// USB-MIDI batching and BLE-MIDI packet encoding used by the cooperative
// bridge loop. Kept free of Arduino / ESP-IDF headers so the wire format and
// channel accounting can be regression-tested on the host.
#pragma once

#include "ble_midi.h"

#include <cstddef>
#include <cstdint>

constexpr size_t usbMidiBatchCapacity = 64;
constexpr uint16_t bleMidiTimestampMask = 0x1fff;

struct UsbMidiBatch {
    uint8_t packets[usbMidiBatchCapacity]{};
    size_t bytes = 0;
    uint16_t channels = 0;

    bool full() const { return bytes + 4 > sizeof(packets); }

    bool append(MidiMessage message) {
        if (full()) return false;
        packets[bytes++] = message.status >> 4;
        packets[bytes++] = message.status;
        packets[bytes++] = message.first;
        packets[bytes++] = message.second;
        channels |= 1U << (message.status & 0x0f);
        return true;
    }

    void clear() {
        bytes = 0;
        channels = 0;
    }
};

inline size_t bleMidiPacket(uint8_t *out, uint16_t millisLow, MidiMessage message) {
    const uint8_t high = 0x80 | ((millisLow & bleMidiTimestampMask) >> 7);
    const uint8_t low = 0x80 | (millisLow & bleMidiTimestampMask & 0x7f);
    out[0] = high;
    out[1] = low;
    out[2] = message.status;
    out[3] = message.first;
    const size_t data = midiDataSize(message.status);
    if (data > 1) out[4] = message.second;
    return 3 + data;
}

// Release sustain, sostenuto and all-notes-off on one BLE MIDI channel.
inline constexpr size_t bleMidiSilenceSize = 13;

inline size_t bleMidiSilencePacket(uint8_t *out, uint8_t channel, uint16_t millisLow) {
    const uint8_t high = 0x80 | ((millisLow & bleMidiTimestampMask) >> 7);
    const uint8_t low = 0x80 | (millisLow & bleMidiTimestampMask & 0x7f);
    const uint8_t status = 0xb0 | (channel & 0x0f);
    size_t pos = 0;
    out[pos++] = high;
    out[pos++] = low;
    out[pos++] = status;
    out[pos++] = 64;
    out[pos++] = 0;
    out[pos++] = low;
    out[pos++] = status;
    out[pos++] = 66;
    out[pos++] = 0;
    out[pos++] = low;
    out[pos++] = status;
    out[pos++] = 120;
    out[pos++] = 0;
    return pos;
}
