// Light synthesis: MIDI notes to pixels, standby effects and previews.
#pragma once

#include <algorithm>
#include <bitset>
#include <math.h>
#include "ble_midi.h"
#include "light_config.h"

enum class LightTest : uint8_t { Note, Channels, Keyboard };

// Visual metronome state for the strip: a count-in sweep and a beat pulse.
struct LightBeat {
    bool countIn = false;
    unsigned index = 0;
    unsigned total = 0;
    bool accent = false;
    uint8_t pulse = 0;
};

class PianoLights {
public:
    static constexpr uint8_t firstNote = LightSettings::firstNote;
    static constexpr uint8_t lastNote = LightSettings::lastNote;
    static constexpr size_t maxPixels = LightSettings::maxPixels;
    static constexpr uint8_t defaultUpcomingBrightness = 30;

    const LightSettings &settings() const;
    // An App cue remains active until the App turns it off or clears the session.
    bool hasCues() const;
    bool palettePreviewActive() const;
    bool busy(uint32_t now) const;
    unsigned wrongCount() const;
    bool mappedKey(uint8_t note) const;

    int position(uint8_t note) const;

    // Call with a validated configuration on the same task that processes MIDI.
    void configure(const LightSettings &value, uint32_t now, bool animate = true);

    void clear();

    void blackout();

    void startAnimation(uint32_t now);

    bool previewStandby(uint32_t now);

    bool testNote(uint8_t note, uint32_t now, LightTest test = LightTest::Note);

    bool setLayoutPreview(bool enabled, uint32_t now);

    bool setPalettePreview(bool enabled, uint32_t now);

    void command(LightCommand command, uint32_t now = 0);

    void command(LightCommand command, uint32_t now, uint32_t receivedAt);

    void appMidi(MidiMessage message, uint32_t now = 0);
    void pianoMidi(MidiMessage message, uint32_t now);

    void appCueMidi(MidiMessage message, uint32_t now, uint32_t receivedAt);

    void setPracticeHands(const std::bitset<LightSettings::noteCount> &left,
                          const std::bitset<LightSettings::noteCount> &right);

    void setUpcomingCues(const std::bitset<LightSettings::noteCount> &notes,
                         const std::bitset<LightSettings::noteCount> &left = {},
                         const std::bitset<LightSettings::noteCount> &right = {},
                         uint8_t brightnessPercent = defaultUpcomingBrightness);

    void endPracticeCues();

    void clearAppNotes();

    void pianoDisconnected();

    void invalidateFrame();

    // A/B repeat: dim dots on both strip ends while the loop is active and a
    // short brighter pulse after each restart.
    void setLoopMarker(bool active, bool pulse);

    // Scale the preview of the next group by the time left before it starts.
    void setUpcomingApproach(uint32_t remainingMs);

    // Beat grid overlay: count-in sweep, then a fading pulse on both ends.
    void setBeat(const LightBeat &beat);

    // The strip consumes a rendered frame on the main task when DMA is ready.
    bool renderFrame(LightRgb (&pixels)[maxPixels], uint32_t now, bool testPattern = false);

    // Run before MIDI input is enabled; no physical pixels are written.
    bool selfTestEffects();

    PianoLights();
private:
    static constexpr size_t maxEffects = 32;
    static constexpr size_t maxPulses = 16;
    static constexpr uint32_t standbyPreviewMs = 10000;
    static constexpr uint32_t crossfadeMs = 450;
    static constexpr uint32_t startupTravelMs = 1000;
    static constexpr uint32_t startupDurationMs = 1600;
    static constexpr uint32_t rainbowCycle = 8000 * 100;  // Phase units are milliseconds times speed percent.
    static constexpr uint32_t noteDensityWindowMs = 1000;
    // Captured App packets paired across writes were at most 18 ms apart.
    static constexpr uint32_t cueVelocityWindowMs = 25;
    // Repeated App cues must leave a visible gap; off/on pairs arrive together.
    static constexpr uint32_t cueRetriggerGapMs = 30;
    static constexpr uint32_t cueRetriggerWindowMs = 60;
    static constexpr uint32_t upcomingRampWindowMs = 1000;
    static constexpr unsigned upcomingRampMinPercent = 35;
    static constexpr uint8_t waitingCueVelocity = 64;
    static constexpr uint8_t fullDensityNotes = 16;
    static constexpr uint32_t appSources = 0x0000ffff;
    static constexpr uint32_t pianoSources = 0xffff0000;

    struct Key {
        uint32_t held = 0;
        uint16_t wrongHeld = 0;
        uint8_t velocity[32]{};
        uint32_t stopWrongAt = 0;
        uint32_t noteOnAt = 0, cueAt = 0;
        uint32_t cueOffAt = 0, cueBlankUntil = 0;
        int16_t pixel = -1;
        uint8_t cue = 0;
        uint8_t cueVelocity = 0, pendingVelocity = 0;
        bool wrong = false;
    };

    struct Effect {
        uint32_t started = 0;
        uint32_t releasedAt = 0;
        uint8_t note = 0;
        uint8_t channel = 0;
        uint8_t velocity = 0;
        bool released = false;
    };

    LightSettings config;
    Key keys[LightSettings::noteCount]{};
    uint8_t cueOrder[LightSettings::noteCount]{};
    std::bitset<LightSettings::noteCount> upcomingCues;
    uint8_t upcomingBrightness = defaultUpcomingBrightness;
    uint8_t upcomingRamp = 100;  // Percent of the upcoming brightness. 
    struct HandCues {
        std::bitset<LightSettings::noteCount> left, right;
    } practiceHands, upcomingHands;
    Effect effects[maxEffects]{};
    uint32_t recentNoteOns[fullDensityNotes]{};
    size_t cueCount = 0;
    size_t effectCount = 0;
    uint8_t recentNoteOnCount = 0, nextNoteOn = 0;
    unsigned displayedNoteDensity = 0;
    uint32_t pedals = 0;
    unsigned wrongEvents = 0;
    bool loopMarker = false, loopPulse = false;
    LightBeat beat;
    bool explicitCues = false, dirty = true, rendered = false, blackedOut = false, lastTestPattern = false;
    bool startup = false, hasActivity = false, standby = false, standbyPreview = false;
    bool transitionActive = false;
    bool rainbowActive = false;
    uint8_t testKey = 0;
    LightTest testMode = LightTest::Note;
    bool layoutPreview = false;
    bool palettePreview = false;
    mutable uint8_t standbyPhase = 0;
    uint32_t lastFrame = 0, lastActivity = 0, standbyAt = 0, standbyPreviewUntil = 0;
    uint32_t startupAt = 0, testedAt = 0, transitionStartedAt = 0;
    uint32_t rainbowPhase = 0, rainbowUpdatedAt = 0;
    LightRgb displayed[maxPixels]{};
    LightRgb transitionFrom[maxPixels]{};

    static bool validNote(uint8_t note);
    static uint32_t channelMask(uint8_t channel);
    static uint32_t elapsed(uint32_t now, uint32_t then);

    bool sameLayout(const LightSettings &value) const;

    int pixelFor(uint8_t note) const;

    // Segment correction applied to every key above a threshold.
    int segmentOffset(uint8_t note) const;

    bool hasMappedKeys() const;

    uint32_t visibleSources() const;

    bool hasMappedHeldNotes(uint32_t sources) const;

    bool hasVisibleNotes() const;

    void startCrossfade(uint32_t now);

    static LightRgb blendColor(LightRgb from, LightRgb to, unsigned amount);

    void activity(uint32_t now);

    void stopPreview(bool allowKeyboard = false);

    bool testActive(uint32_t now) const;

    bool animatedMode() const;

    bool animatedStandby() const;

    uint32_t fadeDuration() const;

    void clearWrong();

    void clearCueNotes();

    void clearPianoNotes();

    void clearChannel(uint8_t channel);

    void clearNotes(uint32_t sources);

    void removeEffect(size_t index);

    void removeEffects(uint32_t sources);

    size_t effectIndex(uint8_t note, uint8_t channel) const;

    void startEffect(uint8_t note, uint8_t channel, uint8_t velocity, uint32_t now, bool released);

    void pedal(uint8_t channel, uint8_t value);

    void playNote(uint8_t note, uint8_t channel, bool on, uint8_t velocity, uint32_t now);

    void wrongNote(Key &key, uint8_t channel, bool on, uint32_t now);

    void midi(MidiMessage message, uint32_t now, bool physical);

    unsigned attackStrength(const Effect &effect) const;

    bool effectExpired(const Effect &effect, uint32_t now) const;

    void updateAnimation(uint32_t now, bool testPattern);

    bool allKeyPalettePreview() const;

    bool performancePaletteVisible() const;

    void updatePaletteAnimation(uint32_t now, bool testPattern);

    void advanceRainbow(uint32_t now);

    unsigned rainbowShift() const;

    // Maps a note position to the selected palette's phase (0-255), including
    // the configured span and start offset.
    unsigned rainbowPosition(unsigned position, unsigned span) const;

    // Palette colour at a full-scale phase; callers apply brightness.
    LightRgb rainbowColor(uint8_t index) const;

    void expireNoteOns(uint32_t now);

    void recordNoteOn(uint32_t now);

    unsigned noteDensityAmount() const;

    void updateStandby(uint32_t now);

    static void lighten(LightRgb &dst, LightRgb src);

    static uint8_t peak(LightRgb color);

    static LightRgb rainbow(unsigned hue, uint8_t full);

    LightRgb rainbow(unsigned hue) const;

    LightRgb gradientColor(uint8_t note) const;

    LightRgb velocityColor(uint8_t velocity) const;

    // The idle/preview view of velocity rainbow: the palette's low-to-high
    // range spread across the keyboard, without gradient stops.
    LightRgb velocityRangeColor(uint8_t note) const;

    LightRgb densityColor(unsigned amount) const;

    unsigned previewDensityAmount(uint8_t note) const;

    LightRgb pitchColor(uint8_t note, uint8_t velocity, unsigned rainbowShift = 0, unsigned density = 0) const;

    LightRgb performanceColor(uint8_t note, uint8_t velocity) const;

    LightRgb previewColor(uint8_t note) const;

    LightRgb noteColor(uint8_t note, uint8_t velocity) const;

    void renderPulse(LightRgb *pixels, const Effect &effect, uint32_t now) const;

    void renderStartup(LightRgb *pixels, LightRgb firstColor, uint32_t now) const;

    static LightRgb scaledHueSafe(LightRgb color, unsigned gain, unsigned full);

    static unsigned standalonePaletteNote(unsigned index, unsigned count, uint8_t low, uint8_t high,
                                          bool reverse);

    uint8_t standbyNote(unsigned index) const;

    LightRgb standbyBaseColor(unsigned index) const;

    bool standbyInheritsRainbow() const;

    uint8_t standbyPalettePeak() const;

    bool standbyHasColor() const;

    static unsigned smoothGain(unsigned value);

    static float easedTravel(float phase);

    static unsigned softBand(int distance, int width);

    static LightRgb scaledAnimation(LightRgb color, unsigned gain, unsigned full);

    // Standby uses only 2..32 of the strip's 255 levels, so rounding to whole
    // levels leaves about thirty visible steps in a slow breath. The remainder
    // is spread over successive frames instead: consecutive frames alternate
    // between the two nearest levels, and pixels that share a level also share
    // the rounding, so the strip never shows per-LED brightness or hue noise.
    // Every pixel is scaled by the same factor, which keeps its own hue.
    static LightRgb ditheredAnimation(LightRgb color, unsigned gain, unsigned full, unsigned phase);

    // Standby steps at 1/255 of the strip, so it renders several times faster
    // than the performance effects are sampled. That keeps the rounding
    // alternation around 80 Hz, where it blends into a steady level.
    static constexpr uint32_t standbyFrameMs = 6;

    uint32_t frameIntervalMs() const;

    uint32_t standbyPeriod(uint32_t normalMs) const;

    // Standby effects run on a scaled clock so one speed setting applies to
    // every animation. The hash and level helpers keep the per-frame work
    // bounded: effects compute their geometry outside the pixel loop.
    uint32_t standbyClock(uint32_t now) const;

    static uint32_t hash32(uint32_t value);

    unsigned standbyLimit() const;

    unsigned standbyBreathLevel(uint32_t now) const;

    void renderBreath(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                      unsigned ditherPhase) const;

    // A few broad curtains of light drift along the strip at different
    // speeds, swell and dim independently, and add up where they cross. A
    // faint base plus a slow ray texture keep the strip from going flat or
    // fully dark. The palette supplies the colour, so a gradient or rainbow
    // performance palette gives the curtains different colours as they move.
    void renderAurora(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                      unsigned ditherPhase) const;

    void renderStandby(LightRgb *pixels, uint32_t now) const;

    // WLED-style sweep: a solid bar with a sharp head and a short soft tail
    // behind it. The bar has no internal gradient, so it needs no dithering
    // except in the tail; the tail fades out near the ends, where the bar
    // reverses direction.
    void renderScan(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                    unsigned ditherPhase) const;

    // A broad crest travels from one end to the other and back over eight
    // seconds, with a faint base so the strip never goes fully dark.
    void renderWave(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                    unsigned ditherPhase) const;

    // Four wide blobs drift at different speeds and swell independently. The
    // blobs overlap instead of adding up, so the palette colour stays readable.
    void renderLavaLamp(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                        unsigned ditherPhase) const;

    // Three staggered rings expand from pseudo-random centres and fade out, so
    // a new ripple starts before the previous one leaves the strip.
    void renderColorRipple(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                           unsigned ditherPhase) const;

    // Each pixel owns a pseudo-random period and phase, so twinkles stay
    // sparse and never pulse in lockstep.
    void renderStardust(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                        unsigned ditherPhase) const;

    // Two bursts alternate: a bright core, then a cluster of sparks that
    // spreads outward and fades.
    void renderFireworks(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                         unsigned ditherPhase) const;

    // The hue spread turns along the strip so the rainbow travels.
    void renderRainbowCycle(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                            unsigned ditherPhase) const;

    void render(LightRgb *pixels, uint32_t now, bool testPattern) const;

    void renderNotes(LightRgb *pixels, uint32_t now, LightRgb groupOne, LightRgb groupTwo, LightRgb wrong) const;
};

