// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include <inttypes.h> // PRIu32, PRIu64
#include <stddef.h> // size_t
#include <stdint.h> // uint8_t, uint32_t, uint64_t
#include <stdio.h> // printf
#include <unity.h>
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "pico/time.h"
#include "signaletic-midi-parser.h"

#define STREAM_SIZE 16384
#define NUM_PASSES 64
#define SYSEX_BUFFER_SIZE 64
#define SYSEX_MESSAGE_SIZE 32

enum ReadMethod {
    ReadMethod_WHOLE_STREAM,
    ReadMethod_ONE_BYTE_AT_A_TIME
};

struct Counter {
    uint32_t numMessages;
    uint32_t numSysexBytes;
};

struct Expected {
    uint32_t numMessages;
    uint32_t numSysexBytes;
};

static uint8_t stream[STREAM_SIZE];
static uint8_t sysexBuffer[SYSEX_BUFFER_SIZE];
static struct sig_MidiParser parser;
static struct Counter counter;

static void count(const struct sig_MidiEvent* event) {
    if (event->type == sig_MidiEventType_MESSAGE) {
        counter.numMessages++;
    } else {
        counter.numSysexBytes += (uint32_t) event->sysexSize;
    }
}

static void readEvents(const uint8_t* bytes, size_t size) {
    const uint8_t* cursor = bytes;
    struct sig_MidiEvent event;
    while (sig_MidiParser_nextEvent(&parser, &cursor, bytes + size, 0,
        &event)) {
        count(&event);
    }
}

static void readStream(enum ReadMethod method) {
    if (method == ReadMethod_WHOLE_STREAM) {
        readEvents(stream, STREAM_SIZE);
        return;
    }

    for (size_t i = 0; i < STREAM_SIZE; i++) {
        readEvents(&stream[i], 1);
    }
}

// Hundredths.
static void printHundredths(uint64_t value) {
    printf("%" PRIu64 ".%02" PRIu64, value / 100, value % 100);
}

static void printTimePerByte(const char* name, enum ReadMethod method,
    uint64_t elapsed) {
    uint64_t numBytes = (uint64_t) STREAM_SIZE * NUM_PASSES;
    uint64_t clockHz = clock_get_hz(clk_sys);
    printf("%s, %s: ", name,
        method == ReadMethod_WHOLE_STREAM ? "whole stream" :
            "one byte at a time");
    printHundredths(elapsed * 1000 * 100 / numBytes);
    printf(" ns, ");
    printHundredths(elapsed * clockHz * 100 / 1000000 / numBytes);
    printf(" cycles per byte\n");
}

static void measure(const char* name, enum ReadMethod method,
    struct Expected expected) {
    TEST_ASSERT_EQUAL(sig_MidiParser_Status_SUCCESS,
        sig_MidiParser_init(&parser, sysexBuffer, SYSEX_BUFFER_SIZE));
    readStream(method);
    counter.numMessages = 0;
    counter.numSysexBytes = 0;

    uint32_t interrupts = save_and_disable_interrupts();
    uint64_t start = time_us_64();
    for (uint32_t pass = 0; pass < NUM_PASSES; pass++) {
        readStream(method);
    }
    uint64_t elapsed = time_us_64() - start;
    restore_interrupts(interrupts);

    TEST_ASSERT_EQUAL_UINT32(expected.numMessages * NUM_PASSES,
        counter.numMessages);
    TEST_ASSERT_EQUAL_UINT32(expected.numSysexBytes * NUM_PASSES,
        counter.numSysexBytes);
    printTimePerByte(name, method, elapsed);
}

static void measureBothMethods(const char* name, struct Expected expected) {
    measure(name, ReadMethod_WHOLE_STREAM, expected);
    measure(name, ReadMethod_ONE_BYTE_AT_A_TIME, expected);
}

void setUp(void) {
}

void tearDown(void) {
}

void test_noteMessagesWithRunningStatus(void) {
    stream[0] = 0x90;
    for (size_t i = 1; i < STREAM_SIZE; i++) {
        stream[i] = i % 2 == 1 ? 0x3C : 0x40;
    }

    struct Expected expected = {(STREAM_SIZE - 1) / 2, 0};
    measureBothMethods("Note messages with running status", expected);
}

void test_noteMessagesWithStatusBytes(void) {
    const uint8_t messages[] = {0x90, 0x3C, 0x40, 0x80, 0x3C, 0x00};
    for (size_t i = 0; i < STREAM_SIZE; i++) {
        stream[i] = messages[i % sizeof(messages)];
    }

    struct Expected expected = {STREAM_SIZE / 3, 0};
    measureBothMethods("Note messages with status bytes", expected);
}

void test_clockBytes(void) {
    for (size_t i = 0; i < STREAM_SIZE; i++) {
        stream[i] = 0xF8;
    }

    struct Expected expected = {STREAM_SIZE, 0};
    measureBothMethods("Clock bytes", expected);
}

void test_sysexMessages(void) {
    for (size_t i = 0; i < STREAM_SIZE; i++) {
        size_t position = i % SYSEX_MESSAGE_SIZE;
        if (position == 0) {
            stream[i] = 0xF0;
        } else if (position == SYSEX_MESSAGE_SIZE - 1) {
            stream[i] = 0xF7;
        } else {
            stream[i] = (uint8_t) (i & 0x7F);
        }
    }

    uint32_t numMessages = STREAM_SIZE / SYSEX_MESSAGE_SIZE;
    struct Expected expected = {0, numMessages * SYSEX_MESSAGE_SIZE};
    measureBothMethods("32-byte SysEx messages", expected);
}

void test_sysexInChunks(void) {
    stream[0] = 0xF0;
    for (size_t i = 1; i < STREAM_SIZE; i++) {
        stream[i] = (uint8_t) (i & 0x7F);
    }

    struct Expected expected = {0, STREAM_SIZE};
    measureBothMethods("SysEx in 64-byte chunks", expected);
}

int main(void) {
    UNITY_BEGIN();
    printf("System clock: %" PRIu32 " Hz\n", clock_get_hz(clk_sys));

    RUN_TEST(test_noteMessagesWithRunningStatus);
    RUN_TEST(test_noteMessagesWithStatusBytes);
    RUN_TEST(test_clockBytes);
    RUN_TEST(test_sysexMessages);
    RUN_TEST(test_sysexInChunks);

    return UNITY_END();
}
