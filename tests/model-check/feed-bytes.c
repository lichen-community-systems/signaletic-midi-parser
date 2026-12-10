// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include <stdbool.h> // bool
#include <stddef.h> // size_t, NULL
#include <stdint.h> // uint8_t
#include <stdlib.h> // free, malloc
// CBMC doesn't find the body of a function defined as extern inline in another file.
#include "signaletic-midi-parser.c"

// The justfile's model-check recipe defines INPUT_SIZE and MAX_SYSEX_BUFFER_SIZE, and may define FIXED_SYSEX_BUFFER_SIZE.

bool nondet_bool(void);
uint8_t nondet_uint8_t(void);
size_t nondet_size_t(void);

static struct sig_MidiParser parser;
static size_t sysexBufferSize;

static void checkMessage(const struct sig_MidiMessage* message) {
    __CPROVER_assert(message->size >= 1 &&
        message->size <= sig_MIDI_MAX_MESSAGE_SIZE,
        "a message has one to three bytes");
    __CPROVER_assert(message->bytes[0] >= 0x80,
        "a message starts with a status byte");
}

static void checkSysexChunk(const uint8_t* sysexData, size_t size) {
    __CPROVER_assert(size == sysexBufferSize,
        "a SysEx chunk fills the SysEx buffer");
    __CPROVER_assert(__CPROVER_r_ok(sysexData, size),
        "a SysEx chunk can be read");
}

static void checkSysexEnd(const uint8_t* sysexData, size_t size) {
    __CPROVER_assert(size <= sysexBufferSize,
        "the end of a SysEx message fits in the SysEx buffer");
    __CPROVER_assert(size == 0 || __CPROVER_r_ok(sysexData, size),
        "the end of a SysEx message can be read");
}

static void checkEvent(const struct sig_MidiEvent* event) {
    if (event->type == sig_MidiEventType_MESSAGE) {
        checkMessage(&event->message);
    } else if (event->sysexState == sig_MidiSysexState_IN_PROGRESS) {
        checkSysexChunk(event->sysexData, event->sysexSize);
    } else {
        checkSysexEnd(event->sysexData, event->sysexSize);
    }
}

// CBMC takes too long to check 1. a nextEvent() loop until it returns false, or 2. a SysEx buffer of any size over 24 bytes. This check calls nextEvent() at most twice for each byte. The justfile sets a fixed buffer size for the 24-byte runs.
static void feedByte(void) {
    uint8_t byte = nondet_uint8_t();
    const uint8_t* cursor = &byte;
    struct sig_MidiEvent event;
    if (sig_MidiParser_nextEvent(&parser, &cursor, &byte + 1, 0, &event)) {
        checkEvent(&event);
        if (event.type == sig_MidiEventType_SYSEX &&
            event.sysexState == sig_MidiSysexState_CUT_OFF) {
            __CPROVER_assert(cursor == &byte,
                "the cursor stays on a byte that cuts off SysEx");
        }

        if (cursor == &byte && sig_MidiParser_nextEvent(&parser, &cursor,
            &byte + 1, 0, &event)) {
            checkEvent(&event);
        }
    }

    __CPROVER_assert(cursor == &byte + 1, "the parser reads the byte");
}

static void reset(void) {
    struct sig_MidiEvent event;
    if (sig_MidiParser_reset(&parser, &event)) {
        checkEvent(&event);
    }
}

int main(void) {
#ifdef FIXED_SYSEX_BUFFER_SIZE
    sysexBufferSize = FIXED_SYSEX_BUFFER_SIZE;
#else
    sysexBufferSize = nondet_size_t();
    __CPROVER_assume(sysexBufferSize >= 1 &&
        sysexBufferSize <= MAX_SYSEX_BUFFER_SIZE);
#endif
    uint8_t* sysexBuffer = (uint8_t*) malloc(sysexBufferSize);
    __CPROVER_assume(sysexBuffer != NULL);

    enum sig_MidiParser_Status status = sig_MidiParser_init(&parser,
        sysexBuffer, sysexBufferSize);
    __CPROVER_assert(status == sig_MidiParser_Status_SUCCESS,
        "the parser initializes");

    for (size_t i = 0; i < INPUT_SIZE; i++) {
        if (nondet_bool()) {
            reset();
        }

        feedByte();
    }

    reset();
    free(sysexBuffer);

    return 0;
}
