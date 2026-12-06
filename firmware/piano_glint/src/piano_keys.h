// Physical piano key state derived from USB MIDI note on/off.
#pragma once

#include "ble_midi.h"
#include "light_config.h"

// The caller synchronizes MIDI writes and HTTP snapshots.
struct PianoKeys {
    uint32_t sequence = 0;
    uint8_t latest = 0;
    uint16_t held[LightSettings::noteCount]{};
    uint16_t pedals[4]{};

    uint16_t heldPedal(uint8_t cc) const { return cc >= 64 && cc <= 67 ? pedals[cc - 64] : 0; }

    void feed(MidiMessage message) {
        const uint8_t kind = message.status & 0xf0;
        const uint16_t channel = uint16_t(1u << (message.status & 0x0f));
        if (kind == 0xb0 && message.first >= 64 && message.first <= 67) {
            auto &pedal = pedals[message.first - 64];
            if (message.second >= 64) pedal |= channel;
            else pedal &= ~channel;
        } else if (kind == 0xb0 && message.first == 121) {
            for (auto &pedal : pedals) pedal &= ~channel;
        } else if (kind == 0xb0 && (message.first == 120 || message.first == 123)) {
            for (auto &key : held) key &= ~channel;
        } else if ((kind == 0x80 || kind == 0x90) &&
                   message.first >= LightSettings::firstNote && message.first <= LightSettings::lastNote) {
            auto &key = held[message.first - LightSettings::firstNote];
            if (kind == 0x90 && message.second) {
                key |= channel;
                latest = message.first;
                ++sequence;
            } else {
                key &= ~channel;
            }
        }
    }

    void clearHeld() {
        for (auto &key : held) key = 0;
        for (auto &pedal : pedals) pedal = 0;
    }
};
