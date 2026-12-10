// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause
//
// The byte sequences and expected results in this file are ported from
// Chromium's media/midi/midi_message_queue_unittest.cc and
// media/midi/message_util_unittest.cc. The original notice is as follows:
//
// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Chromium's LICENSE file:
//
// Copyright 2015 The Chromium Authors
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//    * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//    * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//    * Neither the name of Google LLC nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The parser deliberately differs from Chromium in these ways:
// - It always applies running status. Chromium's queue can also ignore it, so RunningStatusDisabled is not ported.
// - Chromium's queue discards a SysEx message interruped by a status byte, including a Tune Request or a reserved status byte. The Signaletic MIDI Parser passes a partial message to the SysEx end callback without an End of Exclusive byte. The expected results of ReconstructBrokenSysExMessage, OneByteMessageInjectedInSysExMessage, and ReservedMessageInjectedInSysExMessage include the partial messages.
// - Chromium passes a SysEx message on whole, while the Signaletic MIDI parser passes it on in chunks. These tests use a 16-byte SysEx buffer, so all SysEx messages arrives whole in the SysEx end callback.
// - GetMessageLength counts a message's status byte. sig_MidiParser_messageDataSize() does not.
// - IsValidWebMIDIData checks data sent by a program, which the parser does not do. Only Chromium's streams that contain real-time bytes are ported as parsing tests.

#include <stddef.h> // size_t
#include <stdint.h> // uint8_t
#include <unity.h>
#include "signaletic-midi-parser.h"
#include "vector-test.h"

static const uint8_t gmOn[] = {0xF0, 0x7E, 0x7F, 0x09, 0x01, 0xF7};
static const uint8_t partialGMOn1st[] = {0xF0};
static const uint8_t partialGMOn2nd[] = {0x7E, 0x7F, 0x09, 0x01};
static const uint8_t partialGMOn3rd[] = {0xF7};
static const uint8_t gmOnWithoutEnd[] = {0xF0, 0x7E, 0x7F, 0x09, 0x01};
static const uint8_t gsOn[] = {
    0xF0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7F, 0x00, 0x41, 0xF7
};
static const uint8_t noteOn[] = {0x90, 0x3C, 0x7F};
static const uint8_t partialNoteOn1st[] = {0x90};
static const uint8_t partialNoteOn2nd[] = {0x3C};
static const uint8_t partialNoteOn3rd[] = {0x7F};
static const uint8_t noteOnWithRunningStatus[] = {
    0x90, 0x3C, 0x7F, 0x3C, 0x7F, 0x3C, 0x7F
};
static const uint8_t channelPressure[] = {0xD0, 0x01};
static const uint8_t channelPressureWithRunningStatus[] = {
    0xD0, 0x01, 0x01, 0x01
};
static const uint8_t timingClock[] = {0xF8};
static const uint8_t tuneRequest[] = {0xF6};
static const uint8_t mtcFrame[] = {0xF1, 0x00};
static const uint8_t brokenData1[] = {0x92};
static const uint8_t brokenData2[] = {0xF7};
static const uint8_t brokenData3[] = {0xF2, 0x00};
static const uint8_t dataByte0[] = {0x00};
static const uint8_t reservedMessage1[] = {0xF4};
static const uint8_t reservedMessage2[] = {0xF5};
static const uint8_t reservedMessage1WithDataBytes[] = {
    0xF4, 0x01, 0x01, 0x01, 0x01, 0x01
};

#define FEED_ARRAY(array) vectorTest_feed((array), sizeof(array))

#define ASSERT_MESSAGE_IS(index, array) vectorTest_assertEvent((index), \
    sig_MidiTestEventKind_MESSAGE, (array), sizeof(array))

#define ASSERT_SYSEX_END_IS(index, array) vectorTest_assertEvent((index), \
    sig_MidiTestEventKind_SYSEX_ENDED, (array), sizeof(array))

#define ASSERT_SYSEX_CUT_OFF_IS(index, array) vectorTest_assertEvent((index), \
    sig_MidiTestEventKind_SYSEX_CUT_OFF, (array), sizeof(array))

void setUp(void) {
    vectorTest_init(VECTOR_SYSEX_BUFFER_SIZE);
}

void tearDown(void) {
    vectorTest_finish();
}

void test_ChromiumMidiMessageQueue_emptyData(void) {
    ASSERT_NUM_EVENTS(0);
}

void test_ChromiumMidiMessageQueue_runningStatusEnabled(void) {
    FEED_ARRAY(gmOn);
    FEED_ARRAY(brokenData1);
    FEED_ARRAY(noteOnWithRunningStatus);
    FEED_ARRAY(brokenData2);
    FEED_ARRAY(channelPressureWithRunningStatus);
    FEED_ARRAY(brokenData3);
    FEED_ARRAY(noteOn);
    FEED_ARRAY(brokenData1);
    FEED_ARRAY(gsOn);
    FEED_ARRAY(brokenData2);
    FEED_ARRAY(timingClock);
    FEED_ARRAY(dataByte0);

    ASSERT_NUM_EVENTS(10);
    ASSERT_SYSEX_END_IS(0, gmOn);
    ASSERT_MESSAGE_IS(1, noteOn);
    ASSERT_MESSAGE_IS(2, noteOn);
    ASSERT_MESSAGE_IS(3, noteOn);
    ASSERT_MESSAGE_IS(4, channelPressure);
    ASSERT_MESSAGE_IS(5, channelPressure);
    ASSERT_MESSAGE_IS(6, channelPressure);
    ASSERT_MESSAGE_IS(7, noteOn);
    ASSERT_SYSEX_END_IS(8, gsOn);
    ASSERT_MESSAGE_IS(9, timingClock);
}

void test_ChromiumMidiMessageQueue_runningStatusEnabledWithRealTimeEvent(void) {
    FEED(0x90, 0xF8, 0x3C, 0xF8, 0x7F, 0xF8, 0x3C,
        0xF8, 0x7F, 0xF8, 0x3C, 0xF8, 0x7F);

    ASSERT_NUM_EVENTS(9);
    ASSERT_MESSAGE_IS(0, timingClock);
    ASSERT_MESSAGE_IS(1, timingClock);
    ASSERT_MESSAGE_IS(2, noteOn);
    ASSERT_MESSAGE_IS(3, timingClock);
    ASSERT_MESSAGE_IS(4, timingClock);
    ASSERT_MESSAGE_IS(5, noteOn);
    ASSERT_MESSAGE_IS(6, timingClock);
    ASSERT_MESSAGE_IS(7, timingClock);
    ASSERT_MESSAGE_IS(8, noteOn);
}

void test_ChromiumMidiMessageQueue_runningStatusEnabledWithSystemCommonMessage(void) {
    FEED(0x90, 0x3C, 0x7F, 0xF1, 0x00, 0x3C, 0x7F, 0xF8, 0x90, 0x3C, 0x7F);

    ASSERT_NUM_EVENTS(4);
    ASSERT_MESSAGE_IS(0, noteOn);
    ASSERT_MESSAGE_IS(1, mtcFrame);
    ASSERT_MESSAGE_IS(2, timingClock);
    ASSERT_MESSAGE_IS(3, noteOn);
}

void test_ChromiumMidiMessageQueue_issue540016(void) {
    FEED(0xF4, 0x3A);

    ASSERT_NUM_EVENTS(0);
}

void test_ChromiumMidiMessageQueue_reconstructNonSysExMessage(void) {
    FEED_ARRAY(partialNoteOn1st);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(partialNoteOn2nd);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(partialNoteOn3rd);
    ASSERT_NUM_EVENTS(1);
    ASSERT_MESSAGE_IS(0, noteOn);
}

void test_ChromiumMidiMessageQueue_reconstructBrokenNonSysExMessage(void) {
    FEED_ARRAY(partialNoteOn1st);
    FEED_ARRAY(partialNoteOn2nd);
    FEED_ARRAY(partialGMOn1st);
    FEED_ARRAY(partialNoteOn3rd);

    ASSERT_NUM_EVENTS(0);
}

void test_ChromiumMidiMessageQueue_reconstructSysExMessage(void) {
    FEED_ARRAY(partialGMOn1st);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(partialGMOn2nd);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(partialGMOn3rd);
    ASSERT_NUM_EVENTS(1);
    ASSERT_SYSEX_END_IS(0, gmOn);
}

void test_ChromiumMidiMessageQueue_reconstructBrokenSysExMessage(void) {
    FEED_ARRAY(partialGMOn1st);
    FEED_ARRAY(partialGMOn2nd);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(partialNoteOn1st);
    ASSERT_NUM_EVENTS(1);
    ASSERT_SYSEX_CUT_OFF_IS(0, gmOnWithoutEnd);

    FEED_ARRAY(partialGMOn3rd);
    ASSERT_NUM_EVENTS(1);
}

void test_ChromiumMidiMessageQueue_oneByteMessage(void) {
    FEED_ARRAY(tuneRequest);
    FEED_ARRAY(tuneRequest);
    FEED_ARRAY(tuneRequest);
    FEED_ARRAY(tuneRequest);
    FEED_ARRAY(noteOn);
    FEED_ARRAY(tuneRequest);
    FEED_ARRAY(noteOn);
    FEED_ARRAY(noteOn);
    FEED_ARRAY(tuneRequest);

    ASSERT_NUM_EVENTS(9);
    ASSERT_MESSAGE_IS(0, tuneRequest);
    ASSERT_MESSAGE_IS(1, tuneRequest);
    ASSERT_MESSAGE_IS(2, tuneRequest);
    ASSERT_MESSAGE_IS(3, tuneRequest);
    ASSERT_MESSAGE_IS(4, noteOn);
    ASSERT_MESSAGE_IS(5, tuneRequest);
    ASSERT_MESSAGE_IS(6, noteOn);
    ASSERT_MESSAGE_IS(7, noteOn);
    ASSERT_MESSAGE_IS(8, tuneRequest);
}

void test_ChromiumMidiMessageQueue_oneByteMessageInjectedInNonSysExMessage(void) {
    FEED_ARRAY(partialNoteOn1st);
    FEED_ARRAY(partialNoteOn2nd);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(tuneRequest);
    ASSERT_NUM_EVENTS(1);
    ASSERT_MESSAGE_IS(0, tuneRequest);

    FEED_ARRAY(partialNoteOn3rd);
    ASSERT_NUM_EVENTS(1);
}

void test_ChromiumMidiMessageQueue_oneByteMessageInjectedInSysExMessage(void) {
    FEED_ARRAY(partialGMOn1st);
    FEED_ARRAY(partialGMOn2nd);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(tuneRequest);
    ASSERT_NUM_EVENTS(2);
    ASSERT_SYSEX_CUT_OFF_IS(0, gmOnWithoutEnd);
    ASSERT_MESSAGE_IS(1, tuneRequest);

    FEED_ARRAY(partialGMOn3rd);
    ASSERT_NUM_EVENTS(2);
}

void test_ChromiumMidiMessageQueue_reservedMessage(void) {
    FEED_ARRAY(reservedMessage1);
    FEED_ARRAY(noteOn);
    FEED_ARRAY(reservedMessage2);
    FEED_ARRAY(noteOn);
    FEED_ARRAY(reservedMessage1WithDataBytes);
    FEED_ARRAY(noteOn);
    FEED_ARRAY(reservedMessage2);
    FEED_ARRAY(reservedMessage1WithDataBytes);
    FEED_ARRAY(noteOn);
    FEED_ARRAY(reservedMessage1WithDataBytes);
    FEED_ARRAY(reservedMessage2);
    FEED_ARRAY(noteOn);
    ASSERT_NUM_EVENTS(5);

    FEED_ARRAY(reservedMessage1);
    ASSERT_NUM_EVENTS(5);
    FEED_ARRAY(noteOn);
    ASSERT_NUM_EVENTS(6);

    FEED_ARRAY(reservedMessage2);
    ASSERT_NUM_EVENTS(6);
    FEED_ARRAY(noteOn);
    ASSERT_NUM_EVENTS(7);

    FEED_ARRAY(reservedMessage1WithDataBytes);
    ASSERT_NUM_EVENTS(7);
    FEED_ARRAY(noteOn);
    ASSERT_NUM_EVENTS(8);

    FEED_ARRAY(reservedMessage2);
    FEED_ARRAY(reservedMessage1WithDataBytes);
    ASSERT_NUM_EVENTS(8);
    FEED_ARRAY(noteOn);
    ASSERT_NUM_EVENTS(9);

    FEED_ARRAY(reservedMessage1WithDataBytes);
    FEED_ARRAY(reservedMessage2);
    ASSERT_NUM_EVENTS(9);
    FEED_ARRAY(noteOn);
    ASSERT_NUM_EVENTS(10);

    for (size_t i = 0; i < 10; i++) {
        ASSERT_MESSAGE_IS(i, noteOn);
    }
}

void test_ChromiumMidiMessageQueue_reservedMessageInjectedInNonSysExMessage(void) {
    FEED_ARRAY(partialNoteOn1st);
    FEED_ARRAY(partialNoteOn2nd);
    FEED_ARRAY(reservedMessage1);
    FEED_ARRAY(partialNoteOn3rd);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(partialNoteOn1st);
    FEED_ARRAY(partialNoteOn2nd);
    FEED_ARRAY(reservedMessage2);
    FEED_ARRAY(partialNoteOn3rd);
    ASSERT_NUM_EVENTS(0);

    FEED_ARRAY(partialNoteOn1st);
    FEED_ARRAY(partialNoteOn2nd);
    FEED_ARRAY(reservedMessage1WithDataBytes);
    FEED_ARRAY(partialNoteOn3rd);
    ASSERT_NUM_EVENTS(0);
}

void test_ChromiumMidiMessageQueue_reservedMessageInjectedInSysExMessage(void) {
    FEED_ARRAY(partialGMOn1st);
    FEED_ARRAY(partialGMOn2nd);
    FEED_ARRAY(reservedMessage1);
    FEED_ARRAY(partialGMOn3rd);
    ASSERT_NUM_EVENTS(1);

    FEED_ARRAY(partialGMOn1st);
    FEED_ARRAY(partialGMOn2nd);
    FEED_ARRAY(reservedMessage2);
    FEED_ARRAY(partialGMOn3rd);
    ASSERT_NUM_EVENTS(2);

    FEED_ARRAY(partialGMOn1st);
    FEED_ARRAY(partialGMOn2nd);
    FEED_ARRAY(reservedMessage1WithDataBytes);
    FEED_ARRAY(partialGMOn3rd);
    ASSERT_NUM_EVENTS(3);

    ASSERT_SYSEX_CUT_OFF_IS(0, gmOnWithoutEnd);
    ASSERT_SYSEX_CUT_OFF_IS(1, gmOnWithoutEnd);
    ASSERT_SYSEX_CUT_OFF_IS(2, gmOnWithoutEnd);
}

void test_ChromiumMessageUtil_getMessageLength(void) {
    TEST_ASSERT_EQUAL_UINT8(sizeof(noteOn) - 1,
        sig_MidiParser_messageDataSize(noteOn[0]));
    TEST_ASSERT_EQUAL_UINT8(sizeof(channelPressure) - 1,
        sig_MidiParser_messageDataSize(channelPressure[0]));
    TEST_ASSERT_EQUAL_UINT8(sizeof(timingClock) - 1,
        sig_MidiParser_messageDataSize(timingClock[0]));
    TEST_ASSERT_EQUAL_UINT8(sizeof(tuneRequest) - 1,
        sig_MidiParser_messageDataSize(tuneRequest[0]));

    TEST_ASSERT_EQUAL_UINT8(0, sig_MidiParser_messageDataSize(gmOn[0]));

    TEST_ASSERT_EQUAL_UINT8(0,
        sig_MidiParser_messageDataSize(reservedMessage1[0]));
    TEST_ASSERT_EQUAL_UINT8(0,
        sig_MidiParser_messageDataSize(reservedMessage2[0]));

    TEST_ASSERT_EQUAL_UINT8(0, sig_MidiParser_messageDataSize(gmOn[1]));
    TEST_ASSERT_EQUAL_UINT8(0, sig_MidiParser_messageDataSize(noteOn[1]));
    TEST_ASSERT_EQUAL_UINT8(0,
        sig_MidiParser_messageDataSize(channelPressure[1]));
}

void test_ChromiumMessageUtil_noteOnWithRealTimeClock(void) {
    FEED(0x90, 0xF8, 0x3C, 0x7F, 0x90, 0xF8, 0x3C, 0xF8, 0x7F, 0xF8);

    ASSERT_NUM_EVENTS(6);
    ASSERT_MESSAGE_IS(0, timingClock);
    ASSERT_MESSAGE_IS(1, noteOn);
    ASSERT_MESSAGE_IS(2, timingClock);
    ASSERT_MESSAGE_IS(3, timingClock);
    ASSERT_MESSAGE_IS(4, noteOn);
    ASSERT_MESSAGE_IS(5, timingClock);
}

void test_ChromiumMessageUtil_gmOnWithRealTimeClock(void) {
    FEED(0xF0, 0xF8, 0x7E, 0x7F, 0x09, 0x01, 0xF8, 0xF7);

    ASSERT_NUM_EVENTS(3);
    ASSERT_MESSAGE_IS(0, timingClock);
    ASSERT_MESSAGE_IS(1, timingClock);
    ASSERT_SYSEX_END_IS(2, gmOn);
}

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_ChromiumMidiMessageQueue_emptyData);
    RUN_TEST(test_ChromiumMidiMessageQueue_runningStatusEnabled);
    RUN_TEST(test_ChromiumMidiMessageQueue_runningStatusEnabledWithRealTimeEvent);
    RUN_TEST(test_ChromiumMidiMessageQueue_runningStatusEnabledWithSystemCommonMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_issue540016);
    RUN_TEST(test_ChromiumMidiMessageQueue_reconstructNonSysExMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_reconstructBrokenNonSysExMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_reconstructSysExMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_reconstructBrokenSysExMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_oneByteMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_oneByteMessageInjectedInNonSysExMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_oneByteMessageInjectedInSysExMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_reservedMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_reservedMessageInjectedInNonSysExMessage);
    RUN_TEST(test_ChromiumMidiMessageQueue_reservedMessageInjectedInSysExMessage);
    RUN_TEST(test_ChromiumMessageUtil_getMessageLength);
    RUN_TEST(test_ChromiumMessageUtil_noteOnWithRealTimeClock);
    RUN_TEST(test_ChromiumMessageUtil_gmOnWithRealTimeClock);

    return UNITY_END();
}
