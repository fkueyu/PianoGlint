// Piano-roll preview data for the song library page.
#pragma once

#include "smf.h"

// PGR1 stores time, channel status and MIDI pitch. PGR2 adds the track index.
// PGR3 inserts the PPQN division and tempo/meter map before the tracked events.
// Fields are little endian. Note times are in ms, timing ticks are scaled by 64.
template <typename Write>
bool writePianoRoll(const SmfSong &song, Write write, bool withTracks = false, bool withMeasures = false) {
    withMeasures = withMeasures && song.timingAvailable && song.timingCount && song.timingCount <= UINT16_MAX;
    withTracks = withTracks || withMeasures;
    const size_t eventSize = withTracks ? 7 : 6;
    uint8_t chunk[1024] = {'P', 'G', 'R', uint8_t(withMeasures ? '3' : withTracks ? '2' : '1')};
    const auto put = [](uint8_t *destination, uint64_t value, unsigned width) {
        for (unsigned i = 0; i < width; ++i) destination[i] = static_cast<uint8_t>(value >> (8 * i));
    };
    put(chunk + 4, song.durationMs, 4);
    size_t length = 8;
    const auto reserve = [&](size_t size) {
        if (length + size <= sizeof(chunk)) return true;
        if (!write(chunk, length)) return false;
        length = 0;
        return true;
    };
    if (withMeasures) {
        put(chunk + 8, song.division, 2);
        put(chunk + 10, song.timingCount, 2);
        length = 12;
        for (size_t i = 0; i < song.timingCount; ++i) {
            const auto &point = song.timing[i];
            if (!reserve(14)) return false;
            put(chunk + length, point.tick, 8);
            put(chunk + length + 8, point.tempo, 4);
            chunk[length + 12] = point.tick == point.barStart ? point.beats : 0;
            chunk[length + 13] = point.unit;
            length += 14;
        }
    }
    for (size_t i = 0; i < song.eventCount; ++i) {
        const auto &event = song.events[i];
        const uint8_t type = event.message.status & 0xf0;
        if (type != 0x80 && type != 0x90) continue;
        if (!reserve(eventSize)) return false;
        put(chunk + length, event.atMs, 4);
        const uint8_t channel = event.message.status & 0x0f;
        chunk[length + 4] = (type == 0x90 && event.message.second ? 0x90 : 0x80) | channel;
        chunk[length + 5] = event.message.first;
        if (withTracks) chunk[length + 6] = event.track;
        length += eventSize;
    }
    return write(chunk, length);
}
