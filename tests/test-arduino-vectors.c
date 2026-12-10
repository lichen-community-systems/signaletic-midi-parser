// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause
//
// The byte sequences and expected results in this file are ported from the
// Arduino MIDI Library's test/unit-tests/tests/unit-tests_MidiInput.cpp,
// which is released under this license:
//
// MIT License
//
// Copyright (c) 2016 Francois Best
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
//
// The Signaletic MIDI parser deliberately differs from the Arduino MIDI Library in these ways:
// - The Arduino library reports message types and channels, filters messages by channel, and can be switched off. Signaletic's MIDI parser does not have these features. As a result, getTypeFromStatusByte, getChannelFromStatusByte, isChannelMessage, begin, initInputChannel, initMessage, channelFiltering, noRxData, and inputDisabled were not ported.
// - The Arduino library reports a Note On with a velocity of 0 as a Note Off. The Signaletic MIDI parser passes the message's bytes unchanged, while sig_MidiParser_isNoteOff() reports it as a Note Off.
// - The Arduino library passes 0xF9 on as a Tick message, but the MIDI 1.0 specification leaves 0xF9 undefined. Following the spec, the Signaletic parser ignores 0xF9 so the expected results of realTime omit it.
// - The Arduino library passes a SysEx message on whole, or in pieces when its buffer fills. The Signaletic MIDI parser passes it on in chunks the size of its buffer. sysExOverBufferSize accordingly expects the chunks produced by an 8-byte buffer, and the long frame in sysExWithinBufferSize arrives in 16-byte chunks.

#include <stddef.h> // size_t
#include <stdint.h> // uint8_t
#include <string.h> // memcpy
#include <unity.h>
#include "signaletic-midi-parser.h"
#include "vector-test.h"

#define LONG_FRAME_LENGTH 957

static const char loremIpsum[] =
    "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Proin m"
    "aximus dui a massa maximus, a vestibulum mi venenatis. Cras sit "
    "amet ex id velit suscipit pharetra eget a turpis. Phasellus inte"
    "rdum metus ac sagittis cursus. Nam quis est at nisl ullamcorper "
    "egestas pulvinar eu erat. Duis a elit dignissim, vestibulum eros"
    " vel, tempus nisl. Aenean turpis nunc, cursus vel lacinia non, p"
    "haretra eget sapien. Duis condimentum, lacus at pulvinar tempor,"
    " leo libero volutpat nisl, eget porttitor lorem mi sed magna. Du"
    "is dictum, massa vel euismod interdum, lorem mi egestas elit, he"
    "ndrerit tincidunt est arcu a libero. Interdum et malesuada fames"
    " ac ante ipsum primis in faucibus. Curabitur vehicula magna libe"
    "ro, at rhoncus sem ornare a. In elementum, elit et congue pulvin"
    "ar, massa velit commodo velit, non elementum purus ligula eget l"
    "acus. Donec efficitur nisi eu ultrices efficitur. Donec neque du"
    "i, ullamcorper id molestie quis, consequat sit amet ligula.";

static const uint8_t helloWorldFrame[] = {
    0xF0, 'H', 'e', 'l', 'l', 'o', ',', ' ', 'W', 'o', 'r', 'l', 'd', '!', 0xF7
};

void setUp(void) {
    vectorTest_init(VECTOR_SYSEX_BUFFER_SIZE);
}

void tearDown(void) {
    vectorTest_finish();
}

void test_ArduinoMidiInput_multiByteParsing(void) {
    FEED(0x9B, 0x0C, 0x22);

    ASSERT_NUM_EVENTS(1);
    ASSERT_MESSAGE(0, 0x9B, 0x0C, 0x22);
}

void test_ArduinoMidiInput_noteOn(void) {
    FEED(0x9B, 0x0C, 0x22, 0x9B, 0x38, 0x4E, 0x0C, 0x22, 0x38, 0x00);

    ASSERT_NUM_EVENTS(4);
    ASSERT_MESSAGE(0, 0x9B, 0x0C, 0x22);
    ASSERT_MESSAGE(1, 0x9B, 0x38, 0x4E);
    ASSERT_MESSAGE(2, 0x9B, 0x0C, 0x22);
    ASSERT_MESSAGE(3, 0x9B, 0x38, 0x00);
    TEST_ASSERT_TRUE(sig_MidiParser_isNoteOn(
        vectorTest.parserEvents.events[0].bytes, 3));
    TEST_ASSERT_TRUE(sig_MidiParser_isNoteOff(
        vectorTest.parserEvents.events[3].bytes, 3));
}

void test_ArduinoMidiInput_noteOff(void) {
    FEED(0x8B, 0x0C, 0x22, 0x8B, 0x38, 0x4E, 0x0C, 0x22);

    ASSERT_NUM_EVENTS(3);
    ASSERT_MESSAGE(0, 0x8B, 0x0C, 0x22);
    ASSERT_MESSAGE(1, 0x8B, 0x38, 0x4E);
    ASSERT_MESSAGE(2, 0x8B, 0x0C, 0x22);
}

void test_ArduinoMidiInput_programChange(void) {
    FEED(0xC3, 0x0C, 0x22, 0xC4, 0x38, 0x4E);

    ASSERT_NUM_EVENTS(4);
    ASSERT_MESSAGE(0, 0xC3, 0x0C);
    ASSERT_MESSAGE(1, 0xC3, 0x22);
    ASSERT_MESSAGE(2, 0xC4, 0x38);
    ASSERT_MESSAGE(3, 0xC4, 0x4E);
}

void test_ArduinoMidiInput_controlChange(void) {
    FEED(0xBB, 0x0C, 0x22, 0xBB, 0x38, 0x4E, 0x0C, 0x22);

    ASSERT_NUM_EVENTS(3);
    ASSERT_MESSAGE(0, 0xBB, 0x0C, 0x22);
    ASSERT_MESSAGE(1, 0xBB, 0x38, 0x4E);
    ASSERT_MESSAGE(2, 0xBB, 0x0C, 0x22);
}

void test_ArduinoMidiInput_pitchBend(void) {
    FEED(0xEB, 0x0C, 0x22, 0xEB, 0x38, 0x4E, 0x0C, 0x22);

    ASSERT_NUM_EVENTS(3);
    ASSERT_MESSAGE(0, 0xEB, 0x0C, 0x22);
    ASSERT_MESSAGE(1, 0xEB, 0x38, 0x4E);
    ASSERT_MESSAGE(2, 0xEB, 0x0C, 0x22);
}

void test_ArduinoMidiInput_afterTouchPoly(void) {
    FEED(0xAB, 0x0C, 0x22, 0xAB, 0x38, 0x4E, 0x0C, 0x22);

    ASSERT_NUM_EVENTS(3);
    ASSERT_MESSAGE(0, 0xAB, 0x0C, 0x22);
    ASSERT_MESSAGE(1, 0xAB, 0x38, 0x4E);
    ASSERT_MESSAGE(2, 0xAB, 0x0C, 0x22);
}

void test_ArduinoMidiInput_afterTouchChannel(void) {
    FEED(0xD3, 0x0C, 0x22, 0xD4, 0x38, 0x4E);

    ASSERT_NUM_EVENTS(4);
    ASSERT_MESSAGE(0, 0xD3, 0x0C);
    ASSERT_MESSAGE(1, 0xD3, 0x22);
    ASSERT_MESSAGE(2, 0xD4, 0x38);
    ASSERT_MESSAGE(3, 0xD4, 0x4E);
}

void test_ArduinoMidiInput_sysExWithinBufferSize(void) {
    vectorTest_feed(helloWorldFrame, sizeof(helloWorldFrame));

    ASSERT_NUM_EVENTS(1);
    vectorTest_assertEvent(0, sig_MidiTestEventKind_SYSEX_ENDED, helloWorldFrame,
        sizeof(helloWorldFrame));

    vectorTest_finish();
    vectorTest_init(VECTOR_SYSEX_BUFFER_SIZE);
    uint8_t longFrame[LONG_FRAME_LENGTH];
    TEST_ASSERT_EQUAL_size_t(LONG_FRAME_LENGTH - 2, sizeof(loremIpsum) - 1);
    longFrame[0] = 0xF0;
    memcpy(longFrame + 1, loremIpsum, LONG_FRAME_LENGTH - 2);
    longFrame[LONG_FRAME_LENGTH - 1] = 0xF7;

    vectorTest_feed(longFrame, sizeof(longFrame));

    vectorTest_assertSysex(longFrame, sizeof(longFrame));
}

void test_ArduinoMidiInput_sysExOverBufferSize(void) {
    vectorTest_init(8);

    vectorTest_feed(helloWorldFrame, sizeof(helloWorldFrame));

    ASSERT_NUM_EVENTS(2);
    ASSERT_SYSEX_CHUNK(0, 0xF0, 'H', 'e', 'l', 'l', 'o', ',', ' ');
    ASSERT_SYSEX_END(1, 'W', 'o', 'r', 'l', 'd', '!', 0xF7);
}

void test_ArduinoMidiInput_mtcQuarterFrame(void) {
    FEED(0xF1, 0x0C, 0xF1, 0x2A);

    ASSERT_NUM_EVENTS(2);
    ASSERT_MESSAGE(0, 0xF1, 0x0C);
    ASSERT_MESSAGE(1, 0xF1, 0x2A);
}

void test_ArduinoMidiInput_songPosition(void) {
    FEED(0xF2, 0x0C, 0x22, 0xF2, 0x38, 0x4E);

    ASSERT_NUM_EVENTS(2);
    ASSERT_MESSAGE(0, 0xF2, 0x0C, 0x22);
    ASSERT_MESSAGE(1, 0xF2, 0x38, 0x4E);
}

void test_ArduinoMidiInput_songSelect(void) {
    FEED(0xF3, 0x0C, 0xF3, 0x2A);

    ASSERT_NUM_EVENTS(2);
    ASSERT_MESSAGE(0, 0xF3, 0x0C);
    ASSERT_MESSAGE(1, 0xF3, 0x2A);
}

void test_ArduinoMidiInput_tuneRequest(void) {
    FEED(0xF6);

    ASSERT_NUM_EVENTS(1);
    ASSERT_MESSAGE(0, 0xF6);
}

void test_ArduinoMidiInput_realTime(void) {
    FEED(0xF8, 0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF);

    ASSERT_NUM_EVENTS(6);
    ASSERT_MESSAGE(0, 0xF8);
    ASSERT_MESSAGE(1, 0xFA);
    ASSERT_MESSAGE(2, 0xFB);
    ASSERT_MESSAGE(3, 0xFC);
    ASSERT_MESSAGE(4, 0xFE);
    ASSERT_MESSAGE(5, 0xFF);
}

void test_ArduinoMidiInput_interleavedRealTime(void) {
    FEED(0x9B, 0x0C, 0xF8, 0x22, 0x0C, 0x00, 0x2A, 0xF8, 0x7F, 0xF8,
        0x2A, 0xF8, 0x00);

    ASSERT_NUM_EVENTS(8);
    ASSERT_MESSAGE(0, 0xF8);
    ASSERT_MESSAGE(1, 0x9B, 0x0C, 0x22);
    ASSERT_MESSAGE(2, 0x9B, 0x0C, 0x00);
    ASSERT_MESSAGE(3, 0xF8);
    ASSERT_MESSAGE(4, 0x9B, 0x2A, 0x7F);
    ASSERT_MESSAGE(5, 0xF8);
    ASSERT_MESSAGE(6, 0xF8);
    ASSERT_MESSAGE(7, 0x9B, 0x2A, 0x00);

    FEED(0xF0, 0x0C, 0x22, 0xFE, 0x38, 0xF7);

    ASSERT_NUM_EVENTS(10);
    ASSERT_MESSAGE(8, 0xFE);
    ASSERT_SYSEX_END(9, 0xF0, 0x0C, 0x22, 0x38, 0xF7);
}

void test_ArduinoMidiInput_strayEox(void) {
    FEED(0x8B, 0x2A, 0xF7, 0x0C);

    ASSERT_NUM_EVENTS(0);
}

void test_ArduinoMidiInput_strayUndefinedOneByteParsing(void) {
    FEED(0xBB, 0x0C, 0xFD, 0x22, 0x0C, 0x00, 0x2A, 0xFD, 0x7F, 0xFD,
        0x2A, 0xFD, 0x00);

    ASSERT_NUM_EVENTS(4);
    ASSERT_MESSAGE(0, 0xBB, 0x0C, 0x22);
    ASSERT_MESSAGE(1, 0xBB, 0x0C, 0x00);
    ASSERT_MESSAGE(2, 0xBB, 0x2A, 0x7F);
    ASSERT_MESSAGE(3, 0xBB, 0x2A, 0x00);
}

void test_ArduinoMidiInput_strayUndefinedMultiByteParsing(void) {
    FEED(0xBB, 0x0C, 0xFD, 0x22);

    ASSERT_NUM_EVENTS(1);
    ASSERT_MESSAGE(0, 0xBB, 0x0C, 0x22);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_ArduinoMidiInput_multiByteParsing);
    RUN_TEST(test_ArduinoMidiInput_noteOn);
    RUN_TEST(test_ArduinoMidiInput_noteOff);
    RUN_TEST(test_ArduinoMidiInput_programChange);
    RUN_TEST(test_ArduinoMidiInput_controlChange);
    RUN_TEST(test_ArduinoMidiInput_pitchBend);
    RUN_TEST(test_ArduinoMidiInput_afterTouchPoly);
    RUN_TEST(test_ArduinoMidiInput_afterTouchChannel);
    RUN_TEST(test_ArduinoMidiInput_sysExWithinBufferSize);
    RUN_TEST(test_ArduinoMidiInput_sysExOverBufferSize);
    RUN_TEST(test_ArduinoMidiInput_mtcQuarterFrame);
    RUN_TEST(test_ArduinoMidiInput_songPosition);
    RUN_TEST(test_ArduinoMidiInput_songSelect);
    RUN_TEST(test_ArduinoMidiInput_tuneRequest);
    RUN_TEST(test_ArduinoMidiInput_realTime);
    RUN_TEST(test_ArduinoMidiInput_interleavedRealTime);
    RUN_TEST(test_ArduinoMidiInput_strayEox);
    RUN_TEST(test_ArduinoMidiInput_strayUndefinedOneByteParsing);
    RUN_TEST(test_ArduinoMidiInput_strayUndefinedMultiByteParsing);

    return UNITY_END();
}
