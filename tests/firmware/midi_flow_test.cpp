#include "../../firmware/piano_glint/src/midi_flow.h"

#include <assert.h>

int main() {
    constexpr MidiMessage on{0x92, 60, 90};
    constexpr MidiMessage off{0x82, 60, 25};
    constexpr MidiMessage zeroVelocity{0x92, 60, 0};
    constexpr MidiMessage pedalDown{0xb2, 64, 127};
    constexpr MidiMessage pedalUp{0xb2, 64, 0};
    constexpr MidiMessage centerPedalUp{0xb2, 66, 63};
    constexpr MidiMessage softPedal{0xb2, 67, 0};
    assert(!isMidiRelease(on) && !isMidiRelease(pedalDown) && !isMidiRelease(softPedal));
    assert(isMidiRelease(off) && isMidiRelease(zeroVelocity) && isMidiRelease(pedalUp));
    assert(isMidiRelease(centerPedalUp) && isMidiRelease({0xb2, 120, 0}) && isMidiRelease({0xb2, 123, 0}));
    assert(canQueueMidi(on, 17) && !canQueueMidi(on, 16));
    assert(canQueueMidi(off, 16) && canQueueMidi(pedalUp, 1) && !canQueueMidi(off, 0));

    uint8_t packets[64]{};
    const auto first = makeMidiSilence(0x8014, packets, 24);
    assert(first.channels == 0x14 && first.bytes == 24);
    assert(packets[0] == 0x0b && packets[1] == 0xb2 && packets[2] == 64 && packets[3] == 0);
    assert(packets[4] == 0x0b && packets[5] == 0xb2 && packets[6] == 66 && packets[7] == 0);
    assert(packets[8] == 0x0b && packets[9] == 0xb2 && packets[10] == 120 && packets[11] == 0);
    assert(packets[13] == 0xb4);
    const auto rest = makeMidiSilence(0x8014 & ~first.channels, packets, sizeof(packets));
    assert(rest.channels == 0x8000 && rest.bytes == 12 && packets[1] == 0xbf);
    assert(!makeMidiSilence(0xffff, packets, 11).channels);
    assert(makeMidiSilence(0xffff, packets, sizeof(packets)).channels == 0x1f);
}
