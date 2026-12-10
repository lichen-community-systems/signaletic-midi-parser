// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#include "signaletic-midi-parser.h"

extern inline bool sig_MidiParser_isNoteOn(const uint8_t* message, size_t size);

extern inline bool sig_MidiParser_isNoteOff(const uint8_t* message, size_t size);

extern inline uint8_t sig_MidiParser_messageDataSize(uint8_t status);

extern inline void sig_MidiParser_endSysexMessage(struct sig_MidiParser* self,
    enum sig_MidiSysexState state, struct sig_MidiEvent* event);

extern inline bool sig_MidiParser_reset(struct sig_MidiParser* self,
    struct sig_MidiEvent* event);

extern inline void sig_MidiCallbackParser_dispatchEvent(
    const struct sig_MidiCallbackParser* self,
    const struct sig_MidiEvent* event);

extern inline void sig_MidiCallbackParser_reset(
    struct sig_MidiCallbackParser* self);

enum sig_MidiParser_Status sig_MidiParser_init(struct sig_MidiParser* self,
    uint8_t* sysexBuffer, size_t sysexBufferSize) {
    if (sysexBuffer == NULL) {
        return sig_MidiParser_Status_NULL_BUFFER;
    }

    if (sysexBufferSize < 1) {
        return sig_MidiParser_Status_BUFFER_TOO_SMALL;
    }

    self->sysexBuffer = sysexBuffer;
    self->sysexBufferSize = sysexBufferSize;
    self->runningStatusByte = 0;
    self->message.size = 0;
    self->expectedDataBytes = 0;
    self->messageTime = 0;
    self->isParsingSysex = false;
    self->sysexWriteIdx = 0;
    self->sysexTime = 0;

    return sig_MidiParser_Status_SUCCESS;
}

extern inline void sig_MidiParser_setMessageEvent(struct sig_MidiEvent* event,
    struct sig_MidiMessage message, uint32_t time) {
    event->type = sig_MidiEventType_MESSAGE;
    event->message = message;
    event->firstByteTime = time;
}

extern inline bool sig_MidiParser_readSysexByte(struct sig_MidiParser* self,
    uint8_t byte, struct sig_MidiEvent* event) {
    self->sysexBuffer[self->sysexWriteIdx] = byte;
    self->sysexWriteIdx++;

    if (byte == sig_MIDI_STATUS_SYSEX_END) {
        sig_MidiParser_endSysexMessage(self, sig_MidiSysexState_ENDED, event);
        return true;
    }

    if (self->sysexWriteIdx < self->sysexBufferSize) {
        return false;
    }

    self->sysexWriteIdx = 0;
    event->type = sig_MidiEventType_SYSEX;
    event->sysexData = self->sysexBuffer;
    event->sysexSize = self->sysexBufferSize;
    event->sysexState = sig_MidiSysexState_IN_PROGRESS;
    event->firstByteTime = self->sysexTime;

    return true;
}

extern inline bool sig_MidiParser_startSysexMessage(
    struct sig_MidiParser* self, struct sig_MidiEvent* event, uint32_t time) {
    self->isParsingSysex = true;
    self->runningStatusByte = 0;
    self->message.size = 0;
    self->sysexWriteIdx = 0;
    self->sysexTime = time;

    return sig_MidiParser_readSysexByte(self, sig_MIDI_STATUS_SYSEX_START,
        event);
}

extern inline bool sig_MidiParser_readRealtimeByte(struct sig_MidiParser* self,
    uint8_t byte, struct sig_MidiEvent* event, uint32_t time) {
    // Ignored because they're undefined in MIDI 1.0.
    if (byte == 0xF9 || byte == 0xFD) {
        return false;
    }

    // MIDI 1.0's definition of System Reset:
    // * Running status should be cleared
    // * Unlike other real-time messages, partial messages on reset (returning the receiver to its power-up state).
    // * System Reset does not end a SysEx message.
    if (byte == sig_MIDI_STATUS_SYSTEM_RESET) {
        self->runningStatusByte = 0;
        self->message.size = 0;
    }

    struct sig_MidiMessage message = {{byte, 0, 0}, 1};
    sig_MidiParser_setMessageEvent(event, message, time);

    return true;
}

extern inline bool sig_MidiParser_readStatusByte(struct sig_MidiParser* self,
    uint8_t byte, struct sig_MidiEvent* event, uint32_t time) {
    // System common messages (0xF1-0xF7) cancel running status.
    // Channel messages (0x80-0xEF) set it.
    self->runningStatusByte = (byte < 0xF0) ? byte : 0;
    self->message.bytes[0] = byte;
    self->expectedDataBytes = sig_MidiParser_messageDataSize(byte);
    self->messageTime = time;

    if (self->expectedDataBytes > 0) {
        self->message.size = 1;
        return false;
    }

    self->message.size = 0;

    // 0xF4 and 0xF5 are undefined. An End of Exclusive outside of an active
    // SysEx message doesn't do anything. Only clear running status.
    // Tune Request is the only system common message that doesn't have data bytes.
    if (byte != sig_MIDI_STATUS_TUNE_REQUEST) {
        return false;
    }

    struct sig_MidiMessage message = {{byte, 0, 0}, 1};
    sig_MidiParser_setMessageEvent(event, message, time);

    return true;
}

extern inline bool sig_MidiParser_readDataByte(struct sig_MidiParser* self,
    uint8_t byte, struct sig_MidiEvent* event, uint32_t time) {
    if (self->message.size == 0) {
        // No running status. We're in the midst of a message that we
        // missed the start of. Ignore this byte.
        if (self->runningStatusByte == 0) {
            return false;
        }

        // Set up for running status.
        self->message.bytes[0] = self->runningStatusByte;
        self->message.size = 1;
        self->messageTime = time;
    }

    // Add data byte
    self->message.bytes[self->message.size] = byte;
    self->message.size++;

    if (self->message.size <= self->expectedDataBytes) {
        return false;
    }

    sig_MidiParser_setMessageEvent(event, self->message, self->messageTime);
    self->message.size = 0;

    return true;
}

extern inline bool sig_MidiParser_shouldInterruptSysex(
    const struct sig_MidiParser* self, uint8_t byte) {
    return self->isParsingSysex && byte >= 0x80 && byte < 0xF8 &&
        byte != sig_MIDI_STATUS_SYSEX_END;
}

extern inline bool sig_MidiParser_readByte(struct sig_MidiParser* self,
    uint8_t byte, struct sig_MidiEvent* event, uint32_t time) {
    // Dispatch Real-time messages immediately.
    if (byte >= 0xF8) {
        return sig_MidiParser_readRealtimeByte(self, byte, event, time);
    }

    // We're already in the midst of receiving a SysEx message.
    if (self->isParsingSysex) {
        return sig_MidiParser_readSysexByte(self, byte, event);
    }

    // Start of new SysEx message.
    if (byte == sig_MIDI_STATUS_SYSEX_START) {
        return sig_MidiParser_startSysexMessage(self, event, time);
    }

    // Status byte for any non-realtime message.
    if (byte & 0x80) {
        return sig_MidiParser_readStatusByte(self, byte, event, time);
    }

    return sig_MidiParser_readDataByte(self, byte, event, time);
}

extern inline bool sig_MidiParser_nextEvent(struct sig_MidiParser* self,
    const uint8_t** cursor, const uint8_t* end, uint32_t time,
    struct sig_MidiEvent* event) {
    const uint8_t* next = *cursor;
    bool hasEvent = false;
    while (!hasEvent && next < end) {
        uint8_t byte = *next;
        if (sig_MidiParser_shouldInterruptSysex(self, byte)) {
            sig_MidiParser_endSysexMessage(self, sig_MidiSysexState_CUT_OFF,
                event);
            hasEvent = true;
        } else {
            next++;
            hasEvent = sig_MidiParser_readByte(self, byte, event, time);
        }
    }

    *cursor = next;

    return hasEvent;
}

void sig_MidiCallbackParser_ignoreMessage(void* context,
    struct sig_MidiMessage message, uint32_t firstByteTime) {
    (void) context;
    (void) message;
    (void) firstByteTime;
}

// The parameters must match sig_MidiCallbackParser_SysexCallback.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
void sig_MidiCallbackParser_ignoreSysex(void* context,
    const uint8_t* sysexData, size_t size, enum sig_MidiSysexState state,
    uint32_t firstByteTime) {
    (void) context;
    (void) sysexData;
    (void) size;
    (void) state;
    (void) firstByteTime;
}
// NOLINTEND(bugprone-easily-swappable-parameters)

enum sig_MidiParser_Status sig_MidiCallbackParser_init(
    struct sig_MidiCallbackParser* self,
    uint8_t* sysexBuffer, size_t sysexBufferSize,
    struct sig_MidiCallbackParser_Callbacks callbacks, void* context) {
    enum sig_MidiParser_Status status = sig_MidiParser_init(&self->parser,
        sysexBuffer, sysexBufferSize);
    if (status != sig_MidiParser_Status_SUCCESS) {
        return status;
    }

    if (callbacks.onMessage == NULL || callbacks.onSysex == NULL) {
        return sig_MidiParser_Status_NULL_CALLBACK;
    }

    self->callbacks = callbacks;
    self->context = context;

    return sig_MidiParser_Status_SUCCESS;
}

void sig_MidiCallbackParser_feedBytes(struct sig_MidiCallbackParser* self,
    const uint8_t* buffer, size_t len, uint32_t time) {
    const uint8_t* cursor = buffer;
    struct sig_MidiEvent event;
    while (sig_MidiParser_nextEvent(&self->parser, &cursor, buffer + len, time,
        &event)) {
        sig_MidiCallbackParser_dispatchEvent(self, &event);
    }
}
