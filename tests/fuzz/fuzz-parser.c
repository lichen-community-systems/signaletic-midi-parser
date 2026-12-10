// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include <stddef.h> // size_t, NULL
#include <stdint.h> // uint8_t
#include <stdio.h> // fprintf, stderr
#include <stdlib.h> // abort, free, malloc
#include <string.h> // memcmp, memcpy
#include "signaletic-midi-parser.h"
#include "signaletic-midi-parser-test-support.h"

#define MAX_INPUT_SIZE 4096
#define MAX_EVENTS (3 * MAX_INPUT_SIZE)
#define MAX_EVENT_BYTES (4 * MAX_INPUT_SIZE)
#define MAX_SYSEX_BUFFER_SIZE 64
#define HEADER_SIZE 2

#define SEGMENT_LENGTH_MASK 0x1F
#define SEGMENT_RESETS_FIRST 0x20
#define SEGMENT_FEEDS_FROM_CALLBACK 0x40

enum FeedMode {
    FeedMode_ALL_AT_ONCE,
    FeedMode_ONE_BYTE_AT_A_TIME,
    FeedMode_SEGMENTS,
    FeedMode_COUNT
};

struct Event {
    enum sig_MidiTestEventKind kind;
    size_t offset;
    size_t size;
};

typedef void (*FeedFunction)(const uint8_t* bytes, size_t size);

struct Target {
    FeedFunction feed;
    struct Event events[MAX_EVENTS];
    size_t numEvents;
    uint8_t bytes[MAX_EVENT_BYTES];
    size_t numBytes;
    const uint8_t* pending;
    size_t pendingSize;
};

static struct sig_MidiCallbackParser* parser;
static struct sig_MidiEventForwarder forwarder;
static struct sig_MidiParserChecker checker;
static struct sig_MidiReferenceModel model;
static struct Target parserTarget;
static struct Target modelTarget;

static void fail(const char* reason, size_t index) {
    fprintf(stderr, "%s at event %zu\n", reason, index);
    abort();
}

static void feedPending(struct Target* target) {
    if (target->pendingSize == 0) {
        return;
    }

    const uint8_t* bytes = target->pending;
    size_t size = target->pendingSize;
    target->pending = NULL;
    target->pendingSize = 0;
    target->feed(bytes, size);
}

static void recordEvent(void* context, const struct sig_MidiEvent* event) {
    struct Target* target = (struct Target*) context;
    size_t size = sig_MidiTestSupport_eventSize(event);
    if (target->numEvents == MAX_EVENTS ||
        size > MAX_EVENT_BYTES - target->numBytes) {
        fail("Too many events", target->numEvents);
    }

    struct Event* recorded = &target->events[target->numEvents];
    recorded->kind = sig_MidiTestSupport_eventKind(event);
    recorded->offset = target->numBytes;
    recorded->size = size;
    memcpy(target->bytes + target->numBytes,
        sig_MidiTestSupport_eventBytes(event), size);
    target->numBytes += size;
    target->numEvents++;

    feedPending(target);
}

static void checkAndRecordEvent(void* context,
    const struct sig_MidiEvent* event) {
    sig_MidiParserChecker_check(&checker, event);
    recordEvent(context, event);
}

static void feedParser(const uint8_t* bytes, size_t size) {
    sig_MidiCallbackParser_feedBytes(parser, bytes, size, 0);
}

static void feedModel(const uint8_t* bytes, size_t size) {
    for (size_t i = 0; i < size; i++) {
        sig_MidiReferenceModel_feedByte(&model, bytes[i]);
    }
}

static void initTarget(struct Target* target, FeedFunction feed) {
    target->feed = feed;
    target->numEvents = 0;
    target->numBytes = 0;
    target->pending = NULL;
    target->pendingSize = 0;
}

static void feedBoth(const uint8_t* bytes, size_t size) {
    parserTarget.feed(bytes, size);
    modelTarget.feed(bytes, size);
}

static void feedBothFromNextCallback(const uint8_t* bytes, size_t size) {
    feedPending(&parserTarget);
    feedPending(&modelTarget);
    parserTarget.pending = bytes;
    parserTarget.pendingSize = size;
    modelTarget.pending = bytes;
    modelTarget.pendingSize = size;
}

static void resetBoth(void) {
    sig_MidiCallbackParser_reset(parser);
    sig_MidiReferenceModel_reset(&model);
}

static void feedSegments(const uint8_t* data, size_t size) {
    size_t offset = 0;
    while (offset < size) {
        uint8_t control = data[offset];
        offset++;
        size_t length = (size_t) (control & SEGMENT_LENGTH_MASK);
        if (length > size - offset) {
            length = size - offset;
        }

        if (control & SEGMENT_RESETS_FIRST) {
            resetBoth();
        }

        if (control & SEGMENT_FEEDS_FROM_CALLBACK) {
            feedBothFromNextCallback(data + offset, length);
        } else {
            feedBoth(data + offset, length);
        }

        offset += length;
    }
}

static void feedStream(enum FeedMode mode, const uint8_t* data, size_t size) {
    switch (mode) {
        case FeedMode_ALL_AT_ONCE:
            feedBoth(data, size);
            break;
        case FeedMode_ONE_BYTE_AT_A_TIME:
            for (size_t i = 0; i < size; i++) {
                feedBoth(data + i, 1);
            }
            break;
        default:
            feedSegments(data, size);
            break;
    }
}

static void checkInvariants(void) {
    if (checker.firstViolation != sig_MidiParserChecker_Violation_NONE) {
        fprintf(stderr, "Invariant violation %d\n",
            (int) checker.firstViolation);
        abort();
    }

    if (sig_MidiParserChecker_checkFinished(&checker) !=
        sig_MidiParserChecker_Violation_NONE) {
        fprintf(stderr, "SysEx message did not end\n");
        abort();
    }
}

static void compareEvents(void) {
    size_t numEvents = parserTarget.numEvents < modelTarget.numEvents ?
        parserTarget.numEvents : modelTarget.numEvents;
    for (size_t i = 0; i < numEvents; i++) {
        const struct Event* expected = &modelTarget.events[i];
        const struct Event* actual = &parserTarget.events[i];
        if (expected->kind != actual->kind) {
            fail("Event kinds differ", i);
        }

        if (expected->size != actual->size ||
            memcmp(modelTarget.bytes + expected->offset,
                parserTarget.bytes + actual->offset, expected->size) != 0) {
            fail("Event bytes differ", i);
        }
    }

    if (parserTarget.numEvents != modelTarget.numEvents) {
        fail("Numbers of events differ", numEvents);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < HEADER_SIZE || size > MAX_INPUT_SIZE) {
        return 0;
    }

    size_t sysexBufferSize = (size_t) data[0] % MAX_SYSEX_BUFFER_SIZE + 1;
    enum FeedMode mode = (enum FeedMode) (data[1] % FeedMode_COUNT);
    parser = (struct sig_MidiCallbackParser*) malloc(sizeof(*parser));
    uint8_t* parserBuffer = (uint8_t*) malloc(sysexBufferSize);
    uint8_t* modelBuffer = (uint8_t*) malloc(sysexBufferSize);
    if (parser == NULL || parserBuffer == NULL || modelBuffer == NULL) {
        abort();
    }

    initTarget(&parserTarget, feedParser);
    initTarget(&modelTarget, feedModel);
    sig_MidiParserChecker_init(&checker, &parser->parser);
    sig_MidiEventForwarder_init(&forwarder, checkAndRecordEvent, &parserTarget);
    sig_MidiCallbackParser_init(parser, parserBuffer, sysexBufferSize,
        sig_MidiEventForwarder_callbacks, &forwarder);
    sig_MidiReferenceModel_init(&model, modelBuffer, sysexBufferSize,
        recordEvent, &modelTarget);

    feedStream(mode, data + HEADER_SIZE, size - HEADER_SIZE);
    feedPending(&parserTarget);
    feedPending(&modelTarget);
    resetBoth();

    checkInvariants();
    compareEvents();

    free(parser);
    free(parserBuffer);
    free(modelBuffer);
    return 0;
}
