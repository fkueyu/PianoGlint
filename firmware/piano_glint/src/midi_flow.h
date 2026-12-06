// MIDI queue sizing, timestamped events and forwarding statistics.
#pragma once

#include "ble_midi.h"

struct TimedMidi {
    MidiMessage message;
    uint32_t queuedAt;
};

constexpr size_t midiQueueCapacity = 128;
constexpr size_t midiReleaseReserve = 16;

inline constexpr bool isMidiRelease(MidiMessage message) {
    const uint8_t type = message.status & 0xf0;
    if (type == 0x80 || (type == 0x90 && message.second == 0)) return true;
    if (type != 0xb0) return false;
    return ((message.first == 64 || message.first == 66) && message.second < 64) ||
           message.first == 120 || message.first == 121 || message.first == 123;
}

inline constexpr bool canQueueMidi(MidiMessage message, size_t available) {
    return available > 0 && (available > midiReleaseReserve || isMidiRelease(message));
}

struct MidiSilenceBatch {
    uint16_t channels = 0;
    size_t bytes = 0;
};

inline MidiSilenceBatch makeMidiSilence(uint16_t channels, uint8_t *packets, size_t capacity) {
    constexpr uint8_t controls[]{64, 66, 120};
    MidiSilenceBatch batch;
    for (uint8_t channel = 0; channel < 16 && capacity - batch.bytes >= sizeof(controls) * 4; ++channel) {
        const uint16_t mask = 1U << channel;
        if (!(channels & mask)) continue;
        for (uint8_t control : controls) {
            packets[batch.bytes++] = 0x0b;
            packets[batch.bytes++] = 0xb0 | channel;
            packets[batch.bytes++] = control;
            packets[batch.bytes++] = 0;
        }
        batch.channels |= mask;
    }
    return batch;
}
