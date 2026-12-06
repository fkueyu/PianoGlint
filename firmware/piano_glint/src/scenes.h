// Pedal-triggered light scene bank model.
#pragma once

#include "ble_midi.h"
#include "light_config.h"

enum class PedalEdge : uint8_t { Press, Release };

inline bool validPracticePedal(uint8_t cc) { return cc == 0 || cc == 64 || cc == 66 || cc == 67; }

struct SceneBank {
    static constexpr size_t capacity = 4;
    LightAppearance appearance[capacity]{};
    uint8_t count = 0;
    uint8_t pedal = 0;
    PedalEdge edge = PedalEdge::Press;
};

inline int nextScene(int active, unsigned count) {
    return count ? (active + 1) % static_cast<int>(count) : -1;
}

class PedalSceneTrigger {
public:
    void configure(uint8_t control, PedalEdge triggerEdge = PedalEdge::Press, uint16_t alreadyHeld = 0) {
        pedal = control;
        edge = triggerEdge;
        held = alreadyHeld;
    }

    void reset() { held = 0; }

    bool matches(MidiMessage message) const {
        return pedal && (message.status & 0xf0) == 0xb0 && message.first == pedal;
    }

    bool feed(MidiMessage message, bool suppressed = false) {
        const uint16_t channel = 1U << (message.status & 0x0f);
        if ((message.status & 0xf0) == 0xb0 && message.first == 121) held &= ~channel;
        if (!matches(message)) return false;
        if (suppressed) {
            held &= ~channel;
            return false;
        }
        const bool wasHeld = (held & channel) != 0;
        const bool isHeld = message.second >= 64;
        if (wasHeld == isHeld) return false;
        if (isHeld) held |= channel;
        else held &= ~channel;
        return isHeld == (edge == PedalEdge::Press);
    }

private:
    uint16_t held = 0;
    uint8_t pedal = 0;
    PedalEdge edge = PedalEdge::Press;
};
