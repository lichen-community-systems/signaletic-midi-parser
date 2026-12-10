// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include <stdbool.h> // bool
#include <stdint.h> // uint8_t
#include <unity.h>
#include "signaletic-midi-parser.h"

static uint8_t sysexBuffer[4];
static struct sig_MidiParser parser;

void setUp(void) {
    enum sig_MidiParser_Status status = sig_MidiParser_init(&parser,
        sysexBuffer, sizeof(sysexBuffer));
    TEST_ASSERT_EQUAL_INT(sig_MidiParser_Status_SUCCESS, status);
}

void tearDown(void) {}

void test_sig_MidiParser_parsesNoteOn(void) {
    const uint8_t noteOn[] = {0x90, 0x3C, 0x40};
    const uint8_t* cursor = noteOn;
    struct sig_MidiEvent event;

    bool hasEvent = sig_MidiParser_nextEvent(&parser, &cursor,
        noteOn + sizeof(noteOn), 0, &event);

    TEST_ASSERT_TRUE(hasEvent);
    TEST_ASSERT_EQUAL_size_t(sizeof(noteOn), event.message.size);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(noteOn, event.message.bytes, sizeof(noteOn));
    TEST_ASSERT_TRUE(sig_MidiParser_isNoteOn(event.message.bytes,
        event.message.size));
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_sig_MidiParser_parsesNoteOn);

    return UNITY_END();
}
