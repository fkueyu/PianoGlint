#include "piano_lights.h"

#include "piano_lights.h"

const LightSettings &PianoLights::settings() const { return config; }

bool PianoLights::hasCues() const { return cueCount != 0; }

bool PianoLights::palettePreviewActive() const { return palettePreview; }

bool PianoLights::busy(uint32_t now) const { return hasCues() || hasVisibleNotes() || (testMode != LightTest::Keyboard && testActive(now)); }

unsigned PianoLights::wrongCount() const { return wrongEvents; }

bool PianoLights::mappedKey(uint8_t note) const { return validNote(note) && pixelFor(note) >= 0; }

int PianoLights::segmentOffset(uint8_t note) const {
    int offset = 0;
    for (size_t i = 0; i < config.offset_count; ++i) {
        if (note > config.offsets[i].note) offset += config.offsets[i].offset;
    }
    return offset;
}

int PianoLights::position(uint8_t note) const {
    if (note < firstNote || note > lastNote) return -1;
    const int overrideIndex = config.note_map[note - firstNote];
    if (overrideIndex != LightSettings::unmapped) return overrideIndex;
    // The lowest configured key sits on `start`; density stretches the keys
    // above it, and segment corrections move both sides by the same amount.
    const int base = (config.density * (note - 20)) / 72;
    const int anchor = (config.density * (config.note_min - 20)) / 72;
    const int offset = segmentOffset(note) - segmentOffset(config.note_min);
    const int stretch = base - anchor;
    return config.reverse ? static_cast<int>(config.start) - stretch + offset
                          : static_cast<int>(config.start) + stretch - offset;
}

void PianoLights::configure(const LightSettings &value, uint32_t now, bool animate) {
    const bool preserveStartup = startup && !testKey && !hasCues() && !hasVisibleNotes();
    const uint32_t preservedStartupAt = startupAt;
    const bool structural = !sameLayout(value);
    const bool crossfade = animate && rendered && !structural && !startup && !testKey &&
        !hasCues() && !blackedOut && !standby;
    const bool modeChanged = config.light_mode != value.light_mode || config.mode_ms != value.mode_ms;
    if (structural) clear();
    if (config.freeplay && !value.freeplay) clearPianoNotes();
    if (modeChanged || (config.light_mode == LightMode::Custom && config.fade_ms != value.fade_ms)) {
        effectCount = 0;
    }
    config = value;
    for (uint8_t note = firstNote; note <= lastNote; ++note) {
        const int index = position(note);
        keys[note - firstNote].pixel = note >= config.note_min && note <= config.note_max &&
            index >= 0 && index < config.count ? index : -1;
    }
    if (modeChanged && animatedMode() && !hasCues()) {
        for (uint8_t note = firstNote; note <= lastNote; ++note) {
            const Key &key = keys[note - firstNote];
            for (uint32_t held = key.held & visibleSources(); held; held &= held - 1) {
                const uint8_t channel = __builtin_ctz(held);
                startEffect(note, channel, key.velocity[channel], now, false);
            }
        }
    }
    activity(now);
    if (preserveStartup) {
        startup = true;
        startupAt = preservedStartupAt;
    }
    if (crossfade) startCrossfade(now);
    dirty = true;
}

void PianoLights::clear() {
    for (auto &key : keys) {
        const int pixel = key.pixel;
        key = {};
        key.pixel = pixel;
    }
    cueCount = effectCount = 0;
    upcomingCues.reset();
    practiceHands = upcomingHands = {};
    recentNoteOnCount = 0;
    rainbowPhase = 0;
    rainbowActive = false;
    explicitCues = blackedOut = startup = standby = standbyPreview = hasActivity = false;
    testKey = 0;
    pedals = 0;
    transitionActive = false;
    dirty = true;
}

void PianoLights::blackout() {
    clear();
    layoutPreview = false;
    palettePreview = false;
    blackedOut = true;
}

void PianoLights::startAnimation(uint32_t now) {
    if (hasCues() || hasVisibleNotes()) return;
    transitionActive = false;
    activity(now);
    startup = true;
    startupAt = now;
    dirty = true;
}

bool PianoLights::previewStandby(uint32_t now) {
    if (layoutPreview || palettePreview || blackedOut || startup || testKey || hasCues() || hasVisibleNotes() ||
        config.light_mode == LightMode::Disabled || !standbyHasColor()) return false;
    transitionActive = false;
    standby = true;
    standbyAt = now;
    standbyPhase = 0;
    standbyPreview = true;
    standbyPreviewUntil = now + standbyPreviewMs;
    dirty = true;
    return true;
}

bool PianoLights::testNote(uint8_t note, uint32_t now, LightTest test) {
    if (!validNote(note) || pixelFor(note) < 0) return false;
    transitionActive = false;
    if (test != LightTest::Keyboard) effectCount = 0;
    activity(now);
    startup = false;
    testKey = note;
    testMode = test;
    testedAt = now;
    dirty = true;
    return true;
}

bool PianoLights::setLayoutPreview(bool enabled, uint32_t now) {
    if (enabled && !hasMappedKeys()) return false;
    stopPreview();
    transitionActive = false;
    layoutPreview = enabled;
    if (enabled) palettePreview = false;
    activity(now);
    dirty = true;
    return true;
}

bool PianoLights::setPalettePreview(bool enabled, uint32_t now) {
    if (enabled && (layoutPreview || !hasMappedKeys())) return false;
    if (enabled) stopPreview();
    transitionActive = false;
    palettePreview = enabled;
    activity(now);
    dirty = true;
    return true;
}

void PianoLights::command(LightCommand command, uint32_t now) {
    this->command(command, now, now);
}

void PianoLights::command(LightCommand command, uint32_t now, uint32_t receivedAt) {
    transitionActive = false;
    if (command.clear) {
        clear();
        return;
    }
    if (!validNote(command.note)) return;

    activity(now);
    stopPreview(true);
    auto &key = keys[command.note - firstNote];
    const bool on = (command.code & 0x0f) != 0;
    if (!explicitCues || (on && !hasCues())) {
        effectCount = 0;
        clearPianoNotes();
        explicitCues = true;
        dirty = true;
    }
    if (on) {
        const uint8_t group = command.code >> 4 ? 2 : 1;
        // The App can batch cue-off and cue-on for a repeated note before one
        // frame renders; keep the cue dark for one frame so the repeat is visible.
        const bool retrigger = key.cue != 0 ||
            (key.cueOffAt && static_cast<int32_t>(receivedAt - key.cueOffAt) >= 0 &&
             receivedAt - key.cueOffAt <= cueRetriggerWindowMs);
        if (!key.cue) cueOrder[cueCount++] = command.note;
        if (key.cue != group) {
            key.cueAt = receivedAt;
            key.cueVelocity = receivedAt - key.noteOnAt <= cueVelocityWindowMs ? key.pendingVelocity : 0;
            key.pendingVelocity = 0;
        }
        key.cue = group;
        if (retrigger) key.cueBlankUntil = receivedAt + cueRetriggerGapMs;
        key.wrong = false;
        dirty = true;
    } else if (key.cue) {
        const auto item = std::find(cueOrder, cueOrder + cueCount, command.note);
        std::copy(item + 1, cueOrder + cueCount, item);
        --cueCount;
        key.cue = 0;
        key.cueVelocity = 0;
        key.cueOffAt = receivedAt;
        dirty = true;
    }
    if (!hasCues()) clearWrong();
}

void PianoLights::appMidi(MidiMessage message, uint32_t now) { midi(message, now, false); }

void PianoLights::pianoMidi(MidiMessage message, uint32_t now) { midi(message, now, true); }

void PianoLights::appCueMidi(MidiMessage message, uint32_t now, uint32_t receivedAt) {
    const uint8_t kind = message.status & 0xf0;
    if ((kind == 0x90 || kind == 0x80) && validNote(message.first)) {
        auto &key = keys[message.first - firstNote];
        if (kind == 0x90 && message.second) {
            // Note On and cue can arrive in either order or in adjacent BLE writes.
            if (key.cue && !key.cueVelocity && receivedAt - key.cueAt <= cueVelocityWindowMs) {
                key.cueVelocity = message.second;
                key.pendingVelocity = 0;
                dirty = true;
            } else {
                key.noteOnAt = receivedAt;
                key.pendingVelocity = message.second;
            }
        } else {
            key.pendingVelocity = 0;
        }
    }
    appMidi(message, now);
}

void PianoLights::setPracticeHands(const std::bitset<LightSettings::noteCount> &left, const std::bitset<LightSettings::noteCount> &right) {
    practiceHands = {left, right};
    dirty = true;
}

void PianoLights::setUpcomingCues(const std::bitset<LightSettings::noteCount> &notes, const std::bitset<LightSettings::noteCount> &left, const std::bitset<LightSettings::noteCount> &right, uint8_t brightnessPercent) {
    upcomingCues = notes;
    upcomingHands = {left, right};
    upcomingBrightness = brightnessPercent;
    dirty = true;
}

void PianoLights::endPracticeCues() {
    clearCueNotes();
    explicitCues = false;
}

void PianoLights::clearAppNotes() {
    clearNotes(appSources);
    dirty = true;
}

void PianoLights::pianoDisconnected() { clear(); }

void PianoLights::invalidateFrame() { dirty = true; }

void PianoLights::setLoopMarker(bool active, bool pulse) {
    if (loopMarker == active && loopPulse == pulse) return;
    loopMarker = active;
    loopPulse = pulse;
    dirty = true;
}

void PianoLights::setBeat(const LightBeat &value) {
    if (beat.countIn == value.countIn && beat.index == value.index && beat.total == value.total &&
        beat.accent == value.accent && beat.pulse == value.pulse) return;
    beat = value;
    dirty = true;
}

void PianoLights::setUpcomingApproach(uint32_t remainingMs) {
    const unsigned ramp = remainingMs >= upcomingRampWindowMs
        ? upcomingRampMinPercent
        : upcomingRampMinPercent +
              (100 - upcomingRampMinPercent) * (upcomingRampWindowMs - remainingMs) / upcomingRampWindowMs;
    const uint8_t quantized = static_cast<uint8_t>(ramp / 5 * 5);
    if (quantized == upcomingRamp) return;
    upcomingRamp = quantized;
    dirty = true;
}

