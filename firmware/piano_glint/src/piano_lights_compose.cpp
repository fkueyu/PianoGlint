#include "piano_lights.h"

// Standby scan and note compositing (render/renderNotes).
void PianoLights::renderScan(LightRgb *pixels, uint32_t now, unsigned master, unsigned full, unsigned ditherPhase) const {
    const uint32_t cycleMs = standbyPeriod(8000);
    const uint32_t phase = elapsed(now, standbyAt) % cycleMs;
    const uint32_t travel = std::min(phase, cycleMs - phase);
    const float fraction = 2.0f * travel / cycleMs;
    const float length = std::max(3.0f, config.count / 14.0f);
    const float tail = std::max(3.0f, config.count / 22.0f);
    const float span = std::max(1.0f, config.count - length);
    const float head = span * easedTravel(fraction);
    const bool forward = phase < cycleMs / 2;
    const bool dual = config.standby_mode == LightStandbyMode::DualScan;
    // The tail would swap sides when the bar reverses, so it fades out
    // towards the ends instead of popping.
    const float tailStrength = std::min(1.0f, 8.0f * fraction * (1.0f - fraction));
    const auto shape = [&](unsigned index, float left, bool advances) {
        const float right = left + length;
        float coverage = std::max(0.0f, std::min(index + 1.0f, right) - std::max(float(index), left));
        if (!tailStrength) return coverage;
        const float behind = advances ? left - float(index) : float(index + 1) - right;
        if (behind < 0.0f || behind >= tail) return coverage;
        const float t = 1.0f - behind / tail;
        return std::max(coverage, tailStrength * t * t * (3.0f - 2.0f * t));
    };
    const float mirror = config.count - head - length;
    for (unsigned index = 0; index < config.count; ++index) {
        float coverage = shape(index, head, forward);
        if (dual) coverage = std::max(coverage, shape(index, mirror, !forward));
        if (coverage <= 0.0f) continue;
        const unsigned level = static_cast<unsigned>(coverage * 255.0f + 0.5f);
        pixels[index] = ditheredAnimation(standbyBaseColor(index), master * level, full, ditherPhase);
    }
}

void PianoLights::render(LightRgb *pixels, uint32_t now, bool testPattern) const {
    const auto groupOne = scaledHueSafe(config.color_a, config.brightness, 255);
    const auto groupTwo = scaledHueSafe(config.color_b, config.brightness, 255);
    const auto wrong = scaledHueSafe(config.color_wrong, config.brightness, 255);
    const auto background = config.background_enabled
        ? scaledHueSafe(config.background, config.brightness * config.background_level, 25500)
        : LightRgb{};
    const bool layout = layoutPreview && !testPattern && !testKey;
    const bool palette = !testPattern && allKeyPalettePreview();
    std::fill_n(pixels, config.count, blackedOut || layout || palette ? LightRgb{} : background);
    if (testPattern) {
        if (pixelFor(21) >= 0) pixels[pixelFor(21)] = wrong;
        if (pixelFor(60) >= 0) pixels[pixelFor(60)] = groupOne;
        if (pixelFor(108) >= 0) pixels[pixelFor(108)] = groupTwo;
        return;
    }
    if (blackedOut) return;
    if (layout) {
        bool focused = false;
        for (uint8_t note = firstNote; note <= lastNote; ++note) {
            const auto &key = keys[note - firstNote];
            if (key.pixel < 0 || !(key.held & pianoSources)) continue;
            focused = true;
            for (uint32_t held = key.held & pianoSources; held; held &= held - 1) {
                const uint8_t channel = __builtin_ctz(held);
                lighten(pixels[key.pixel], performanceColor(note, key.velocity[channel]));
            }
        }
        if (focused) return;
    }
    if (layout || palette) {
        for (uint8_t note = config.note_min; note <= config.note_max; ++note) {
            const int pixel = pixelFor(note);
            if (pixel >= 0) pixels[pixel] = previewColor(note);
        }
        return;
    }
    if (standby) {
        renderStandby(pixels, now);
    } else if (startup) {
        renderStartup(pixels, groupOne, now);
    } else {
        if (config.light_mode != LightMode::Disabled ||
            (hasCues() && config.follow.mode == FollowLightMode::Custom)) {
            renderNotes(pixels, now, groupOne, groupTwo, wrong);
        }
        if (beat.countIn && beat.total) {
            const unsigned span = std::min<unsigned>(
                config.count, (unsigned(beat.index + 1) * config.count + beat.total - 1) / (beat.total * 2));
            const unsigned level = std::max<unsigned>(6, config.brightness * (beat.accent ? 30 : 18) / 100);
            const LightRgb marker{static_cast<uint8_t>(level), static_cast<uint8_t>(level),
                                  static_cast<uint8_t>(level)};
            for (unsigned i = 0; i < span; ++i) {
                pixels[i] = marker;
                pixels[config.count - 1 - i] = marker;
            }
        } else if (beat.pulse) {
            const unsigned base = config.brightness * (beat.accent ? 45 : 25) / 100;
            const unsigned level = base * beat.pulse / 100;
            const LightRgb marker{static_cast<uint8_t>(level), static_cast<uint8_t>(level),
                                  static_cast<uint8_t>(level)};
            const int width = std::min<int>(3, config.count);
            for (int i = 0; i < width; ++i) {
                pixels[i] = marker;
                pixels[config.count - 1 - i] = marker;
            }
        }
        if (loopMarker && config.count >= 2) {
            const unsigned level = std::max<unsigned>(8, config.brightness * (loopPulse ? 45 : 12) / 100);
            const LightRgb marker{static_cast<uint8_t>(level), static_cast<uint8_t>(level),
                                  static_cast<uint8_t>(level)};
            pixels[0] = marker;
            pixels[config.count - 1] = marker;
        }
        if (testKey) {
            if (testMode == LightTest::Keyboard) {
                pixels[pixelFor(testKey)] = previewColor(testKey);
            } else if (testMode == LightTest::Channels) {
                auto low = config.note_min, high = config.note_max;
                while (low < testKey && pixelFor(low) < 0) ++low;
                while (high > testKey && pixelFor(high) < 0) --high;
                pixels[pixelFor(low)] = {32, 0, 0};
                pixels[pixelFor(testKey)] = {0, 32, 0};
                pixels[pixelFor(high)] = {0, 0, 32};
            } else {
                pixels[pixelFor(testKey)] = groupOne;
            }
        }
    }
}

void PianoLights::renderNotes(LightRgb *pixels, uint32_t now, LightRgb groupOne, LightRgb groupTwo, LightRgb wrong) const {
    LightRgb foreground[maxPixels]{};
    std::bitset<maxPixels> main, preview;
    const uint8_t previewLevel = static_cast<uint8_t>(std::max<unsigned>(
        1, (upcomingBrightness * upcomingRamp + 50) / 100));
    const auto compose = [&](int index, LightRgb color, bool replace = false) {
        if (index < 0) return;
        if (replace) foreground[index] = color;
        else lighten(foreground[index], color);
        main.set(index);
    };

    if (hasCues()) {
        const auto &follow = config.follow;
        const auto brightness = follow.mode == FollowLightMode::Custom ? follow.brightness : config.brightness;
        const auto handColor = [&](size_t index, const HandCues &hands, LightRgb fallback) {
            if (hands.left.test(index)) return scaledHueSafe(config.hand_left_color, brightness, 255);
            if (hands.right.test(index)) return scaledHueSafe(config.hand_right_color, brightness, 255);
            return fallback;
        };
        if (follow.mode == FollowLightMode::Custom) {
            groupOne = scaledHueSafe(follow.color_a, follow.brightness, 255);
            groupTwo = scaledHueSafe(follow.color_b, follow.brightness, 255);
            wrong = scaledHueSafe(follow.color_wrong, follow.brightness, 255);
        }
        // Compose the preview independently of the background and neighboring LEDs.
        if (upcomingCues.any()) {
            for (size_t i = 0; i < upcomingCues.size(); ++i) {
                const int pixel = keys[i].pixel;
                if (pixel < 0 || !upcomingCues.test(i)) continue;
                const auto color = follow.mode == FollowLightMode::Inherit
                    ? pitchColor(uint8_t(firstNote + i), waitingCueVelocity) : groupOne;
                lighten(foreground[pixel], scaledHueSafe(handColor(i, upcomingHands, color), previewLevel, 100));
                preview.set(pixel);
            }
        }
        // The last inserted cue wins when notes share a calibrated pixel.
        for (size_t i = 0; i < cueCount; ++i) {
            const auto note = cueOrder[i];
            const auto &key = keys[note - firstNote];
            if (key.cueBlankUntil && static_cast<int32_t>(key.cueBlankUntil - now) > 0) continue;
            const uint8_t velocity = key.cueVelocity ? key.cueVelocity : waitingCueVelocity;
            const auto color = follow.mode == FollowLightMode::Inherit ? pitchColor(note, velocity) :
                key.cue == 1 ? groupOne : groupTwo;
            compose(key.pixel, handColor(note - firstNote, practiceHands, color), true);
        }
    } else if (config.light_mode == LightMode::Pulse) {
        for (size_t i = 0; i < effectCount; ++i) renderPulse(pixels, effects[i], now);
    } else {
        if (!animatedMode()) {
            const uint32_t sources = visibleSources();
            for (uint8_t note = firstNote; note <= lastNote; ++note) {
                const auto &key = keys[note - firstNote];
                if (key.pixel < 0) continue;
                for (uint32_t held = key.held & sources; held; held &= held - 1) {
                    compose(key.pixel, noteColor(note, key.velocity[__builtin_ctz(held)]));
                }
            }
        }
        for (size_t i = 0; i < effectCount; ++i) {
            const auto &effect = effects[i];
            const int index = pixelFor(effect.note);
            if (index < 0) continue;
            const auto base = noteColor(effect.note, effect.velocity);
            if (animatedMode()) {
                const unsigned gain = attackStrength(effect) - elapsed(now, effect.started) * 127 / config.mode_ms;
                compose(index, scaledHueSafe(base, gain, 127));
            } else {
                const unsigned duration = fadeDuration();
                compose(index, scaledHueSafe(
                    base, duration - elapsed(now, effect.releasedAt), duration));
            }
        }
    }
    if (config.adjacent && config.adjacent_level) {
        const bool customHalo = !config.adjacent_palette.inherit &&
            (!hasCues() || config.follow.mode == FollowLightMode::Inherit);
        for (int i = 0; i < config.count; ++i) {
            if (!main[i]) continue;
            const unsigned brightness = peak(foreground[i]);
            if (!brightness) continue;
            for (int distance = 1; distance <= config.adjacent; ++distance) {
                const unsigned gain = config.adjacent_level * (config.adjacent - distance + 1) / config.adjacent;
                const auto halo = customHalo
                    ? scaledHueSafe(config.adjacent_palette.color, brightness * gain, 255 * 100)
                    : scaledHueSafe(foreground[i], gain, 100);
                if (i >= distance) lighten(pixels[i - distance], halo);
                if (i + distance < config.count) lighten(pixels[i + distance], halo);
            }
        }
    }
    if (hasCues()) {
        for (int i = 0; i < config.count; ++i) {
            if (preview[i] && !main[i]) pixels[i] = foreground[i];
        }
        for (const auto &key : keys) {
            if (key.wrong && key.pixel >= 0) pixels[key.pixel] = wrong;
        }
    }
    for (int i = 0; i < config.count; ++i) {
        if (main[i]) pixels[i] = foreground[i];
    }
}
