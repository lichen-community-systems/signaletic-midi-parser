// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#ifndef SIGNALETIC_MIDI_PARSER_TEST_SUPPORT_H
#define SIGNALETIC_MIDI_PARSER_TEST_SUPPORT_H

#include <stdbool.h> // bool
#include <stddef.h> // size_t
#include <stdint.h> // uint8_t
#include "signaletic-midi-parser.h"

#ifdef __cplusplus
extern "C" {
#endif

enum sig_MidiParserChecker_Violation {
    sig_MidiParserChecker_Violation_NONE = 0,
    sig_MidiParserChecker_Violation_MESSAGE_WITHOUT_STATUS,
    sig_MidiParserChecker_Violation_MESSAGE_SIZE,
    sig_MidiParserChecker_Violation_MESSAGE_DATA_BYTE,
    sig_MidiParserChecker_Violation_DATA_OUTSIDE_PARSER,
    sig_MidiParserChecker_Violation_SYSEX_CHUNK_SIZE,
    sig_MidiParserChecker_Violation_SYSEX_OUTSIDE_MESSAGE,
    sig_MidiParserChecker_Violation_SYSEX_END_SIZE,
    sig_MidiParserChecker_Violation_SYSEX_NOT_ENDED,
    sig_MidiParserChecker_Violation_MESSAGE_INSIDE_SYSEX,
    sig_MidiParserChecker_Violation_MESSAGE_INVALID_STATUS,
    sig_MidiParserChecker_Violation_SYSEX_DATA_BYTE
};

struct sig_MidiParserChecker {
    const struct sig_MidiParser* parser;
    bool isInSysex;
    enum sig_MidiParserChecker_Violation firstViolation;
};

void sig_MidiParserChecker_init(struct sig_MidiParserChecker* self,
    const struct sig_MidiParser* parser);

enum sig_MidiParserChecker_Violation sig_MidiParserChecker_check(
    struct sig_MidiParserChecker* self, const struct sig_MidiEvent* event);

enum sig_MidiParserChecker_Violation sig_MidiParserChecker_checkMessage(
    const struct sig_MidiParserChecker* self,
    const uint8_t* message, size_t size);

enum sig_MidiParserChecker_Violation sig_MidiParserChecker_checkSysexChunk(
    struct sig_MidiParserChecker* self,
    const uint8_t* sysexData, size_t size);

enum sig_MidiParserChecker_Violation sig_MidiParserChecker_checkSysexEnd(
    struct sig_MidiParserChecker* self,
    const uint8_t* sysexData, size_t size);

/**
 * Completes the parser checks and reports any final violations.
 *
 * Call this after the parser's final reset.
 */
enum sig_MidiParserChecker_Violation sig_MidiParserChecker_checkFinished(
    const struct sig_MidiParserChecker* self);

typedef void (*sig_MidiTestSupport_EventCallback)(void* context,
    const struct sig_MidiEvent* event);

struct sig_MidiEventForwarder {
    sig_MidiTestSupport_EventCallback onEvent;
    void* context;
};

// Pass these callbacks to sig_MidiCallbackParser_init() with the forwarder as the context.
extern const struct sig_MidiCallbackParser_Callbacks
    sig_MidiEventForwarder_callbacks;

void sig_MidiEventForwarder_init(struct sig_MidiEventForwarder* self,
    sig_MidiTestSupport_EventCallback onEvent, void* context);

enum sig_MidiTestEventKind {
    sig_MidiTestEventKind_MESSAGE,
    sig_MidiTestEventKind_SYSEX_IN_PROGRESS,
    sig_MidiTestEventKind_SYSEX_ENDED,
    sig_MidiTestEventKind_SYSEX_CUT_OFF
};

enum sig_MidiTestEventKind sig_MidiTestSupport_eventKind(
    const struct sig_MidiEvent* event);

const uint8_t* sig_MidiTestSupport_eventBytes(
    const struct sig_MidiEvent* event);

size_t sig_MidiTestSupport_eventSize(const struct sig_MidiEvent* event);

struct sig_MidiReferenceModel {
    sig_MidiTestSupport_EventCallback onEvent;
    void* context;
    uint8_t* sysexBuffer;
    size_t sysexBufferSize;
    size_t sysexSize;
    bool isInSysex;
    uint8_t message[sig_MIDI_MAX_MESSAGE_SIZE];
    size_t messageSize;
    size_t expectedMessageSize;
    uint8_t runningStatus;
};

// The SysEx buffer and the context must outlive the model.
void sig_MidiReferenceModel_init(struct sig_MidiReferenceModel* self,
    uint8_t* sysexBuffer, size_t sysexBufferSize,
    sig_MidiTestSupport_EventCallback onEvent, void* context);

void sig_MidiReferenceModel_feedByte(struct sig_MidiReferenceModel* self,
    uint8_t byte);

void sig_MidiReferenceModel_reset(struct sig_MidiReferenceModel* self);

#ifdef __cplusplus
}
#endif

#endif // SIGNALETIC_MIDI_PARSER_TEST_SUPPORT_H
