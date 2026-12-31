// Synthesia guide-light routing for the BLE-MIDI App stream.
//
// Synthesia multiplexes two independent streams on one MIDI port (the same
// split Piano-LED-Visualizer's lib/learning_router.py uses):
//
//   guide stream   note_on velocity 1 turns a guide light on, note_off turns it off.
//                  The channel selects the hand / finger.
//   sound stream   note_on velocity > 1 starts a note, note_on velocity 0 ends it.
//
// The two streams are scheduled separately, so a guide note_off can arrive
// after the sound-on of the next occurrence of the same note. Guide traffic
// therefore drives the LEDs only and never reaches the piano, and the keys we
// start on the piano are not echoed back as a second note-on. Everything else
// passes through unchanged, so the 弹琴吧 App keeps its own protocol.
#pragma once

#include <stdint.h>
#include <string.h>

#include "ble_midi.h"

// Result of routing one App message. `fromApp` fills this; the sketch turns it
// into queue writes (USB piano, BLE notify) and light events.
struct SynthesiaRoute {
    bool toPiano = false;       // forward the message to the USB piano
    bool toLights = false;      // pass the message to the lights as an App event
    bool cueOn = false;         // turn the guide light for the message note on
    uint8_t cueGroup = 1;       // guide colour group while cueOn: 1 left, 2 right
    uint8_t cueOffCount = 0;    // guide lights to turn off (a finished chord may list several)
    uint8_t cueOffs[128]{};     // notes whose guide light should go off
};

class SynthesiaRouter {
public:
    // Synthesia releases a completed chord with note_offs a few milliseconds
    // apart. Only treat the chord as done inside this window.
    static constexpr uint32_t guideOffWindowMs = 100;
    static constexpr size_t maxNote = 128;
    static constexpr uint8_t noGuide = 0xff;

    // Synthesia's finger-based key light channels (the low nibble of the
    // status byte). 1-5 and 11 are left hand, 6-10 and 12 are right hand.
    static bool isGuideChannel(uint8_t channel) { return channel >= 1 && channel <= 12; }
    static bool isRightHand(uint8_t channel) { return (channel >= 6 && channel <= 10) || channel == 12; }

    // LightCommand code for a guide colour group (1 = left, 2 = right), as
    // PianoLights::command expects it: low nibble != 0 lights the key, a
    // non-zero high nibble selects group 2.
    static uint8_t lightCode(uint8_t group) { return group == 2 ? 0x11 : 0x01; }

    SynthesiaRouter() { reset(); }

    // App (BLE MIDI) message, `now` in milliseconds.
    SynthesiaRoute fromApp(MidiMessage message, uint32_t now);

    // Physical piano message; tracks held keys and pressed guides.
    void fromPiano(MidiMessage message);

    void reset();

    bool guideLit(uint8_t note) const { return note < maxNote && channel_[note] != noGuide; }
    uint8_t guideChannel(uint8_t note) const { return note < maxNote ? channel_[note] : noGuide; }
    bool hasGuides() const { return guideCount_ != 0; }
    unsigned guideCount() const { return guideCount_; }
    bool forwarded(uint8_t note) const { return note < maxNote && forwarded_[note]; }
    bool pianoHeld(uint8_t note) const { return note < maxNote && held_[note]; }
    bool pressedGuide(uint8_t note) const { return note < maxNote && pressed_[note]; }
    bool released(uint8_t note) const { return note < maxNote && released_[note]; }

private:
    uint8_t channel_[maxNote];      // guide channel per note, noGuide when off
    uint32_t releasedAt_[maxNote];  // time of a recent guide note_off
    bool released_[maxNote];        // note is inside the chord-release window
    bool pressed_[maxNote];         // guide the player hit while it was lit
    bool forwarded_[maxNote];       // notes this router started on the piano
    bool held_[maxNote];            // notes physically held on the piano
    unsigned guideCount_ = 0;

    void clearGuides();
    void clearHeld();
};

inline SynthesiaRoute SynthesiaRouter::fromApp(MidiMessage message, uint32_t now) {
    SynthesiaRoute route;
    const uint8_t kind = message.status & 0xf0;
    const uint8_t channel = message.status & 0x0f;
    const uint8_t note = message.first;
    const uint8_t velocity = message.second;
    if (note >= maxNote) return route;

    if (kind == 0x90) {
        if (velocity == 1) {
            // Guide light on. The channel picks the hand colour group.
            if (channel_[note] == noGuide) ++guideCount_;
            channel_[note] = channel;
            released_[note] = false;
            pressed_[note] = false;
            route.cueOn = true;
            route.cueGroup = isRightHand(channel) ? 2 : 1;
            return route;
        }
        if (velocity == 0) {
            // The sound stream ends notes with note_on velocity 0.
            if (forwarded_[note]) {
                forwarded_[note] = false;
                route.toPiano = true;
            }
            return route;
        }
        if (held_[note]) return route;  // our own key coming back from the computer
        forwarded_[note] = true;
        route.toPiano = true;
        return route;
    }

    if (kind == 0x80) {
        if (channel_[note] != noGuide) {
            // A note_off for a lit guide is light-stream traffic, never sound.
            released_[note] = true;
            releasedAt_[note] = now;
            for (unsigned n = 0; n < maxNote; ++n) {
                if (released_[n] && static_cast<uint32_t>(now - releasedAt_[n]) > guideOffWindowMs)
                    released_[n] = false;
            }
            bool allReleased = true;
            for (unsigned n = 0; n < maxNote; ++n) {
                if (channel_[n] != noGuide && !released_[n]) {
                    allReleased = false;
                    break;
                }
            }
            // The player hit this guide but not the rest of the chord, so the
            // software is not advancing: keep every light on.
            if (!allReleased && pressed_[note]) return route;
            if (allReleased) {
                for (unsigned n = 0; n < maxNote; ++n) {
                    if (channel_[n] != noGuide && n != note) route.cueOffs[route.cueOffCount++] = uint8_t(n);
                }
                clearGuides();
                route.cueOffs[route.cueOffCount++] = note;
            } else {
                channel_[note] = noGuide;
                if (guideCount_) --guideCount_;
                released_[note] = false;
                pressed_[note] = false;
                route.cueOffs[route.cueOffCount++] = note;
            }
            return route;
        }
        // No guide was lit, so this is a peer that releases with note_off.
        forwarded_[note] = false;
        route.toPiano = true;
        return route;
    }

    if (kind == 0xb0 && (message.first == 120 || message.first == 123)) {
        // All sound off / all notes off: drop guides, release what we started,
        // and let the light engine clear pending cues.
        clearGuides();
        memset(forwarded_, 0, sizeof(forwarded_));
        route.toPiano = true;
        route.toLights = true;
        return route;
    }

    // Pedals, program changes, pitch bend and the rest stay transparent.
    route.toPiano = true;
    return route;
}

inline void SynthesiaRouter::fromPiano(MidiMessage message) {
    const uint8_t kind = message.status & 0xf0;
    const uint8_t note = message.first;
    if (kind == 0xb0 && (note == 120 || note == 123)) {
        clearHeld();
        return;
    }
    if ((kind != 0x80 && kind != 0x90) || note >= maxNote) return;
    if (kind == 0x90 && message.second > 0) {
        held_[note] = true;
        if (channel_[note] != noGuide) pressed_[note] = true;
    } else {
        held_[note] = false;
    }
}

inline void SynthesiaRouter::reset() {
    clearGuides();
    clearHeld();
    memset(forwarded_, 0, sizeof(forwarded_));
}

inline void SynthesiaRouter::clearGuides() {
    memset(channel_, noGuide, sizeof(channel_));
    memset(releasedAt_, 0, sizeof(releasedAt_));
    memset(released_, 0, sizeof(released_));
    memset(pressed_, 0, sizeof(pressed_));
    guideCount_ = 0;
}

inline void SynthesiaRouter::clearHeld() {
    memset(held_, 0, sizeof(held_));
}
