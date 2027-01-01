// Host regression tests for USB-MIDI batching and BLE-MIDI packet encoding
// extracted from the firmware main loop into src/midi_bridge.h.
#include "../../firmware/piano_glint/src/midi_bridge.h"
#include "../../firmware/piano_glint/src/midi_flow.h"

#include <cassert>
#include <cstdio>
#include <cstring>

static void usbBatchPacksFourBytesPerMessage() {
    UsbMidiBatch batch;
    assert(batch.append({0x90, 60, 100}));
    assert(batch.append({0x80, 60, 0}));
    assert(batch.append({0xb0, 64, 127}));
    assert(batch.bytes == 12);
    assert(batch.channels == 0x0001);
    const uint8_t expected[]{0x09, 0x90, 60, 100, 0x08, 0x80, 60, 0, 0x0b, 0xb0, 64, 127};
    assert(std::memcmp(batch.packets, expected, sizeof(expected)) == 0);

    assert(batch.append({0x93, 64, 80}));
    assert(batch.channels == 0x0009);
}

static void usbBatchRespectsCapacity() {
    UsbMidiBatch batch;
    for (int i = 0; i < 15; ++i) assert(batch.append({0x90, static_cast<uint8_t>(i), 100}));
    assert(!batch.full());
    assert(batch.append({0x90, 15, 100}));
    assert(batch.full());
    assert(batch.bytes == 64);
    assert(!batch.append({0x90, 99, 100}));
    assert(batch.bytes == 64);
    batch.clear();
    assert(batch.bytes == 0 && batch.channels == 0 && !batch.full());
}

static void blePacketsCarryTimestampAndChannel() {
    uint8_t packet[5]{};
    // 13-bit millis wrap: 0x1fff -> high=0xff, low=0xff; 0x2000 wraps to 0.
    assert(bleMidiPacket(packet, 0x1fff, {0x92, 64, 100}) == 5);
    const uint8_t expected[]{0xbf, 0xff, 0x92, 64, 100};
    assert(std::memcmp(packet, expected, sizeof(expected)) == 0);
    assert(bleMidiPacket(packet, 0x2000, {0xc3, 2, 0}) == 4);
    assert(packet[0] == 0x80 && packet[1] == 0x80 && packet[2] == 0xc3 && packet[3] == 2);
}

static void bleSilenceReleasesPedalsAndAllNotes() {
    uint8_t clear[bleMidiSilenceSize]{};
    assert(bleMidiSilencePacket(clear, 3, 0x1fff) == bleMidiSilenceSize);
    const uint8_t expected[]{0xbf, 0xff, 0xb3, 64, 0, 0xff, 0xb3, 66, 0, 0xff, 0xb3, 120, 0};
    assert(std::memcmp(clear, expected, sizeof(expected)) == 0);
}

static void usbSilenceKeepsChannelMask() {
    uint8_t packets[usbMidiBatchCapacity]{};
    const auto batch = makeMidiSilence(0x0009, packets, sizeof(packets));
    assert(batch.channels == 0x0009);
    assert(batch.bytes == 24);
    assert(packets[1] == 0xb0 && packets[13] == 0xb3);
}

int main() {
    usbBatchPacksFourBytesPerMessage();
    usbBatchRespectsCapacity();
    blePacketsCarryTimestampAndChannel();
    bleSilenceReleasesPedalsAndAllNotes();
    usbSilenceKeepsChannelMask();
    std::puts("midi_bridge_test: OK");
    return 0;
}
