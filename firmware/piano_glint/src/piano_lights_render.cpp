#include "piano_lights.h"

// Frame rendering entry, note bookkeeping and palette activity helpers.
bool PianoLights::renderFrame(LightRgb (&pixels)[maxPixels], uint32_t now, bool testPattern) {
    if (rendered && elapsed(now, lastFrame) < frameIntervalMs()) return false;
    if (lastTestPattern != testPattern) dirty = true;
    if (!blackedOut || testPattern) updateAnimation(now, testPattern);
    if (!dirty) return false;
    dirty = false;
    rendered = true;
    lastFrame = now;
    lastTestPattern = testPattern;
    if (rainbowActive) advanceRainbow(now);
    displayedNoteDensity = noteDensityAmount();
    render(pixels, now, testPattern);
    if (transitionActive) {
        const uint32_t progress = std::min<uint32_t>(
            255, elapsed(now, transitionStartedAt) * 255 / crossfadeMs);
        const unsigned eased = smoothGain(progress);
        for (int index = 0; index < config.count; ++index) {
            pixels[index] = blendColor(transitionFrom[index], pixels[index], eased);
        }
    }
    std::copy_n(pixels, config.count, displayed);
    return true;
}

bool PianoLights::selfTestEffects() {
    const auto previous = config;
    const auto previousWrongCount = wrongEvents;
    LightSettings probe;
    probe.count = 4;
    probe.note_map[60 - firstNote] = 1;
    probe.note_map[61 - firstNote] = 2;
    probe.note_map[62 - firstNote] = 3;
    probe.velocity = true;
    probe.fade_ms = 500;
    probe.adjacent = 1;
    probe.freeplay = true;
    LightRgb pixels[maxPixels]{};
    const LightRgb off{}, blue{0, 0, 32}, red{32, 0, 0};
    clear();
    rendered = false;
    configure(probe, 0, false);
    const bool passed = [&] {
        appMidi({0x90, 60, 64}, 0);
        if (!renderFrame(pixels, 0) || pixels[1] != LightRgb{0, 0, 16}) return false;
        appMidi({0x80, 60, 0}, 20);
        if (!renderFrame(pixels, 270) || pixels[1] != LightRgb{0, 0, 8}) return false;
        command({false, 61, 1}, 300);
        pianoMidi({0x90, 62, 100}, 300);
        if (!renderFrame(pixels, 300) || pixels[2] != blue || pixels[3] != red) return false;
        clear();
        probe.light_mode = LightMode::Pedal;
        probe.mode_ms = 400;
        probe.adjacent = 0;
        configure(probe, 320, false);
        pianoMidi({0xb0, 64, 127}, 320);
        pianoMidi({0x90, 60, 127}, 320);
        pianoMidi({0x80, 60, 0}, 320);
        if (!renderFrame(pixels, 320) || pixels[1] != blue) return false;
        pianoMidi({0xb0, 64, 0}, 340);
        if (!renderFrame(pixels, 340) || pixels[1] != off) return false;
        probe.light_mode = LightMode::Pulse;
        probe.pulse_radius = 2;
        configure(probe, 400, false);
        pianoMidi({0x90, 60, 127}, 400);
        if (!renderFrame(pixels, 600) || pixels[2] == off) return false;
        pianoMidi({0x80, 60, 0}, 650);
        return renderFrame(pixels, 1050) && std::all_of(pixels, pixels + 4, [&](LightRgb pixel) {
            return pixel == off;
        });
    }();
    configure(previous, 0, false);
    clear();
    rendered = false;
    wrongEvents = previousWrongCount;
    return passed;
}

PianoLights::PianoLights() { configure(config, 0); hasActivity = false; }

bool PianoLights::validNote(uint8_t note) { return note >= firstNote && note <= lastNote; }

uint32_t PianoLights::channelMask(uint8_t channel) { return uint32_t{1} << channel; }

uint32_t PianoLights::elapsed(uint32_t now, uint32_t then) {
    // Valid for millis() wraparound and events stamped after the frame's clock sample.
    return static_cast<uint32_t>(std::max(int32_t{0}, static_cast<int32_t>(now - then)));
}

bool PianoLights::sameLayout(const LightSettings &value) const {
    if (config.count != value.count || config.start != value.start || config.reverse != value.reverse ||
        config.density != value.density || config.note_min != value.note_min ||
        config.note_max != value.note_max || config.offset_count != value.offset_count) return false;
    for (size_t i = 0; i < config.offset_count; ++i) {
        if (config.offsets[i].note != value.offsets[i].note ||
            config.offsets[i].offset != value.offsets[i].offset) return false;
    }
    return std::equal(config.note_map, config.note_map + LightSettings::noteCount, value.note_map);
}

int PianoLights::pixelFor(uint8_t note) const { return keys[note - firstNote].pixel; }

bool PianoLights::hasMappedKeys() const {
    return std::any_of(std::begin(keys), std::end(keys), [](const auto &key) { return key.pixel >= 0; });
}

uint32_t PianoLights::visibleSources() const {
    if (hasCues() || config.light_mode == LightMode::Disabled) return 0;
    return (explicitCues ? 0 : appSources) | (config.freeplay ? pianoSources : 0);
}

bool PianoLights::hasMappedHeldNotes(uint32_t sources) const {
    for (const auto &key : keys) {
        if ((key.held & sources) && key.pixel >= 0) return true;
    }
    return false;
}

bool PianoLights::hasVisibleNotes() const { return hasMappedHeldNotes(visibleSources()); }

void PianoLights::startCrossfade(uint32_t now) {
    std::copy_n(displayed, config.count, transitionFrom);
    transitionStartedAt = now;
    transitionActive = true;
}

LightRgb PianoLights::blendColor(LightRgb from, LightRgb to, unsigned amount) {
    const auto channel = [amount](uint8_t start, uint8_t end) {
        return static_cast<uint8_t>((start * (255 - amount) + end * amount + 127) / 255);
    };
    return {channel(from.r, to.r), channel(from.g, to.g), channel(from.b, to.b)};
}

void PianoLights::activity(uint32_t now) {
    if (blackedOut || standby) dirty = true;
    blackedOut = standby = standbyPreview = false;
    hasActivity = true;
    lastActivity = now;
}

void PianoLights::stopPreview(bool allowKeyboard) {
    if (startup || testKey) dirty = true;
    startup = false;
    if (!allowKeyboard || testMode != LightTest::Keyboard) testKey = 0;
}

bool PianoLights::testActive(uint32_t now) const {
    const uint32_t duration = testMode == LightTest::Channels ? 3000 : 1200;
    return testKey && elapsed(now, testedAt) < duration;
}

bool PianoLights::animatedMode() const {
    return config.light_mode == LightMode::Velocity || config.light_mode == LightMode::Pedal ||
        config.light_mode == LightMode::Pulse;
}

bool PianoLights::animatedStandby() const {
    switch (config.standby_mode) {
    case LightStandbyMode::Breathe:
    case LightStandbyMode::Scan:
    case LightStandbyMode::DualScan:
    case LightStandbyMode::Aurora:
    case LightStandbyMode::Wave:
    case LightStandbyMode::LavaLamp:
    case LightStandbyMode::ColorRipple:
    case LightStandbyMode::Stardust:
    case LightStandbyMode::Fireworks:
    case LightStandbyMode::RainbowCycle:
        return true;
    default:
        return false;
    }
}

uint32_t PianoLights::fadeDuration() const {
    if (config.light_mode == LightMode::Fading) return config.mode_ms;
    return config.light_mode == LightMode::Custom ? config.fade_ms : 0;
}

void PianoLights::clearWrong() {
    for (auto &key : keys) {
        key.wrong = false;
        key.wrongHeld = 0;
    }
}

void PianoLights::clearCueNotes() {
    for (auto &key : keys) {
        key.cue = key.cueVelocity = key.pendingVelocity = 0;
        key.cueOffAt = key.cueBlankUntil = 0;
    }
    cueCount = 0;
    upcomingCues.reset();
    practiceHands = upcomingHands = {};
    clearWrong();
    dirty = true;
}

void PianoLights::clearPianoNotes() {
    clearNotes(pianoSources);
    recentNoteOnCount = 0;
}

void PianoLights::clearChannel(uint8_t channel) {
    clearNotes(channelMask(channel));
}

void PianoLights::clearNotes(uint32_t sources) {
    for (auto &key : keys) key.held &= ~sources;
    pedals &= ~sources;
    removeEffects(sources);
}

