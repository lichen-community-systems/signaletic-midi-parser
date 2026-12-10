// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include <stdbool.h> // bool
#include <stddef.h> // size_t
#include <stdint.h> // uint8_t, uint32_t
#include <string.h> // memcpy
#include <unity.h>
#include "signaletic-midi-parser.h"
#include "signaletic-midi-parser-test-support.h"

#define SYSEX_BUFFER_SIZE 4
#define MAX_EVENTS 8
#define MAX_EVENT_SIZE 8

struct RecordedEvent {
    enum sig_MidiTestEventKind kind;
    uint8_t bytes[MAX_EVENT_SIZE];
    size_t size;
    uint32_t time;
};

static uint8_t sysexBuffer[SYSEX_BUFFER_SIZE];
static struct sig_MidiParser parser;
static struct RecordedEvent events[MAX_EVENTS];
static size_t numEvents;

static void record(const struct sig_MidiEvent* event) {
    TEST_ASSERT_LESS_THAN_size_t(MAX_EVENTS, numEvents);

    struct RecordedEvent* recorded = &events[numEvents];
    recorded->kind = sig_MidiTestSupport_eventKind(event);
    if (event->type == sig_MidiEventType_MESSAGE) {
        recorded->size = event->message.size;
        memcpy(recorded->bytes, event->message.bytes, recorded->size);
    } else {
        TEST_ASSERT_LESS_OR_EQUAL_size_t(MAX_EVENT_SIZE, event->sysexSize);
        recorded->size = event->sysexSize;
        memcpy(recorded->bytes, event->sysexData, recorded->size);
    }
    recorded->time = event->firstByteTime;
    numEvents++;
}

static void readEvents(const uint8_t* bytes, size_t size, uint32_t time) {
    const uint8_t* cursor = bytes;
    struct sig_MidiEvent event;
    while (sig_MidiParser_nextEvent(&parser, &cursor, bytes + size, time,
        &event)) {
        record(&event);
    }

    TEST_ASSERT_EQUAL_PTR(bytes + size, cursor);
}

static void assertEvent(size_t index, enum sig_MidiTestEventKind kind,
    const uint8_t* bytes, size_t size) {
    TEST_ASSERT_LESS_THAN_size_t(numEvents, index);

    const struct RecordedEvent* event = &events[index];
    TEST_ASSERT_EQUAL_INT(kind, event->kind);
    TEST_ASSERT_EQUAL_size_t(size, event->size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, event->bytes, size);
}

#define READ_AT(time, ...) do { \
    const uint8_t bytes[] = {__VA_ARGS__}; \
    readEvents(bytes, sizeof(bytes), (time)); \
} while (0)

#define READ(...) READ_AT(0, __VA_ARGS__)

#define ASSERT_EVENT(index, kind, ...) do { \
    const uint8_t expected[] = {__VA_ARGS__}; \
    assertEvent((index), (kind), expected, sizeof(expected)); \
} while (0)

#define ASSERT_MESSAGE(index, ...) \
    ASSERT_EVENT((index), sig_MidiTestEventKind_MESSAGE, __VA_ARGS__)

#define ASSERT_TIME(index, expected) \
    TEST_ASSERT_EQUAL_UINT32((expected), events[(index)].time)

void setUp(void) {
    numEvents = 0;
    enum sig_MidiParser_Status status = sig_MidiParser_init(&parser,
        sysexBuffer, sizeof(sysexBuffer));
    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
}

void tearDown(void) {}

void test_sig_MidiParser_nextEventReturnsEachMessage(void) {
    READ(0x90, 0x3C, 0x40, 0x3E, 0x40);

    TEST_ASSERT_EQUAL_size_t(2, numEvents);
    ASSERT_MESSAGE(0, 0x90, 0x3C, 0x40);
    ASSERT_MESSAGE(1, 0x90, 0x3E, 0x40);
}

void test_sig_MidiParser_nextEventReturnsRealtimeWithinMessage(void) {
    READ(0x90, 0x3C, 0xF8, 0x40);

    TEST_ASSERT_EQUAL_size_t(2, numEvents);
    ASSERT_MESSAGE(0, 0xF8);
    ASSERT_MESSAGE(1, 0x90, 0x3C, 0x40);
}

void test_sig_MidiParser_nextEventReturnsTuneRequest(void) {
    READ(0x90, 0x3C, 0x40, 0xF6, 0x3E, 0x40);

    TEST_ASSERT_EQUAL_size_t(2, numEvents);
    ASSERT_MESSAGE(0, 0x90, 0x3C, 0x40);
    ASSERT_MESSAGE(1, 0xF6);
}

void test_sig_MidiParser_nextEventReturnsSysexChunksAndEnd(void) {
    READ(0xF0, 0x01, 0x02, 0x03, 0x04, 0x05, 0xF7);

    TEST_ASSERT_EQUAL_size_t(2, numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_IN_PROGRESS, 0xF0, 0x01, 0x02, 0x03);
    ASSERT_EVENT(1, sig_MidiTestEventKind_SYSEX_ENDED, 0x04, 0x05, 0xF7);
}

void test_sig_MidiParser_nextEventCutsOffSysexBeforeStatusByte(void) {
    READ(0xF0, 0x01, 0x02, 0xF6);

    TEST_ASSERT_EQUAL_size_t(2, numEvents);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01, 0x02);
    ASSERT_MESSAGE(1, 0xF6);
}

void test_sig_MidiParser_nextEventLeavesCursorOnStatusByteThatCutsOffSysex(
    void) {
    const uint8_t bytes[] = {0xF0, 0x01, 0x90};
    const uint8_t* cursor = bytes;
    struct sig_MidiEvent event;

    bool hasEvent = sig_MidiParser_nextEvent(&parser, &cursor,
        bytes + sizeof(bytes), 0, &event);

    TEST_ASSERT_TRUE(hasEvent);
    TEST_ASSERT_EQUAL_INT(sig_MidiEventType_SYSEX, event.type);
    TEST_ASSERT_EQUAL_INT(sig_MidiSysexState_CUT_OFF, event.sysexState);
    TEST_ASSERT_EQUAL_PTR(&bytes[2], cursor);
}

void test_sig_MidiParser_resetCutsOffSysex(void) {
    READ(0xF0, 0x01, 0x02);
    struct sig_MidiEvent event;

    bool hasEvent = sig_MidiParser_reset(&parser, &event);

    TEST_ASSERT_TRUE(hasEvent);
    record(&event);
    ASSERT_EVENT(0, sig_MidiTestEventKind_SYSEX_CUT_OFF, 0xF0, 0x01, 0x02);
}

void test_sig_MidiParser_resetOutsideSysexReturnsNoEvent(void) {
    READ(0x90, 0x3C);
    struct sig_MidiEvent event;

    TEST_ASSERT_FALSE(sig_MidiParser_reset(&parser, &event));
}

void test_sig_MidiParser_initRejectsNullSysexBuffer(void) {
    enum sig_MidiParser_Status status = sig_MidiParser_init(&parser, NULL,
        SYSEX_BUFFER_SIZE);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_NULL_BUFFER, status);
}

void test_sig_MidiParser_initRejectsEmptySysexBuffer(void) {
    enum sig_MidiParser_Status status = sig_MidiParser_init(&parser,
        sysexBuffer, 0);

    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_BUFFER_TOO_SMALL, status);
}

void test_sig_MidiParser_messageIncludesTimeOfItsFirstByte(void) {
    READ_AT(10, 0x90);
    READ_AT(20, 0x3C, 0x40);

    TEST_ASSERT_EQUAL_size_t(1, numEvents);
    ASSERT_TIME(0, 10);
}

void test_sig_MidiParser_runningStatusMessageIncludesTimeOfItsFirstDataByte(
    void) {
    READ_AT(10, 0x90, 0x3C, 0x40);
    READ_AT(20, 0x3E);
    READ_AT(30, 0x41);

    TEST_ASSERT_EQUAL_size_t(2, numEvents);
    ASSERT_TIME(1, 20);
}

void test_sig_MidiParser_realtimeMessageIncludesItsTime(void) {
    READ_AT(10, 0x90);
    READ_AT(20, 0xF8);

    TEST_ASSERT_EQUAL_size_t(1, numEvents);
    ASSERT_TIME(0, 20);
}

void test_sig_MidiParser_sysexEventsIncludeTimeOfSysexStart(void) {
    READ_AT(10, 0xF0, 0x01, 0x02, 0x03, 0x04);
    READ_AT(20, 0x05, 0xF7);
    READ_AT(30, 0xF0);
    READ_AT(40, 0x01, 0xF6);

    TEST_ASSERT_EQUAL_size_t(4, numEvents);
    ASSERT_TIME(0, 10);
    ASSERT_TIME(1, 10);
    ASSERT_TIME(2, 30);
    ASSERT_TIME(3, 40);
}

void test_sig_MidiParser_resetCutOffIncludesTimeOfSysexStart(void) {
    READ_AT(10, 0xF0);
    READ_AT(20, 0x01);
    struct sig_MidiEvent event;

    TEST_ASSERT_TRUE(sig_MidiParser_reset(&parser, &event));
    record(&event);
    ASSERT_TIME(0, 10);
}

void test_sig_MidiParser_nextEventLeavesCursorAfterByteThatCompletesEvent(
    void) {
    const uint8_t bytes[] = {0x90, 0x3C, 0xF8, 0x40, 0x3E, 0x40};
    const uint8_t* end = bytes + sizeof(bytes);
    const uint8_t* cursor = bytes;
    struct sig_MidiEvent event;

    TEST_ASSERT_TRUE(sig_MidiParser_nextEvent(&parser, &cursor, end, 0,
        &event));
    TEST_ASSERT_EQUAL_PTR(&bytes[3], cursor);
    TEST_ASSERT_TRUE(sig_MidiParser_nextEvent(&parser, &cursor, end, 0,
        &event));
    TEST_ASSERT_EQUAL_PTR(&bytes[4], cursor);
    TEST_ASSERT_TRUE(sig_MidiParser_nextEvent(&parser, &cursor, end, 0,
        &event));
    TEST_ASSERT_EQUAL_PTR(end, cursor);
}

void test_sig_MidiParser_nextEventGivesEachSysexState(void) {
    const uint8_t bytes[] = {
        0xF0, 0x01, 0x02, 0x03, 0x04, 0xF7, 0xF0, 0x05, 0xF6
    };
    const uint8_t* end = bytes + sizeof(bytes);
    const uint8_t* cursor = bytes;
    struct sig_MidiEvent event;

    TEST_ASSERT_TRUE(sig_MidiParser_nextEvent(&parser, &cursor, end, 0,
        &event));
    TEST_ASSERT_EQUAL_INT(sig_MidiEventType_SYSEX, event.type);
    TEST_ASSERT_EQUAL_INT(sig_MidiSysexState_IN_PROGRESS, event.sysexState);
    TEST_ASSERT_TRUE(sig_MidiParser_nextEvent(&parser, &cursor, end, 0,
        &event));
    TEST_ASSERT_EQUAL_INT(sig_MidiEventType_SYSEX, event.type);
    TEST_ASSERT_EQUAL_INT(sig_MidiSysexState_ENDED, event.sysexState);
    TEST_ASSERT_TRUE(sig_MidiParser_nextEvent(&parser, &cursor, end, 0,
        &event));
    TEST_ASSERT_EQUAL_INT(sig_MidiEventType_SYSEX, event.type);
    TEST_ASSERT_EQUAL_INT(sig_MidiSysexState_CUT_OFF, event.sysexState);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_sig_MidiParser_nextEventReturnsEachMessage);
    RUN_TEST(test_sig_MidiParser_nextEventReturnsRealtimeWithinMessage);
    RUN_TEST(test_sig_MidiParser_nextEventReturnsTuneRequest);
    RUN_TEST(test_sig_MidiParser_nextEventReturnsSysexChunksAndEnd);
    RUN_TEST(test_sig_MidiParser_nextEventCutsOffSysexBeforeStatusByte);
    RUN_TEST(
        test_sig_MidiParser_nextEventLeavesCursorOnStatusByteThatCutsOffSysex);
    RUN_TEST(test_sig_MidiParser_resetCutsOffSysex);
    RUN_TEST(test_sig_MidiParser_resetOutsideSysexReturnsNoEvent);
    RUN_TEST(test_sig_MidiParser_initRejectsNullSysexBuffer);
    RUN_TEST(test_sig_MidiParser_initRejectsEmptySysexBuffer);
    RUN_TEST(test_sig_MidiParser_messageIncludesTimeOfItsFirstByte);
    RUN_TEST(
        test_sig_MidiParser_runningStatusMessageIncludesTimeOfItsFirstDataByte);
    RUN_TEST(test_sig_MidiParser_realtimeMessageIncludesItsTime);
    RUN_TEST(test_sig_MidiParser_sysexEventsIncludeTimeOfSysexStart);
    RUN_TEST(test_sig_MidiParser_resetCutOffIncludesTimeOfSysexStart);
    RUN_TEST(
        test_sig_MidiParser_nextEventLeavesCursorAfterByteThatCompletesEvent);
    RUN_TEST(test_sig_MidiParser_nextEventGivesEachSysexState);

    return UNITY_END();
}
