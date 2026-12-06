#include "piano_lights.h"

// Standby palette and the breath/aurora/scan effect renderers.

unsigned PianoLights::softBand(int distance, int width) {
    return distance >= width ? 0 : smoothGain(static_cast<unsigned>(width - distance) * 255 / width);
}

LightRgb PianoLights::scaledAnimation(LightRgb color, unsigned gain, unsigned full) {
    // Equal intensities in the same frame must map to the same LED values.
    const auto channel = [gain, full](uint8_t value) {
        return static_cast<uint8_t>((value * gain + full / 2) / full);
    };
    return {channel(color.r), channel(color.g), channel(color.b)};
}

LightRgb PianoLights::ditheredAnimation(LightRgb color, unsigned gain, unsigned full, unsigned phase) {
    const unsigned peakValue = std::max({color.r, color.g, color.b});
    if (!peakValue || !full) return {};
    const uint32_t exactPeak = static_cast<uint32_t>(peakValue) * gain;
    const unsigned shared = exactPeak / full;
    if (shared < 4) {
        // In the faintest levels one code is most of the light, so
        // alternating it would twinkle rather than smooth. Hold the
        // nearest level instead.
        const auto channel = [gain, full](uint8_t value) {
            return static_cast<uint8_t>((static_cast<uint32_t>(value) * gain + full / 2) / full);
        };
        return {channel(color.r), channel(color.g), channel(color.b)};
    }
    // Alternate the rounding every frame: a steady half-frame-rate
    // flicker fuses far better than a pattern that pauses on some levels.
    const bool second = (phase & 1u) != 0;
    const bool roundUp = (exactPeak % full) * 4u > (second ? 3u : 1u) * full;
    const auto channel = [gain, full, roundUp](uint8_t value) {
        if (!value) return uint8_t{0};
        return static_cast<uint8_t>(static_cast<uint32_t>(value) * gain / full + (roundUp ? 1u : 0u));
    };
    return {channel(color.r), channel(color.g), channel(color.b)};
}

uint32_t PianoLights::frameIntervalMs() const {
    return standby && animatedStandby() ? standbyFrameMs : 20;
}

uint32_t PianoLights::standbyPeriod(uint32_t normalMs) const {
    return normalMs * 100 / std::max(1u, static_cast<unsigned>(config.standby_speed));
}

uint32_t PianoLights::standbyClock(uint32_t now) const {
    // Scale before truncating so 50% still advances at half a millisecond per
    // millisecond; the value is only used modulo a period.
    return static_cast<uint32_t>(static_cast<uint64_t>(elapsed(now, standbyAt)) *
                                 std::max(1u, static_cast<unsigned>(config.standby_speed)) / 100u);
}

uint32_t PianoLights::hash32(uint32_t value) {
    // Fixed-pattern random for geometry that needs no state: the same frame
    // time always produces the same pixels on every strip length.
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return value;
}

unsigned PianoLights::standbyLimit() const {
    // Standby stays dim: these are the brightest single channel each effect
    // may request before the configured brightness is applied on top. The
    // user-facing standby brightness scales the whole effect, so 100% keeps
    // the tuned ceilings and lower values dim the animation without touching
    // performance lights.
    unsigned limit;
    switch (config.standby_mode) {
    case LightStandbyMode::Breathe: limit = 64; break;
    case LightStandbyMode::Aurora: limit = 32; break;
    case LightStandbyMode::Wave:
    case LightStandbyMode::LavaLamp:
    case LightStandbyMode::ColorRipple: limit = 40; break;
    case LightStandbyMode::Stardust:
    case LightStandbyMode::Fireworks: limit = 56; break;
    case LightStandbyMode::RainbowCycle: limit = 48; break;
    default: limit = 24; break;
    }
    return std::max(2u, limit * static_cast<unsigned>(config.standby_brightness) / 100u);
}

unsigned PianoLights::standbyBreathLevel(uint32_t now) const {
    const uint32_t cycleMs = standbyPeriod(4000);
    const uint32_t phase = elapsed(now, standbyAt) % cycleMs;
    const float slope = 2.0f * std::min(phase, cycleMs - phase) / cycleMs;
    const float wave = 0.5f - 0.5f * cosf(slope * 3.14159265f);
    const float level = 0.7f * wave + 0.3f * slope;
    return 32 + static_cast<unsigned>(223.0f * level + 0.5f);
}

void PianoLights::renderBreath(LightRgb *pixels, uint32_t now, unsigned master, unsigned full, unsigned ditherPhase) const {
    const unsigned gain = master * standbyBreathLevel(now);
    if (!config.standby_palette.inherit) {
        for (unsigned index = 0; index < config.count; ++index) {
            pixels[index] = ditheredAnimation(config.standby_palette.color, gain, full, ditherPhase);
        }
        return;
    }
    if (standbyInheritsRainbow()) {
        // The whole strip shares one palette phase at a time, including during
        // the dim phase.
        const uint32_t cycle = 1600000u / std::max(1u, static_cast<unsigned>(config.rainbow_flow.speed));
        const unsigned phase = (elapsed(now, standbyAt) % cycle) * 256u / cycle;
        const LightRgb color = rainbowColor((phase + config.rainbow_offset * 256u / 360u) & 0xff);
        for (unsigned index = 0; index < config.count; ++index) {
            pixels[index] = ditheredAnimation(color, gain, 255u * 255u, ditherPhase);
        }
        return;
    }
    for (unsigned index = 0; index < config.count; ++index) {
        pixels[index] = ditheredAnimation(standbyBaseColor(index), gain, full, ditherPhase);
    }
}

void PianoLights::renderAurora(LightRgb *pixels, uint32_t now, unsigned master, unsigned full, unsigned ditherPhase) const {
    static constexpr uint16_t driftMs[] = {26000, 36000, 20000};
    static constexpr uint16_t swellMs[] = {12000, 18000, 9000};
    static constexpr float phases[] = {0.4f, 2.4f, 4.6f};
    static constexpr float widths[] = {0.22f, 0.15f, 0.30f};
    static constexpr float amplitudes[] = {0.55f, 0.45f, 0.35f};
    constexpr size_t waves = sizeof(driftMs) / sizeof(driftMs[0]);
    constexpr float turn = 6.2831853f;
    constexpr float overlapGain = 1.6f;
    const uint32_t since = elapsed(now, standbyAt);
    const float scaled = static_cast<float>(since) * config.standby_speed * 0.01f;
    const float half = config.count * 0.5f;
    for (unsigned index = 0; index < config.count; ++index) {
        float level = 0.08f;
        for (size_t w = 0; w < waves; ++w) {
            const uint32_t drift = standbyPeriod(driftMs[w]);
            const uint32_t swell = standbyPeriod(swellMs[w]);
            const float width = config.count * widths[w];
            const float center = half + (half + width) *
                sinf(turn * static_cast<float>(since % drift) / drift + phases[w]);
            const float age = 0.6f + 0.4f *
                sinf(turn * static_cast<float>(since % swell) / swell + phases[w] * 1.6f);
            const float distance = fabsf(static_cast<float>(index) - center) / width;
            if (distance >= 1.0f) continue;
            const float shape = 1.0f - distance;
            level += amplitudes[w] * age * shape * shape * (3.0f - 2.0f * shape);
        }
        level = level * overlapGain;
        // Faint rays with slowly varying spacing, drifting along the strip.
        const float rays = static_cast<float>(index) * 0.55f + scaled * 0.006f +
            0.5f * sinf(static_cast<float>(index) * 0.09f + scaled * 0.0009f);
        level *= 1.0f + 0.10f * sinf(rays);
        const unsigned shape = static_cast<unsigned>(std::clamp(level, 0.0f, 1.0f) * 255.0f + 0.5f);
        pixels[index] = ditheredAnimation(standbyBaseColor(index), master * shape, full, ditherPhase);
    }
}

namespace {

constexpr float turn = 6.2831853f;

// 1 at the centre and 0 at the edge, with flat ends so the crest has no seam.
float softBump(float distance, float width) {
    if (width <= 0.0f || distance >= width) return 0.0f;
    const float t = 1.0f - distance / width;
    return t * t * (3.0f - 2.0f * t);
}

float ringBump(float distance, float radius, float width) {
    return softBump(fabsf(distance - radius), width);
}

unsigned levelByte(float level) {
    return static_cast<unsigned>(std::clamp(level, 0.0f, 1.0f) * 255.0f + 0.5f);
}

}  // namespace

void PianoLights::renderWave(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                             unsigned ditherPhase) const {
    if (config.count < 2) return;
    constexpr uint32_t travelMs = 8000;
    const uint32_t clock = standbyClock(now);
    const uint32_t phaseMs = clock % (2u * travelMs);
    const float progress = phaseMs <= travelMs
        ? static_cast<float>(phaseMs) / travelMs
        : static_cast<float>(2u * travelMs - phaseMs) / travelMs;
    const float span = config.count - 1;
    constexpr float halfWidth = 0.16f;
    for (unsigned index = 0; index < config.count; ++index) {
        const float crest = softBump(fabsf(index / span - progress), halfWidth);
        // A faint base keeps the strip readable between crests.
        const unsigned level = levelByte(0.10f + 0.90f * crest);
        pixels[index] = ditheredAnimation(standbyBaseColor(index), master * level, full, ditherPhase);
    }
}

void PianoLights::renderLavaLamp(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                                 unsigned ditherPhase) const {
    if (config.count < 2) return;
    struct Blob {
        uint32_t drift;
        float phase, width, gain;
    };
    static constexpr Blob blobs[] = {
        {19000, 0.35f, 0.20f, 0.82f},
        {27000, 2.30f, 0.14f, 0.58f},
        {23000, 4.10f, 0.24f, 0.72f},
        {33000, 5.60f, 0.11f, 0.46f},
    };
    constexpr size_t blobCount = sizeof(blobs) / sizeof(blobs[0]);
    const uint32_t clock = standbyClock(now);
    const float span = config.count - 1;
    float center[blobCount]{}, width[blobCount]{}, gain[blobCount]{};
    for (size_t blob = 0; blob < blobCount; ++blob) {
        const float angle = turn * static_cast<float>(clock % blobs[blob].drift) / blobs[blob].drift +
            blobs[blob].phase;
        center[blob] = span * (0.5f + 0.42f * sinf(angle));
        width[blob] = config.count * blobs[blob].width;
        gain[blob] = blobs[blob].gain * (0.75f + 0.25f * sinf(angle * 1.7f + 1.1f));
    }
    for (unsigned index = 0; index < config.count; ++index) {
        float level = 0.06f;
        // Overlapping blobs take the brighter one instead of adding up, so a
        // palette with several hues never washes out to white.
        for (size_t blob = 0; blob < blobCount; ++blob) {
            const float shape = gain[blob] * softBump(fabsf(index - center[blob]), width[blob]);
            if (shape > 0.0f) level = std::max(level, 0.06f + shape);
        }
        pixels[index] = ditheredAnimation(standbyBaseColor(index), master * levelByte(level), full, ditherPhase);
    }
}

void PianoLights::renderColorRipple(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                                    unsigned ditherPhase) const {
    if (config.count < 2) return;
    constexpr uint32_t lifeMs = 4200;
    struct Ripple {
        float center, radius, band, fade;
    };
    Ripple ripples[3]{};
    const uint32_t clock = standbyClock(now);
    for (unsigned slot = 0; slot < 3; ++slot) {
        const uint32_t stamp = clock + slot * lifeMs / 3u;
        const uint32_t h = hash32(stamp / lifeMs * 0x9e3779b9u + slot * 0x85ebca6bu);
        const float progress = static_cast<float>(stamp % lifeMs) / lifeMs;
        ripples[slot].center = static_cast<float>(h % config.count);
        ripples[slot].radius = progress * (config.count * 0.65f + 1.0f);
        ripples[slot].band = std::max(2.5f, config.count / 20.0f);
        ripples[slot].fade = (1.0f - progress) * (1.0f - progress);
    }
    for (unsigned index = 0; index < config.count; ++index) {
        float level = 0.0f;
        for (const auto &ripple : ripples) {
            // A soft inner echo keeps the ring from reading as a single lit LED
            // once it expands past a few pixels per frame.
            level += ripple.fade * ringBump(index, ripple.radius, ripple.band);
            level += ripple.fade * 0.35f * ringBump(index, ripple.radius * 0.55f, ripple.band * 1.6f);
        }
        pixels[index] = ditheredAnimation(standbyBaseColor(index), master * levelByte(level), full, ditherPhase);
    }
}

void PianoLights::renderStardust(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                                 unsigned ditherPhase) const {
    const uint32_t clock = standbyClock(now);
    for (unsigned index = 0; index < config.count; ++index) {
        // Every pixel owns its own period and phase, so twinkles stay sparse
        // and never pulse together.
        const uint32_t h = hash32(index * 0x9e3779b9u + 0x165667b1u);
        const uint32_t period = 2600u + h % 5200u;
        const uint32_t age = (clock + (h >> 12) % period) % period;
        const uint32_t fade = 500u + (h >> 24) % 700u;
        if (age >= fade) continue;
        const float t = static_cast<float>(age) / fade;
        const float amplitude = 0.55f + static_cast<float>((h >> 8) % 45u) * 0.01f;
        const float level = (1.0f - t) * (1.0f - t) * amplitude;
        pixels[index] = ditheredAnimation(standbyBaseColor(index), master * levelByte(level), full, ditherPhase);
    }
}

void PianoLights::renderFireworks(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                                  unsigned ditherPhase) const {
    constexpr uint32_t cycleMs = 4200;
    constexpr uint32_t burstMs = 1900;
    constexpr unsigned sparkCount = 12;
    struct Spark {
        float position, width, level;
    };
    Spark sparks[2][sparkCount]{};
    float coreCenter[2]{}, coreLevel[2]{};
    bool active[2]{};
    const uint32_t clock = standbyClock(now);
    for (unsigned slot = 0; slot < 2; ++slot) {
        const uint32_t stamp = clock + slot * cycleMs / 2u;
        const uint32_t seed = stamp / cycleMs;
        const uint32_t age = stamp % cycleMs;
        if (age >= burstMs) continue;
        const uint32_t h = hash32(seed * 0x27d4eb2du + slot * 0x165667b1u);
        const unsigned span = config.count * 7u / 10u + 1u;
        const float center = static_cast<float>(config.count * 3u / 20u + h % span);
        const float progress = static_cast<float>(age) / burstMs;
        const float remaining = 1.0f - progress;
        const float fade = remaining * remaining * (3.0f - 2.0f * remaining);
        active[slot] = true;
        coreCenter[slot] = center;
        coreLevel[slot] = age < 120u ? 1.0f - static_cast<float>(age) / 120.0f : 0.0f;
        const float travel = config.count * 0.40f;
        for (unsigned spark = 0; spark < sparkCount; ++spark) {
            const uint32_t sh = hash32(seed * 0x9e3779b9u + spark * 0x85ebca6bu + slot * 0x27d4eb2du);
            const float direction = (sh & 1u) ? -1.0f : 1.0f;
            const float spread = 0.18f + static_cast<float>((sh >> 1) % 82u) * 0.01f;
            sparks[slot][spark].position = center + direction * travel * spread * progress;
            sparks[slot][spark].width = 1.2f + static_cast<float>((sh >> 20) % 20u) * 0.05f;
            sparks[slot][spark].level =
                (0.45f + static_cast<float>((sh >> 10) % 55u) * 0.01f) * fade;
        }
    }
    for (unsigned index = 0; index < config.count; ++index) {
        float level = 0.0f;
        for (unsigned slot = 0; slot < 2; ++slot) {
            if (!active[slot]) continue;
            level += coreLevel[slot] * softBump(fabsf(index - coreCenter[slot]), 3.0f);
            for (const auto &spark : sparks[slot]) {
                level += spark.level * softBump(fabsf(index - spark.position), spark.width);
            }
        }
        pixels[index] = ditheredAnimation(standbyBaseColor(index), master * levelByte(level), full, ditherPhase);
    }
}

void PianoLights::renderRainbowCycle(LightRgb *pixels, uint32_t now, unsigned master, unsigned full,
                                     unsigned ditherPhase) const {
    // The palette spread turns along the strip, so the rainbow travels
    // instead of blinking through one colour at a time.
    constexpr uint32_t cycleMs = 9000;
    const uint32_t clock = standbyClock(now);
    const unsigned turnPhase = static_cast<unsigned>((clock % cycleMs) * 256u / cycleMs);
    const unsigned span = std::max(1, config.count - 1);
    for (unsigned index = 0; index < config.count; ++index) {
        const unsigned phase = (rainbowPosition(index, span) + turnPhase) & 0xff;
        pixels[index] = ditheredAnimation(rainbowColor(phase), master * 255u, full, ditherPhase);
    }
}

void PianoLights::renderStandby(LightRgb *pixels, uint32_t now) const {
    const unsigned ditherPhase = standbyPhase;
    standbyPhase = static_cast<uint8_t>(standbyPhase + 1u);
    std::fill_n(pixels, config.count, LightRgb{});
    if (config.light_mode == LightMode::Disabled) return;
    // Rainbow cycle carries its own full-scale colours, so its brightness is
    // the configured master level rather than a palette peak.
    if (config.standby_mode == LightStandbyMode::RainbowCycle) {
        const unsigned master = std::min<unsigned>(config.brightness, standbyLimit());
        if (master) renderRainbowCycle(pixels, now, master, 255u * 255u, ditherPhase);
        return;
    }
    const unsigned palettePeak = standbyPalettePeak();
    if (!palettePeak) return;
    const unsigned full = palettePeak * 255u;
    const unsigned master = std::min(palettePeak, standbyLimit());
    if (!master) return;
    switch (config.standby_mode) {
    case LightStandbyMode::Aurora:
        renderAurora(pixels, now, master, full, ditherPhase);
        break;
    case LightStandbyMode::Breathe:
        renderBreath(pixels, now, master, full, ditherPhase);
        break;
    case LightStandbyMode::Scan:
    case LightStandbyMode::DualScan:
        if (config.count >= 2) renderScan(pixels, now, master, full, ditherPhase);
        break;
    case LightStandbyMode::Wave:
        renderWave(pixels, now, master, full, ditherPhase);
        break;
    case LightStandbyMode::LavaLamp:
        renderLavaLamp(pixels, now, master, full, ditherPhase);
        break;
    case LightStandbyMode::ColorRipple:
        renderColorRipple(pixels, now, master, full, ditherPhase);
        break;
    case LightStandbyMode::Stardust:
        renderStardust(pixels, now, master, full, ditherPhase);
        break;
    case LightStandbyMode::Fireworks:
        renderFireworks(pixels, now, master, full, ditherPhase);
        break;
    default:
        break;
    }
}

