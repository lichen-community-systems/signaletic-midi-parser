// Copyright 2026 Lichen Community Systems Worker Cooperative Canada
// SPDX-License-Identifier: BSD-3-Clause

#ifndef SIGNALETIC_MIDI_PARSER_H
#define SIGNALETIC_MIDI_PARSER_H

#include <stddef.h> // size_t
#include <stdbool.h> // bool, false
#include <stdint.h> // uint8_t, uint32_t

#ifdef __cplusplus
extern "C" {
#endif

enum sig_MidiParser_Status {
    sig_MidiParser_Status_SUCCESS = 0,
    sig_MidiParser_Status_BUFFER_TOO_SMALL,
    sig_MidiParser_Status_NULL_BUFFER,
    sig_MidiParser_Status_NULL_CALLBACK
};

/**
 * MIDI Status Byte Constants
 *
 * These constants define commonly-used MIDI status bytes.
 * Channel messages are MESSAGE_TYPE | channel (0-15).
 */
#define sig_MIDI_STATUS_NOTE_OFF 0x80
#define sig_MIDI_STATUS_NOTE_ON 0x90
#define sig_MIDI_STATUS_POLY_AFTERTOUCH 0xA0
#define sig_MIDI_STATUS_CONTROL_CHANGE 0xB0
#define sig_MIDI_STATUS_PROGRAM_CHANGE 0xC0
#define sig_MIDI_STATUS_CHANNEL_AFTERTOUCH 0xD0
#define sig_MIDI_STATUS_PITCH_BEND 0xE0
#define sig_MIDI_STATUS_SYSEX_START 0xF0
#define sig_MIDI_STATUS_SYSEX_END 0xF7
#define sig_MIDI_STATUS_MTC_QUARTER_FRAME 0xF1
#define sig_MIDI_STATUS_SONG_POSITION 0xF2
#define sig_MIDI_STATUS_SONG_SELECT 0xF3
#define sig_MIDI_STATUS_TUNE_REQUEST 0xF6
#define sig_MIDI_STATUS_TIMING_CLOCK 0xF8
#define sig_MIDI_STATUS_START 0xFA
#define sig_MIDI_STATUS_CONTINUE 0xFB
#define sig_MIDI_STATUS_STOP 0xFC
#define sig_MIDI_STATUS_ACTIVE_SENSING 0xFE
#define sig_MIDI_STATUS_SYSTEM_RESET 0xFF

#define sig_MIDI_MAX_MESSAGE_SIZE 3

/**
 * Helper macro for creating a channel message status byte.
 *
 * @param msgType Message type constant
 * @param channel Channel number (0-15)
 * @return A complete status byte for the specified message type and channel
 */
#define sig_MIDI_CHANNEL_MESSAGE(msgType, channel) ((msgType) | ((channel) & 0x0F))

/**
 * Helper macro for extracting the message type from a status byte.
 *
 * @param statusByte A channel message status byte (0x80-0xEF)
 * @return The message type (high nibble)
 */
#define sig_MIDI_MESSAGE_TYPE(statusByte) ((statusByte) & 0xF0)

/**
 * Helper macro for extracting the channel from a channel message status byte.
 *
 * @param statusByte A channel message status byte (0x80-0xEF)
 * @return The channel number (0-15)
 */
#define sig_MIDI_CHANNEL(statusByte) ((statusByte) & 0x0F)

/**
 * @brief Checks if a MIDI message is a Note On message.
 *
 * @param message the MIDI message buffer
 * @param size the size of the message in bytes
 * @return true if the message is a Note On message
 */
inline bool sig_MidiParser_isNoteOn(const uint8_t* message, size_t size);

/**
 * @brief Checks if a MIDI message is a Note Off message.
 *
 * @param message the MIDI message buffer
 * @param size the size of the message in bytes
 * @return true if the message is a Note Off message
 */
inline bool sig_MidiParser_isNoteOff(const uint8_t* message, size_t size);

struct sig_MidiMessage {
    uint8_t bytes[sig_MIDI_MAX_MESSAGE_SIZE];
    uint8_t size;
};

enum sig_MidiEventType {
    sig_MidiEventType_MESSAGE,
    sig_MidiEventType_SYSEX_CHUNK,
    sig_MidiEventType_SYSEX_END,
    sig_MidiEventType_SYSEX_CUT_OFF
};

struct sig_MidiEvent {
    /**
     * @brief The type of this MIDI event.
     */
    enum sig_MidiEventType type;

    /**
     * @brief The MIDI message received for this event.
     */
    struct sig_MidiMessage message;

    /**
     * @brief A sysexMessage's data chunk.
     *
     * This is a pointer into the parser's internal SysEx buffer,
     * so it is only valid until the next call to nextEvent() or
     * until the parser is reset.
     */
    const uint8_t* sysexData;

    /**
     * @brief The number of bytes in sysexData.
     *
     * A chunk fills the SysEx buffer. The final chunk of a SysEx message
     * can be smaller, or empty.
     */
    size_t sysexSize;

    /**
     * @brief The time when the event's first byte was received.
     *
     * For running status, a message's first byte is its first data
     * byte. SysEx message events provide the time of their start byte (0xF0).
     */
    uint32_t firstByteTime;
};

struct sig_MidiParser {
    uint8_t runningStatusByte;
    struct sig_MidiMessage message;
    uint8_t expectedDataBytes;
    uint32_t messageTime;

    bool isParsingSysex;
    uint8_t* sysexBuffer;
    size_t sysexBufferSize;
    size_t sysexWriteIdx;
    uint32_t sysexTime;
};

/**
 * @brief Initializes a MIDI parser instance.
 *
 * If this function returns any status other than sig_MidiParser_Status_SUCCESS,
 * the parser should not be used.
 *
 * sysexBuffer must outlive the parser.
 *
 * @param self the parser instance
 * @param sysexBuffer the buffer used to store SysEx data chunks
 * @param sysexBufferSize the size of the SysEx buffer in bytes
 * @return a sig_MidiParser_Status value
 */
enum sig_MidiParser_Status sig_MidiParser_init(struct sig_MidiParser* self,
    uint8_t* sysexBuffer, size_t sysexBufferSize);

/**
 * @brief Reads MIDI bytes into an event.
 *
 * Returns true when a complete MIDI event has occurred.
 * To parse all events in the buffer, call this method repeatedly
 * until it returns false.
 *
 * The cursor argument is incremented as each byte is read.
 *
 * If a SysEx messages was interrupted by a status byte,
 * this function will return a sig_MidiEventType_SYSEX_CUT_OFF event.
 * The cursor will be left on the status byte.
 *
 * @param self the parser instance to use
 * @param cursor the next byte to read
 * @param end a pointer to the position just past the last byte to read
 * @param time the time when the bytes arrived
 * @param event a MIDI event, which is set when a call returns true
 * @return true if the bytes completed an event
 */
bool sig_MidiParser_nextEvent(struct sig_MidiParser* self,
    const uint8_t** cursor, const uint8_t* end, uint32_t time,
    struct sig_MidiEvent* event);

/**
 * @brief Resets the parser.
 *
 * @param self the parser instance to reset
 * @param event the event that may be completed upon reset
 */
inline bool sig_MidiParser_reset(struct sig_MidiParser* self,
    struct sig_MidiEvent* event);

// Unsupported, non-API function.
bool sig_MidiParser_readByte(struct sig_MidiParser* self, uint8_t byte,
    struct sig_MidiEvent* event, uint32_t time);

// Unsupported, non-API function.
bool sig_MidiParser_shouldInterruptSysex(const struct sig_MidiParser* self,
    uint8_t byte);

// Unsupported, non-API function.
bool sig_MidiParser_startSysexMessage(struct sig_MidiParser* self,
    struct sig_MidiEvent* event, uint32_t time);

// Unsupported, non-API function.
bool sig_MidiParser_readSysexByte(struct sig_MidiParser* self, uint8_t byte,
    struct sig_MidiEvent* event);

// Unsupported, non-API function.
inline void sig_MidiParser_endSysexMessage(struct sig_MidiParser* self,
    enum sig_MidiEventType type, struct sig_MidiEvent* event);

// Unsupported, non-API function.
bool sig_MidiParser_readRealtimeByte(struct sig_MidiParser* self,
    uint8_t byte, struct sig_MidiEvent* event, uint32_t time);

// Unsupported, non-API function.
bool sig_MidiParser_readStatusByte(struct sig_MidiParser* self, uint8_t byte,
    struct sig_MidiEvent* event, uint32_t time);

// Unsupported, non-API function.
bool sig_MidiParser_readDataByte(struct sig_MidiParser* self, uint8_t byte,
    struct sig_MidiEvent* event, uint32_t time);

// Unsupported, non-API function.
void sig_MidiParser_setMessageEvent(struct sig_MidiEvent* event,
    struct sig_MidiMessage message, uint32_t time);

enum sig_MidiSysexState {
    sig_MidiSysexState_IN_PROGRESS,
    sig_MidiSysexState_ENDED,
    sig_MidiSysexState_CUT_OFF
};

typedef void (*sig_MidiCallbackParser_MessageCallback)(void* context,
    struct sig_MidiMessage message, uint32_t firstByteTime);

typedef void (*sig_MidiCallbackParser_SysexCallback)(void* context,
    const uint8_t* sysexData, size_t size, enum sig_MidiSysexState state,
    uint32_t firstByteTime);

struct sig_MidiCallbackParser_Callbacks {
    sig_MidiCallbackParser_MessageCallback onMessage;
    sig_MidiCallbackParser_SysexCallback onSysex;
};

void sig_MidiCallbackParser_ignoreMessage(void* context,
    struct sig_MidiMessage message, uint32_t firstByteTime);

void sig_MidiCallbackParser_ignoreSysex(void* context,
    const uint8_t* sysexData, size_t size, enum sig_MidiSysexState state,
    uint32_t firstByteTime);

/**
 * Reads incoming MIDI bytes and invokes callbacks
 * when complete messages have been parsed.
 *
 * Includes streaming support for System Exclusive messages.
 */
struct sig_MidiCallbackParser {
    struct sig_MidiParser parser;
    struct sig_MidiCallbackParser_Callbacks callbacks;
    void* context;
};

/**
 * @brief Resets the parser's state and clears all message buffers.
 *
 * If a SysEx message is in progress, this function will send its final chunk
 * to the SysEx callback.
 */
inline void sig_MidiCallbackParser_reset(struct sig_MidiCallbackParser* self);

/**
 * @brief Initializes a callback-based MIDI parser instance.
 *
 * If this function returns any other status than sig_MidiParser_Status_SUCCESS,
 * the parser should not be used.
 *
 * The SysEx buffer and context must outlive the parser.
 *
 * @param self the parser instance.
 * @param sysexBuffer the buffer used to store SysEx data chunks
 * @param sysexBufferSize the size of the SysEx buffer in bytes
 * @param callbacks the callbacks to invoke with messages and SysEx data
 * @param context a pointer to pass to each callback
 * @return a sig_MidiParser_Status value
 */
enum sig_MidiParser_Status sig_MidiCallbackParser_init(
    struct sig_MidiCallbackParser* self,
    uint8_t* sysexBuffer, size_t sysexBufferSize,
    struct sig_MidiCallbackParser_Callbacks callbacks, void* context);

// Unsupported, non-API function.
inline void sig_MidiCallbackParser_dispatchEvent(
    const struct sig_MidiCallbackParser* self,
    const struct sig_MidiEvent* event);

/**
 * @brief Determines the size of a message from its status byte.
 *
 * This function will return 0 for any messages that do not have
 * data bytes as well as for system exclusive messages, which have
 * an indeterminate length.
 *
 * @param status the message's status bytes
 * @return the size of the message in bytes
 */
inline uint8_t sig_MidiParser_messageDataSize(uint8_t status);

/**
 * @brief Feeds a buffer of MIDI bytes to the parser.
 *
 * @param self the parser instance
 * @param buffer pointer to a buffer of MIDI bytes to parse
 * @param len length of the buffer in bytes
 * @param time the time when the bytes arrived
 */
// Intentionally not declared inline so the compiler can
// inline sig_MidiParser_nextEvent() and helpers.
void sig_MidiCallbackParser_feedBytes(struct sig_MidiCallbackParser* self,
    const uint8_t* buffer, size_t len, uint32_t time);

/*******************************
 * Inline function definitions *
 *******************************/

inline uint8_t sig_MidiParser_messageDataSize(uint8_t status) {
    // Not a status byte.
    if (status < 0x80) {
        return 0;
    }

    // Note on, Note off, Poly key pressure, Control change
    if (status <= 0xBF) {
        return 2;
    }

    // Program Change, Channel Pressure
    if (status <= 0xDF) {
        return 1;
    }

    // Pitch Bend
    if (status <= 0xEF) {
        return 2;
    }

    // System Messages
    switch (status) {
        // System Exclusive (variable length, handled specially)
        case 0xF0:
            return 0;
        // Time Code Quarter Frame
        case 0xF1:
            return 1;
        // Song Position Pointer
        case 0xF2:
            return 2;
        // Song Select
        case 0xF3:
            return 1;
        // Reserved
        case 0xF4:
        case 0xF5:
        // Tune Request
        case 0xF6:
        // System Exclusive End
        case 0xF7:
        // Timing Clock
        case 0xF8:
        // Reserved
        case 0xF9:
        // Start
        case 0xFA:
        // Continue
        case 0xFB:
        // Stop
        case 0xFC:
        // Reserved
        case 0xFD:
        // Active Sensing
        case 0xFE:
        // System Reset
        case 0xFF:
        default:
            return 0;
    }
}

inline void sig_MidiParser_endSysexMessage(struct sig_MidiParser* self,
    enum sig_MidiEventType type, struct sig_MidiEvent* event) {
    event->type = type;
    event->sysexData = self->sysexBuffer;
    event->sysexSize = self->sysexWriteIdx;
    event->firstByteTime = self->sysexTime;
    self->isParsingSysex = false;
    self->sysexWriteIdx = 0;
}

inline bool sig_MidiParser_reset(struct sig_MidiParser* self,
    struct sig_MidiEvent* event) {
    self->runningStatusByte = 0;
    self->message.size = 0;
    self->expectedDataBytes = 0;

    if (!self->isParsingSysex) {
        return false;
    }

    sig_MidiParser_endSysexMessage(self, sig_MidiEventType_SYSEX_CUT_OFF,
        event);

    return true;
}

inline void sig_MidiCallbackParser_dispatchEvent(
    const struct sig_MidiCallbackParser* self,
    const struct sig_MidiEvent* event) {
    if (event->type == sig_MidiEventType_MESSAGE) {
        self->callbacks.onMessage(self->context, event->message,
            event->firstByteTime);

        return;
    }

    enum sig_MidiSysexState state = sig_MidiSysexState_CUT_OFF;
    if (event->type == sig_MidiEventType_SYSEX_CHUNK) {
        state = sig_MidiSysexState_IN_PROGRESS;
    } else if (event->type == sig_MidiEventType_SYSEX_END) {
        state = sig_MidiSysexState_ENDED;
    }

    self->callbacks.onSysex(self->context, event->sysexData,
        event->sysexSize, state, event->firstByteTime);
}

inline void sig_MidiCallbackParser_reset(struct sig_MidiCallbackParser* self) {
    struct sig_MidiEvent event;
    if (sig_MidiParser_reset(&self->parser, &event)) {
        sig_MidiCallbackParser_dispatchEvent(self, &event);
    }
}

inline bool sig_MidiParser_isNoteOn(const uint8_t* message, size_t size) {
    return size == 3 &&
        sig_MIDI_MESSAGE_TYPE(message[0]) == sig_MIDI_STATUS_NOTE_ON &&
        message[2] > 0;
}

inline bool sig_MidiParser_isNoteOff(const uint8_t* message, size_t size) {
    if (size != 3) {
        return false;
    }

    uint8_t type = sig_MIDI_MESSAGE_TYPE(message[0]);

    return type == sig_MIDI_STATUS_NOTE_OFF ||
        (type == sig_MIDI_STATUS_NOTE_ON && message[2] == 0);
}

#ifdef __cplusplus
}
#endif

#endif // SIGNALETIC_MIDI_PARSER_H
