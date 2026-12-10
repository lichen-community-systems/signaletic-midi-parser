// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include <stddef.h> // size_t, NULL
#include <stdint.h> // uint8_t
#include <stdlib.h> // free, malloc
#include <string.h> // memcpy, memset
#include <unity.h>
#include "signaletic-midi-parser.h"
#include "signaletic-midi-parser-test-support.h"

#define SYSEX_BUFFER_SIZE 4
#define MAX_EVENTS 16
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

struct PendingBytes {
    uint8_t bytes[MAX_EVENT_SIZE];
    size_t size;
};

struct sig_MidiCallbackParser parser;
struct sig_MidiParserChecker checker;
uint8_t* sysexBuffer = NULL;
struct Recorder recorder;
struct PendingBytes pending;
struct sig_MidiEventForwarder forwarder;

static void recordEvent(void* context, const struct sig_MidiEvent* event) {
    struct Recorder* self = (struct Recorder*) context;
    size_t size = sig_MidiTestSupport_eventSize(event);
    TEST_ASSERT_LESS_THAN_size_t(MAX_EVENTS, self->numEvents);
    TEST_ASSERT_LESS_OR_EQUAL_size_t(MAX_EVENT_SIZE, size);

    sig_MidiParserChecker_check(&checker, event);
    struct Event* recorded = &self->events[self->numEvents];
    recorded->kind = sig_MidiTestSupport_eventKind(event);
    memcpy(recorded->bytes, sig_MidiTestSupport_eventBytes(event), size);
    recorded->size = size;
    self->numEvents++;
}

static void feedPendingBytes(void) {
    size_t size = pending.size;
    pending.size = 0;
    sig_MidiCallbackParser_feedBytes(&parser, pending.bytes, size, 0);
}

static void recordEventThenFeed(void* context,
    const struct sig_MidiEvent* event) {
    recordEvent(context, event);
    feedPendingBytes();
}

static void recordEventThenReset(void* context,
    const struct sig_MidiEvent* event) {
    recordEvent(context, event);
    sig_MidiCallbackParser_reset(&parser);
}

static void allocateSysexBuffer(size_t size) {
    free(sysexBuffer);
    sysexBuffer = (uint8_t*) malloc(size);
    TEST_ASSERT_NOT_NULL(sysexBuffer);
}

static void initParserWith(sig_MidiTestSupport_EventCallback onEvent,
    size_t sysexBufferSize) {
    memset(&recorder, 0, sizeof(recorder));
    pending.size = 0;
    allocateSysexBuffer(sysexBufferSize);
    sig_MidiParserChecker_init(&checker, &parser.parser);
    sig_MidiEventForwarder_init(&forwarder, onEvent, &recorder);
    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, sysexBufferSize, sig_MidiEventForwarder_callbacks,
        &forwarder);
    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
}

static void initParser(size_t sysexBufferSize) {
    initParserWith(recordEvent, sysexBufferSize);
}

static void assertEvent(size_t index, enum sig_MidiTestEventKind kind,
    const uint8_t* bytes, size_t size) {
    TEST_ASSERT_LESS_THAN_size_t(recorder.numEvents, index);

    struct Event* event = &recorder.events[index];
    TEST_ASSERT_EQUAL_INT(kind, event->kind);
    TEST_ASSERT_EQUAL_size_t(size, event->size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, event->bytes, size);
}

static void assertEmptyEvent(size_t index, enum sig_MidiTestEventKind kind) {
    TEST_ASSERT_LESS_THAN_size_t(recorder.numEvents, index);

    struct Event* event = &recorder.events[index];
    TEST_ASSERT_EQUAL_INT(kind, event->kind);
    TEST_ASSERT_EQUAL_size_t(0, event->size);
}

#define FEED(...) do { \
    const uint8_t bytes[] = {__VA_ARGS__}; \
    sig_MidiCallbackParser_feedBytes(&parser, bytes, sizeof(bytes), 0); \
} while (0)

#define FEED_FROM_NEXT_CALLBACK(...) do { \
    uint8_t bytes[] = {__VA_ARGS__}; \
    memcpy(pending.bytes, bytes, sizeof(bytes)); \
    pending.size = sizeof(bytes); \
} while (0)

#define ASSERT_EVENT(index, kind, ...) do { \
    uint8_t expected[] = {__VA_ARGS__}; \
    assertEvent((index), (kind), expected, sizeof(expected)); \
} while (0)

void setUp(void) {
    initParser(SYSEX_BUFFER_SIZE);
}

void tearDown(void) {
    sig_MidiCallbackParser_reset(&parser);
    enum sig_MidiParserChecker_Violation firstViolation = checker.firstViolation;
    enum sig_MidiParserChecker_Violation finishedViolation =
        sig_MidiParserChecker_checkFinished(&checker);
    free(sysexBuffer);
    sysexBuffer = NULL;

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_NONE, firstViolation);
    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_NONE,
        finishedViolation);
}

void test_sig_MidiCallbackParser_noteOn(void) {
    FEED(0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_runningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3E, 0x41);
}

void test_sig_MidiCallbackParser_runningStatusTwoByteMessages(void) {
    FEED(0xC3, 0x01, 0x02);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xC3, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xC3, 0x02);
}

void test_sig_MidiCallbackParser_realtimeWithinMessage(void) {
    FEED(0x90, 0x3C, 0xF8, 0x40, 0x3E, 0xFA, 0x41);

    TEST_ASSERT_EQUAL_size_t(4, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF8);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0xFA);
    ASSERT_EVENT(3, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3E, 0x41);
}

void test_sig_MidiCallbackParser_tuneRequestCancelsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xF6, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xF6);
}

void test_sig_MidiCallbackParser_sysexCancelsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xF0, 0x7E, 0xF7, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x7E, 0xF7);
}

void test_sig_MidiCallbackParser_sysexDiscardsPartialMessage(void) {
    FEED(0x90, 0x3C, 0xF0, 0x01, 0xF7, 0x40);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x01, 0xF7);
}

void test_sig_MidiCallbackParser_orphanDataBytesIgnored(void) {
    FEED(0x3C, 0x40, 0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_sysexChunks(void) {
    FEED(0xF0, 0x01, 0x02, 0x03, 0x04, 0x05, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0x04, 0x05, 0xF7);
}

void test_sig_MidiCallbackParser_sysexEndOfExclusiveAloneInFinalChunk(void) {
    FEED(0xF0, 0x01, 0x02, 0x03, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF7);
}

void test_sig_MidiCallbackParser_sysexBufferOfOneByte(void) {
    initParser(1);

    FEED(0xF0, 0x01, 0xF7);

    TEST_ASSERT_EQUAL_size_t(3, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0x01);
    ASSERT_EVENT(2, sig_MidiTestEventKind_SYSEX_ENDED, 0xF7);
}

void test_sig_MidiCallbackParser_realtimeWithinSysex(void) {
    FEED(0xF0, 0x01, 0xF8, 0x02, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF8);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x01, 0x02, 0xF7);
}

void test_sig_MidiCallbackParser_realtimeAcrossSysexChunks(void) {
    FEED(0xF0, 0x01, 0x02, 0xF8, 0x03, 0x04, 0xFE, 0x05, 0x06, 0x07, 0xF8,
        0xF7);

    TEST_ASSERT_EQUAL_size_t(6, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF8);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0xFE);
    ASSERT_EVENT(3, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0x04, 0x05, 0x06, 0x07);
    ASSERT_EVENT(4, sig_MidiTestEventKind_MESSAGE, 0xF8);
    ASSERT_EVENT(5, sig_MidiTestEventKind_SYSEX_ENDED, 0xF7);
}

void test_sig_MidiCallbackParser_undefinedRealtimeWithinSysex(void) {
    FEED(0xF0, 0x01, 0xF9, 0x02, 0xFD, 0xF7);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x01, 0x02, 0xF7);
}

void test_sig_MidiCallbackParser_systemResetWithinSysex(void) {
    FEED(0xF0, 0x01, 0xFF, 0x02, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xFF);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x01, 0x02, 0xF7);
}

void test_sig_MidiCallbackParser_systemResetClearsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xFF, 0x3D, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xFF);
}

void test_sig_MidiCallbackParser_systemResetDiscardsPartialMessage(void) {
    FEED(0x90, 0x3C, 0xFF, 0x40);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xFF);
}

void test_sig_MidiCallbackParser_statusByteEndsSysex(void) {
    FEED(0xF0, 0x01, 0x02, 0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01, 0x02);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_mtcQuarterFrame(void) {
    FEED(0xF1, 0x35);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF1, 0x35);
}

void test_sig_MidiCallbackParser_songPositionPointer(void) {
    FEED(0xF2, 0x10, 0x20);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF2, 0x10, 0x20);
}

void test_sig_MidiCallbackParser_songSelectCancelsRunningStatus(void) {
    FEED(0xC0, 0x05, 0xF3, 0x07, 0x08);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xC0, 0x05);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xF3, 0x07);
}

void test_sig_MidiCallbackParser_systemCommonIsNotRunningStatus(void) {
    FEED(0xF2, 0x10, 0x20, 0x11, 0x21);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF2, 0x10, 0x20);
}

void test_sig_MidiCallbackParser_messageCallbackCanFeedParser(void) {
    initParserWith(recordEventThenFeed, SYSEX_BUFFER_SIZE);
    FEED_FROM_NEXT_CALLBACK(0xB0, 0x07);

    FEED(0x90, 0x3C, 0x40, 0x64);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xB0, 0x07, 0x64);
}

void test_sig_MidiCallbackParser_tuneRequestCallbackCanFeedParser(void) {
    initParserWith(recordEventThenFeed, SYSEX_BUFFER_SIZE);
    FEED_FROM_NEXT_CALLBACK(0x90, 0x3C);

    FEED(0xF6, 0x40);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF6);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_sysexChunkCallbackCanFeedParser(void) {
    initParserWith(recordEventThenFeed, 2);
    FEED_FROM_NEXT_CALLBACK(0x7F);

    FEED(0xF0, 0x01, 0x02, 0xF7);

    TEST_ASSERT_EQUAL_size_t(3, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0x7F, 0x02);
    ASSERT_EVENT(2, sig_MidiTestEventKind_SYSEX_ENDED, 0xF7);
}

void test_sig_MidiCallbackParser_statusByteAfterFullSysexChunk(void) {
    FEED(0xF0, 0x01, 0x02, 0x03, 0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(3, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    assertEmptyEvent(1, sig_MidiTestEventKind_SYSEX_CUT_OFF);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_undefinedStatusBytesIgnored(void) {
    FEED(0xF4, 0xF5, 0xF9, 0xFD);

    TEST_ASSERT_EQUAL_size_t(0, recorder.numEvents);
}

void test_sig_MidiCallbackParser_undefinedRealtimeWithinMessage(void) {
    FEED(0x90, 0x3C, 0xF9, 0x40, 0xFD, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3E, 0x41);
}

void test_sig_MidiCallbackParser_undefinedSystemCommonCancelsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xF4, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_strayEndOfExclusiveCancelsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40, 0xF7, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_resetEndsSysex(void) {
    FEED(0xF0, 0x01, 0x02, 0x03, 0x04, 0x05);

    sig_MidiCallbackParser_reset(&parser);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0x04, 0x05);
}

void test_sig_MidiCallbackParser_initRejectsNullSysexBuffer(void) {
    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        NULL, SYSEX_BUFFER_SIZE, sig_MidiEventForwarder_callbacks, &forwarder);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_NULL_BUFFER, status);
}

void test_sig_MidiParser_isNoteOn(void) {
    uint8_t noteOn[] = {0x91, 0x3C, 0x40};
    uint8_t zeroVelocity[] = {0x91, 0x3C, 0x00};
    uint8_t noteOff[] = {0x81, 0x3C, 0x40};

    TEST_ASSERT_TRUE(sig_MidiParser_isNoteOn(noteOn, sizeof(noteOn)));
    TEST_ASSERT_FALSE(sig_MidiParser_isNoteOn(zeroVelocity,
        sizeof(zeroVelocity)));
    TEST_ASSERT_FALSE(sig_MidiParser_isNoteOn(noteOff, sizeof(noteOff)));
}

void test_sig_MidiParser_isNoteOnRequiresThreeBytes(void) {
    uint8_t status[] = {0x90};

    TEST_ASSERT_FALSE(sig_MidiParser_isNoteOn(status, sizeof(status)));
}

void test_sig_MidiParser_isNoteOff(void) {
    uint8_t noteOff[] = {0x81, 0x3C, 0x40};
    uint8_t zeroVelocity[] = {0x91, 0x3C, 0x00};
    uint8_t noteOn[] = {0x91, 0x3C, 0x40};

    TEST_ASSERT_TRUE(sig_MidiParser_isNoteOff(noteOff, sizeof(noteOff)));
    TEST_ASSERT_TRUE(sig_MidiParser_isNoteOff(zeroVelocity,
        sizeof(zeroVelocity)));
    TEST_ASSERT_FALSE(sig_MidiParser_isNoteOff(noteOn, sizeof(noteOn)));
}

void test_sig_MidiParser_isNoteOffRequiresThreeBytes(void) {
    uint8_t status[] = {0x80};

    TEST_ASSERT_FALSE(sig_MidiParser_isNoteOff(status, sizeof(status)));
}

void test_sig_MidiParser_isNoteOffRejectsOtherMessages(void) {
    uint8_t controlChange[] = {0xB1, 0x07, 0x00};

    TEST_ASSERT_FALSE(sig_MidiParser_isNoteOff(controlChange,
        sizeof(controlChange)));
}

void test_sig_MidiParser_undefinedRealtimeStatusesHaveNoDataBytes(void) {
    TEST_ASSERT_EQUAL_UINT8(0, sig_MidiParser_messageDataSize(0xF9));
    TEST_ASSERT_EQUAL_UINT8(0, sig_MidiParser_messageDataSize(0xFD));
}

void test_sig_MidiCallbackParser_channelMessageSizes(void) {
    FEED(0x80, 0x3C, 0x40, 0xA0, 0x3C, 0x10, 0xD0, 0x11, 0xE0, 0x00, 0x40);

    TEST_ASSERT_EQUAL_size_t(4, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x80, 0x3C, 0x40);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xA0, 0x3C, 0x10);
    ASSERT_EVENT(2, sig_MidiTestEventKind_MESSAGE, 0xD0, 0x11);
    ASSERT_EVENT(3, sig_MidiTestEventKind_MESSAGE, 0xE0, 0x00, 0x40);
}

void test_sig_MidiCallbackParser_statusByteDiscardsPartialMessage(void) {
    FEED(0x90, 0x3C, 0x80, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x80, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_realtimeWithinSystemCommon(void) {
    FEED(0xF2, 0x10, 0xF8, 0x20);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0xF8);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xF2, 0x10, 0x20);
}

void test_sig_MidiCallbackParser_sysexStartEndsSysex(void) {
    FEED(0xF0, 0x01, 0xF0, 0x02, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x02, 0xF7);
}

void test_sig_MidiCallbackParser_tuneRequestEndsSysex(void) {
    FEED(0xF0, 0x01, 0xF6);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0xF6);
}

void test_sig_MidiCallbackParser_undefinedSystemCommonEndsSysex(void) {
    FEED(0xF0, 0x01, 0xF4, 0xF0, 0x02, 0xF5);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x02);
}

void test_sig_MidiCallbackParser_resetClearsRunningStatus(void) {
    FEED(0x90, 0x3C, 0x40);

    sig_MidiCallbackParser_reset(&parser);
    FEED(0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_resetDiscardsPartialMessage(void) {
    FEED(0x90, 0x3C);

    sig_MidiCallbackParser_reset(&parser);
    FEED(0x40);

    TEST_ASSERT_EQUAL_size_t(0, recorder.numEvents);
}

void test_sig_MidiCallbackParser_sysexEndCallbackCanFeedParser(void) {
    initParserWith(recordEventThenFeed, SYSEX_BUFFER_SIZE);
    FEED_FROM_NEXT_CALLBACK(0x90, 0x3C);

    FEED(0xF0, 0x01, 0xF7, 0x40);

    TEST_ASSERT_EQUAL_size_t(2, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_ENDED, 0xF0, 0x01, 0xF7);
    ASSERT_EVENT(1, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_callbackCanResetParser(void) {
    initParserWith(recordEventThenReset, SYSEX_BUFFER_SIZE);

    FEED(0x90, 0x3C, 0x40, 0x3E, 0x41);

    TEST_ASSERT_EQUAL_size_t(1, recorder.numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_MESSAGE, 0x90, 0x3C, 0x40);
}

void test_sig_MidiCallbackParser_initRejectsEmptySysexBuffer(void) {
    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, 0, sig_MidiEventForwarder_callbacks, &forwarder);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_BUFFER_TOO_SMALL, status);
}

void test_sig_MidiCallbackParser_initRejectsNullMessageCallback(void) {
    struct sig_MidiCallbackParser_Callbacks callbacks =
        sig_MidiEventForwarder_callbacks;
    callbacks.onMessage = NULL;

    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, SYSEX_BUFFER_SIZE, callbacks, &forwarder);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_NULL_CALLBACK, status);
}

void test_sig_MidiCallbackParser_initRejectsNullSysexCallback(void) {
    struct sig_MidiCallbackParser_Callbacks callbacks =
        sig_MidiEventForwarder_callbacks;
    callbacks.onSysex = NULL;

    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, SYSEX_BUFFER_SIZE, callbacks, &forwarder);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_NULL_CALLBACK, status);
}

static void* contexts[MAX_EVENTS];
static size_t numContexts;

static void recordContext(void* context) {
    TEST_ASSERT_LESS_THAN_size_t(MAX_EVENTS, numContexts);
    contexts[numContexts] = context;
    numContexts++;
}

static void recordMessageContext(void* context,
    struct sig_MidiMessage message, uint32_t firstByteTime) {
    (void) message;
    (void) firstByteTime;
    recordContext(context);
}

static void recordSysexContext(void* context, const uint8_t* sysexData,
    size_t size, enum sig_MidiSysexState state, uint32_t firstByteTime) {
    (void) sysexData;
    (void) size;
    (void) state;
    (void) firstByteTime;
    recordContext(context);
}

void test_sig_MidiCallbackParser_passesItsContextToEachCallback(void) {
    static const struct sig_MidiCallbackParser_Callbacks callbacks = {
        recordMessageContext, recordSysexContext
    };
    uint8_t context = 0;
    numContexts = 0;
    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, SYSEX_BUFFER_SIZE, callbacks, &context);

    FEED(0x90, 0x3C, 0x40, 0xF0, 0x01, 0x02, 0x03, 0x04, 0xF7);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
    TEST_ASSERT_EQUAL_size_t(3, numContexts);
    for (size_t i = 0; i < numContexts; i++) {
        TEST_ASSERT_EQUAL_PTR(&context, contexts[i]);
    }
}

static enum sig_MidiSysexState sysexStates[MAX_EVENTS];
static size_t sysexSizes[MAX_EVENTS];
static size_t numSysexCalls;

static void recordSysexState(void* context, const uint8_t* sysexData,
    size_t size, enum sig_MidiSysexState state, uint32_t firstByteTime) {
    (void) context;
    (void) sysexData;
    (void) firstByteTime;
    TEST_ASSERT_LESS_THAN_size_t(MAX_EVENTS, numSysexCalls);
    sysexStates[numSysexCalls] = state;
    sysexSizes[numSysexCalls] = size;
    numSysexCalls++;
}

void test_sig_MidiCallbackParser_passesEachSysexState(void) {
    static const struct sig_MidiCallbackParser_Callbacks callbacks = {
        sig_MidiCallbackParser_ignoreMessage, recordSysexState
    };
    numSysexCalls = 0;
    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, SYSEX_BUFFER_SIZE, callbacks, NULL);

    FEED(0xF0, 0x01, 0x02, 0x03, 0x04, 0xF7, 0xF0, 0x05, 0xF6);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
    TEST_ASSERT_EQUAL_size_t(3, numSysexCalls);
    TEST_ASSERT_EQUAL_INT(sig_MidiSysexState_IN_PROGRESS, sysexStates[0]);
    TEST_ASSERT_EQUAL_size_t(4, sysexSizes[0]);
    TEST_ASSERT_EQUAL_INT(sig_MidiSysexState_ENDED, sysexStates[1]);
    TEST_ASSERT_EQUAL_size_t(2, sysexSizes[1]);
    TEST_ASSERT_EQUAL_INT(sig_MidiSysexState_CUT_OFF, sysexStates[2]);
    TEST_ASSERT_EQUAL_size_t(2, sysexSizes[2]);
}

static uint32_t messageTime;
static uint32_t sysexTime;

static void recordMessageTime(void* context, struct sig_MidiMessage message,
    uint32_t firstByteTime) {
    (void) context;
    (void) message;
    messageTime = firstByteTime;
}

static void recordSysexTime(void* context, const uint8_t* sysexData,
    size_t size, enum sig_MidiSysexState state, uint32_t firstByteTime) {
    (void) context;
    (void) sysexData;
    (void) size;
    (void) state;
    sysexTime = firstByteTime;
}

void test_sig_MidiCallbackParser_passesFirstByteTimes(void) {
    static const struct sig_MidiCallbackParser_Callbacks callbacks = {
        recordMessageTime, recordSysexTime
    };
    const uint8_t first[] = {0x90};
    const uint8_t second[] = {0x3C, 0x40, 0xF0, 0x01};
    const uint8_t third[] = {0xF7};
    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, SYSEX_BUFFER_SIZE, callbacks, NULL);

    sig_MidiCallbackParser_feedBytes(&parser, first, sizeof(first), 10);
    sig_MidiCallbackParser_feedBytes(&parser, second, sizeof(second), 20);
    sig_MidiCallbackParser_feedBytes(&parser, third, sizeof(third), 30);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(10, messageTime);
    TEST_ASSERT_EQUAL_UINT32(20, sysexTime);
}

static size_t numMessages;

static void countMessage(void* context, struct sig_MidiMessage message,
    uint32_t firstByteTime) {
    (void) context;
    (void) message;
    (void) firstByteTime;
    numMessages++;
}

void test_sig_MidiCallbackParser_ignoreSysexLeavesOnlyMessages(void) {
    static const struct sig_MidiCallbackParser_Callbacks callbacks = {
        countMessage, sig_MidiCallbackParser_ignoreSysex
    };
    numMessages = 0;
    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, SYSEX_BUFFER_SIZE, callbacks, NULL);

    FEED(0xF0, 0x01, 0x02, 0x03, 0x04, 0xF7, 0x90, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
    TEST_ASSERT_EQUAL_size_t(1, numMessages);
}

void test_sig_MidiCallbackParser_ignoreMessageLeavesOnlySysex(void) {
    static const struct sig_MidiCallbackParser_Callbacks callbacks = {
        sig_MidiCallbackParser_ignoreMessage, recordSysexState
    };
    numSysexCalls = 0;
    enum sig_MidiParser_Status status = sig_MidiCallbackParser_init(&parser,
        sysexBuffer, SYSEX_BUFFER_SIZE, callbacks, NULL);

    FEED(0x90, 0x3C, 0x40, 0xF0, 0x01, 0x02, 0x03, 0x04, 0xF7);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
    TEST_ASSERT_EQUAL_size_t(2, numSysexCalls);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_sig_MidiCallbackParser_noteOn);
    RUN_TEST(test_sig_MidiCallbackParser_runningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_runningStatusTwoByteMessages);
    RUN_TEST(test_sig_MidiCallbackParser_realtimeWithinMessage);
    RUN_TEST(test_sig_MidiCallbackParser_tuneRequestCancelsRunningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_sysexCancelsRunningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_sysexDiscardsPartialMessage);
    RUN_TEST(test_sig_MidiCallbackParser_orphanDataBytesIgnored);
    RUN_TEST(test_sig_MidiCallbackParser_sysexChunks);
    RUN_TEST(test_sig_MidiCallbackParser_sysexEndOfExclusiveAloneInFinalChunk);
    RUN_TEST(test_sig_MidiCallbackParser_sysexBufferOfOneByte);
    RUN_TEST(test_sig_MidiCallbackParser_realtimeWithinSysex);
    RUN_TEST(test_sig_MidiCallbackParser_realtimeAcrossSysexChunks);
    RUN_TEST(test_sig_MidiCallbackParser_undefinedRealtimeWithinSysex);
    RUN_TEST(test_sig_MidiCallbackParser_systemResetWithinSysex);
    RUN_TEST(test_sig_MidiCallbackParser_systemResetClearsRunningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_systemResetDiscardsPartialMessage);
    RUN_TEST(test_sig_MidiCallbackParser_statusByteEndsSysex);
    RUN_TEST(test_sig_MidiCallbackParser_mtcQuarterFrame);
    RUN_TEST(test_sig_MidiCallbackParser_songPositionPointer);
    RUN_TEST(test_sig_MidiCallbackParser_songSelectCancelsRunningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_systemCommonIsNotRunningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_messageCallbackCanFeedParser);
    RUN_TEST(test_sig_MidiCallbackParser_tuneRequestCallbackCanFeedParser);
    RUN_TEST(test_sig_MidiCallbackParser_sysexChunkCallbackCanFeedParser);
    RUN_TEST(test_sig_MidiCallbackParser_statusByteAfterFullSysexChunk);
    RUN_TEST(test_sig_MidiCallbackParser_undefinedStatusBytesIgnored);
    RUN_TEST(test_sig_MidiCallbackParser_undefinedRealtimeWithinMessage);
    RUN_TEST(test_sig_MidiCallbackParser_undefinedSystemCommonCancelsRunningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_strayEndOfExclusiveCancelsRunningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_resetEndsSysex);
    RUN_TEST(test_sig_MidiCallbackParser_initRejectsNullSysexBuffer);
    RUN_TEST(test_sig_MidiParser_isNoteOn);
    RUN_TEST(test_sig_MidiParser_isNoteOnRequiresThreeBytes);
    RUN_TEST(test_sig_MidiParser_isNoteOff);
    RUN_TEST(test_sig_MidiParser_isNoteOffRequiresThreeBytes);
    RUN_TEST(test_sig_MidiParser_isNoteOffRejectsOtherMessages);
    RUN_TEST(test_sig_MidiParser_undefinedRealtimeStatusesHaveNoDataBytes);
    RUN_TEST(test_sig_MidiCallbackParser_channelMessageSizes);
    RUN_TEST(test_sig_MidiCallbackParser_statusByteDiscardsPartialMessage);
    RUN_TEST(test_sig_MidiCallbackParser_realtimeWithinSystemCommon);
    RUN_TEST(test_sig_MidiCallbackParser_sysexStartEndsSysex);
    RUN_TEST(test_sig_MidiCallbackParser_tuneRequestEndsSysex);
    RUN_TEST(test_sig_MidiCallbackParser_undefinedSystemCommonEndsSysex);
    RUN_TEST(test_sig_MidiCallbackParser_resetClearsRunningStatus);
    RUN_TEST(test_sig_MidiCallbackParser_resetDiscardsPartialMessage);
    RUN_TEST(test_sig_MidiCallbackParser_sysexEndCallbackCanFeedParser);
    RUN_TEST(test_sig_MidiCallbackParser_callbackCanResetParser);
    RUN_TEST(test_sig_MidiCallbackParser_initRejectsEmptySysexBuffer);
    RUN_TEST(test_sig_MidiCallbackParser_initRejectsNullMessageCallback);
    RUN_TEST(test_sig_MidiCallbackParser_initRejectsNullSysexCallback);
    RUN_TEST(test_sig_MidiCallbackParser_passesItsContextToEachCallback);
    RUN_TEST(test_sig_MidiCallbackParser_passesEachSysexState);
    RUN_TEST(test_sig_MidiCallbackParser_passesFirstByteTimes);
    RUN_TEST(test_sig_MidiCallbackParser_ignoreSysexLeavesOnlyMessages);
    RUN_TEST(test_sig_MidiCallbackParser_ignoreMessageLeavesOnlySysex);

    return UNITY_END();
}
