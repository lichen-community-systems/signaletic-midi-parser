// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include <stddef.h> // size_t
#include <stdint.h> // uint8_t
#include <string.h> // memcpy
#include <unity.h>
#include "signaletic-midi-parser.h"
#include "signaletic-midi-parser-test-support.h"

#define SYSEX_BUFFER_SIZE 4

static uint8_t sysexBuffer[SYSEX_BUFFER_SIZE];
static struct sig_MidiParser parser;
static struct sig_MidiParserChecker checker;

void setUp(void) {
    sig_MidiParserChecker_init(&checker, &parser);
    enum sig_MidiParser_Status status = sig_MidiParser_init(&parser,
        sysexBuffer, sizeof(sysexBuffer));
    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
}

void tearDown(void) {}

void test_sig_MidiParserChecker_rejectsMessageWithoutStatusByte(void) {
    const uint8_t message[] = {0x3C, 0x40};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkMessage(&checker, message, sizeof(message));

    TEST_ASSERT_EQUAL_INT(
        sig_MidiParserChecker_Violation_MESSAGE_WITHOUT_STATUS, violation);
}

void test_sig_MidiParserChecker_rejectsMessageWithWrongSize(void) {
    const uint8_t noteOn[] = {0x90, 0x3C};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkMessage(&checker, noteOn, sizeof(noteOn));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_MESSAGE_SIZE,
        violation);
}

void test_sig_MidiParserChecker_rejectsRealtimeMessageLongerThanOneByte(void) {
    const uint8_t clock[] = {0xF8, 0x00};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkMessage(&checker, clock, sizeof(clock));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_MESSAGE_SIZE,
        violation);
}

void test_sig_MidiParserChecker_rejectsDataByteAboveSevenBits(void) {
    const uint8_t noteOn[] = {0x90, 0x3C, 0x80};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkMessage(&checker, noteOn, sizeof(noteOn));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_MESSAGE_DATA_BYTE,
        violation);
}

void test_sig_MidiParserChecker_rejectsSysexChunkOfWrongSize(void) {
    const uint8_t chunk[] = {0xF0, 0x01};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkSysexChunk(&checker, chunk, sizeof(chunk));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_SYSEX_CHUNK_SIZE,
        violation);
}

void test_sig_MidiParserChecker_rejectsSysexChunkOutsideMessage(void) {
    const uint8_t chunk[] = {0x01, 0x02, 0x03, 0x04};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkSysexChunk(&checker, chunk, sizeof(chunk));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_SYSEX_OUTSIDE_MESSAGE,
        violation);
}

void test_sig_MidiParserChecker_rejectsSysexEndOutsideMessage(void) {
    const uint8_t end[] = {0x04, 0xF7};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkSysexEnd(&checker, end, sizeof(end));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_SYSEX_OUTSIDE_MESSAGE,
        violation);
}

void test_sig_MidiParserChecker_rejectsFinalChunkLargerThanBuffer(void) {
    const uint8_t end[] = {0xF0, 0x01, 0x02, 0x03, 0x04, 0xF7};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkSysexEnd(&checker, end, sizeof(end));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_SYSEX_END_SIZE,
        violation);
}

void test_sig_MidiParserChecker_rejectsSysexChunkOutsideBuffer(void) {
    const uint8_t chunk[] = {0xF0, 0x01, 0x02, 0x03};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkSysexChunk(&checker, chunk, sizeof(chunk));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_DATA_OUTSIDE_PARSER,
        violation);
}

void test_sig_MidiParserChecker_rejectsSysexEndOutsideBuffer(void) {
    const uint8_t end[] = {0xF0, 0x01, 0xF7};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkSysexEnd(&checker, end, sizeof(end));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_DATA_OUTSIDE_PARSER,
        violation);
}

void test_sig_MidiParserChecker_rejectsSysexMessageThatDoesNotEnd(void) {
    const uint8_t chunk[] = {0xF0, 0x01, 0x02, 0x03};
    memcpy(sysexBuffer, chunk, sizeof(chunk));
    sig_MidiParserChecker_checkSysexChunk(&checker, sysexBuffer,
        sizeof(sysexBuffer));

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkFinished(&checker);

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_SYSEX_NOT_ENDED,
        violation);
}

void test_sig_MidiParserChecker_recordsFirstViolation(void) {
    struct sig_MidiEvent noteOn = {0};
    noteOn.type = sig_MidiEventType_MESSAGE;
    noteOn.message = (struct sig_MidiMessage) {{0x90, 0x3C, 0}, 2};
    const uint8_t end[] = {0x04, 0xF7};
    struct sig_MidiEvent sysexEnd = {0};
    sysexEnd.type = sig_MidiEventType_SYSEX;
    sysexEnd.sysexState = sig_MidiSysexState_ENDED;
    sysexEnd.sysexData = end;
    sysexEnd.sysexSize = sizeof(end);

    sig_MidiParserChecker_check(&checker, &noteOn);
    sig_MidiParserChecker_check(&checker, &sysexEnd);

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_MESSAGE_SIZE,
        checker.firstViolation);
}

void test_sig_MidiParserChecker_acceptsParsedStream(void) {
    const uint8_t bytes[] = {
        0x90, 0x3C, 0x40, 0x3E, 0x40, 0xC0, 0x05, 0x90, 0x40, 0xF8, 0x40,
        0xF0, 0x01, 0x02, 0x03, 0x04, 0x05, 0xF8, 0x06, 0xF7,
        0xF0, 0x07, 0x90, 0x3C, 0x40, 0xF6, 0xF2, 0x10, 0x20, 0xF0, 0x08
    };
    const uint8_t* cursor = bytes;
    struct sig_MidiEvent event;

    while (sig_MidiParser_nextEvent(&parser, &cursor, bytes + sizeof(bytes), 0,
        &event)) {
        sig_MidiParserChecker_check(&checker, &event);
    }
    if (sig_MidiParser_reset(&parser, &event)) {
        sig_MidiParserChecker_check(&checker, &event);
    }

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_NONE,
        checker.firstViolation);
    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_NONE,
        sig_MidiParserChecker_checkFinished(&checker));
}

void test_sig_MidiParserChecker_rejectsMessageInsideSysex(void) {
    const uint8_t chunk[] = {0xF0, 0x01, 0x02, 0x03};
    const uint8_t noteOn[] = {0x90, 0x3C, 0x40};
    memcpy(sysexBuffer, chunk, sizeof(chunk));
    sig_MidiParserChecker_checkSysexChunk(&checker, sysexBuffer,
        sizeof(sysexBuffer));

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkMessage(&checker, noteOn, sizeof(noteOn));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_MESSAGE_INSIDE_SYSEX,
        violation);
}

void test_sig_MidiParserChecker_rejectsMessageWithInvalidStatus(void) {
    const uint8_t invalidStatuses[] = {0xF0, 0xF4, 0xF5, 0xF7, 0xF9, 0xFD};

    for (size_t i = 0; i < sizeof(invalidStatuses); i++) {
        enum sig_MidiParserChecker_Violation violation =
            sig_MidiParserChecker_checkMessage(&checker, &invalidStatuses[i], 1);

        TEST_ASSERT_EQUAL_INT(
            sig_MidiParserChecker_Violation_MESSAGE_INVALID_STATUS, violation);
    }
}

void test_sig_MidiParserChecker_rejectsSysexChunkDataByteAboveSevenBits(void) {
    const uint8_t chunk[] = {0xF0, 0x01, 0x90, 0x03};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkSysexChunk(&checker, chunk, sizeof(chunk));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_SYSEX_DATA_BYTE,
        violation);
}

void test_sig_MidiParserChecker_rejectsSysexEndDataByteAboveSevenBits(void) {
    const uint8_t end[] = {0xF0, 0x81, 0xF7};

    enum sig_MidiParserChecker_Violation violation =
        sig_MidiParserChecker_checkSysexEnd(&checker, end, sizeof(end));

    TEST_ASSERT_EQUAL_INT(sig_MidiParserChecker_Violation_SYSEX_DATA_BYTE,
        violation);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_sig_MidiParserChecker_rejectsMessageWithoutStatusByte);
    RUN_TEST(test_sig_MidiParserChecker_rejectsMessageWithWrongSize);
    RUN_TEST(test_sig_MidiParserChecker_rejectsRealtimeMessageLongerThanOneByte);
    RUN_TEST(test_sig_MidiParserChecker_rejectsDataByteAboveSevenBits);
    RUN_TEST(test_sig_MidiParserChecker_rejectsSysexChunkOfWrongSize);
    RUN_TEST(test_sig_MidiParserChecker_rejectsSysexChunkOutsideMessage);
    RUN_TEST(test_sig_MidiParserChecker_rejectsSysexEndOutsideMessage);
    RUN_TEST(test_sig_MidiParserChecker_rejectsFinalChunkLargerThanBuffer);
    RUN_TEST(test_sig_MidiParserChecker_rejectsSysexChunkOutsideBuffer);
    RUN_TEST(test_sig_MidiParserChecker_rejectsSysexEndOutsideBuffer);
    RUN_TEST(test_sig_MidiParserChecker_rejectsSysexMessageThatDoesNotEnd);
    RUN_TEST(test_sig_MidiParserChecker_recordsFirstViolation);
    RUN_TEST(test_sig_MidiParserChecker_acceptsParsedStream);
    RUN_TEST(test_sig_MidiParserChecker_rejectsMessageInsideSysex);
    RUN_TEST(test_sig_MidiParserChecker_rejectsMessageWithInvalidStatus);
    RUN_TEST(test_sig_MidiParserChecker_rejectsSysexChunkDataByteAboveSevenBits);
    RUN_TEST(test_sig_MidiParserChecker_rejectsSysexEndDataByteAboveSevenBits);

    return UNITY_END();
}
