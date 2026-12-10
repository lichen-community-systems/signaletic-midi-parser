// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include <inttypes.h> // PRIX32
#include <stdbool.h> // bool
#include <stddef.h> // size_t
#include <stdint.h> // uint8_t, uint32_t
#include <stdio.h> // snprintf
#include <stdlib.h> // free, malloc
#include <string.h> // memcpy
#include <unity.h>
#include "signaletic-midi-parser.h"
#include "signaletic-midi-parser-test-support.h"

#define SYSEX_BUFFER_SIZE 4
#define MAX_EVENTS 128
#define NUM_GENERATED_STREAMS 2000
#define GENERATED_STREAM_LENGTH 48
#define MAX_GENERATED_BUFFER_SIZE 8
#define MAX_EVENT_SIZE 16

struct Event {
    enum sig_MidiTestEventKind kind;
    uint8_t bytes[MAX_EVENT_SIZE];
    size_t size;
};

struct Recorder {
    struct Event events[MAX_EVENTS];
    size_t numEvents;
};

static void recordEvent(void* context, const struct sig_MidiEvent* event) {
    struct Recorder* recorder = (struct Recorder*) context;
    size_t size = sig_MidiTestSupport_eventSize(event);
    TEST_ASSERT_LESS_THAN_size_t(MAX_EVENTS, recorder->numEvents);
    TEST_ASSERT_LESS_OR_EQUAL_size_t(MAX_EVENT_SIZE, size);

    struct Event* recorded = &recorder->events[recorder->numEvents];
    recorded->kind = sig_MidiTestSupport_eventKind(event);
    memcpy(recorded->bytes, sig_MidiTestSupport_eventBytes(event), size);
    recorded->size = size;
    recorder->numEvents++;
}

static uint8_t sysexBuffer[SYSEX_BUFFER_SIZE];
static struct sig_MidiReferenceModel model;
static struct Recorder recorder;
// These are declared as static so that compareWithParser() fits into the 4 KB stack of RP2350 core 0.
static struct Recorder parserRecorder;
static struct Recorder modelRecorder;
static struct sig_MidiParserChecker checker;
static struct sig_MidiEventForwarder forwarder;

static void initRecorder(struct Recorder* self) {
    self->numEvents = 0;
}

static void checkAndRecordEvent(void* context,
    const struct sig_MidiEvent* event) {
    sig_MidiParserChecker_check(&checker, event);
    recordEvent(context, event);
}

static void startSysexOnFirstCutOff(void* context,
    const struct sig_MidiEvent* event) {
    bool isFirstEvent = recorder.numEvents == 0;
    recordEvent(context, event);
    if (isFirstEvent && sig_MidiTestSupport_eventKind(event) ==
        sig_MidiTestEventKind_SYSEX_CUT_OFF) {
        sig_MidiReferenceModel_feedByte(&model, 0xF0);
    }
}

static void assertEvent(size_t index, enum sig_MidiTestEventKind kind,
    const uint8_t* bytes, size_t size) {
    TEST_ASSERT_LESS_THAN_size_t(recorder.numEvents, index);

    struct Event* event = &recorder.events[index];
    TEST_ASSERT_EQUAL_INT(kind, event->kind);
    TEST_ASSERT_EQUAL_size_t(size, event->size);
    if (size > 0) {
        TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, event->bytes, size);
    }
}

#define FEED(...) do { \
    const uint8_t bytes[] = {__VA_ARGS__}; \
    for (size_t i = 0; i < sizeof(bytes); i++) { \
        sig_MidiReferenceModel_feedByte(&model, bytes[i]); \
    } \
} while (0)

#define ASSERT_EVENT(index, kind, ...) do { \
    const uint8_t expected[] = {__VA_ARGS__}; \
    assertEvent((index), (kind), expected, sizeof(expected)); \
} while (0)

#define ASSERT_EMPTY_EVENT(index, kind) assertEvent((index), (kind), NULL, 0)

static uint32_t nextRandom(uint32_t* state) {
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

// xorshift32 never leaves a state of zero, so a seed must not be zero.
static uint32_t streamSeed(size_t sysexBufferSize, size_t stream) {
    uint32_t seed = (uint32_t) (sysexBufferSize * NUM_GENERATED_STREAMS +
        stream + 1);
    seed ^= seed >> 16;
    seed *= 0x85EBCA6B;
    seed ^= seed >> 13;
    seed *= 0xC2B2AE35;
    seed ^= seed >> 16;
    return seed;
}

static uint8_t generateByte(uint32_t* state) {
    uint32_t kind = nextRandom(state) % 100;
    uint32_t value = nextRandom(state);

    if (kind < 50) {
        return (uint8_t) (value % 0x80);
    }

    if (kind < 75) {
        return (uint8_t) (0x80 + value % 0x70);
    }

    if (kind < 90) {
        return (uint8_t) (0xF0 + value % 0x08);
    }

    return (uint8_t) (0xF8 + value % 0x08);
}

static void assertSameEvents(const struct Recorder* expected,
    const struct Recorder* actual, const char* context) {
    TEST_ASSERT_EQUAL_size_t_MESSAGE(expected->numEvents, actual->numEvents,
        context);

    for (size_t i = 0; i < expected->numEvents; i++) {
        const struct Event* expectedEvent = &expected->events[i];
        const struct Event* actualEvent = &actual->events[i];
        TEST_ASSERT_EQUAL_INT_MESSAGE(expectedEvent->kind, actualEvent->kind,
            context);
        TEST_ASSERT_EQUAL_size_t_MESSAGE(expectedEvent->size,
            actualEvent->size, context);
        if (expectedEvent->size > 0) {
            TEST_ASSERT_EQUAL_HEX8_ARRAY_MESSAGE(expectedEvent->bytes,
                actualEvent->bytes, expectedEvent->size, context);
        }
    }
}

static void compareWithParser(size_t sysexBufferSize, uint32_t seed,
    const char* context) {
    uint32_t state = seed;
    uint8_t* parserBuffer = (uint8_t*) malloc(sysexBufferSize);
    uint8_t* modelBuffer = (uint8_t*) malloc(sysexBufferSize);
    TEST_ASSERT_NOT_NULL(parserBuffer);
    TEST_ASSERT_NOT_NULL(modelBuffer);

    initRecorder(&parserRecorder);
    initRecorder(&modelRecorder);
    struct sig_MidiCallbackParser parser = {0};
    sig_MidiParserChecker_init(&checker, &parser.parser);
    sig_MidiEventForwarder_init(&forwarder, checkAndRecordEvent,
        &parserRecorder);
    sig_MidiCallbackParser_init(&parser, parserBuffer, sysexBufferSize,
        sig_MidiEventForwarder_callbacks, &forwarder);
    sig_MidiReferenceModel_init(&model, modelBuffer, sysexBufferSize,
        recordEvent, &modelRecorder);

    for (size_t i = 0; i < GENERATED_STREAM_LENGTH; i++) {
        if (nextRandom(&state) % 50 == 0) {
            sig_MidiCallbackParser_reset(&parser);
            sig_MidiReferenceModel_reset(&model);
        } else {
            uint8_t byte = generateByte(&state);
            sig_MidiCallbackParser_feedBytes(&parser, &byte, 1, 0);
            sig_MidiReferenceModel_feedByte(&model, byte);
        }
    }

    sig_MidiCallbackParser_reset(&parser);
    sig_MidiReferenceModel_reset(&model);
    enum sig_MidiParserChecker_Violation firstViolation =
        checker.firstViolation;
    enum sig_MidiParserChecker_Violation finishedViolation =
        sig_MidiParserChecker_checkFinished(&checker);
    free(parserBuffer);
    free(modelBuffer);

    TEST_ASSERT_EQUAL_INT_MESSAGE(sig_MidiParserChecker_Violation_NONE,
        firstViolation, context);
    TEST_ASSERT_EQUAL_INT_MESSAGE(sig_MidiParserChecker_Violation_NONE,
        finishedViolation, context);
    assertSameEvents(&modelRecorder, &parserRecorder, context);
}

void setUp(void) {
    initRecorder(&recorder);
    sig_MidiReferenceModel_init(&model, sysexBuffer, sizeof(sysexBuffer),
        recordEvent, &recorder);
}

void tearDown(void) {}

void test_sig_MidiReferenceModel_passesChannelMessage(void) {
    FEED(0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiReferenceModel_usesRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3E, 0x41);
}

void test_sig_MidiReferenceModel_discardsDataBytesWithoutStatus(void) {
    FEED(0x3C, 0x40, 0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiReferenceModel_passesRealtimeInsideMessage(void) {
    FEED(0x90, 0xF8, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF8);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiReferenceModel_ignoresUndefinedRealtimeBytes(void) {
    FEED(0x90, 0x3C, 0xF9, 0x40, 0xFD);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiReferenceModel_systemResetClearsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xFF, 0x3E, 0x41, 0x90, 0x3C, 0xFF, 0x40);

    TEST_ASSERT_EQUAL_size_t(3, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xFF);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0xFF);
}

void test_sig_MidiReferenceModel_passesSystemCommonMessages(void) {
    FEED(0xF1, 0x10, 0xF2, 0x10, 0x20, 0xF3, 0x05, 0xF6);

    TEST_ASSERT_EQUAL_size_t(4, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF1, 0x10);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xF2, 0x10, 0x20);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0xF3, 0x05);
    ASSERT_EVENT(3, sig_MidiTestEventKind_MESSAGE, 0xF6);
}

void test_sig_MidiReferenceModel_systemCommonClearsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xF3, 0x05, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xF3, 0x05);
}

void test_sig_MidiReferenceModel_undefinedStatusClearsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xF4, 0x3E, 0x41,
        0x90, 0x3C, 0x40, 0xF5, 0x3E, 0x41,
        0x90, 0x3C, 0x40, 0xF7, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(3, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiReferenceModel_passesSysexInChunks(void) {
    FEED(0xF0, 0x01, 0x02, 0x03, 0x04, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0x04, 0xF7);
}

void test_sig_MidiReferenceModel_endsSysexWhenEndOfExclusiveFillsBuffer(void) {
    FEED(0xF0, 0x01, 0x02, 0xF7);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x01, 0x02, 0xF7);
}

void test_sig_MidiReferenceModel_passesEndOfExclusiveAfterFullChunk(void) {
    FEED(0xF0, 0x01, 0x02, 0x03, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF7);
}

void test_sig_MidiReferenceModel_passesRealtimeInsideSysex(void) {
    FEED(0xF0, 0x01, 0xF8, 0x02, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF8);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x01, 0x02, 0xF7);
}

void test_sig_MidiReferenceModel_statusByteEndsSysex(void) {
    FEED(0xF0, 0x01, 0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiReferenceModel_endsSysexWithEmptyChunkAfterFullChunk(void) {
    FEED(0xF0, 0x01, 0x02, 0x03, 0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(3, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    ASSERT_EMPTY_EVENT(1, sig_MidiTestEventKind_SYSEX_CUT_OFF);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiReferenceModel_sysexClearsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xF0, 0x01, 0xF7, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x01, 0xF7);
}

void test_sig_MidiReferenceModel_tuneRequestEndsSysex(void) {
    FEED(0xF0, 0x01, 0xF6);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xF6);
}

void test_sig_MidiReferenceModel_sysexStartEndsSysex(void) {
    FEED(0xF0, 0x01, 0xF0, 0x02, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x02, 0xF7);
}

void test_sig_MidiReferenceModel_resetEndsSysexAndClearsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40);
    sig_MidiReferenceModel_reset(&model);
    FEED(0x3E, 0x41, 0xF0, 0x01);
    sig_MidiReferenceModel_reset(&model);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01);
}

void test_sig_MidiReferenceModel_statusByteEndsSysexStartedFromEndCallback(void) {
    sig_MidiReferenceModel_init(&model, sysexBuffer, sizeof(sysexBuffer),
        startSysexOnFirstCutOff, &recorder);
    FEED(0xF0, 0x01, 0xF6);
    sig_MidiReferenceModel_reset(&model);

    TEST_ASSERT_EQUAL_size_t(3, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0xF6);
}

void test_sig_MidiReferenceModel_agreesWithParserOnGeneratedStreams(void) {
    char context[80];

    for (size_t size = 1; size <= MAX_GENERATED_BUFFER_SIZE; size++) {
        for (size_t stream = 0; stream < NUM_GENERATED_STREAMS; stream++) {
            uint32_t seed = streamSeed(size, stream);
            snprintf(context, sizeof(context),
                "SysEx buffer size %zu, stream %zu, seed 0x%08" PRIX32,
                size, stream, seed);
            compareWithParser(size, seed, context);
        }
    }
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_sig_MidiReferenceModel_passesChannelMessage);
    RUN_TEST(test_sig_MidiReferenceModel_usesRunningStatus);
    RUN_TEST(test_sig_MidiReferenceModel_discardsDataBytesWithoutStatus);
    RUN_TEST(test_sig_MidiReferenceModel_passesRealtimeInsideMessage);
    RUN_TEST(test_sig_MidiReferenceModel_ignoresUndefinedRealtimeBytes);
    RUN_TEST(test_sig_MidiReferenceModel_systemResetClearsRunningStatus);
    RUN_TEST(test_sig_MidiReferenceModel_passesSystemCommonMessages);
    RUN_TEST(test_sig_MidiReferenceModel_systemCommonClearsRunningStatus);
    RUN_TEST(test_sig_MidiReferenceModel_undefinedStatusClearsRunningStatus);
    RUN_TEST(test_sig_MidiReferenceModel_passesSysexInChunks);
    RUN_TEST(test_sig_MidiReferenceModel_endsSysexWhenEndOfExclusiveFillsBuffer);
    RUN_TEST(test_sig_MidiReferenceModel_passesEndOfExclusiveAfterFullChunk);
    RUN_TEST(test_sig_MidiReferenceModel_passesRealtimeInsideSysex);
    RUN_TEST(test_sig_MidiReferenceModel_statusByteEndsSysex);
    RUN_TEST(test_sig_MidiReferenceModel_endsSysexWithEmptyChunkAfterFullChunk);
    RUN_TEST(test_sig_MidiReferenceModel_sysexClearsRunningStatus);
    RUN_TEST(test_sig_MidiReferenceModel_tuneRequestEndsSysex);
    RUN_TEST(test_sig_MidiReferenceModel_sysexStartEndsSysex);
    RUN_TEST(test_sig_MidiReferenceModel_resetEndsSysexAndClearsRunningStatus);
    RUN_TEST(test_sig_MidiReferenceModel_statusByteEndsSysexStartedFromEndCallback);
    RUN_TEST(test_sig_MidiReferenceModel_agreesWithParserOnGeneratedStreams);

    return UNITY_END();
}
