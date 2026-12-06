// Standard MIDI File parsing: reader, events and timing.
#pragma once

#include "ble_midi.h"

#include <memory>

struct SmfReader {
    void *context;
    size_t size;
    // Read exactly length bytes at offset. Return false if the read fails.
    bool (*read)(void *context, size_t offset, uint8_t *output, size_t length);
};

struct SmfEvent {
    uint32_t atMs;
    MidiMessage message;
    uint8_t track = 0;
};

struct SmfTimingPoint {
    // Tick and elapsed time are both scaled by 64 to accommodate short beats.
    uint64_t tick = 0, elapsed = 0, barStart = 0;
    uint32_t tempo = 500000;
    uint8_t beats = 4, unit = 4;
};

struct SmfSong {
    static constexpr size_t maxEvents = 6000;
    SmfEvent events[maxEvents];
    size_t eventCount = 0;
    uint32_t durationMs = 0;
    uint16_t division = 0;
    size_t timingCount = 0;
    std::unique_ptr<SmfTimingPoint[]> timing;
    bool timingAvailable = true;
};

enum class SmfError : uint8_t {
    None,
    ReadFailed,
    TooLarge,
    Malformed,
    Unsupported,
    TooManyTracks,
    TooManyEvents,
    TooLong,
    OutOfMemory
};

constexpr size_t smfMaxFileSize = 96 * 1024;
constexpr size_t smfMaxTracks = 32;
constexpr uint32_t smfMaxDurationMs = 30 * 60 * 1000;

SmfError decodeSmf(const SmfReader &reader, SmfSong &song, bool collectTiming = true);
SmfError validateSmf(const SmfReader &reader);
const char *smfErrorMessage(SmfError error);
