#include "../../firmware/piano_glint/src/practice_metronome.h"
#include "../../firmware/piano_glint/src/smf.h"
#include "../../firmware/piano_glint/src/piano_roll.h"

#include <algorithm>
#include <cassert>
#include <memory>
#include <vector>

using Bytes = std::vector<uint8_t>;

static void append16(Bytes &bytes, unsigned value) {
    bytes.push_back(static_cast<uint8_t>(value >> 8));
    bytes.push_back(static_cast<uint8_t>(value));
}

static void append32(Bytes &bytes, unsigned value) {
    append16(bytes, value >> 16);
    append16(bytes, value);
}

static Bytes midi(unsigned format, unsigned division, const std::vector<Bytes> &tracks) {
    Bytes bytes{'M', 'T', 'h', 'd', 0, 0, 0, 6};
    append16(bytes, format);
    append16(bytes, static_cast<unsigned>(tracks.size()));
    append16(bytes, division);
    for (const auto &track : tracks) {
        bytes.insert(bytes.end(), {'M', 'T', 'r', 'k'});
        append32(bytes, static_cast<unsigned>(track.size()));
        bytes.insert(bytes.end(), track.begin(), track.end());
    }
    return bytes;
}

static SmfReader reader(Bytes &bytes) {
    return {&bytes, bytes.size(), [](void *context, size_t offset, uint8_t *dst, size_t count) {
        const auto &src = *static_cast<const Bytes *>(context);
        if (offset > src.size() || count > src.size() - offset) return false;
        std::copy_n(src.data() + offset, count, dst);
        return true;
    }};
}

static void event(const SmfSong &song, size_t index, uint32_t ms, uint8_t status, uint8_t first, uint8_t second) {
    assert(index < song.eventCount);
    const auto &item = song.events[index];
    assert(item.atMs == ms && item.message.status == status && item.message.first == first &&
           item.message.second == second);
}

static void decodesFormatZeroRunningStatusAndSkipsMetadata() {
    auto bytes = midi(0, 480, {{
        0, 0xc2, 42,
        0, 43, // Running status with a one-data-byte message.
        0, 0x92, 61, 99,
        0x83, 0x60, 61, 0, // 480 ticks with a Note On velocity-zero release.
        0, 0xff, 1, 4, 't', 'e', 's', 't',
        0, 0xf0, 3, 0x7d, 0, 0xf7,
        0, 0xf7, 1, 0xf8,
        0, 0xb2, 64, 127,
        0x81, 0x70, 0xff, 0x2f, 0 // 240 ticks of closing silence.
    }});
    const auto song = std::make_unique<SmfSong>();
    assert(decodeSmf(reader(bytes), *song) == SmfError::None);
    assert(validateSmf(reader(bytes)) == SmfError::None);
    assert(song->eventCount == 5 && song->durationMs == 750);
    event(*song, 0, 0, 0xc2, 42, 0);
    event(*song, 1, 0, 0xc2, 43, 0);
    event(*song, 2, 0, 0x92, 61, 99);
    event(*song, 3, 500, 0x92, 61, 0);
    event(*song, 4, 500, 0xb2, 64, 127);
}

static void mergesFormatOneAndConductorTempo() {
    auto bytes = midi(1, 480, {
        {0, 0xff, 0x51, 3, 0x07, 0xa1, 0x20,
         0x81, 0x70, 0xff, 0x51, 3, 0x0f, 0x42, 0x40,
         0x85, 0x50, 0xff, 0x2f, 0},
        {0, 0x90, 60, 70,
         0x81, 0x70, 64, 72,
         0x81, 0x70, 0x80, 60, 0,
         0, 64, 0,
         0, 0xff, 0x2f, 0},
        {0x81, 0x70, 0xb1, 64, 127,
         0, 0xc1, 8,
         0x81, 0x70, 0xe1, 10, 66,
         0, 0xff, 0x2f, 0}
    });
    const auto song = std::make_unique<SmfSong>();
    assert(decodeSmf(reader(bytes), *song) == SmfError::None);
    assert(song->eventCount == 7 && song->durationMs == 1750);
    event(*song, 0, 0, 0x90, 60, 70);
    event(*song, 1, 250, 0x90, 64, 72);
    event(*song, 2, 250, 0xb1, 64, 127);
    event(*song, 3, 250, 0xc1, 8, 0);
    event(*song, 4, 750, 0x80, 60, 0);
    event(*song, 5, 750, 0x80, 64, 0);
    event(*song, 6, 750, 0xe1, 10, 66);
}

static void retainsFractionalTimeAcrossTempoChanges() {
    auto bytes = midi(1, 3, {
        {1, 0xff, 0x51, 3, 0x07, 0xa1, 0x20,
         1, 0xff, 0x51, 3, 0x07, 0xa1, 0x20,
         1, 0xff, 0x2f, 0},
        {3, 0x90, 60, 70, 0, 0xff, 0x2f, 0}
    });
    const auto song = std::make_unique<SmfSong>();
    assert(decodeSmf(reader(bytes), *song) == SmfError::None);
    event(*song, 0, 500, 0x90, 60, 70);
}

static void streamsOnlyNoteEventsAtDecodedSongTimes() {
    auto bytes = midi(1, 480, {
        {0x81, 0x70, 0xff, 0x51, 3, 0x0f, 0x42, 0x40,
         0x83, 0x60, 0xff, 0x2f, 0},
        {0, 0x91, 60, 80, 0x81, 0x70, 0xb1, 64, 127,
         0x81, 0x70, 0x91, 60, 0, 0, 0x92, 67, 80,
         0x81, 0x70, 0x82, 67, 42, 0, 0xff, 0x2f, 0}
    });
    const auto song = std::make_unique<SmfSong>();
    assert(decodeSmf(reader(bytes), *song) == SmfError::None);
    Bytes wire;
    assert(writePianoRoll(*song, [&](const uint8_t *data, size_t length) {
        wire.insert(wire.end(), data, data + length);
        return true;
    }));
    assert((wire == Bytes{'P', 'G', 'R', '1', 0xe2, 0x04, 0, 0, // 1,250 ms
                         0, 0, 0, 0, 0x91, 60,
                         0xee, 0x02, 0, 0, 0x81, 60, // 750 ms, zero-velocity release
                         0xee, 0x02, 0, 0, 0x92, 67,
                         0xe2, 0x04, 0, 0, 0x82, 67}));
    assert(!writePianoRoll(*song, [](const uint8_t *, size_t) { return false; }));
    wire.clear();
    assert(writePianoRoll(*song, [&](const uint8_t *data, size_t length) {
        wire.insert(wire.end(), data, data + length);
        return true;
    }, true));
    assert((wire == Bytes{'P', 'G', 'R', '2', 0xe2, 0x04, 0, 0,
                         0, 0, 0, 0, 0x91, 60, 1,
                         0xee, 0x02, 0, 0, 0x81, 60, 1,
                         0xee, 0x02, 0, 0, 0x92, 67, 1,
                         0xe2, 0x04, 0, 0, 0x82, 67, 1}));
    const Bytes tracked = wire;
    wire.clear();
    assert(writePianoRoll(*song, [&](const uint8_t *data, size_t length) {
        wire.insert(wire.end(), data, data + length);
        return true;
    }, true, true));
    Bytes expected{'P', 'G', 'R', '3', 0xe2, 0x04, 0, 0, 0xe0, 0x01, 2, 0,
                   0, 0, 0, 0, 0, 0, 0, 0, 0x20, 0xa1, 7, 0, 4, 4,
                   0x00, 0x3c, 0, 0, 0, 0, 0, 0, 0x40, 0x42, 0x0f, 0, 0, 4};
    expected.insert(expected.end(), tracked.begin() + 8, tracked.end());
    assert(wire == expected);
}

static void schedulesCountInAndClicksFromTempoAndMeter() {
    auto bytes = midi(0, 480, {
        {0, 0xff, 0x58, 4, 3, 2, 24, 8,
         0, 0x90, 60, 80,
         0x87, 0x40, 0xff, 0x51, 3, 0x03, 0xd0, 0x90,
         0x83, 0x60, 0xff, 0x58, 4, 6, 3, 24, 8,
         0x8f, 0x00, 0x80, 60, 0, 0, 0xff, 0x2f, 0}
    });
    const auto song = std::make_unique<SmfSong>();
    assert(decodeSmf(reader(bytes), *song) == SmfError::None);
    assert(song->timingCount == 3 && song->durationMs == 2250);
    assert(song->timing[0].beats == 3 && song->timing[1].tempo == 250000);
    assert(song->timing[2].beats == 6 && song->timing[2].unit == 8);

    PlaybackWindow full;
    assert(selectPlaybackWindow(*song, {}, full));
    PracticeMetronome beat;
    beat.configure(*song, full, CountIn::Off, true);
    assert(beat.restart(10000, true) == 350);
    auto clicks = beat.upcoming(10000);
    assert(clicks.count == 4);
    assert(clicks.beats[0].at == 10350 && clicks.beats[0].accent);
    assert(clicks.beats[1].at == 10850 && !clicks.beats[1].accent);
    assert(clicks.beats[2].at == 11350 && !clicks.beats[2].accent);
    assert(clicks.beats[3].at == 11600 && clicks.beats[3].accent);

    full.options.speedPercent = 50;
    beat.configure(*song, full, CountIn::Once, false);
    assert(beat.restart(10000, true) == 3350);
    clicks = beat.upcoming(11200);
    assert(clicks.count == 2 && clicks.beats[0].at == 11350 && clicks.beats[1].at == 12350);
    assert(beat.restart(20000, false) == 0 && !beat.audible(20000));

    PlaybackWindow section;
    assert(selectPlaybackWindow(*song, {100, true, 1250, 0}, section));
    beat.configure(*song, section, CountIn::EveryLoop, true);
    assert(beat.restart(30000, true) == 1100);
    clicks = beat.upcoming(30000);
    assert(clicks.count > 6 && clicks.beats[0].at == 30350 && clicks.beats[0].accent);
    for (unsigned i = 1; i < 6; ++i) {
        assert(clicks.beats[i].at == 30350 + i * 125 && !clicks.beats[i].accent);
    }
    assert(clicks.beats[6].at == 31100 && clicks.beats[6].accent);
    const auto oldCycle = clicks.cycle;
    assert(beat.restart(32000, false) == 1100 && beat.upcoming(32000).cycle != oldCycle);

    section.options.startMs = 1300;  // Loop begins between the first and second eighth notes.
    beat.configure(*song, section, CountIn::Off, true);
    assert(beat.restart(40000, true) == 350);
    clicks = beat.upcoming(40000);
    assert(clicks.count && clicks.beats[0].at == 40425 && !clicks.beats[0].accent);
}

static void reportsTheBeatPhaseForTheStrip() {
    auto bytes = midi(0, 480, {
        {0, 0xff, 0x58, 4, 3, 2, 24, 8,
         0, 0x90, 60, 80,
         0x87, 0x40, 0xff, 0x51, 3, 0x03, 0xd0, 0x90,
         0x83, 0x60, 0xff, 0x58, 4, 6, 3, 24, 8,
         0x8f, 0x00, 0x80, 60, 0, 0, 0xff, 0x2f, 0}
    });
    const auto song = std::make_unique<SmfSong>();
    assert(decodeSmf(reader(bytes), *song) == SmfError::None);
    PlaybackWindow full;
    assert(selectPlaybackWindow(*song, {}, full));
    PracticeMetronome beat;
    beat.configure(*song, full, CountIn::Off, true);
    assert(beat.restart(10000, true) == 350);
    auto phase = beat.phase(10000);
    assert(!phase.running);
    phase = beat.phase(10350);
    assert(phase.running && phase.hasBeat && phase.accent && phase.sinceMs == 0 && !phase.countIn);
    phase = beat.phase(10850);
    assert(phase.hasBeat && !phase.accent && phase.sinceMs == 0);
    phase = beat.phase(10900);
    assert(phase.hasBeat && !phase.accent && phase.sinceMs == 50);

    full.options.speedPercent = 50;
    beat.configure(*song, full, CountIn::Once, false);
    assert(beat.restart(20000, true) == 3350);
    phase = beat.phase(20100);
    assert(phase.running && phase.countIn && !phase.hasBeat && phase.intro == 3);
    phase = beat.phase(20350);
    assert(phase.countIn && phase.hasBeat && phase.index == 0 && phase.accent && phase.sinceMs == 0);
    phase = beat.phase(20450);
    assert(phase.countIn && phase.index == 0 && phase.accent && phase.sinceMs == 100);
    phase = beat.phase(21450);
    assert(phase.countIn && phase.index == 1 && !phase.accent && phase.sinceMs == 100);
    phase = beat.phase(23350);
    assert(phase.running && !phase.countIn && phase.hasBeat && phase.accent && phase.sinceMs == 0);
}

static void keepsBeatPhaseAcrossAChangeBetweenBeats() {
    auto bytes = midi(0, 480, {
        {0, 0x90, 60, 80,
         0x81, 0x70, 0xff, 0x51, 3, 0x03, 0xd0, 0x90,
         0x81, 0x70, 0x80, 60, 0,
         0x83, 0x60, 0xff, 0x2f, 0}
    });
    const auto song = std::make_unique<SmfSong>();
    assert(decodeSmf(reader(bytes), *song) == SmfError::None && song->durationMs == 625);
    assert(song->timing[0].beats == 4 && song->timing[0].unit == 4);
    PlaybackWindow window;
    assert(selectPlaybackWindow(*song, {}, window));
    PracticeMetronome beat;
    beat.configure(*song, window, CountIn::Off, true);
    assert(beat.restart(0, true) == 350);
    const auto clicks = beat.upcoming(0);
    assert(clicks.count == 2);
    assert(clicks.beats[0].at == 350 && clicks.beats[0].accent);
    assert(clicks.beats[1].at == 725 && !clicks.beats[1].accent);
}

static void rejectsMalformedBoundsAndUnsupportedFormats() {
    const auto song = std::make_unique<SmfSong>();
    const auto check = [&](Bytes bytes, SmfError error) {
        song->eventCount = 1;
        song->durationMs = 1;
        assert(decodeSmf(reader(bytes), *song) == error);
        assert(validateSmf(reader(bytes)) == error);
        assert(song->eventCount == 0 && song->durationMs == 0);
    };
    const Bytes end{0, 0xff, 0x2f, 0};
    auto truncated = midi(0, 480, {end});
    truncated.pop_back();
    check(truncated, SmfError::Malformed);
    check(midi(0, 480, {{0, 0x90, 60, 90}}), SmfError::Malformed); // Missing EOT.
    check(midi(0, 480, {{0, 0xff, 0x2f, 0, 0}}), SmfError::Malformed); // Bytes after EOT.
    check(midi(0, 480, {{0, 0x90, 60, 90, 0, 0xff, 1, 0, 0, 60, 0}}), SmfError::Malformed);
    check(midi(0, 480, {{0, 0x90, 60, 90, 0, 0xf0, 2, 1, 0xf7, 0, 60, 0}}), SmfError::Malformed);
    check(midi(0, 480, {{0, 0xf0, 0x81, 0, 0, 0xff, 0x2f, 0}}), SmfError::Malformed);
    check(midi(0, 480, {{0x80, 0x80, 0x80, 0x80, 0, 0xff, 0x2f, 0}}), SmfError::Malformed);
    check(midi(0, 480, {{0, 0xff, 0x51, 3, 0, 0, 0, 0, 0xff, 0x2f, 0}}), SmfError::Malformed);
    check(midi(1, 480, {{0, 0x90, 60, 90, 0, 0xff, 0x2f, 0}, {0, 60, 0, 0, 0xff, 0x2f, 0}}),
          SmfError::Malformed);
    check(midi(0, 480, {end, end}), SmfError::Malformed);
    check(midi(2, 480, {end}), SmfError::Unsupported);
    check(midi(0, 0xe728, {end}), SmfError::Unsupported);
    check(midi(1, 480, std::vector<Bytes>(33, end)), SmfError::TooManyTracks);
    check(midi(0, 480, {{0xff, 0xff, 0xff, 0x7f, 0xff, 0x2f, 0}}), SmfError::TooLong);
    check(Bytes(smfMaxFileSize + 1), SmfError::TooLarge);

    Bytes dense{0, 0x90, 60, 1};
    for (size_t i = 1; i < SmfSong::maxEvents; ++i) dense.insert(dense.end(), {0, 60, 0});
    auto atLimit = dense;
    atLimit.insert(atLimit.end(), end.begin(), end.end());
    auto denseMidi = midi(0, 480, {atLimit});
    assert(decodeSmf(reader(denseMidi), *song) == SmfError::None && song->eventCount == SmfSong::maxEvents);
    dense.insert(dense.end(), {0, 60, 0});
    dense.insert(dense.end(), end.begin(), end.end());
    check(midi(0, 480, {dense}), SmfError::TooManyEvents);
}

static void readsThroughExtendedHeadersAndUnknownChunks() {
    auto bytes = midi(0, 480, {{0, 0xff, 0x2f, 0}});
    bytes[7] = 8;
    bytes.insert(bytes.begin() + 14, {0x12, 0x34, 'J', 'U', 'N', 'K', 0, 0, 0, 2, 0x70, 0x71});
    assert(validateSmf(reader(bytes)) == SmfError::None);
    auto failedRead = reader(bytes);
    failedRead.read = [](void *, size_t, uint8_t *, size_t) { return false; };
    assert(validateSmf(failedRead) == SmfError::ReadFailed);
}

int main() {
    decodesFormatZeroRunningStatusAndSkipsMetadata();
    mergesFormatOneAndConductorTempo();
    retainsFractionalTimeAcrossTempoChanges();
    streamsOnlyNoteEventsAtDecodedSongTimes();
    schedulesCountInAndClicksFromTempoAndMeter();
    reportsTheBeatPhaseForTheStrip();
    keepsBeatPhaseAcrossAChangeBetweenBeats();
    rejectsMalformedBoundsAndUnsupportedFormats();
    readsThroughExtendedHeadersAndUnknownChunks();
}
