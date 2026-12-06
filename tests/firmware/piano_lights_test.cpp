#include "../../firmware/piano_glint/src/ble_midi.h"
#include "../../firmware/piano_glint/src/piano_lights.h"
#include "../../firmware/piano_glint/src/piano_keys.h"

#include <algorithm>
#include <assert.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <set>

#ifndef PIANOGLINT_TEST_FIXTURES
#define PIANOGLINT_TEST_FIXTURES "tests/firmware/fixtures"
#endif

static constexpr LightRgb off{}, blue{0, 0, 32}, amber{32, 12, 0}, red{32, 0, 0};

static void followsAppCuesAndKeepsMidiSeparate() {
    PianoLights lights;
    LightSettings config;
    config.freeplay = true;
    lights.configure(config, 0);
    LightRgb pixels[LightSettings::maxPixels]{};
    BleMidiDecoder decoder;
    std::vector<LightCommand> commands;
    unsigned forwarded = 0;
    uint32_t now = 0;
    const auto receive = [&](const std::vector<uint8_t> &packet) {
        decoder.receive(packet.data(), packet.size(), [&](MidiMessage message) {
            ++forwarded;
            lights.appMidi(message, now);
        }, [] {}, [&](LightCommand command) {
            commands.push_back(command);
            lights.command(command, now);
        });
    };

    assert(lights.position(21) == 2 && lights.position(60) == 79 && lights.position(108) == 173);
    receive({0x80, 0x80, 0x90, 60, 0x7f});
    assert(lights.renderFrame(pixels, 0) && pixels[79] == blue);

    // The captured guide frame is split across BLE writes and never sent as music.
    now = 20;
    receive({0x80, 0x80, 0xf0, 0x4d, 0x4f, 0x4f, 0x45});
    receive({0x80, 62, 0x11, 0x80, 0xf7});
    assert(forwarded == 1 && commands.size() == 1);
    assert(lights.renderFrame(pixels, 20) && pixels[83] == amber && pixels[79] == off);
    assert(lights.hasCues() && lights.busy(20));
    lights.pianoMidi({0x90, 62, 80}, 30);
    lights.pianoMidi({0x90, 64, 80}, 35);
    assert(lights.renderFrame(pixels, 40) && pixels[83] == amber && pixels[87] == red);
    lights.pianoMidi({0x80, 64, 0}, 50);
    // Wrong-note feedback ends on the next frame after release.
    assert(lights.renderFrame(pixels, 60) && pixels[87] == off);
    lights.pianoMidi({0x90, 64, 80}, 230);
    assert(lights.renderFrame(pixels, 230) && pixels[87] == red);
    lights.pianoMidi({0x90, 64, 80}, 5220);
    assert(lights.renderFrame(pixels, 5230) && pixels[87] == off);
    lights.pianoMidi({0x90, 65, 100}, 5240);
    lights.pianoDisconnected();
    assert(lights.renderFrame(pixels, 5250) && pixels[89] == off && pixels[83] == off);

    now = 5270;
    receive({0x80, 0x80, 0xf0, 0x4d, 0x4f, 0x4f, 0x45, 62, 0x10, 0x80, 0xf7});
    assert(lights.renderFrame(pixels, now) && pixels[83] == off && pixels[79] == off);
    lights.pianoMidi({0x90, 60, 100}, 5290);
    assert(lights.renderFrame(pixels, 5290) && pixels[79] == blue);
    lights.pianoMidi({0x90, 60, 0}, 5310);
    assert(lights.renderFrame(pixels, 5310) && pixels[79] == off);
    now = 5330;
    receive({0x80, 0x80, 0xf0, 0x45, 0x26, 0, 0x80, 0xf7, 0x80, 0x90, 60, 0x7f});
    assert(forwarded == 2 && lights.renderFrame(pixels, now) && pixels[79] == blue);
    now = 5350;
    receive({0x80, 0x80, 0xf0, 0x4d, 0x4f, 0x4f, 0x45, 60, 15, 0x80, 0xf7});
    assert(lights.renderFrame(pixels, now) && pixels[79] == off);
}

static void blanksRepeatedAppCues() {
    PianoLights lights;
    LightSettings config;
    lights.configure(config, 0);
    LightRgb pixels[LightSettings::maxPixels]{};

    lights.command({false, 60, 1}, 0, 0);
    assert(lights.renderFrame(pixels, 0) && pixels[79] == blue);

    // A repeated cue-on must leave a dark frame before it lights again.
    lights.command({false, 60, 1}, 20, 20);
    assert(lights.renderFrame(pixels, 20) && pixels[79] == off);
    assert(lights.renderFrame(pixels, 50) && pixels[79] == blue);

    // Off and on can arrive in the same BLE batch; the gap must still apply.
    lights.command({false, 60, 0}, 60, 60);
    lights.command({false, 60, 1}, 60, 60);
    assert(lights.renderFrame(pixels, 70) && pixels[79] == off);
    assert(lights.renderFrame(pixels, 90) && pixels[79] == blue);
}

static void matchesAppCueVelocityWithoutLeakingItAcrossNotesOrSessions() {
    PianoLights lights;
    LightSettings config;
    config.color_mode = LightColorMode::VelocityRainbow;
    config.follow.mode = FollowLightMode::Inherit;
    lights.configure(config, 0);
    LightRgb pixels[LightSettings::maxPixels]{};

    const auto colorAt = [&](uint8_t velocity) {
        PianoLights reference;
        LightRgb frame[LightSettings::maxPixels]{};
        reference.configure(config, 0);
        reference.appMidi({0x90, 60, velocity}, 0);
        assert(reference.renderFrame(frame, 0));
        return frame[79];
    };
    const auto soft = colorAt(30), strong = colorAt(110), waiting = colorAt(64);
    assert(soft != strong && soft != waiting && strong != waiting);

    // Delayed rendering must still use the original reception times across BLE writes.
    lights.appCueMidi({0x9e, 60, 30}, 100, 10);
    lights.command({false, 60, 1}, 100, 28);
    assert(lights.renderFrame(pixels, 100) && pixels[79] == soft);
    lights.command({false, 60, 1}, 120, 30);
    assert(lights.renderFrame(pixels, 120) && pixels[79] == soft);
    lights.command({false, 60, 0x10}, 140, 50);
    lights.command({false, 60, 0x11}, 140, 51);
    assert(lights.renderFrame(pixels, 140) && pixels[79] == waiting);
    lights.appCueMidi({0x9e, 60, 110}, 160, 55);
    assert(lights.renderFrame(pixels, 160) && pixels[79] == strong);

    lights.pianoMidi({0x90, 64, 110}, 180);
    assert(lights.renderFrame(pixels, 180) && pixels[87] == red);
    lights.appCueMidi({0x9e, 65, 110}, 180, 60);
    lights.command({true, 0, 0}, 180, 61);
    lights.command({false, 65, 1}, 200, 62);
    assert(lights.renderFrame(pixels, 200) && pixels[79] == off && pixels[87] == off && pixels[89] == waiting);
    lights.endPracticeCues();
    lights.appMidi({0x90, 60, 110}, 220);
    assert(lights.renderFrame(pixels, 220) && pixels[79] == strong && pixels[89] == off);

    lights.appCueMidi({0x9e, 60, 30}, 240, 100);
    lights.command({false, 60, 1}, 260, 130);
    assert(lights.renderFrame(pixels, 260) && pixels[79] == waiting);
}

static void rendersUpcomingPracticeNotesBelowCurrentAndWrongCues() {
    PianoLights lights;
    LightSettings config;
    config.follow.mode = FollowLightMode::Custom;
    config.follow.brightness = 32;
    config.follow.color_a = {0, 255, 0};
    config.note_map[61 - PianoLights::firstNote] = 79;  // Shares the current cue's pixel.
    lights.configure(config, 0);
    LightRgb pixels[LightSettings::maxPixels]{};
    const LightRgb green{0, 32, 0}, dimGreen{0, 10, 0};
    std::bitset<LightSettings::noteCount> next;
    next.set(60 - PianoLights::firstNote).set(61 - PianoLights::firstNote).set(64 - PianoLights::firstNote);

    lights.command({false, 60, 1}, 0);
    lights.setUpcomingCues(next);
    assert(lights.renderFrame(pixels, 0) && pixels[79] == green && pixels[87] == dimGreen);
    lights.pianoMidi({0x90, 64, 90}, 20);
    assert(lights.renderFrame(pixels, 20) && pixels[79] == green && pixels[87] == red);
    lights.endPracticeCues();
    lights.command({false, 62, 1}, 40);
    assert(lights.renderFrame(pixels, 40) && pixels[79] == off && pixels[83] == green && pixels[87] == off);
    lights.setUpcomingCues(next);
    lights.pianoDisconnected();
    assert(lights.renderFrame(pixels, 60) && pixels[79] == off && pixels[83] == off && pixels[87] == off);

    config.background = {0, 0, 255};
    config.background_enabled = true;
    config.adjacent = 2;
    config.adjacent_level = 100;
    config.note_map[64 - PianoLights::firstNote] = 80;  // A current cue's neighboring LED.
    lights.configure(config, 80);
    lights.command({false, 60, 1}, 80);
    lights.setUpcomingCues(next, {}, {}, 15);
    const LightRgb dimmerGreen{0, 5, 0};
    assert(lights.renderFrame(pixels, 80) && pixels[79] == green && pixels[80] == dimmerGreen);
    lights.pianoMidi({0x90, 64, 90}, 100);
    assert(lights.renderFrame(pixels, 100) && pixels[80] == red);
}

static void drawsCountInSweepAndBeatPulse() {
    PianoLights lights;
    LightSettings config;
    config.count = 24;
    config.brightness = 200;
    config.light_mode = LightMode::Disabled;
    lights.configure(config, 0, false);
    LightRgb pixels[LightSettings::maxPixels]{};
    LightBeat beat;
    beat.countIn = true;
    beat.index = 1;
    beat.total = 3;
    lights.setBeat(beat);
    assert(lights.renderFrame(pixels, 0));
    const LightRgb dim{36, 36, 36};
    for (unsigned i = 0; i < 8; ++i) assert(pixels[i] == dim && pixels[23 - i] == dim);
    assert(pixels[8] == LightRgb{} && pixels[23 - 8] == LightRgb{});
    beat = {};
    beat.pulse = 50;
    beat.accent = true;
    lights.setBeat(beat);
    assert(lights.renderFrame(pixels, 40));
    const LightRgb pulse{45, 45, 45};
    for (int i = 0; i < 3; ++i) assert(pixels[i] == pulse && pixels[23 - i] == pulse);
    assert(pixels[3] == LightRgb{});
    beat = {};
    lights.setBeat(beat);
    assert(lights.renderFrame(pixels, 80));
    assert(pixels[0] == LightRgb{} && pixels[23] == LightRgb{});
}

static void marksLoopEndsAndPulsesOnRestart() {
    PianoLights lights;
    LightSettings config;
    config.count = 16;
    config.brightness = 200;
    config.light_mode = LightMode::Disabled;
    lights.configure(config, 0, false);
    LightRgb pixels[LightSettings::maxPixels]{};
    const LightRgb off{};
    assert(lights.renderFrame(pixels, 0));
    assert(pixels[0] == off && pixels[15] == off);
    lights.setLoopMarker(true, false);
    assert(lights.renderFrame(pixels, 40));
    const LightRgb dim{24, 24, 24};
    assert(pixels[0] == dim && pixels[15] == dim && pixels[7] == off);
    lights.setLoopMarker(true, true);
    assert(lights.renderFrame(pixels, 80));
    const LightRgb pulse{90, 90, 90};
    assert(pixels[0] == pulse && pixels[15] == pulse);
    lights.setLoopMarker(false, false);
    assert(lights.renderFrame(pixels, 120));
    assert(pixels[0] == off && pixels[15] == off);
}

static void rampsUpcomingPreviewWithDistance() {
    PianoLights lights;
    LightSettings config;
    config.color_a = {0, 255, 0};
    config.note_map[60 - LightSettings::firstNote] = 79;
    config.note_map[64 - LightSettings::firstNote] = 87;
    LightRgb pixels[LightSettings::maxPixels]{};
    lights.configure(config, 0, false);
    lights.command({false, 60, 1}, 0);
    std::bitset<LightSettings::noteCount> next;
    next.set(64 - LightSettings::firstNote);
    lights.setUpcomingCues(next, {}, {}, 40);
    lights.setUpcomingApproach(1000);
    assert(lights.renderFrame(pixels, 0));
    const int far = pixels[87].g;
    lights.setUpcomingApproach(0);
    assert(lights.renderFrame(pixels, 40));
    const int near = pixels[87].g;
    assert(far > 0);
    assert(near > far);
}

static void appliesCalibrationAndUsesDefaultFreeplaySetting() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    lights.pianoMidi({0x90, 60, 127}, 0);
    assert(lights.renderFrame(pixels, 0) && pixels[79] == off);

    config.count = 512;
    config.start = 425;
    config.reverse = true;
    config.note_map[60 - 21] = 511;
    config.note_map[61 - 21] = -1;
    config.note_min = 60;
    config.freeplay = true;
    config.adjacent = 1;
    lights.configure(config, 20);
    assert(lights.position(60) == 511 && lights.position(61) == -1 && lights.position(62) == 421);
    lights.pianoMidi({0x90, 61, 127}, 20);
    lights.pianoMidi({0x90, 59, 127}, 20);
    assert(lights.renderFrame(pixels, 20));
    for (const auto pixel : pixels) assert(pixel == off);
    lights.pianoMidi({0x90, 60, 127}, 40);
    const LightRgb halo{0, 0, 8};
    assert(lights.renderFrame(pixels, 40) && pixels[511] == blue && pixels[510] == halo);

    config.count = 4;
    config.note_map[60 - 21] = 1;
    lights.configure(config, 60);
    assert(lights.renderFrame(pixels, 60) && pixels[1] == off);
    assert(!lights.testNote(59, 80) && !lights.testNote(61, 80));
    assert(lights.testNote(60, 80));
    assert(lights.renderFrame(pixels, 80) && pixels[1] == blue && pixels[0] == off);
}

static void rendersHandColorsForCurrentAndUpcomingLocalCues() {
    PianoLights lights;
    LightSettings config;
    config.follow.mode = FollowLightMode::Inherit;
    config.brightness = 255;
    lights.configure(config, 0);
    LightRgb pixels[LightSettings::maxPixels]{};
    std::bitset<LightSettings::noteCount> left, right, next;
    left.set(60 - PianoLights::firstNote);
    right.set(64 - PianoLights::firstNote);
    next.set(65 - PianoLights::firstNote);
    lights.command({false, 60, 1}, 0);
    lights.command({false, 64, 1}, 0);
    lights.setPracticeHands(left, right);
    lights.setUpcomingCues(next, {}, next);
    assert(lights.renderFrame(pixels, 0));
    assert(pixels[79] == practiceLeftColor && pixels[87] == practiceRightColor);
    assert(pixels[89].r > pixels[89].g && pixels[89].g > pixels[89].b && pixels[89].r < practiceRightColor.r);
    lights.endPracticeCues();
    lights.command({false, 60, 1}, 20);
    assert(lights.renderFrame(pixels, 20) && pixels[79] != practiceLeftColor && pixels[89] == off);
}

static void rendersFadesAndMatchesSources() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.freeplay = true;
    config.velocity = true;
    config.fade_ms = 500;
    lights.configure(config, 0);
    lights.pianoMidi({0x90, 60, 64}, 0);
    const LightRgb halfBlue{0, 0, 16}, quarterBlue{0, 0, 8};
    assert(lights.renderFrame(pixels, 0) && pixels[79] == halfBlue);
    lights.appMidi({0x80, 60, 0}, 50);
    assert(!lights.renderFrame(pixels, 50));
    lights.pianoMidi({0x80, 60, 0}, 100);
    assert(lights.renderFrame(pixels, 100) && pixels[79] == halfBlue);
    assert(!lights.renderFrame(pixels, 139));
    assert(lights.renderFrame(pixels, 350) && pixels[79] == quarterBlue);
    lights.pianoMidi({0x90, 60, 127}, 400);
    assert(lights.renderFrame(pixels, 400) && pixels[79] == blue);
    lights.pianoDisconnected();
    assert(lights.renderFrame(pixels, 420) && pixels[79] == off);
}

static void rendersPedalPulseAndPalettes() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.freeplay = true;
    config.light_mode = LightMode::Pedal;
    config.color_mode = LightColorMode::Zones;
    config.zone_colors[0] = {255, 0, 0};
    config.zone_colors[1] = {0, 0, 255};
    lights.configure(config, 0);
    lights.pianoMidi({0xb0, 64, 127}, 0);
    lights.pianoMidi({0x90, 59, 32}, 0);
    lights.pianoMidi({0x90, 60, 32}, 0);
    lights.pianoMidi({0x80, 60, 0}, 0);
    assert(lights.renderFrame(pixels, 0) && pixels[77] == red && pixels[79] == blue);
    lights.appMidi({0xb0, 64, 0}, 200);
    const LightRgb decayBlue{0, 0, 26};
    assert(lights.renderFrame(pixels, 200) && pixels[79] == decayBlue);
    lights.pianoMidi({0xb0, 64, 0}, 250);
    assert(lights.renderFrame(pixels, 250) && pixels[79] == off);
    lights.clear();

    config.light_mode = LightMode::Pulse;
    config.pulse_radius = 4;
    config.color_mode = LightColorMode::VelocityRainbow;
    lights.configure(config, 300);
    lights.appMidi({0x90, 60, 127}, 300);
    const LightRgb magenta{32, 4, 16};
    assert(lights.renderFrame(pixels, 300) && pixels[79] == magenta && pixels[78] == off);
    assert(lights.renderFrame(pixels, 550) && pixels[79] == magenta && pixels[78] != off && pixels[77] == off);
    lights.appMidi({0x80, 60, 0}, 600);
    assert(lights.renderFrame(pixels, 700) && pixels[79].r > 0 && pixels[79].r < magenta.r);
    assert(lights.renderFrame(pixels, 740) && pixels[79] == off && pixels[78] != off);
    lights.command({false, 60, 1}, 760);
    assert(lights.renderFrame(pixels, 760) && pixels[79] == blue && pixels[78] == off);
}

static void switchesBackgroundIndependently() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 8;
    config.brightness = 255;
    config.background = {255, 0, 0};
    config.background_level = 100;
    config.background_enabled = false;
    lights.configure(config, 0, false);
    assert(lights.renderFrame(pixels, 0));
    for (int i = 0; i < config.count; ++i) assert(pixels[i] == LightRgb{});
    config.background_enabled = true;
    lights.configure(config, 20, false);
    assert(lights.renderFrame(pixels, 20));
    for (int i = 0; i < config.count; ++i) assert(pixels[i] == (LightRgb{255, 0, 0}));
}

static void handlesStandbyStartupAndBlackout() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.background = {255, 0, 0};
    config.background_level = 25;
    config.background_enabled = true;
    config.standby_mode = LightStandbyMode::Breathe;
    config.standby_seconds = 5;
    lights.configure(config, 0);
    lights.startAnimation(0);
    assert(lights.renderFrame(pixels, 0) && pixels[0] != off);
    const LightRgb background{8, 0, 0}, breathe{0, 0, 32};
    assert(lights.renderFrame(pixels, 1200) && pixels[0] == background && pixels[87] != off);
    assert(lights.renderFrame(pixels, 2500) && pixels[0] == background);
    assert(lights.renderFrame(pixels, 5000) && pixels[0] != off && pixels[0].b < 32);
    const uint8_t standbyFloor = pixels[0].b;
    assert(lights.renderFrame(pixels, 5020) && pixels[0].b + 1 >= standbyFloor);
    assert(lights.renderFrame(pixels, 5040) && pixels[0].b <= standbyFloor + 1);
    assert(lights.renderFrame(pixels, 7000) && pixels[100] == breathe);
    assert(lights.testNote(60, 7020));
    assert(lights.renderFrame(pixels, 7020) && pixels[79] == blue && pixels[0] == background);
    lights.blackout();
    assert(lights.renderFrame(pixels, 7040) && pixels[79] == off && pixels[0] == off);
    assert(!lights.renderFrame(pixels, 15000));
    lights.command({false, 60, 1}, 15020);
    assert(lights.renderFrame(pixels, 15020) && pixels[79] == blue && pixels[0] == background);
    assert(!lights.renderFrame(pixels, 21000));
}

static void rendersVisibleStartupSweep() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 32;
    config.brightness = 255;
    config.color_a = {0, 16, 32};
    lights.configure(config, 0);
    lights.startAnimation(1000);
    assert(lights.renderFrame(pixels, 1000) && pixels[0] != off && pixels[31] != off && pixels[15] == off);
    assert(lights.renderFrame(pixels, 1600) && pixels[0] == off && (pixels[7] != off || pixels[8] != off));
    assert(lights.renderFrame(pixels, 2200) && pixels[15] != off && pixels[0] == off);
    const uint8_t convergence = pixels[15].b;
    assert(lights.renderFrame(pixels, 2220) && pixels[15].b <= convergence);
    assert(lights.renderFrame(pixels, 2400) && pixels[15].b <= convergence);
    assert(lights.renderFrame(pixels, 3500));
    assert(std::all_of(pixels, pixels + config.count, [](LightRgb color) { return color == LightRgb{}; }));
}

static void preservesStartupAcrossInitialConfigLoad() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 32;
    lights.configure(config, 0);
    lights.startAnimation(100);
    config.count = 40;
    config.brightness = 255;
    config.color_a = {0, 16, 32};
    lights.configure(config, 900);
    assert(lights.renderFrame(pixels, 900) && pixels[0] == off && (pixels[15] != off || pixels[16] != off));
    assert(lights.renderFrame(pixels, 1000) && pixels[0] == off && (pixels[17] != off || pixels[21] != off));
}

static void crossfadesAppearanceChangesButKeepsInputImmediate() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 4;
    config.brightness = 255;
    config.freeplay = true;
    config.note_map[60 - LightSettings::firstNote] = 1;
    config.color_a = {0, 0, 255};
    lights.configure(config, 0, false);
    lights.pianoMidi({0x90, 60, 127}, 10);
    assert((lights.renderFrame(pixels, 10) && pixels[1] == LightRgb{0, 0, 255}));

    config.color_a = {255, 0, 0};
    lights.configure(config, 20);
    assert((lights.renderFrame(pixels, 30) && pixels[1] == LightRgb{0, 0, 255}));
    assert(lights.renderFrame(pixels, 245) && pixels[1].r > 0 && pixels[1].b > 0);
    assert((lights.renderFrame(pixels, 500) && pixels[1] == LightRgb{255, 0, 0}));

    config.color_a = {0, 255, 0};
    lights.configure(config, 520);
    assert(lights.renderFrame(pixels, 520) && pixels[1].r > 0);
    lights.pianoMidi({0x80, 60, 0}, 540);
    assert(lights.renderFrame(pixels, 540) && pixels[1] == off);
}

static void keepsHueAtTheLastVisibleFadeStep() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 4;
    config.brightness = 255;
    config.freeplay = true;
    config.fade_ms = 2000;
    config.note_map[60 - LightSettings::firstNote] = 1;
    config.color_a = {0, 0, 32};
    lights.configure(config, 0, false);
    lights.pianoMidi({0x90, 60, 127}, 0);
    assert((lights.renderFrame(pixels, 0) && pixels[1] == LightRgb{0, 0, 32}));

    lights.pianoMidi({0x80, 60, 0}, 100);
    // WLED-style video fading keeps the dominant channel visible until the
    // effect is removed, avoiding a dark, intermittent hue in the final step.
    assert((lights.renderFrame(pixels, 2080) && pixels[1] == LightRgb{0, 0, 1}));
    assert(lights.renderFrame(pixels, 2100) && pixels[1] == off);
    assert(!lights.renderFrame(pixels, 2140));
}

static void previewsSmoothStandbyAnimations() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 32;
    config.background = {255, 0, 0};
    config.background_level = 25;
    config.background_enabled = true;
    config.brightness = 255;
    config.color_a = {0, 16, 32};
    config.standby_mode = LightStandbyMode::Breathe;
    lights.configure(config, 0);

    assert(lights.previewStandby(1000));
    assert(lights.renderFrame(pixels, 1000) && pixels[0] != off);
    const LightRgb breathingFloor = pixels[0];
    assert(lights.renderFrame(pixels, 2000) && pixels[0].g != 0 && pixels[0].b > pixels[0].g);
    assert(pixels[0].b > breathingFloor.b);
    assert(lights.renderFrame(pixels, 2800) && pixels[0].b > breathingFloor.b);
    const uint8_t climbing = pixels[0].b;
    assert(lights.renderFrame(pixels, 2900) && pixels[0].b + 1 >= climbing);
    assert(lights.renderFrame(pixels, 3000) && pixels[0].b == 32);
    assert(lights.renderFrame(pixels, 3600) && pixels[0].b < 32 && pixels[0].b > breathingFloor.b);
    assert(lights.renderFrame(pixels, 11000));
    const LightRgb background{64, 0, 0};
    assert(std::all_of(pixels, pixels + config.count, [background](LightRgb color) {
        return color == background;
    }));

    config.standby_mode = LightStandbyMode::Scan;
    lights.configure(config, 20000);
    assert(lights.previewStandby(20100));
    assert(lights.renderFrame(pixels, 20100) && pixels[0] != off && pixels[31] == off);
    assert(lights.renderFrame(pixels, 21600) && pixels[0] == off && pixels[10] != off &&
           pixels[20] == off);

    config.standby_mode = LightStandbyMode::DualScan;
    lights.configure(config, 30000);
    assert(lights.previewStandby(30100));
    assert(lights.renderFrame(pixels, 30100) && pixels[0] != off && pixels[31] != off && pixels[15] == off);
}

static void adjustsStandbySpeedWithoutChangingTheBrightnessCurve() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 32;
    config.color_a = {255, 0, 0};
    config.standby_mode = LightStandbyMode::Breathe;
    config.standby_speed = 200;
    lights.configure(config, 0, false);
    assert(lights.previewStandby(1000));
    assert(lights.renderFrame(pixels, 1000));
    const auto floor = pixels[0];
    assert(floor.r > 0);
    assert(lights.renderFrame(pixels, 2000) && pixels[0].r == 32);
    assert(lights.renderFrame(pixels, 3000) && std::abs(pixels[0].r - floor.r) <= 1);

    config.standby_speed = 50;
    lights.configure(config, 4000, false);
    assert(lights.previewStandby(5000));
    assert(lights.renderFrame(pixels, 9000) && pixels[0].r == 32);

    config.standby_mode = LightStandbyMode::Scan;
    config.standby_speed = 200;
    lights.configure(config, 10000, false);
    assert(lights.previewStandby(11000));
    assert(lights.renderFrame(pixels, 12500));
    assert(pixels[25].r == 24 && pixels[0] == off);
    assert(lights.renderFrame(pixels, 13000) && pixels[31].r == 24);
}

static void previewsStandbyWithThePerformancePalette() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 32;
    config.brightness = 255;
    config.color_a = {0, 0, 0};
    config.color_mode = LightColorMode::Gradient;
    config.palette_low = {255, 0, 0};
    config.palette_high = {0, 0, 255};
    config.standby_mode = LightStandbyMode::Breathe;
    lights.configure(config, 0, false);

    assert(lights.previewStandby(1000));
    assert(lights.renderFrame(pixels, 2900));
    assert(pixels[0].r > pixels[0].b && pixels[31].b > pixels[31].r);
    assert(pixels[0].r <= 64 && pixels[31].b <= 64);

    config.reverse = true;
    lights.configure(config, 4000);
    assert(lights.previewStandby(4100));
    assert(lights.renderFrame(pixels, 6000));
    assert(pixels[0].b > pixels[0].r && pixels[31].r > pixels[31].b);

    config.reverse = false;
    config.color_mode = LightColorMode::Zones;
    config.zone_colors[0] = {0, 0, 0};
    config.zone_colors[1] = {0, 255, 0};
    config.zone_colors[2] = {0, 0, 0};
    lights.configure(config, 8000);
    assert(lights.previewStandby(8100));
    assert(lights.renderFrame(pixels, 10000));
    assert(pixels[0] == off && pixels[15].g != 0 && pixels[31] == off);

}

static void keepsCustomStandbyColorIndependentOfPerformance() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.color_a = {0, 0, 255};
    config.freeplay = true;
    config.standby_mode = LightStandbyMode::Breathe;
    config.standby_palette = {false, {255, 120, 0}};
    lights.configure(config, 0, false);

    assert(lights.previewStandby(1000));
    assert(lights.renderFrame(pixels, 2900));
    assert(pixels[0].r > pixels[0].g && pixels[0].g > 0 && pixels[0].b == 0);
    assert(pixels[0] == pixels[config.count - 1]);
    lights.pianoMidi({0x90, 60, 127}, 2920);
    assert(lights.renderFrame(pixels, 2920) && pixels[lights.position(60)] == blue);

    config.standby_palette.color = {};
    lights.configure(config, 4000);
    lights.pianoMidi({0x80, 60, 0}, 4100);
    assert(!lights.previewStandby(5000));
    config.standby_palette.inherit = true;
    lights.configure(config, 6000);
    assert(lights.previewStandby(7000));
}

static void movesAuroraWavesWithoutFlashingAndRespectsSpeed() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 176;
    config.standby_mode = LightStandbyMode::Aurora;
    config.standby_palette = {false, {0, 255, 128}};
    config.standby_speed = 200;
    lights.configure(config, 0, false);
    assert(lights.previewStandby(1000));
    assert(lights.renderFrame(pixels, 1000));
    const std::vector<LightRgb> first(pixels, pixels + config.count);
    assert(std::any_of(first.begin(), first.end(), [&](LightRgb color) { return color != first.front(); }));
    std::vector<LightRgb> moved;
    for (uint32_t time = 1020; time <= 7000; time += 20) {
        const std::vector<LightRgb> previous(pixels, pixels + config.count);
        assert(lights.renderFrame(pixels, time));
        for (unsigned index = 0; index < config.count; ++index) {
            const LightRgb color = pixels[index];
            assert(color.r == 0 && color.g >= color.b && color.b > 0 && color.g <= 32);
            assert(std::abs(color.g - previous[index].g) <= 3);
            assert(std::abs(color.b - previous[index].b) <= 2);
        }
        if (time == 2500) moved.assign(pixels, pixels + config.count);
    }
    assert(moved != first);

    // Half the speed must reproduce the same wave position after twice the
    // time. The rounding alternation runs on its own clock, so a single frame
    // may differ by one level.
    config.standby_speed = 50;
    lights.configure(config, 8000, false);
    assert(lights.previewStandby(9000));
    assert(lights.renderFrame(pixels, 15000));
    for (unsigned index = 0; index < config.count; ++index) {
        assert(std::abs(pixels[index].g - moved[index].g) <= 1);
        assert(std::abs(pixels[index].b - moved[index].b) <= 1);
    }
}

static void usesInheritedAuroraColorsAndWakesOnPianoOrAppMidi() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.standby_mode = LightStandbyMode::Aurora;
    config.standby_seconds = 5;
    config.color_mode = LightColorMode::Gradient;
    config.palette_low = {255, 0, 0};
    config.palette_high = {0, 0, 255};
    config.freeplay = true;
    lights.configure(config, 0, false);
    assert(lights.renderFrame(pixels, 0) && pixels[0] == off);
    assert(!lights.renderFrame(pixels, 4980));
    assert(lights.renderFrame(pixels, 5000));
    assert(pixels[0].r > 0 && pixels[0].b == 0);
    assert(pixels[config.count - 1].b > 0 && pixels[config.count - 1].r == 0);
    lights.pianoMidi({0x90, 60, 127}, 5020);
    assert(lights.renderFrame(pixels, 5020));
    assert(pixels[0] == off && pixels[lights.position(60)] != off);
    lights.pianoMidi({0x80, 60, 0}, 5040);
    assert(lights.previewStandby(5060));
    assert(lights.renderFrame(pixels, 5060) && pixels[0] != off);
    lights.appMidi({0x90, 64, 127}, 5080);
    assert(lights.renderFrame(pixels, 5080));
    assert(pixels[0] == off && pixels[lights.position(64)] != off);
}

static void clearsPlaybackLightsWhileKeepingPhysicalKeys() {
    PianoLights lights;
    LightSettings config;
    config.freeplay = true;
    lights.configure(config, 0, false);
    LightRgb pixels[LightSettings::maxPixels]{};
    lights.pianoMidi({0x90, 60, 100}, 20);
    lights.appMidi({0x90, 64, 100}, 20);
    assert(lights.renderFrame(pixels, 20));
    assert(pixels[lights.position(60)] == blue && pixels[lights.position(64)] == blue);
    lights.clearAppNotes();
    assert(lights.renderFrame(pixels, 40));
    assert(pixels[lights.position(60)] == blue && pixels[lights.position(64)] == off);
}

static void usesSelectedFollowLighting() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.color_a = {0, 255, 0};
    config.follow.mode = FollowLightMode::Inherit;
    lights.configure(config, 0);
    lights.command({false, 60, 0x11}, 0);
    const LightRgb green{0, 32, 0};
    assert(lights.renderFrame(pixels, 0) && pixels[79] == green);
    // The physical key and animation timing must never expire an App cue.
    lights.pianoMidi({0x90, 60, 80}, 40);
    lights.pianoMidi({0x80, 60, 0}, 60);
    assert(lights.hasCues());
    config.light_mode = LightMode::Disabled;
    config.follow.mode = FollowLightMode::Custom;
    config.follow.brightness = 64;
    config.follow.color_b = {255, 0, 255};
    config.follow.color_wrong = {255, 255, 0};
    lights.configure(config, 80);
    lights.pianoMidi({0x90, 62, 80}, 100);
    const LightRgb magenta{64, 0, 64}, yellow{64, 64, 0};
    assert(lights.renderFrame(pixels, 100) && pixels[79] == magenta && pixels[83] == yellow);
    lights.command({false, 60, 0x10}, 120);
    assert(lights.renderFrame(pixels, 120) && pixels[79] == off && pixels[83] == off);
}

static void previewsEveryMappedKeyAndTestsRgbChannels() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.color_mode = LightColorMode::Gradient;
    config.palette_low = {255, 0, 0};
    config.palette_high = {0, 0, 255};
    config.note_map[62 - LightSettings::firstNote] = LightSettings::ignored;
    config.note_map[63 - LightSettings::firstNote] = 170;
    config.standby_mode = LightStandbyMode::Off;
    config.standby_seconds = 5;
    lights.configure(config, 0);
    assert(lights.setPalettePreview(true, 0));
    const LightRgb middle{17, 0, 14};
    assert(lights.renderFrame(pixels, 0));
    assert(pixels[2] == red && pixels[79] == middle && pixels[173] == blue);
    std::bitset<LightSettings::maxPixels> mapped;
    for (uint8_t note = config.note_min; note <= config.note_max; ++note) {
        const int index = lights.position(note);
        if (index >= 0 && index < config.count) mapped.set(index);
    }
    for (size_t index = 0; index < config.count; ++index) {
        assert((pixels[index] != off) == mapped[index]);
    }
    assert(!lights.busy(1200));
    assert(!lights.renderFrame(pixels, 1200));
    lights.invalidateFrame();
    assert(lights.renderFrame(pixels, 360000) && pixels[2] == red && pixels[173] == blue);
    config.palette_low = {0, 255, 0};
    lights.configure(config, 360020);
    const LightRgb green{0, 32, 0};
    assert(lights.renderFrame(pixels, 360020) && pixels[2] == red);
    assert(lights.palettePreviewActive());
    lights.command({false, 60, 1}, 360040);
    assert(lights.renderFrame(pixels, 360040) && pixels[79] == blue && pixels[2] == off);
    lights.command({false, 60, 0}, 360060);
    assert(lights.renderFrame(pixels, 360060) && pixels[2] == green);
    assert(lights.setPalettePreview(false, 360080));
    assert(lights.renderFrame(pixels, 360080));
    assert(pixels[2] == off && pixels[79] == off && pixels[173] == off);
    assert(lights.testNote(60, 360100, LightTest::Channels));
    assert(lights.renderFrame(pixels, 360100));
    assert(pixels[2] == red && pixels[79] == green && pixels[173] == blue);
}

static void interpolatesBetweenGradientStopsInTheKeyboardRange() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.note_min = 40;
    config.note_max = 80;
    config.color_mode = LightColorMode::Gradient;
    config.palette_low = {255, 0, 0};
    config.palette_high = {0, 0, 255};
    config.gradient_stop_count = 6;
    config.gradient_stops[0] = {21, {255, 255, 255}};
    config.gradient_stops[1] = {40, {255, 255, 255}};
    config.gradient_stops[2] = {50, {0, 255, 0}};
    config.gradient_stops[3] = {65, {255, 255, 0}};
    config.gradient_stops[4] = {80, {255, 255, 255}};
    config.gradient_stops[5] = {108, {255, 255, 255}};
    lights.configure(config, 0, false);
    assert(lights.setPalettePreview(true, 0));
    assert(lights.renderFrame(pixels, 0));
    const auto color = [&](uint8_t note) { return pixels[lights.position(note)]; };
    assert(color(40) == red);
    assert((color(45) == LightRgb{16, 16, 0}));
    assert((color(50) == LightRgb{0, 32, 0}));
    assert((color(60) == LightRgb{21, 32, 0}));
    assert((color(65) == LightRgb{32, 32, 0}));
    assert((color(70) == LightRgb{21, 21, 10}));
    assert(color(80) == blue);

    config.note_min = 50;
    config.note_max = 65;
    lights.configure(config, 20, false);
    assert(lights.renderFrame(pixels, 20));
    assert(color(50) == red && color(65) == blue);
    assert((color(60) == LightRgb{10, 0, 21}));

    config.note_max = 50;
    lights.configure(config, 40, false);
    assert(lights.renderFrame(pixels, 40));
    assert(color(50) == red && color(51) == off);
}

static void crossfadesWhenAnActiveGradientStopChanges() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.freeplay = true;
    config.color_mode = LightColorMode::Gradient;
    config.gradient_stop_count = 1;
    config.gradient_stops[0] = {60, {255, 0, 0}};
    lights.configure(config, 0, false);
    lights.pianoMidi({0x90, 60, 127}, 10);
    const auto pixel = lights.position(60);
    assert(lights.renderFrame(pixels, 10) && pixels[pixel] == red);

    config.gradient_stops[0].color = {0, 0, 255};
    lights.configure(config, 30);
    assert(lights.renderFrame(pixels, 30) && pixels[pixel] == red);
    assert(lights.renderFrame(pixels, 250) && pixels[pixel].r > 0 && pixels[pixel].b > 0);
    assert(lights.renderFrame(pixels, 500) && pixels[pixel] == blue);
}

static void usesGradientStopsForInheritedFollowAndStandby() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 5;
    config.note_min = 60;
    config.note_max = 64;
    config.note_map[62 - LightSettings::firstNote] = 2;
    config.color_mode = LightColorMode::Gradient;
    config.palette_low = {255, 0, 0};
    config.palette_high = {0, 0, 255};
    config.gradient_stop_count = 1;
    config.gradient_stops[0] = {62, {0, 255, 0}};
    config.follow.mode = FollowLightMode::Inherit;
    config.standby_mode = LightStandbyMode::Breathe;
    lights.configure(config, 0, false);

    const LightRgb guide{0, 32, 0};
    lights.command({false, 62, 0x11}, 0);
    assert(lights.renderFrame(pixels, 0) && pixels[2] == guide);
    lights.command({false, 62, 0}, 20);

    assert(lights.previewStandby(1000));
    assert(lights.renderFrame(pixels, 3000));
    assert((pixels[0] == LightRgb{32, 0, 0}));
    assert((pixels[2] == LightRgb{0, 32, 0}));
    assert((pixels[4] == LightRgb{0, 0, 32}));
}

static void keepsTheStartupShapeWhenTheHeadsMeet() {
    for (const auto count : {32, 176, 512}) {
        PianoLights lights;
        LightSettings config;
        LightRgb pixels[LightSettings::maxPixels]{};
        config.count = count;
        config.color_a = {255, 0, 0};
        lights.configure(config, 0, false);
        lights.startAnimation(0);
        assert(lights.renderFrame(pixels, 980));
        const std::vector<LightRgb> before(pixels, pixels + count);
        assert(lights.renderFrame(pixels, 1000));
        for (int pixel = 0; pixel < count; ++pixel) {
            assert(std::abs(pixels[pixel].r - before[pixel].r) <= 3);
        }
        assert(pixels[count / 2].r > 20);
    }
}

static void keepsStandbyFramesInSyncAcrossStripLengths() {
    for (const auto count : {32, 176, 512}) {
        for (const auto mode : {LightStandbyMode::Breathe, LightStandbyMode::DualScan}) {
            PianoLights lights;
            LightSettings config;
            LightRgb pixels[LightSettings::maxPixels]{};
            config.count = count;
            config.standby_mode = mode;
            config.standby_palette = {false, {255, 120, 0}};
            lights.configure(config, 0, false);
            assert(lights.previewStandby(1000));
            for (unsigned now = 1000; now < 7000; now += 20) {
                assert(lights.renderFrame(pixels, now));
                for (int i = 0; i < count; ++i) {
                    const int matching = mode == LightStandbyMode::Breathe ? 0 : count - i - 1;
                    assert(pixels[i] == pixels[matching]);
                    const unsigned limit = mode == LightStandbyMode::Breathe ? 64 : 24;
                    assert(pixels[i].r <= limit && pixels[i].g <= pixels[i].r && pixels[i].b == 0);
                }
            }
        }
    }
}

static void breathesThroughMoreLevelsAndKeepsRainbowHueUniform() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.standby_mode = LightStandbyMode::Breathe;
    config.standby_palette = {false, {255, 0, 0}};
    lights.configure(config, 0, false);
    assert(lights.previewStandby(0));
    std::bitset<65> levels;
    for (uint32_t now = 0; now <= 2000; now += 20) {
        assert(lights.renderFrame(pixels, now));
        levels.set(pixels[0].r);
    }
    assert(levels.test(64) && levels.count() >= 52);

    config.standby_palette.inherit = true;
    config.color_mode = LightColorMode::Rainbow;
    PianoLights rainbowLights;
    rainbowLights.configure(config, 0, false);
    assert(rainbowLights.previewStandby(0));
    assert(rainbowLights.renderFrame(pixels, 2000));
    const auto first = pixels[0];
    assert(std::max({first.r, first.g, first.b}) == 32);
    assert(std::all_of(pixels, pixels + config.count, [first](LightRgb color) { return color == first; }));
    assert(rainbowLights.renderFrame(pixels, 6000) && pixels[0] != first);
    const auto second = pixels[0];
    assert(std::all_of(pixels, pixels + config.count, [second](LightRgb color) { return color == second; }));
    assert(std::abs(int(std::max({first.r, first.g, first.b})) -
                    int(std::max({second.r, second.g, second.b}))) <= 1);
}

static void blendsVelocityBetweenPaletteColours() {
    const auto colorAt = [](uint8_t velocity, uint8_t curve) {
        PianoLights lights;
        LightSettings config;
        config.color_mode = LightColorMode::VelocityRainbow;
        config.brightness = 255;
        config.palette_low = {0, 0, 255};
        config.palette_high = {255, 0, 0};
        config.velocity_curve = curve;
        lights.configure(config, 0, false);
        LightRgb frame[LightSettings::maxPixels]{};
        lights.appMidi({0x90, 60, velocity}, 0);
        assert(lights.renderFrame(frame, 0));
        return frame[79];
    };
    const auto soft = colorAt(20, 0), middle = colorAt(64, 0), strong = colorAt(127, 0);
    assert(soft.b > soft.r && strong.r == 255 && strong.b == 0);
    assert(middle.r > soft.r && middle.r < strong.r);
    // A positive curve reaches the high colour with a lighter touch.
    assert(colorAt(64, 100).r > middle.r);
    assert(colorAt(64, 0).r == middle.r);
    assert(colorAt(20, 100).r > soft.r);
}

static void showsVelocityPaletteAsStandbyGradient() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.color_mode = LightColorMode::VelocityRainbow;
    config.palette_low = {255, 0, 0};
    config.palette_high = {0, 0, 255};
    config.brightness = 255;
    config.standby_mode = LightStandbyMode::Breathe;
    lights.configure(config, 0, false);
    assert(lights.previewStandby(1000));
    assert(lights.renderFrame(pixels, 3000));
    assert(pixels[0].r > pixels[0].b && pixels[config.count - 1].b > pixels[config.count - 1].r);
    assert(pixels[0].r <= 64 && pixels[config.count - 1].b <= 64);
}

static void usesConfiguredHandColorsForPracticeCues() {
    PianoLights lights;
    LightSettings config;
    config.follow.mode = FollowLightMode::Inherit;
    config.brightness = 255;
    config.hand_left_color = {0, 255, 0};
    config.hand_right_color = {255, 0, 255};
    lights.configure(config, 0);
    std::bitset<LightSettings::noteCount> left, right;
    left.set(60 - PianoLights::firstNote);
    right.set(64 - PianoLights::firstNote);
    LightRgb pixels[LightSettings::maxPixels]{};
    lights.command({false, 60, 1}, 0);
    lights.command({false, 64, 1}, 0);
    lights.setPracticeHands(left, right);
    assert(lights.renderFrame(pixels, 0));
    assert((pixels[79] == LightRgb{0, 255, 0}));
    assert((pixels[87] == LightRgb{255, 0, 255}));
}

static void flickersPulsesOnlyWhenConfigured() {
    const auto centerAt = [](uint8_t flicker, uint32_t now) {
        PianoLights lights;
        LightSettings config;
        config.light_mode = LightMode::Pulse;
        config.mode_ms = 2000;
        config.pulse_radius = 1;
        config.brightness = 255;
        config.color_a = {255, 0, 0};
        config.pulse_flicker = flicker;
        lights.configure(config, 0, false);
        lights.appMidi({0x90, 60, 127}, 0);
        LightRgb frame[LightSettings::maxPixels]{};
        assert(lights.renderFrame(frame, now));
        return frame[79].r;
    };
    assert(centerAt(0, 300) == centerAt(0, 900));
    assert(centerAt(100, 300) != centerAt(100, 900));
    assert(centerAt(100, 300) < centerAt(0, 300));
}

static void appliesRainbowPaletteSpanAndOffset() {
    const auto colorAt = [](LightRainbowPalette palette, uint8_t scale, uint16_t offset, uint8_t note) {
        PianoLights lights;
        LightSettings config;
        config.color_mode = LightColorMode::Rainbow;
        config.brightness = 255;
        config.rainbow_palette = palette;
        config.rainbow_scale = scale;
        config.rainbow_offset = offset;
        lights.configure(config, 0, false);
        assert(lights.setPalettePreview(true, 0));
        LightRgb frame[LightSettings::maxPixels]{};
        assert(lights.renderFrame(frame, 0));
        return frame[lights.position(note)];
    };
    const auto spectrum = colorAt(LightRainbowPalette::Spectrum, 100, 0, 48);
    assert(spectrum != off);
    assert(colorAt(LightRainbowPalette::Warm, 100, 0, 48) != spectrum);
    assert(colorAt(LightRainbowPalette::Cool, 100, 0, 48) != spectrum);
    assert(colorAt(LightRainbowPalette::Spectrum, 100, 180, 48) != spectrum);
    assert(colorAt(LightRainbowPalette::Spectrum, 25, 0, 48) != spectrum);
    assert(colorAt(LightRainbowPalette::Spectrum, 200, 0, 48) != spectrum);

    // The standby rainbow uses the same palette and span.
    const auto standbyAt = [](LightRainbowPalette palette) {
        PianoLights lights;
        LightSettings config;
        config.color_mode = LightColorMode::Rainbow;
        config.brightness = 255;
        config.rainbow_palette = palette;
        config.standby_mode = LightStandbyMode::RainbowCycle;
        lights.configure(config, 0, false);
        assert(lights.previewStandby(1000));
        LightRgb frame[LightSettings::maxPixels]{};
        assert(lights.renderFrame(frame, 2000));
        return frame[20];
    };
    assert(standbyAt(LightRainbowPalette::Warm) != standbyAt(LightRainbowPalette::Cool));
}

static void animatesEveryStandbyEffectWithinItsBrightnessLimit() {
    struct Case {
        LightStandbyMode mode;
        unsigned limit;
        bool rainbow;
    };
    constexpr Case cases[] = {
        {LightStandbyMode::Wave, 40, false},
        {LightStandbyMode::LavaLamp, 40, false},
        {LightStandbyMode::ColorRipple, 40, false},
        {LightStandbyMode::Stardust, 56, false},
        {LightStandbyMode::Fireworks, 56, false},
        {LightStandbyMode::RainbowCycle, 48, true},
    };
    for (const auto &item : cases) {
        PianoLights lights;
        LightSettings config;
        LightRgb pixels[LightSettings::maxPixels]{};
        config.count = 176;
        config.brightness = 255;
        config.standby_mode = item.mode;
        config.standby_palette = {false, {255, 120, 0}};
        lights.configure(config, 0, false);
        assert(lights.previewStandby(1000));
        std::vector<LightRgb> first;
        bool lit = false, paletteHue = true, rainbowHue = false;
        for (uint32_t now = 1000; now <= 4600; now += 200) {
            assert(lights.renderFrame(pixels, now));
            for (unsigned index = 0; index < config.count; ++index) {
                const LightRgb color = pixels[index];
                assert(color.r <= item.limit && color.g <= item.limit && color.b <= item.limit);
                if (color == LightRgb{}) continue;
                lit = true;
                if (item.rainbow) {
                    if (color.r != color.g || color.g != color.b) rainbowHue = true;
                } else if (!(color.r >= color.g && color.g >= color.b)) {
                    paletteHue = false;
                }
            }
            if (now == 1000) first.assign(pixels, pixels + config.count);
        }
        assert(lit);
        assert(paletteHue);
        if (item.rainbow) assert(rainbowHue);
        bool moved = false;
        for (unsigned index = 0; index < config.count; ++index) {
            if (pixels[index] != first[index]) moved = true;
        }
        assert(moved);
    }
}

static void scalesStandbyBrightnessIndependently() {
    const auto sum = [](const LightRgb *pixels, unsigned count) {
        unsigned total = 0;
        for (unsigned index = 0; index < count; ++index) {
            total += pixels[index].r + pixels[index].g + pixels[index].b;
        }
        return total;
    };
    const auto frameAt = [&sum](unsigned brightness, unsigned &peak) {
        PianoLights lights;
        LightSettings config;
        LightRgb pixels[LightSettings::maxPixels]{};
        config.count = 176;
        config.brightness = 200;
        config.standby_mode = LightStandbyMode::Breathe;
        config.standby_palette = {false, {255, 255, 255}};
        config.standby_brightness = static_cast<uint8_t>(brightness);
        lights.configure(config, 0, false);
        assert(lights.previewStandby(1000));
        assert(lights.renderFrame(pixels, 1000));
        peak = 0;
        for (unsigned index = 0; index < config.count; ++index) {
            peak = std::max(peak, static_cast<unsigned>(std::max({pixels[index].r, pixels[index].g, pixels[index].b})));
        }
        return sum(pixels, config.count);
    };
    unsigned brightPeak = 0, dimPeak = 0;
    const unsigned bright = frameAt(100, brightPeak);
    const unsigned dim = frameAt(50, dimPeak);
    assert(bright > 0 && dim > 0);
    assert(dim < bright);
    assert(brightPeak <= 64 && dimPeak <= 32);
}

static void alternatesStandbyRoundingAcrossFrames() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 176;
    config.brightness = 32;
    config.color_a = {0, 0, 255};
    config.standby_mode = LightStandbyMode::Breathe;
    lights.configure(config, 0, false);
    assert(lights.previewStandby(1000));

    // A whole-level step every few frames reads as a staircase at 2..32/255.
    // Rounding is spread over successive frames instead, so the strip must
    // stay perfectly uniform on every single frame and the two neighbouring
    // levels must both appear.
    constexpr uint32_t frameMs = 6;
    std::vector<unsigned> levels;
    for (uint32_t now = 1000; now <= 3000; now += frameMs) {
        assert(lights.renderFrame(pixels, now));
        for (unsigned index = 0; index < config.count; ++index) assert(pixels[index] == pixels[0]);
        if (!levels.empty()) assert(std::abs(int(pixels[0].b) - int(levels.back())) <= 1);
        levels.push_back(pixels[0].b);
    }
    const std::set<unsigned> distinct(levels.begin(), levels.end());
    assert(distinct.size() >= 25);
    assert(levels.back() > levels.front() + 26);

    // 96 ms windows: the average keeps climbing everywhere, so no part of the
    // curve freezes on one level, and the climb stays even.
    double previousMean = -1;
    for (size_t start = 0; start + 16 <= levels.size(); start += 16) {
        double mean = 0;
        for (size_t i = 0; i < 16; ++i) mean += levels[start + i];
        mean /= 16;
        if (previousMean >= 0) {
            assert(mean > previousMean);
            assert(mean - previousMean < 2.6);
        }
        previousMean = mean;
    }
}

static void sweepsTheStandbyScanAlongTheStrip() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.count = 176;
    config.standby_mode = LightStandbyMode::Scan;
    config.standby_palette = {false, {255, 0, 0}};
    lights.configure(config, 0, false);
    assert(lights.previewStandby(1000));

    // A solid bar of the short original length travels along the strip. The
    // head is a single antialiased pixel; the tail fades over ~8 pixels.
    assert(lights.renderFrame(pixels, 1000) && pixels[0].r == 24 && pixels[100].r == 0);
    assert(lights.renderFrame(pixels, 2500) && pixels[60].r == 24 && pixels[10].r == 0);
    assert(pixels[48].r > 0 && pixels[48].r < 24);   // soft tail behind the bar
    assert(pixels[70].r == 0);                       // nothing ahead of the head
    unsigned lit = 0;
    for (unsigned i = 0; i < config.count; ++i) {
        if (pixels[i].r) ++lit;
    }
    assert(lit <= 26);                               // bar + tail only

    // The bar reaches the far end at the end of the first pass.
    assert(lights.renderFrame(pixels, 5000) && pixels[175].r == 24);
    const std::vector<LightRgb> turnaround(pixels, pixels + config.count);
    assert(lights.renderFrame(pixels, 5020));
    for (unsigned i = 0; i < config.count; ++i) {
        assert(std::abs(pixels[i].r - turnaround[i].r) <= 1);
    }

    // On the way back it crosses the middle again.
    assert(lights.renderFrame(pixels, 7000) && pixels[87].r == 24 && pixels[170].r == 0);
}

static void softensPulseReleaseAndColorPreviewEdits() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.light_mode = LightMode::Pulse;
    config.mode_ms = 800;
    config.pulse_radius = 4;
    config.color_a = {255, 0, 0};
    lights.configure(config, 0, false);
    const int pixel = lights.position(60);
    lights.appMidi({0x90, 60, 127}, 0);
    assert(lights.renderFrame(pixels, 0) && pixels[pixel] == red);
    lights.appMidi({0x80, 60, 0}, 800);
    assert(lights.renderFrame(pixels, 800) && pixels[pixel] == red);
    assert(lights.renderFrame(pixels, 820) && pixels[pixel].r > 0 && pixels[pixel].r < red.r);
    assert(lights.renderFrame(pixels, 900) && pixels[pixel] == off);
    lights.clearAppNotes();

    assert(lights.setPalettePreview(true, 1700));
    assert(lights.renderFrame(pixels, 1700) && pixels[pixel] == red);
    config.color_a = {0, 0, 255};
    lights.configure(config, 1720);
    assert(lights.renderFrame(pixels, 1720) && pixels[pixel] == red);
    assert(lights.renderFrame(pixels, 1860) && pixels[pixel].r && pixels[pixel].b);
    assert(lights.renderFrame(pixels, 2200) && pixels[pixel] == blue);
}

static void previewsMappedKeysOnly() {
    PianoLights lights;
    LightSettings config;
    config.note_min = 60;
    config.note_max = 64;
    config.start = 79;
    config.note_map[61-LightSettings::firstNote] = LightSettings::ignored;
    config.note_map[64-LightSettings::firstNote] = 11;
    config.brightness = 40;
    config.color_a = {0, 255, 0};
    lights.configure(config, 0);
    LightRgb pixels[LightSettings::maxPixels]{};
    assert(lights.setLayoutPreview(true, 0));
    assert(lights.renderFrame(pixels, 0));
    for (size_t i=0;i<config.count;++i) {
        const bool mapped = i==11 || i==79 || i==83 || i==85;
        const LightRgb green{0, 40, 0};
        assert(pixels[i] == (mapped ? green : off));
    }
    assert(!lights.busy(10000));
    lights.invalidateFrame();
    const LightRgb green{0, 40, 0};
    assert(lights.renderFrame(pixels, 10000) && pixels[79] == green && pixels[81] == off);

    // The all-key map remains the background state while a physical key
    // temporarily focuses its own lamp. Releasing it restores the full map.
    lights.pianoMidi({0x90, 60, 99}, 11000);
    assert(lights.renderFrame(pixels, 11020));
    assert(pixels[79] == green && pixels[11] == off && pixels[83] == off && pixels[85] == off);
    lights.pianoMidi({0x80, 60, 0}, 11040);
    assert(lights.renderFrame(pixels, 11060));
    assert(pixels[79] == green && pixels[11] == green && pixels[83] == green && pixels[85] == green);

    assert(lights.testNote(60, 11080, LightTest::Keyboard));
    assert(lights.renderFrame(pixels, 11080));
    assert(pixels[79] == green && pixels[11] == off && pixels[83] == off && pixels[85] == off);
    assert(lights.renderFrame(pixels, 12300));
    assert(pixels[79] == green && pixels[11] == green && pixels[83] == green && pixels[85] == green);

    lights.command({true, 0, 0}, 12400);
    config.start = 80;
    config.color_mode = LightColorMode::Gradient;
    config.palette_low = {255, 0, 0};
    config.palette_high = {0, 0, 255};
    lights.configure(config, 15000);
    const LightRgb low{40, 0, 0}, high{0, 0, 40}, middle{20, 0, 20};
    assert(lights.renderFrame(pixels, 15000));
    assert(pixels[79] == off && pixels[80] == low && pixels[84] == middle && pixels[11] == high);
    assert(lights.setLayoutPreview(false, 15020));
    assert(lights.renderFrame(pixels, 15020) && pixels[80] == off && pixels[11] == off);
}

static void animatesRainbowOnlyForPerformanceAndPalettePreviews() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.freeplay = true;
    config.color_mode = LightColorMode::Rainbow;
    config.adjacent = 1;
    config.follow.mode = FollowLightMode::Inherit;
    lights.configure(config, 0, false);
    lights.pianoMidi({0x90, 60, 127}, 0);
    const auto pixel = lights.position(60);
    assert(lights.renderFrame(pixels, 0));
    const auto fixed = pixels[pixel];
    assert(pixels[pixel + 1] != off);
    assert(!lights.renderFrame(pixels, 100));

    config.rainbow_flow.enabled = true;
    lights.configure(config, 100, false);
    assert(lights.renderFrame(pixels, 100) && pixels[pixel] == fixed);
    assert(!lights.renderFrame(pixels, 120));
    assert(lights.renderFrame(pixels, 2100) && pixels[pixel] != fixed);
    const auto quarterTurn = pixels[pixel];

    PianoLights fast;
    LightRgb fastPixels[LightSettings::maxPixels]{};
    config.rainbow_flow.speed = 200;
    fast.configure(config, 100, false);
    fast.pianoMidi({0x90, 60, 127}, 100);
    assert(fast.renderFrame(fastPixels, 100));
    assert(fast.renderFrame(fastPixels, 1100) && fastPixels[pixel] == quarterTurn);

    lights.pianoMidi({0x90, 60, 0}, 2120);
    assert(lights.renderFrame(pixels, 2120) && pixels[pixel] == off);
    assert(!lights.renderFrame(pixels, 2300));
    lights.command({false, 60, 1}, 2400);
    assert(lights.renderFrame(pixels, 2400) && pixels[pixel] == fixed);
    assert(!lights.renderFrame(pixels, 2500));
    lights.command({false, 60, 0}, 2600);
    assert(lights.setPalettePreview(true, 2600));
    assert(lights.renderFrame(pixels, 2600));
    const auto preview = pixels[pixel];
    assert(lights.renderFrame(pixels, 3100) && pixels[pixel] != preview);
    assert(pixels[pixel + 1] == off);

    config.brightness = 0;
    lights.configure(config, 3120, false);
    assert(lights.renderFrame(pixels, 3120) && pixels[pixel] == off);
    assert(!lights.renderFrame(pixels, 3300));
}

static void colorsNeighborsIndependentlyAndKeepsTheirFade() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.freeplay = true;
    config.adjacent = 2;
    config.adjacent_level = 50;
    config.fade_ms = 1000;
    config.adjacent_palette.inherit = false;
    config.adjacent_palette.color = {255, 0, 0};
    lights.configure(config, 0, false);
    lights.pianoMidi({0x90, 60, 127}, 0);
    const auto pixel = lights.position(60);
    const LightRgb close{16, 0, 0}, far{8, 0, 0}, fadingFar{4, 0, 0};
    assert(lights.renderFrame(pixels, 0) && pixels[pixel] == blue);
    assert(pixels[pixel - 1] == close && pixels[pixel + 1] == close);
    assert(pixels[pixel - 2] == far && pixels[pixel + 2] == far);

    lights.pianoMidi({0x80, 60, 0}, 20);
    assert(lights.renderFrame(pixels, 520));
    assert(pixels[pixel - 1] == far && pixels[pixel + 2] == fadingFar);
    assert(lights.renderFrame(pixels, 1020) && pixels[pixel] == off && pixels[pixel + 1] == off);

    config.color_a = off;
    lights.configure(config, 1040, false);
    lights.pianoMidi({0x90, 60, 127}, 1040);
    assert(lights.renderFrame(pixels, 1040) && pixels[pixel] == off && pixels[pixel + 1] == off);
}

static void keepsIndependentFollowColorsForTheirNeighbors() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.adjacent = 1;
    config.adjacent_palette.inherit = false;
    config.adjacent_palette.color = {255, 0, 0};
    config.follow.mode = FollowLightMode::Custom;
    config.follow.brightness = 40;
    config.follow.color_a = {0, 255, 0};
    lights.configure(config, 0, false);
    lights.command({false, 60, 1}, 0);
    const auto pixel = lights.position(60);
    const LightRgb guide{0, 40, 0}, followHalo{0, 10, 0}, sharedHalo{8, 0, 0};
    assert(lights.renderFrame(pixels, 0) && pixels[pixel] == guide && pixels[pixel + 1] == followHalo);

    config.follow.mode = FollowLightMode::Inherit;
    lights.configure(config, 20, false);
    assert(lights.renderFrame(pixels, 20) && pixels[pixel] == blue && pixels[pixel + 1] == sharedHalo);
}

static void derivesNoteDensityFromRecentPhysicalNoteOns() {
    PianoLights lights;
    LightSettings config;
    LightRgb pixels[LightSettings::maxPixels]{};
    config.freeplay = true;
    config.light_mode = LightMode::Normal;
    config.color_mode = LightColorMode::NoteDensity;
    config.note_density_palette.low = {0, 0, 255};
    config.note_density_palette.high = {255, 0, 0};
    lights.configure(config, 0, false);
    lights.pianoMidi({0x90, 60, 127}, 0);
    const auto pixel = lights.position(60);
    assert(lights.renderFrame(pixels, 0) && pixels[pixel] == blue);

    for (uint8_t note = 61; note <= 76; ++note) {
        lights.appMidi({0x90, note, 127}, 40);
        lights.pianoMidi({0x90, note, 0}, 40);
    }
    assert(lights.renderFrame(pixels, 40) && pixels[pixel] == blue);
    assert(!lights.renderFrame(pixels, 80));

    for (uint8_t note = 61; note <= 75; ++note) lights.pianoMidi({0x90, note, 127}, 100);
    assert(lights.renderFrame(pixels, 100) && pixels[pixel] == red);
    assert(!lights.renderFrame(pixels, 999));
    assert(lights.renderFrame(pixels, 1000) && pixels[pixel].r < 32 && pixels[pixel].b > 0);
    assert(lights.renderFrame(pixels, 1100) && pixels[pixel] == blue);
    assert(!lights.renderFrame(pixels, 1200));

    // The extra early note can expire without changing the saturated color.
    lights.pianoMidi({0x90, 60, 127}, 1220);
    for (uint8_t note = 61; note <= 76; ++note) lights.pianoMidi({0x90, note, 127}, 1240);
    assert(lights.renderFrame(pixels, 1240) && pixels[pixel] == red);
    assert(!lights.renderFrame(pixels, 2220));
    assert(lights.renderFrame(pixels, 2240) && pixels[pixel] == blue);

    lights.pianoDisconnected();
    lights.clearAppNotes();
    assert(lights.setPalettePreview(true, 2260));
    assert(lights.renderFrame(pixels, 2260));
    assert(pixels[lights.position(LightSettings::firstNote)] == blue);
    assert(pixels[lights.position(LightSettings::lastNote)] == red);
    assert(!lights.renderFrame(pixels, 2300));
}


// Golden file shared with the control panel test (automaticPixel): a change to
// the mapping on either side must update the fixture deliberately.
static void sharesPixelPositionsWithControlPanel() {
    const std::string fixturePath = std::string(PIANOGLINT_TEST_FIXTURES) + "/pixel-positions.txt";
    std::ifstream cases(fixturePath);
    if (!cases) std::fprintf(stderr, "pixel fixture not readable: %s\n", fixturePath.c_str());
    assert(cases && "pixel-positions.txt fixture must be readable");
    std::string line;
    int checked = 0;
    while (std::getline(cases, line)) {
        if (line.empty() || line[0] == '#') continue;
        int count = 0, start = 0, density = 0, reverse = 0, note = 0, expected = 0;
        char offsets[128]{};
        if (std::sscanf(line.c_str(), "%d %d %d %d %127s %d %d", &count, &start, &density, &reverse,
                        offsets, &note, &expected) != 7) continue;
        LightSettings config;
        config.count = uint16_t(count);
        config.start = uint16_t(start);
        config.density = uint16_t(density);
        config.reverse = reverse != 0;
        config.offset_count = 0;
        if (std::strcmp(offsets, "-") != 0) {
            std::string text(offsets);
            size_t start = 0;
            while (start <= text.size()) {
                const size_t comma = text.find(',', start);
                const std::string pair = text.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                const size_t colon = pair.find(':');
                assert(colon != std::string::npos && config.offset_count < LightSettings::maxOffsets);
                config.offsets[config.offset_count].note = int16_t(std::stoi(pair.substr(0, colon)));
                config.offsets[config.offset_count].offset = int8_t(std::stoi(pair.substr(colon + 1)));
                ++config.offset_count;
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        }
        PianoLights lights;
        lights.configure(config, 0);
        assert(lights.position(uint8_t(note)) == expected);
        ++checked;
    }
    assert(checked >= 12 && "pixel position fixture must keep its rows");
}

int main() {
    sharesPixelPositionsWithControlPanel();
    rendersHandColorsForCurrentAndUpcomingLocalCues();
    PianoKeys physical;
    physical.feed({0x90, 60, 100});
    physical.feed({0x91, 60, 120});
    physical.feed({0x91, 64, 60});
    assert(physical.sequence == 3 && physical.latest == 64);
    physical.feed({0x90, 60, 0});
    assert(physical.held[60 - LightSettings::firstNote] == 2);
    physical.feed({0x81, 64, 40});
    assert(physical.held[64 - LightSettings::firstNote] == 0 && physical.sequence == 3);
    physical.feed({0xb1, 123, 0});
    assert(physical.held[60 - LightSettings::firstNote] == 0);
    const LightRgb marker{1, 2, 3};
    PianoLights keyboard;
    LightSettings keyboardConfig;
    keyboardConfig.color_mode = LightColorMode::Zones;
    keyboard.configure(keyboardConfig, 0);
    LightRgb keyboardPixels[LightSettings::maxPixels]{};
    assert(keyboard.testNote(60, 0, LightTest::Keyboard));
    assert(!keyboard.busy(0));
    assert(keyboard.renderFrame(keyboardPixels, 0));
    const LightRgb middleGreen{0, 32, 16};
    assert(keyboardPixels[79] == middleGreen);
    assert(keyboard.testNote(62, 20, LightTest::Keyboard));
    assert(keyboard.renderFrame(keyboardPixels, 20));
    assert(keyboardPixels[79] == off && keyboardPixels[83] == middleGreen);
    assert(keyboard.renderFrame(keyboardPixels, 1220) && keyboardPixels[83] == off);
    uint8_t wire[3]{};
    writePixel(marker, LightColorOrder::Grb, wire);
    assert(wire[0] == 2 && wire[1] == 1 && wire[2] == 3);
    writePixel(marker, LightColorOrder::Rbg, wire);
    assert(wire[0] == 1 && wire[1] == 3 && wire[2] == 2);
    PianoLights boot;
    assert(boot.selfTestEffects());
    LightRgb pixels[LightSettings::maxPixels]{};
    boot.command({false, 60, 1}, 0);
    assert(boot.wrongCount() == 0 && boot.renderFrame(pixels, 0) && pixels[79] == blue);
    followsAppCuesAndKeepsMidiSeparate();
    switchesBackgroundIndependently();
    blanksRepeatedAppCues();
    matchesAppCueVelocityWithoutLeakingItAcrossNotesOrSessions();
    rendersUpcomingPracticeNotesBelowCurrentAndWrongCues();
    drawsCountInSweepAndBeatPulse();
    marksLoopEndsAndPulsesOnRestart();
    rampsUpcomingPreviewWithDistance();
    appliesCalibrationAndUsesDefaultFreeplaySetting();
    rendersFadesAndMatchesSources();
    rendersPedalPulseAndPalettes();
    handlesStandbyStartupAndBlackout();
    rendersVisibleStartupSweep();
    preservesStartupAcrossInitialConfigLoad();
    crossfadesAppearanceChangesButKeepsInputImmediate();
    keepsHueAtTheLastVisibleFadeStep();
    previewsSmoothStandbyAnimations();
    previewsStandbyWithThePerformancePalette();
    adjustsStandbySpeedWithoutChangingTheBrightnessCurve();
    keepsCustomStandbyColorIndependentOfPerformance();
    movesAuroraWavesWithoutFlashingAndRespectsSpeed();
    usesInheritedAuroraColorsAndWakesOnPianoOrAppMidi();
    clearsPlaybackLightsWhileKeepingPhysicalKeys();
    usesSelectedFollowLighting();
    previewsEveryMappedKeyAndTestsRgbChannels();
    interpolatesBetweenGradientStopsInTheKeyboardRange();
    crossfadesWhenAnActiveGradientStopChanges();
    usesGradientStopsForInheritedFollowAndStandby();
    keepsTheStartupShapeWhenTheHeadsMeet();
    keepsStandbyFramesInSyncAcrossStripLengths();
    breathesThroughMoreLevelsAndKeepsRainbowHueUniform();
    blendsVelocityBetweenPaletteColours();
    showsVelocityPaletteAsStandbyGradient();
    animatesEveryStandbyEffectWithinItsBrightnessLimit();
    scalesStandbyBrightnessIndependently();
    appliesRainbowPaletteSpanAndOffset();
    usesConfiguredHandColorsForPracticeCues();
    flickersPulsesOnlyWhenConfigured();
    alternatesStandbyRoundingAcrossFrames();
    sweepsTheStandbyScanAlongTheStrip();
    softensPulseReleaseAndColorPreviewEdits();
    previewsMappedKeysOnly();
    animatesRainbowOnlyForPerformanceAndPalettePreviews();
    colorsNeighborsIndependentlyAndKeepsTheirFade();
    keepsIndependentFollowColorsForTheirNeighbors();
    derivesNoteDensityFromRecentPhysicalNoteOns();
}
