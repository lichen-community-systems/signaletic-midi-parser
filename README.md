# Signaletic MIDI Parser

A low-level, portable C parser for MIDI 1.0. It is designed for embedded microcontroller platforms, but can be used in other environments too. The parser depends on a minimal subset of the C standard library (`stddef.h`, `stdbool.h`, and `stdint.h` only) and does not allocate memory. It can be built with a C99 or higher compiler, and can be included in C++14 or higher projects.

## Functionality

The library parses MIDI byte streams into events. Realtime messages are passed immediately, even if they arrive in the middle of another message. The parser supports running status and chunked System Exclusive messages. 

## Building

### Integrating with CMake Projects

These instructions assume CMake 3.13 or later.

1. Add the project as a submodule:

```sh
git submodule add https://github.com/lichen-community-systems/signaletic-midi-parser.git lib/signaletic-midi-parser
```

2. Add it to your CMakeLists.txt and link it to your target:

```cmake
add_subdirectory(lib/signaletic-midi-parser)
target_link_libraries(your-target PRIVATE signaletic_midi_parser)
```

### Other Build Systems

Copy the header and .c file into your project, and build it however you like, using C99 or higher without `-std=gnu89` or `-fgnu89-inline`.

## Usage

### Reading Events

To read events from a block of bytes, call `sig_MidiParser_nextEvent()` until it returns false:

```c
#include <stddef.h>
#include <stdint.h>
#include "signaletic-midi-parser.h"

int main(void) {
    // Allocate a buffer for holding SysEx chunks.
    uint8_t sysexBuffer[32];
    size_t sysexBufferSize = sizeof(sysexBuffer);

    // Create and initialize the parser.
    struct sig_MidiParser parser;
    sig_MidiParser_init(&parser, sysexBuffer, sysexBufferSize);

    // Allocate a MidiEvent.
    struct sig_MidiEvent event;

    // Pass raw MIDI bytes (e.g. from a UART interrupt) to the parser to receive the next event.
    const uint8_t midiBytes[] = {0x90, 0x3C, 0x40, 0xF0, 0x01, 0xF7};
    const uint8_t* cursor = bytes;
    const uint8_t* end = midiBytes + sizeof(bytes);
    uint32_t arrivalTime = 0;

    while (sig_MidiParser_nextEvent(&parser, &cursor, end, arrivalTime, &event)) {
        if (event.type == sig_MidiEventType_MESSAGE) {
            // Handle event.message.
        } else {
            // Handle event.sysexData and event.sysexSize.
        }
    }

    return 0;
}
```

MIDI messages have a type of `sig_MidiEventType_MESSAGE`, and the message is contained in the `message` field. SysEx events have a type of `sig_MidiEventType_SYSEX`. `sysexData` contains a `sysexSize` chunk of data, and `sysexState` contains the message's state.

### Event Times

The time when raw MIDI bytes arrived can be passed to `sig_MidiParser_nextEvent()` in whatever units the caller prefers. The `firstByteTime` field of a completed event contains the time that was passed with the event's first byte. For messages that use running status, this is the first data byte received. SysEx chunk messages provide the time of the Start of SysEx byte (`0xF0`).

A caller that has a time for each byte can look up the event's last byte's time there.

### Cursor Position

When `sig_MidiParser_nextEvent()` produces an event, the cursor will be positioned just after the event's last byte. However, for SysEx messages that were cut off (i.e. a SysEx event whose `sysexState` is `sig_MidiSysexState_CUT_OFF`), the cursor will remain on the status byte that interrupted the SysEx message. 

### Callback-Based Example

`sig_MidiCallbackParser` provides a callback-based API wrapper around the event parser:

```c
#include <stddef.h>
#include <stdint.h>
#include "signaletic-midi-parser.h"

static void onMessage(void* context, struct sig_MidiMessage message,
    uint32_t firstByteTime) {
    // Handle an incoming MIDI message.
}

static void onSysex(void* context, const uint8_t* sysexData, size_t size,
    enum sig_MidiSysexState state, uint32_t firstByteTime) {
    // Handle a chunk of an incoming SysEx message.
}

static const struct sig_MidiCallbackParser_Callbacks callbacks = {
    onMessage,
    onSysex
};

int main(void) {
    // Allocate a buffer for holding SysEx chunks.
    uint8_t sysexBuffer[32];
    size_t sysexBufferSize = sizeof(sysexBuffer);

    // Create and initialize a parser.
    struct sig_MidiCallbackParser parser;
    sig_MidiCallbackParser_init(&parser, sysexBuffer, sysexBufferSize, callbacks, NULL);

    // Feed the parser bytes when they arrive (e.g. from a UART interrupt).
    const uint8_t noteOn[] = {0x90, 0x3C, 0x40};
    uint32_t arrivalTime = 0;
    sig_MidiCallbackParser_feedBytes(&parser, noteOn, sizeof(noteOn), arrivalTime);

    return 0;
}
```

### Storing State for Callbacks

```c
#include <stddef.h>
#include <stdint.h>
#include "signaletic-midi-parser.h"

struct NoteCounter {
    uint32_t numNoteOns;
};

static void countNoteOns(void* context, struct sig_MidiMessage message,
    uint32_t firstByteTime) {
    struct NoteCounter* counter = (struct NoteCounter*) context;
    if (sig_MidiParser_isNoteOn(message.bytes, message.size)) {
        counter->numNoteOns++;
    }
}

static const struct sig_MidiCallbackParser_Callbacks noteCounterCallbacks = {
    countNoteOns,
    sig_MidiCallbackParser_ignoreSysex
};

int main(void) {
    struct NoteCounter counter = {0};

    uint8_t sysexBuffer[32];
    struct sig_MidiCallbackParser parser;
    sig_MidiCallbackParser_init(&parser, sysexBuffer, sizeof(sysexBuffer),
        noteCounterCallbacks, &counter);

    const uint8_t noteOn[] = {0x90, 0x3C, 0x40};
    sig_MidiCallbackParser_feedBytes(&parser, noteOn, sizeof(noteOn), 0);

    return counter.numNoteOns == 1 ? 0 : 1;
}
```

### SysEx Messages

The final chunk of a complete SysEx message will be terminated with an End of Exclusive (`0xF7`) byte. If the SysEx message was interrupted by a status byte or a parser reset, it won't include the `0xF7` byte and the final chunk may be empty. `sig_MidiParser_nextEvent()` and `sig_MidiParser_reset()` return the final chunk of an interrupted message as a SysEx event with a `sysexState` of `sig_MidiSysexState_CUT_OFF`.

SysEx event states are:

* `sig_MidiSysexState_IN_PROGRESS` when more chunks are expected in future events 
* `sig_MidiSysexState_ENDED` when the event's SysEx chunk is the last one (i.e. the SysEx message was successfully received and the last byte contains `0xF7`).
* `sig_MidiSysexState_CUT_OFF` when a SysEx message has been interrupted and this event contains its last chunk.

### Constraints

#### Initialization and Lifetimes
- `sig_MidiParser_init()` and `sig_MidiCallbackParser_init()` will return `sig_MidiParser_Status_SUCCESS` if the parser was successfully initialized. Otherwise, the parser should not be used.
- The SysEx buffer and context must outlive the parser.
- SysEx data in an event is valid until the next call to `sig_MidiParser_nextEvent()` or `sig_MidiParser_reset()`.
- Data passed to a callback is valid until the callback returns or more bytes are fed to the parser.

#### SysEx Interruptions

- When a SysEx message is interrupted by a status byte, `sig_MidiParser_nextEvent()` returns the cut-off event and leaves the cursor on the status byte. To read every byte, call it until it returns `false`.
- If a SysEx message is interrupted by a status byte, and then the SysEx callback feeds more bytes to the parser when it receives the cut-off chunk, the parser processes those bytes before the status byte.

#### Concurrency

- Only feed a parser bytes from one thread or interrupt handler at a time.

## Development and Testing

### Submodules

After cloning the repository for the first time, initialize all submodules:

```sh
git submodule update --init
```

### Nix

The project provides a Nix flake that declares a development shell, which provides all necessary dependencies.

### Commands

To list the commands:

```sh
nix develop --command just
```

To run one, such as the tests:

```sh
nix develop --command just test
```

## License

The library is copyright 2026, Lichen Community Systems Worker Cooperative Canada, and is released under the [BSD 3-Clause License](LICENSE).

The fuzzer corpus contains data from several other projects. See [tests/fuzz/corpus-licenses.md](tests/fuzz/corpus-licenses.md) for their licenses.
