// Replays the Synthesia transcripts Piano-LED-Visualizer documented
// (tests/test_learning_router.py) against the host-side router.
#include "../../firmware/piano_glint/src/synthesia_router.h"

#include <assert.h>
#include <initializer_list>
#include <stdio.h>

namespace {

MidiMessage midi(uint8_t status, uint8_t first, uint8_t second = 0) { return {status, first, second}; }
MidiMessage guideOn(uint8_t note, uint8_t channel) { return midi(uint8_t(0x90 | channel), note, 1); }
MidiMessage soundOn(uint8_t note, uint8_t velocity, uint8_t channel = 0) {
    return midi(uint8_t(0x90 | channel), note, velocity);
}
MidiMessage soundOff(uint8_t note, uint8_t channel = 0) { return midi(uint8_t(0x90 | channel), note, 0); }
MidiMessage lightOff(uint8_t note, uint8_t channel = 0) { return midi(uint8_t(0x80 | channel), note, 0); }
MidiMessage controlChange(uint8_t control, uint8_t value, uint8_t channel = 0) {
    return midi(uint8_t(0xb0 | channel), control, value);
}

bool hasOff(const SynthesiaRoute &route, uint8_t note) {
    for (uint8_t i = 0; i < route.cueOffCount; ++i) {
        if (route.cueOffs[i] == note) return true;
    }
    return false;
}

// A guide note (velocity 1) lights a key without reaching the piano.
void guideLightSplitsFromSound() {
    SynthesiaRouter router;
    const auto lit = router.fromApp(guideOn(86, 9), 0);
    assert(lit.cueOn && lit.cueGroup == 2 && !lit.toPiano && !lit.toLights && lit.cueOffCount == 0);
    assert(router.guideLit(86) && router.guideChannel(86) == 9 && router.guideCount() == 1);

    // The player hits the key: its echo from the computer is dropped.
    router.fromPiano(soundOn(86, 52));
    assert(router.pianoHeld(86) && router.pressedGuide(86));
    assert(!router.fromApp(soundOn(86, 52), 100).toPiano);
    assert(!router.fromApp(soundOn(86, 49), 110).toPiano);

    // The sound stream ends with note_on velocity 0; a note_off for a lit
    // guide is the light stream and never reaches the piano.
    assert(!router.fromApp(soundOff(86), 120).toPiano);
    const auto off = router.fromApp(lightOff(86), 120);
    assert(!off.toPiano && !off.toLights && off.cueOffCount == 1 && off.cueOffs[0] == 86);
    assert(!router.guideLit(86) && router.guideCount() == 0);

    router.fromPiano(soundOff(86));
    assert(!router.pianoHeld(86));
    assert(!router.fromApp(soundOff(86), 140).toPiano);
    const auto stray = router.fromApp(lightOff(86), 141);
    assert(stray.toPiano && !stray.cueOn && stray.cueOffCount == 0);

    const auto next = router.fromApp(guideOn(88, 12), 150);
    assert(next.cueOn && next.cueGroup == 2 && router.guideLit(88));
}

// Watch and Listen: the sound stream plays on the piano, guides follow.
void watchAndListenNoteReachesPiano() {
    SynthesiaRouter router;
    const auto lit = router.fromApp(guideOn(55, 1), 0);
    assert(lit.cueOn && lit.cueGroup == 1);
    assert(router.fromApp(soundOn(55, 64), 10).toPiano && router.forwarded(55));
    const auto end = router.fromApp(soundOff(55), 20);
    assert(end.toPiano && !router.forwarded(55));
    const auto off = router.fromApp(lightOff(55), 30);
    assert(!off.toPiano && off.cueOffCount == 1 && off.cueOffs[0] == 55);
}

// issue #618: a late guide note_off must not cut the repeated note short.
void repeatedNoteKeepsSoundingWhenLightOffArrivesLate() {
    SynthesiaRouter router;
    router.fromApp(guideOn(86, 9), 0);
    assert(router.fromApp(soundOn(86, 64), 10).toPiano);
    assert(router.fromApp(soundOff(86), 20).toPiano);
    assert(router.fromApp(guideOn(86, 9), 30).cueOn);
    assert(router.fromApp(soundOn(86, 64), 40).toPiano);
    const auto off = router.fromApp(lightOff(86), 50);
    assert(!off.toPiano && off.cueOffCount == 1 && off.cueOffs[0] == 86);
    assert(router.forwarded(86));
}

// Watch and Listen: a melody note ends while accompaniment guides stay lit.
void subsetGuideOffTurnsOnlyThatLedOff() {
    SynthesiaRouter router;
    const uint8_t notes[]{41, 48, 53, 65, 70};
    const uint8_t channels[]{11, 11, 11, 12, 12};
    for (size_t i = 0; i < 5; ++i) {
        const auto lit = router.fromApp(guideOn(notes[i], channels[i]), 0);
        assert(lit.cueOn && lit.cueGroup == (channels[i] == 11 ? 1 : 2));
    }
    assert(router.guideCount() == 5);
    router.fromApp(soundOn(70, 49), 10);
    router.fromApp(soundOff(70), 20);
    const auto off = router.fromApp(lightOff(70), 30);
    assert(!off.toPiano && off.cueOffCount == 1 && off.cueOffs[0] == 70);
    assert(router.guideCount() == 4 && !router.guideLit(70) && router.guideLit(65) && router.guideLit(41));

    router.fromApp(soundOn(68, 49), 40);
    const auto relit = router.fromApp(guideOn(68, 12), 50);
    assert(relit.cueOn && relit.cueGroup == 2);
    assert(router.guideCount() == 5);

    for (uint8_t note : {uint8_t(41), uint8_t(48), uint8_t(53), uint8_t(65)}) {
        const auto single = router.fromApp(lightOff(note), 60);
        assert(!single.toPiano && single.cueOffCount == 1 && single.cueOffs[0] == note);
    }
    const auto last = router.fromApp(lightOff(68), 70);
    assert(!last.toPiano && last.cueOffCount == 1 && last.cueOffs[0] == 68);
    assert(router.guideCount() == 0);
}

// A chord pressed only partially keeps every light on until the software advances.
void partialChordKeepsLights() {
    SynthesiaRouter router;
    assert(router.fromApp(guideOn(55, 1), 0).cueGroup == 1);
    assert(router.fromApp(guideOn(67, 10), 0).cueGroup == 2);
    router.fromPiano(soundOn(67, 48));
    assert(!router.fromApp(soundOn(67, 48), 10).toPiano);
    assert(!router.fromApp(soundOn(67, 64, 1), 20).toPiano);
    router.fromPiano(soundOff(67));
    assert(!router.fromApp(soundOff(67), 30).toPiano);
    const auto off = router.fromApp(lightOff(67, 1), 40);
    assert(!off.toPiano && off.cueOffCount == 0);
    assert(router.guideLit(55) && router.guideLit(67) && router.guideCount() == 2);
}

// Pressing the whole chord lets the software clear both guides together.
void chordPressedCorrectlyClearsBothLights() {
    SynthesiaRouter router;
    router.fromApp(guideOn(55, 1), 0);
    router.fromApp(guideOn(67, 10), 0);
    router.fromPiano(soundOn(67, 74));
    router.fromPiano(soundOn(55, 51));
    for (const auto &message : {soundOn(67, 74), soundOn(67, 64, 1), soundOn(55, 51), soundOn(55, 64)}) {
        assert(!router.fromApp(message, 100).toPiano);
    }
    const auto partial = router.fromApp(lightOff(55), 1000);
    assert(!partial.toPiano && partial.cueOffCount == 0);
    const auto done = router.fromApp(lightOff(67), 1005);
    assert(!done.toPiano && done.cueOffCount == 2 && hasOff(done, 55) && hasOff(done, 67));
    assert(router.guideCount() == 0 && !router.guideLit(55) && !router.guideLit(67));

    // The next pair of guides is for the same notes we still hold.
    const auto again55 = router.fromApp(guideOn(55, 11), 1010);
    const auto again67 = router.fromApp(guideOn(67, 12), 1010);
    assert(again55.cueOn && again55.cueGroup == 1 && again67.cueOn && again67.cueGroup == 2);
}

// Pressing the remaining chord notes seconds later is still not a completed chord.
void chordNotesPressedSecondsApartKeepLights() {
    SynthesiaRouter router;
    router.fromApp(guideOn(55, 1), 0);
    router.fromApp(guideOn(67, 10), 0);
    router.fromPiano(soundOn(67, 48));
    router.fromPiano(soundOff(67));
    assert(router.fromApp(lightOff(67, 1), 1000).cueOffCount == 0);
    router.fromPiano(soundOn(55, 48));
    router.fromPiano(soundOff(55));
    assert(router.fromApp(lightOff(55), 3000).cueOffCount == 0);
    assert(router.guideLit(55) && router.guideLit(67));
}

// The song-open reset burst: All Notes Off drops guides and clears the lights.
void allNotesOffClearsGuides() {
    SynthesiaRouter router;
    router.fromApp(guideOn(86, 9), 0);
    const auto clear = router.fromApp(controlChange(123, 0), 10);
    assert(clear.toLights && clear.toPiano && !clear.cueOn && clear.cueOffCount == 0);
    assert(router.guideCount() == 0 && !router.guideLit(86));
    const auto soundsOff = router.fromApp(controlChange(120, 0, 5), 20);
    assert(soundsOff.toLights && router.guideCount() == 0);
}

// Software that releases with note_off and no guides still drives the piano.
void plainNoteOffReachesPianoWhenNoGuideIsLit() {
    SynthesiaRouter router;
    assert(router.fromApp(soundOn(60, 100), 0).toPiano && router.forwarded(60));
    const auto off = router.fromApp(lightOff(60), 10);
    assert(off.toPiano && off.cueOffCount == 0 && !router.forwarded(60));

    // Stray sound-stream release for a note we never started stays out.
    assert(!router.fromApp(soundOff(60), 20).toPiano);
}

// Pedals, program changes and bend pass through; the light engine only sees resets.
void otherMessagesPassThrough() {
    SynthesiaRouter router;
    const auto pedal = router.fromApp(controlChange(64, 127), 0);
    assert(pedal.toPiano && !pedal.toLights && !pedal.cueOn);
    const auto program = router.fromApp(midi(0xc0, 5), 10);
    assert(program.toPiano && !program.toLights);
    const auto bend = router.fromApp(midi(0xe0, 0, 64), 20);
    assert(bend.toPiano && !bend.toLights);
}

// The channel picks the hand group; non-hand channels fall back to group 1.
void guideChannelsMapToHands() {
    assert(!SynthesiaRouter::isGuideChannel(0) && SynthesiaRouter::isGuideChannel(1) &&
           SynthesiaRouter::isGuideChannel(12) && !SynthesiaRouter::isGuideChannel(13));
    for (uint8_t channel : {uint8_t(1), uint8_t(5), uint8_t(11)}) {
        SynthesiaRouter router;
        assert(!SynthesiaRouter::isRightHand(channel));
        assert(router.fromApp(guideOn(60, channel), 0).cueGroup == 1);
    }
    for (uint8_t channel : {uint8_t(6), uint8_t(10), uint8_t(12)}) {
        SynthesiaRouter router;
        assert(SynthesiaRouter::isRightHand(channel));
        assert(router.fromApp(guideOn(60, channel), 0).cueGroup == 2);
    }
    SynthesiaRouter router;
    assert(router.fromApp(guideOn(60, 0), 0).cueGroup == 1);

    // PianoLights::command reads the low nibble as "on" and the high nibble as
    // "group 2", so the encoded codes must decode back to the same group.
    const uint8_t left = SynthesiaRouter::lightCode(1);
    const uint8_t right = SynthesiaRouter::lightCode(2);
    assert((left & 0x0f) != 0 && (left >> 4) == 0);
    assert((right & 0x0f) != 0 && (right >> 4) != 0);
}

void resetClearsEverything() {
    SynthesiaRouter router;
    router.fromApp(guideOn(86, 9), 0);
    router.fromPiano(soundOn(72, 90));
    router.fromApp(soundOn(60, 90), 10);
    router.fromPiano(soundOn(60, 50));
    assert(router.guideLit(86) && router.forwarded(60) && router.pianoHeld(60));

    router.reset();
    assert(router.guideCount() == 0 && !router.guideLit(86) && !router.released(86) &&
           !router.pressedGuide(86) && !router.forwarded(60) && !router.pianoHeld(60));
}

}  // namespace

int main() {
    guideLightSplitsFromSound();
    watchAndListenNoteReachesPiano();
    repeatedNoteKeepsSoundingWhenLightOffArrivesLate();
    subsetGuideOffTurnsOnlyThatLedOff();
    partialChordKeepsLights();
    chordPressedCorrectlyClearsBothLights();
    chordNotesPressedSecondsApartKeepLights();
    allNotesOffClearsGuides();
    plainNoteOffReachesPianoWhenNoGuideIsLit();
    otherMessagesPassThrough();
    guideChannelsMapToHands();
    resetClearsEverything();
    puts("Synthesia router checks passed");
    return 0;
}
