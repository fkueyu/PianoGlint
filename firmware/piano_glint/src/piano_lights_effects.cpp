#include "piano_lights.h"

// Effect slots, note animations and the palette/standby update loop.
void PianoLights::removeEffect(size_t index) {
    std::copy(effects + index + 1, effects + effectCount, effects + index);
    --effectCount;
}

void PianoLights::removeEffects(uint32_t sources) {
    auto *end = std::remove_if(effects, effects + effectCount, [sources](const Effect &effect) {
        return (channelMask(effect.channel) & sources) != 0;
    });
    effectCount = end - effects;
}

size_t PianoLights::effectIndex(uint8_t note, uint8_t channel) const {
    for (size_t i = 0; i < effectCount; ++i) {
        if (effects[i].note == note && effects[i].channel == channel) return i;
    }
    return effectCount;
}

void PianoLights::startEffect(uint8_t note, uint8_t channel, uint8_t velocity, uint32_t now, bool released) {
    const size_t index = effectIndex(note, channel);
    const Effect next{now, now, note, channel, velocity, released};
    if (index < effectCount) {
        effects[index] = next;
        return;
    }
    const size_t limit = config.light_mode == LightMode::Pulse ? maxPulses : maxEffects;
    if (effectCount >= limit) removeEffect(0);
    effects[effectCount++] = next;
}

void PianoLights::pedal(uint8_t channel, uint8_t value) {
    const uint32_t mask = channelMask(channel);
    if (value >= 10) {
        pedals |= mask;
        return;
    }
    pedals &= ~mask;
    if (config.light_mode != LightMode::Velocity && config.light_mode != LightMode::Pedal) return;
    for (size_t i = effectCount; i > 0; --i) {
        const Effect &effect = effects[i - 1];
        if (effect.channel == channel && effect.released) {
            removeEffect(i - 1);
            dirty = true;
        }
    }
}

void PianoLights::playNote(uint8_t note, uint8_t channel, bool on, uint8_t velocity, uint32_t now) {
    Key &key = keys[note - firstNote];
    const uint32_t mask = channelMask(channel);
    const bool visible = (visibleSources() & mask) && key.pixel >= 0;
    if (on) {
        const bool changed = !(key.held & mask) || key.velocity[channel] != velocity;
        key.held |= mask;
        key.velocity[channel] = velocity;
        if (!visible) return;
        if (animatedMode()) {
            startEffect(note, channel, velocity, now, false);
            dirty = true;
        } else {
            const size_t index = effectIndex(note, channel);
            if (index < effectCount) removeEffect(index);
            dirty = dirty || changed;
        }
    } else if (key.held & mask) {
        key.held &= ~mask;
        if (!visible) return;
        const size_t index = effectIndex(note, channel);
        if (index < effectCount) {
            if (config.light_mode == LightMode::Pulse || (pedals & mask)) {
                effects[index].released = true;
                effects[index].releasedAt = now;
            } else {
                removeEffect(index);
            }
        } else if (fadeDuration()) {
            startEffect(note, channel, key.velocity[channel], now, true);
        }
        dirty = true;
    }
}

void PianoLights::wrongNote(Key &key, uint8_t channel, bool on, uint32_t now) {
    if (key.cue) return;
    if (on) {
        if (!key.wrong || !key.wrongHeld) key.stopWrongAt = now + 5000;
        key.wrongHeld |= channelMask(channel - 16);
        key.wrong = true;
        ++wrongEvents;
        dirty = true;
    } else {
        key.wrongHeld &= ~channelMask(channel - 16);
        if (key.wrong && !key.wrongHeld) key.stopWrongAt = now;
    }
}

void PianoLights::midi(MidiMessage message, uint32_t now, bool physical) {
    transitionActive = false;
    const uint8_t kind = message.status & 0xf0;
    const uint8_t channel = (message.status & 0x0f) + (physical ? 16 : 0);
    if (kind == 0xb0 && message.first == 64) {
        activity(now);
        pedal(channel, message.second);
        return;
    }
    if (kind == 0xb0 && (message.first == 120 || message.first == 123)) {
        clearChannel(channel);
        clearWrong();
        if (!physical) clearCueNotes();
        dirty = true;
        return;
    }
    if ((kind != 0x80 && kind != 0x90) || !validNote(message.first)) return;
    activity(now);
    stopPreview(true);
    const uint8_t velocity = std::min<uint8_t>(127, message.second);
    const bool on = kind == 0x90 && velocity != 0;
    if (physical && on && !hasCues()) recordNoteOn(now);
    if (physical && hasCues()) {
        wrongNote(keys[message.first - firstNote], channel, on, now);
    } else if (!physical || config.freeplay || layoutPreview) {
        playNote(message.first, channel, on, velocity, now);
        if (layoutPreview) dirty = true;
    }
}

unsigned PianoLights::attackStrength(const Effect &effect) const {
    return config.light_mode == LightMode::Velocity ? effect.velocity : 127;
}

bool PianoLights::effectExpired(const Effect &effect, uint32_t now) const {
    if (config.light_mode == LightMode::Pulse) {
        return effect.released && elapsed(now, effect.releasedAt) >= config.mode_ms;
    }
    if (animatedMode()) {
        return elapsed(now, effect.started) >=
            (attackStrength(effect) * config.mode_ms + 126) / 127;
    }
    return elapsed(now, effect.releasedAt) >= fadeDuration();
}

void PianoLights::updateAnimation(uint32_t now, bool testPattern) {
    bool moving = false;
    for (size_t i = effectCount; i > 0; --i) {
        const auto &effect = effects[i - 1];
        if (effectExpired(effect, now)) {
            removeEffect(i - 1);
            dirty = true;
        } else if (config.light_mode != LightMode::Pulse || effect.released ||
                   !rendered || elapsed(lastFrame, effect.started) < config.mode_ms) {
            moving = true;
        }
    }
    if (moving && (config.light_mode == LightMode::Pulse || !rendered || elapsed(now, lastFrame) >= 40))
        dirty = true;
    if (hasCues()) {
        for (auto &key : keys) {
            if (key.wrong && static_cast<int32_t>(key.stopWrongAt - now) <= 0) {
                key.wrong = false;
                dirty = true;
            }
            if (key.cueBlankUntil && static_cast<int32_t>(key.cueBlankUntil - now) <= 0) {
                key.cueBlankUntil = 0;
                dirty = true;
            }
        }
    }
    if (startup) {
        if (elapsed(now, startupAt) >= startupDurationMs) startup = false;
        dirty = true;
    }
    if (testKey && !testActive(now)) {
        testKey = 0;
        dirty = true;
    }
    if (transitionActive) {
        if (elapsed(now, transitionStartedAt) >= crossfadeMs) transitionActive = false;
        dirty = true;
    }
    updateStandby(now);
    updatePaletteAnimation(now, testPattern);
}

bool PianoLights::allKeyPalettePreview() const {
    return palettePreview && !testKey && !hasCues() && !hasVisibleNotes() && !effectCount;
}

bool PianoLights::performancePaletteVisible() const {
    if (layoutPreview && !testKey) return hasMappedHeldNotes(pianoSources);
    if (hasCues() || config.light_mode == LightMode::Disabled) return false;
    return (!animatedMode() && hasVisibleNotes()) ||
        std::any_of(effects, effects + effectCount, [&](const Effect &effect) {
            return pixelFor(effect.note) >= 0;
        });
}

void PianoLights::updatePaletteAnimation(uint32_t now, bool testPattern) {
    expireNoteOns(now);
    const bool canAnimate = !testPattern && !startup && !standby && config.brightness;
    const bool animateRainbow = canAnimate && config.color_mode == LightColorMode::Rainbow &&
        config.rainbow_flow.enabled && ((layoutPreview && !testKey) ||
            (testKey && testMode == LightTest::Keyboard) || allKeyPalettePreview() || performancePaletteVisible());
    if (animateRainbow) {
        if (!rainbowActive) rainbowUpdatedAt = now;
        if (!rendered || elapsed(now, lastFrame) >= 40) dirty = true;
    }
    rainbowActive = animateRainbow;

    if (canAnimate && config.color_mode == LightColorMode::NoteDensity) {
        const unsigned density = noteDensityAmount();
        if (density != displayedNoteDensity && densityColor(density) != densityColor(displayedNoteDensity) &&
            performancePaletteVisible()) dirty = true;
    }
}

void PianoLights::advanceRainbow(uint32_t now) {
    const uint32_t interval = elapsed(now, rainbowUpdatedAt) % rainbowCycle;
    rainbowPhase = (rainbowPhase + interval * config.rainbow_flow.speed) % rainbowCycle;
    rainbowUpdatedAt = now;
}

unsigned PianoLights::rainbowShift() const { return rainbowActive ? rainbowPhase * 256 / rainbowCycle : 0; }

void PianoLights::expireNoteOns(uint32_t now) {
    while (recentNoteOnCount) {
        const unsigned oldest = (nextNoteOn + fullDensityNotes - recentNoteOnCount) % fullDensityNotes;
        if (elapsed(now, recentNoteOns[oldest]) < noteDensityWindowMs) break;
        --recentNoteOnCount;
    }
}

void PianoLights::recordNoteOn(uint32_t now) {
    // Keeping the latest sixteen events is sufficient to saturate the density palette.
    expireNoteOns(now);
    recentNoteOns[nextNoteOn] = now;
    nextNoteOn = (nextNoteOn + 1) % fullDensityNotes;
    recentNoteOnCount = std::min(fullDensityNotes, uint8_t(recentNoteOnCount + 1));
}

unsigned PianoLights::noteDensityAmount() const {
    return std::max(0, recentNoteOnCount - 1) * 255 / (fullDensityNotes - 1);
}

void PianoLights::updateStandby(uint32_t now) {
    if (layoutPreview || palettePreview || config.standby_mode == LightStandbyMode::Disabled) return;
    if (standby) {
        if (standbyPreview && static_cast<int32_t>(now - standbyPreviewUntil) >= 0) {
            standby = false;
            standbyPreview = false;
            hasActivity = true;
            lastActivity = now;
            dirty = true;
            return;
        }
        if (animatedStandby() && config.light_mode != LightMode::Disabled &&
            standbyHasColor() && (!rendered || elapsed(now, lastFrame) >= frameIntervalMs())) dirty = true;
        return;
    }
    if (!hasActivity) {
        lastActivity = now;
        hasActivity = true;
    }
    if (elapsed(now, lastActivity) < config.standby_seconds * 1000u) return;
    if (hasCues() || testKey || startup || effectCount) return;
    if (hasVisibleNotes()) {
        lastActivity = now;
        return;
    }
    standby = true;
    standbyAt = now;
    standbyPhase = 0;
    dirty = true;
}

