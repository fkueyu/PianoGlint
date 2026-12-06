#include "../../firmware/piano_glint/src/rhythm_practice.h"

#include <cassert>

static void followsChordsAndRepeatsWithFreshKeyPresses() {
    SmfSong song{};
    song.durationMs = 700;
    song.events[0] = {100, {0xb0, 64, 127}};
    song.events[1] = {120, {0x90, 59, 90}};  // No mapped LED.
    song.events[2] = {150, {0x99, 60, 90}};  // Percussion.
    song.events[3] = {200, {0x90, 60, 80}};
    song.events[4] = {200, {0x91, 60, 70}};  // Same key on another track.
    song.events[5] = {200, {0x90, 64, 90}};
    song.events[6] = {300, {0x80, 64, 0}};
    song.events[7] = {400, {0x90, 60, 105}};
    song.events[8] = {500, {0x90, 67, 90}};
    song.eventCount = 9;

    constexpr auto low = 60 - LightSettings::firstNote;
    constexpr auto high = 64 - LightSettings::firstNote;
    FollowTimeline::Notes mapped;
    mapped.set(low).set(high).set(67 - LightSettings::firstNote);
    FollowTimeline follow;
    PlaybackWindow window;
    assert(selectPlaybackWindow(song, {100, true, 100, 180}, window));
    assert(!follow.begin(song, window, mapped, {}));
    assert(selectPlaybackWindow(song, {100, true, 200, 500}, window));
    PianoKeys heldBeforeStart;
    heldBeforeStart.feed({0x90, 64, 100});
    assert(follow.begin(song, window, mapped, heldBeforeStart));
    assert(follow.position() == 200 && follow.group().count() == 2);
    assert(follow.nextGroup().count() == 1 && follow.nextGroup().test(low));
    assert(follow.position() == 200 && follow.group().count() == 2);  // Preview does not advance.
    assert(!follow.feed({0x90, 61, 90}));  // Wrong note cannot advance.
    assert(!follow.feed({0x90, 64, 90}));  // Key held when practice opened.
    assert(!follow.feed({0x90, 60, 90}));
    assert(!follow.feed({0x90, 64, 0}));
    assert(follow.feed({0x92, 64, 80}));
    assert(follow.position() == 400 && follow.group().test(low) && follow.group().count() == 1);
    const auto loopPreview = follow.nextGroup();
    assert(loopPreview.count() == 2 && loopPreview.test(low) && loopPreview.test(high));
    assert(!follow.feed({0x91, 60, 90}));  // Still held from the first chord.
    assert(!follow.feed({0x80, 60, 0}));
    assert(!follow.feed({0xb1, 123, 0}));  // All Notes Off releases the second channel.
    assert(follow.feed({0x90, 60, 90}));
    assert(follow.position() == 200 && follow.group().test(high));  // The note at B is excluded.

    assert(selectPlaybackWindow(song, {}, window));
    assert(follow.begin(song, window, mapped, {}));
    assert(!follow.feed({0x90, 64, 90}));  // Reverse chord order is also accepted.
    assert(follow.feed({0x90, 60, 90}));
    assert(!follow.feed({0x80, 60, 0}));
    assert(follow.feed({0x90, 60, 90}));
    assert(follow.position() == 500 && follow.nextGroup().none());
    assert(follow.feed({0x90, 67, 90}));
    assert(follow.complete() && follow.position() == song.durationMs);
}

static void filtersTracksAndChannelsAndJudgesTimedNotes() {
    SmfSong song{};
    song.durationMs = 1900;
    song.events[0] = {400, {0x90, 48, 80}, 1};
    song.events[1] = {400, {0x90, 60, 80}, 2};
    song.events[2] = {800, {0x91, 64, 80}, 2};
    song.events[3] = {1200, {0x90, 60, 80}, 2};
    song.events[4] = {1400, {0x90, 67, 80}, 2};
    song.eventCount = 5;
    PlaybackWindow window;
    assert(selectPlaybackWindow(song, {100, true, 300, 1500}, window));
    FollowTimeline follow;
    FollowTimeline::Notes keys;
    keys.set();
    assert(follow.begin(song, window, keys, {}, {2, -1}));
    assert(follow.group().count() == 1 && follow.group()[60 - LightSettings::firstNote]);
    assert(follow.nextGroup()[64 - LightSettings::firstNote]);
    assert(!isBackingNote(song.events[1], {2, -1}) && isBackingNote(song.events[0], {2, -1}));
    assert(!isBackingNote({450, {0xb0, 64, 127}, 1}, {2, -1}));

    RhythmPractice rhythm;
    rhythm.begin(follow, 100);
    assert(!rhythm.feed(follow, {0x90, 48, 80}, 330));
    assert(!rhythm.feed(follow, {0x90, 48, 80}, 331));  // A held key is one error.
    assert(!rhythm.feed(follow, {0x80, 48, 0}, 332));
    assert(rhythm.feed(follow, {0x90, 60, 80}, 330));  // 70 ms early.
    assert(!rhythm.feed(follow, {0x80, 60, 0}, 360));
    assert(rhythm.advance(follow, 750));
    assert(rhythm.feed(follow, {0x90, 64, 80}, 865));  // 65 ms late.
    assert(rhythm.advance(follow, 1200));
    assert(rhythm.feed(follow, {0x90, 60, 80}, 1210));  // On time.
    assert(rhythm.advance(follow, 1490, true));       // Last group was missed.
    assert(rhythm.results.early == 1 && rhythm.results.late == 1);
    assert(rhythm.results.onTime == 1 && rhythm.results.missed == 1);
    assert(rhythm.issues.size() == 2);
    const auto &wrong = rhythm.issues.at(0);
    assert(wrong.position == 330 && wrong.pitch == 48 && wrong.kind == RhythmIssueKind::WrongPitch);
    const auto &missed = rhythm.issues.at(1);
    assert(missed.position == 1400 && missed.pitch == 67 && missed.kind == RhythmIssueKind::Missed);
    follow.restart();
    rhythm.restart(follow);
    assert(!rhythm.feed(follow, {0x90, 60, 80}, 400));  // The key remained held across the loop.
    assert(!rhythm.feed(follow, {0x90, 60, 0}, 405));
    assert(rhythm.feed(follow, {0x90, 60, 80}, 415));
    assert(rhythm.results.onTime == 2);

    assert(follow.begin(song, window, keys, {}, {-1, 1}));
    assert(follow.position() == 800 && follow.group()[64 - LightSettings::firstNote]);
}

static void reviewsOnlyMissedNotesFromAPartiallyPlayedChord() {
    SmfSong song{};
    song.durationMs = 1000;
    song.events[0] = {400, {0x90, 60, 80}};
    song.events[1] = {400, {0x90, 64, 80}};
    song.events[2] = {880, {0x90, 69, 80}};
    song.eventCount = 3;
    PlaybackWindow window;
    assert(selectPlaybackWindow(song, {}, window));
    FollowTimeline follow;
    FollowTimeline::Notes keys;
    keys.set();
    assert(follow.begin(song, window, keys, {}));
    RhythmPractice rhythm;
    rhythm.begin(follow, 100);
    assert(!rhythm.feed(follow, {0x90, 60, 80}, 200));  // Expected pitch, outside the early window.
    assert(!rhythm.feed(follow, {0x90, 60, 0}, 220));
    assert(rhythm.feed(follow, {0x90, 60, 80}, 400));
    assert(rhythm.advance(follow, 560));
    assert(rhythm.issues.size() == 1 && rhythm.issues.at(0).pitch == 64);
    assert(rhythm.issues.at(0).position == 400 && rhythm.results.missed == 1);

    for (uint32_t i = 0; i < RhythmIssueLog::capacity + 2; ++i)
        rhythm.issues.push({i, 60, RhythmIssueKind::WrongPitch});
    assert(rhythm.issues.size() == RhythmIssueLog::capacity && rhythm.issues.overflowed());
    assert(rhythm.issues.at(0).position == 2);
    assert(rhythm.issues.at(RhythmIssueLog::capacity - 1).position == RhythmIssueLog::capacity + 1);
    rhythm.begin(follow, 100);
    assert(rhythm.issues.size() == 0 && !rhythm.issues.overflowed());
    assert(rhythm.timing.size() == 0 && !rhythm.timing.overflowed());
}

static void reportsTimingAtPracticeSpeed() {
    SmfSong song{};
    song.events[0] = {400, {0x90, 60, 90}};
    song.events[1] = {400, {0x90, 64, 90}};
    song.eventCount = 2;
    song.durationMs = 1000;
    PlaybackWindow window;
    assert(selectPlaybackWindow(song, {50}, window));
    FollowTimeline follow;
    FollowTimeline::Notes mapped;
    assert(follow.begin(song, window, mapped.set(), {}));
    RhythmPractice rhythm;
    rhythm.begin(follow, 50);
    assert(!rhythm.feed(follow, {0x90, 61, 90}, 370));
    assert(rhythm.feed(follow, {0x90, 60, 90}, 370));
    assert(rhythm.feed(follow, {0x90, 64, 90}, 425));
    assert(rhythm.timing.size() == 2 && rhythm.issues.size() == 1);
    assert(rhythm.timing.at(0).position == 400 && rhythm.timing.at(0).offsetMs == -60);
    assert(rhythm.timing.at(1).pitch == 64 && rhythm.timing.at(1).offsetMs == 50);
    for (uint32_t i = 0; i < RhythmTimingLog::capacity; ++i) rhythm.timing.push({i, 0, 60});
    assert(rhythm.timing.overflowed() && rhythm.timing.at(0).position == 0);
}

static void gatesBackingAtPracticeNotesAndRestartsAtA() {
    SmfSong song{};
    song.events[0] = {90, {0xb2, 64, 91}, 0};  // Pedal before A, in a separate controller track.
    song.events[1] = {95, {0xb0, 64, 127}, 0};
    song.events[2] = {150, {0x92, 48, 70}, 1};
    song.events[3] = {200, {0x90, 60, 90}, 2};
    song.events[4] = {200, {0x92, 50, 70}, 1};
    song.events[5] = {210, {0x90, 52, 70}, 1};  // Shared channel.
    song.events[6] = {270, {0xb2, 64, 0}, 0};
    song.events[7] = {350, {0x90, 64, 90}, 2};
    song.events[8] = {380, {0x82, 50, 0}, 1};
    song.events[9] = {400, {0x92, 53, 70}, 1};
    song.eventCount = 10;
    song.durationMs = 500;
    PlaybackWindow window;
    assert(selectPlaybackWindow(song, {50, true, 100, 400}, window));
    const MidiPart part{2, -1};
    BackingPedal pedal;
    MidiMessage message;
    pedal.configure(song, window, part);
    assert(pedal.takeRestore(message) && message.status == 0xb2 && message.first == 64 && message.second == 91);
    assert(!pedal.takeRestore(message));
    assert(pedal.allows(song.events[6].message) && !pedal.allows(song.events[1].message));

    FollowTimeline follow;
    FollowTimeline::Notes mapped;
    assert(follow.begin(song, window, mapped.set(), {}, part));
    PlaybackTimeline timeline;
    timeline.begin(window, 1000);
    timeline.waitAt(follow.position());
    assert(!timeline.waiting(1199));
    assert(timeline.takeDueEvent(song, 1199) == &song.events[2]);
    assert(timeline.waiting(4400) && !timeline.takeDue(song, 4400));
    assert(!follow.feed({0x90, 61, 90}, false));
    assert(follow.feed({0x90, 60, 90}, false));
    timeline.resumeFromGate(4400, follow.position());
    assert(timeline.takeDueEvent(song, 4400) == &song.events[3]);
    assert(timeline.takeDueEvent(song, 4400) == &song.events[4]);
    assert(!timeline.takeDue(song, 4419));
    assert(timeline.takeDueEvent(song, 4420) == &song.events[5]);
    assert(timeline.takeDueEvent(song, 4540) == &song.events[6]);
    assert(timeline.waiting(4700) && !timeline.takeDue(song, 4700));
    assert(follow.feed({0x90, 64, 90}, false) && follow.complete());
    timeline.resumeFromGate(4700);
    assert(timeline.takeDueEvent(song, 4700) == &song.events[7]);
    assert(timeline.takeDueEvent(song, 4760) == &song.events[8]);
    assert(timeline.complete(4800) && !timeline.takeDue(song, 4800));

    timeline.restart(5000);
    follow.restart();
    pedal.restart();
    timeline.waitAt(follow.position());
    assert(timeline.position(5000) == 100 && pedal.takeRestore(message) && message.second == 91);
    assert(!follow.feed({0x90, 60, 90}, false));  // A held key cannot satisfy the restarted cue.
}

static void separatesLocalHandCuesWithoutRequiringTwoPressesOfOneKey() {
    SmfSong song{};
    song.events[0] = {0, {0x90, 60, 90}, 2};
    song.events[1] = {0, {0x90, 60, 90}, 1};
    song.events[2] = {0, {0x90, 64, 90}, 2};
    song.events[3] = {300, {0x91, 65, 90}, 1};
    song.eventCount = 4;
    song.durationMs = 500;
    PlaybackWindow window;
    assert(selectPlaybackWindow(song, {100, true}, window));
    FollowTimeline follow;
    FollowTimeline::Notes mapped;
    assert(follow.begin(song, window, mapped.set(), {}, {}, {1, 2}));
    const auto left = 60 - LightSettings::firstNote, right = 64 - LightSettings::firstNote;
    assert(follow.cues().all.count() == 2 && follow.cues().left.test(left) && !follow.cues().right.test(left));
    assert(follow.cues().right.test(right));
    assert(follow.nextCues().left.test(65 - LightSettings::firstNote));
    assert(!follow.feed({0x90, 60, 80}));
    assert(follow.feed({0x90, 64, 80}));
    assert(follow.nextCues().right.test(right));  // The preview wraps to A with both colors.
    assert(follow.begin(song, window, mapped, {}, {-1, 1}, {32, 33}));
    assert(follow.cues().right.test(65 - LightSettings::firstNote) && follow.cues().left.none());
}

int main() {
    separatesLocalHandCuesWithoutRequiringTwoPressesOfOneKey();
    gatesBackingAtPracticeNotesAndRestartsAtA();
    reportsTimingAtPracticeSpeed();
    reviewsOnlyMissedNotesFromAPartiallyPlayedChord();
    filtersTracksAndChannelsAndJudgesTimedNotes();
    followsChordsAndRepeatsWithFreshKeyPresses();
    SmfSong song{};
    song.durationMs = 1000;
    song.events[0] = {0, {0x90, 48, 80}};
    song.events[1] = {200, {0x90, 60, 80}};
    song.events[2] = {200, {0x90, 64, 90}};
    song.events[3] = {599, {0x80, 60, 0}};
    song.events[4] = {600, {0x90, 65, 80}};
    song.events[5] = {1000, {0x80, 65, 0}};
    song.eventCount = 6;

    PlaybackWindow window{};
    assert(!selectPlaybackWindow(song, {0, false, 0, 0}, window));
    assert(!selectPlaybackWindow(song, {100, true, 300, 450}, window));
    assert(!selectPlaybackWindow(song, {100, true, 600, 400}, window));
    assert(!selectPlaybackWindow(song, {100, true, 0, 1001}, window));
    assert(selectPlaybackWindow(song, {50, true, 200, 600}, window));

    PlaybackTimeline timeline;
    constexpr uint32_t start = 0xffffff00;
    timeline.begin(window, start, 1500);
    assert(timeline.delayRemaining(start + 1499) == 1);
    assert(timeline.position(start + 1499) == 200 && !timeline.takeDue(song, start + 1499));
    assert(timeline.takeDue(song, start + 1500)->first == 60);
    timeline.begin(window, start);
    assert(timeline.position(start + 200) == 300);
    assert(timeline.takeDue(song, start)->first == 60);
    assert(timeline.takeDue(song, start)->first == 64);
    assert(!timeline.takeDue(song, start + 797));
    assert(!timeline.complete(start + 900));  // Due events still need to be sent.
    assert(timeline.takeDue(song, start + 798)->first == 60);
    assert(!timeline.takeDue(song, start + 800));  // B belongs to the next phrase.
    assert(timeline.complete(start + 800));
    timeline.restart(1200);
    assert(timeline.position(1200) == 200);
    assert(!timeline.complete(1200));
    assert(timeline.takeDue(song, 1200)->first == 60);

    assert(selectPlaybackWindow(song, {100, true, 600, 0}, window));
    assert(window.endMs == song.durationMs);

    assert(selectPlaybackWindow(song, {}, window));
    timeline.begin(window, 0);
    for (size_t event = 0; event < song.eventCount; ++event) {
        assert(timeline.takeDue(song, 1000) == &song.events[event].message);
    }
    assert(timeline.complete(1000));  // Whole-file playback includes an event at the exact end.

    assert(selectPlaybackWindow(song, {75, false, 200, 600}, window));
    timeline.begin(window, 0);
    assert(timeline.position(0) == 0);
    assert(timeline.takeDue(song, 0)->first == 48);
    assert(!timeline.repeats());
}
