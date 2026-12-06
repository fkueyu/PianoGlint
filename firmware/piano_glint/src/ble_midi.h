// BLE-MIDI decoding: MIDI messages and light commands shared by the bridge and the lights.
#pragma once

#include <stddef.h>
#include <stdint.h>

struct MidiMessage {
    uint8_t status;
    uint8_t first;
    uint8_t second;
};

struct LightCommand {
    bool clear;
    uint8_t note;
    uint8_t code;
};

inline size_t midiDataSize(uint8_t status) {
    const uint8_t type = status >> 4;
    return type == 0xc || type == 0xd ? 1 : 2;
}

class BleMidiDecoder {
public:
    void reset() {
        inSysEx = false;
        sysExSize = 0;
    }

    template <typename Emit, typename IdentityQuery, typename Light>
    void receive(const uint8_t *bytes, size_t length, Emit emit, IdentityQuery identityQuery, Light light) {
        if (length < 2 || (bytes[0] & 0xc0) != 0x80) return;

        uint8_t runningStatus = 0;
        size_t index = 1;
        while (index < length) {
            const bool timestamp = (bytes[index] & 0x80) != 0;
            if (timestamp && ++index == length) break;

            const uint8_t next = bytes[index];
            if (inSysEx) {
                if (!timestamp || next >= 0xf0) {
                    if (timestamp && next == 0xf7) {
                        finishSysEx(light);
                        reset();
                    }
                    if (!timestamp) {
                        if (sysExSize == 0 && next == 0x50) identityQuery();
                        if (sysExSize < sizeof(sysEx)) sysEx[sysExSize++] = next;
                        else sysExSize = sizeof(sysEx) + 1;
                    }
                    ++index;
                    continue;
                }
                if (next < 0x80 || !hasData(bytes, length, index + 1, midiDataSize(next))) {
                    ++index;
                    continue;
                }
                // Some captured app packets omit the SysEx end before a full channel message.
                reset();
            }

            if (timestamp && next >= 0xf0) {
                ++index;
                if (next == 0xf0) {
                    inSysEx = true;
                    sysExSize = 0;
                }
                const size_t count = next == 0xf2 ? 2 : (next == 0xf1 || next == 0xf3 ? 1 : 0);
                if (hasData(bytes, length, index, count)) index += count;
                continue;
            }

            if (timestamp && next >= 0x80) runningStatus = bytes[index++];
            if (!runningStatus) break;

            const size_t count = midiDataSize(runningStatus);
            if (!hasData(bytes, length, index, count)) break;
            const MidiMessage message{runningStatus, bytes[index], count == 2 ? bytes[index + 1] : uint8_t{0}};
            index += count;
            emit(message);
        }
    }

private:
    bool inSysEx = false;
    uint8_t sysEx[6]{};
    size_t sysExSize = 0;

    template <typename Light>
    void finishSysEx(Light light) const {
        if (sysExSize >= 2 && sysEx[0] == 0x45 && (sysEx[1] == 0x26 || sysEx[1] == 0x28)) {
            light(LightCommand{true, 0, 0});
        } else if (sysExSize == 6 && sysEx[0] == 0x4d && sysEx[1] == 0x4f &&
                   sysEx[2] == 0x4f && sysEx[3] == 0x45) {
            const bool startup = sysEx[4] == 60 && (sysEx[5] & 0x0f) == 15;
            light(LightCommand{startup, sysEx[4], sysEx[5]});
        }
    }

    static bool hasData(const uint8_t *bytes, size_t length, size_t index, size_t count) {
        if (count > length - index) return false;
        for (size_t i = 0; i < count; ++i) {
            if (bytes[index + i] & 0x80) return false;
        }
        return true;
    }
};
