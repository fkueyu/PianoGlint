#include "piano_lights.h"

// Colour helpers: rainbow, gradient, density, pitch and animation curves.

namespace {

// Eight evenly spaced stops per palette; the last stop wraps to the first so
// every palette stays continuous when the phase passes 255.
constexpr LightRgb rainbowStops[7][8] = {
    // Warm
    {{255, 0, 0}, {255, 60, 0}, {255, 120, 0}, {255, 190, 20},
     {255, 120, 40}, {255, 40, 60}, {200, 0, 50}, {255, 0, 20}},
    // Cool
    {{0, 180, 200}, {0, 120, 255}, {0, 60, 255}, {60, 0, 255},
     {140, 0, 255}, {0, 80, 220}, {0, 160, 220}, {0, 200, 180}},
    // Pastel
    {{255, 170, 200}, {255, 210, 170}, {200, 255, 190}, {170, 230, 255},
     {190, 190, 255}, {230, 180, 255}, {255, 190, 230}, {255, 170, 190}},
    // Neon
    {{255, 0, 180}, {120, 0, 255}, {0, 80, 255}, {0, 255, 200},
     {120, 255, 0}, {255, 230, 0}, {255, 80, 0}, {255, 0, 120}},
    // Forest
    {{0, 80, 40}, {30, 140, 60}, {90, 180, 60}, {150, 200, 80},
     {60, 160, 110}, {0, 120, 100}, {0, 90, 70}, {20, 70, 50}},
    // Sunset
    {{80, 0, 120}, {180, 0, 110}, {255, 40, 80}, {255, 110, 40},
     {255, 180, 60}, {255, 120, 90}, {200, 50, 120}, {120, 20, 120}},
    // Ice
    {{200, 240, 255}, {140, 220, 255}, {80, 200, 255}, {40, 160, 240},
     {70, 120, 220}, {160, 180, 240}, {220, 220, 255}, {180, 240, 255}},
};

}  // namespace
void PianoLights::lighten(LightRgb &dst, LightRgb src) {
    dst.r = std::max(dst.r, src.r);
    dst.g = std::max(dst.g, src.g);
    dst.b = std::max(dst.b, src.b);
}

uint8_t PianoLights::peak(LightRgb color) { return std::max({color.r, color.g, color.b}); }

LightRgb PianoLights::rainbow(unsigned hue, uint8_t full) {
    hue %= 360;
    const uint8_t ramp = full * (hue % 60) / 60;
    switch (hue / 60) {
    case 0: return {full, ramp, 0};
    case 1: return {uint8_t(full - ramp), full, 0};
    case 2: return {0, full, ramp};
    case 3: return {0, uint8_t(full - ramp), full};
    case 4: return {ramp, 0, full};
    case 5: return {full, 0, uint8_t(full - ramp)};
    default: return {};
    }
}

LightRgb PianoLights::rainbow(unsigned hue) const { return rainbow(hue, config.brightness); }

unsigned PianoLights::rainbowPosition(unsigned position, unsigned span) const {
    const unsigned scale = std::min<unsigned>(200, config.rainbow_scale);
    const unsigned base = span ? position * 255u * scale / (span * 100u) : 0;
    return (base + config.rainbow_offset * 256u / 360u) & 0xff;
}

LightRgb PianoLights::rainbowColor(uint8_t index) const {
    if (config.rainbow_palette == LightRainbowPalette::Spectrum) {
        return rainbow(static_cast<unsigned>(index) * 360u / 256u, 255);
    }
    const auto &stops = rainbowStops[static_cast<uint8_t>(config.rainbow_palette) - 1];
    const unsigned segment = index >> 5;
    const unsigned blend = (index & 0x1f) * 255u / 32u;
    return blendColor(stops[segment], stops[(segment + 1) & 7], blend);
}

LightRgb PianoLights::gradientColor(uint8_t note) const {
    GradientStop low{config.note_min, config.palette_low};
    GradientStop high{config.note_max, config.palette_high};
    const auto full = config.brightness;
    if (note <= low.note) return scaledHueSafe(low.color, full, 255);
    if (note >= high.note) return scaledHueSafe(high.color, full, 255);
    for (size_t i = 0; i < config.gradient_stop_count; ++i) {
        const auto &stop = config.gradient_stops[i];
        if (stop.note <= config.note_min) continue;
        if (stop.note >= config.note_max) break;
        if (note <= stop.note) {
            high = stop;
            break;
        }
        low = stop;
    }
    const unsigned span = high.note - low.note;
    const unsigned pitch = note - low.note;
    const auto from = scaledHueSafe(low.color, full, 255);
    const auto to = scaledHueSafe(high.color, full, 255);
    return {uint8_t((from.r * (span - pitch) + to.r * pitch) / span),
            uint8_t((from.g * (span - pitch) + to.g * pitch) / span),
            uint8_t((from.b * (span - pitch) + to.b * pitch) / span)};
}

LightRgb PianoLights::velocityColor(uint8_t velocity) const {
    // 0 keeps the blend linear; a larger curve reaches the high colour with a
    // lighter touch, matching the reference project's power curve.
    const unsigned linear = std::min<unsigned>(127, velocity) * 255u / 127u;
    const unsigned sensitive = linear * (510u - linear) / 255u;
    const unsigned amount =
        linear + (sensitive - linear) * std::min<unsigned>(100, config.velocity_curve) / 100u;
    return scaledHueSafe(blendColor(config.palette_low, config.palette_high, amount), config.brightness, 255);
}

LightRgb PianoLights::velocityRangeColor(uint8_t note) const {
    const unsigned span = std::max(1, config.note_max - config.note_min);
    const unsigned pitch = note <= config.note_min ? 0
        : note >= config.note_max ? span : note - config.note_min;
    return scaledHueSafe(
        blendColor(config.palette_low, config.palette_high, pitch * 255 / span), config.brightness, 255);
}

LightRgb PianoLights::densityColor(unsigned amount) const {
    const auto &palette = config.note_density_palette;
    return scaledHueSafe(blendColor(palette.low, palette.high, amount), config.brightness, 255);
}

unsigned PianoLights::previewDensityAmount(uint8_t note) const {
    return (note - config.note_min) * 255u / std::max(1, config.note_max - config.note_min);
}

LightRgb PianoLights::pitchColor(uint8_t note, uint8_t velocity, unsigned rainbowShift, unsigned density) const {
    const auto full = config.brightness;
    switch (config.color_mode) {
    case LightColorMode::Single:
        return scaledHueSafe(config.color_a, full, 255);
    case LightColorMode::Zones: {
        const unsigned zone = (note > config.zone_limits[0]) + (note > config.zone_limits[1]);
        return scaledHueSafe(config.zone_colors[zone], full, 255);
    }
    case LightColorMode::Scale: {
        constexpr unsigned major = 0x0ab5, minor = 0x05ad;
        const unsigned mask = config.scale_key < 12 ? major : minor;
        const bool inScale = mask & (1u << ((note + 24 - config.scale_key) % 12));
        return scaledHueSafe(inScale ? config.palette_low : config.palette_high, full, 255);
    }
    case LightColorMode::VelocityRainbow:
        return velocityColor(velocity);
    case LightColorMode::Gradient:
        return gradientColor(note);
    case LightColorMode::Rainbow: {
        const unsigned span = std::max(1, config.note_max - config.note_min);
        const unsigned pitch = note - config.note_min;
        return scaledHueSafe(rainbowColor((rainbowPosition(pitch, span) + rainbowShift) & 0xff), full, 255);
    }
    case LightColorMode::NoteDensity:
        return densityColor(density);
    }
    return {};
}

LightRgb PianoLights::performanceColor(uint8_t note, uint8_t velocity) const {
    return pitchColor(note, velocity, rainbowShift(), displayedNoteDensity);
}

LightRgb PianoLights::previewColor(uint8_t note) const {
    // Velocity rainbow has no single velocity while previewing; show both
    // ends of its palette across the keyboard instead.
    if (config.color_mode == LightColorMode::VelocityRainbow) return velocityRangeColor(note);
    return pitchColor(note, 127, rainbowShift(), previewDensityAmount(note));
}

LightRgb PianoLights::noteColor(uint8_t note, uint8_t velocity) const {
    const auto color = performanceColor(note, velocity);
    if (config.light_mode == LightMode::Custom && config.velocity) {
        return scaledHueSafe(color, std::max<uint8_t>(16, velocity), 127);
    }
    return color;
}

void PianoLights::renderPulse(LightRgb *pixels, const Effect &effect, uint32_t now) const {
    const int center = pixelFor(effect.note);
    if (center < 0) return;
    const auto color = performanceColor(effect.note, effect.velocity);
    const uint32_t duration = config.mode_ms;
    const uint32_t progress = std::min(duration, elapsed(now, effect.started)) * 100 / duration;
    const int outer = config.pulse_radius * progress * (200 - progress) / 100;
    const int inner = effect.released ? config.pulse_radius * 100u * elapsed(now, effect.releasedAt) / duration : 0;
    const int left = std::max(0, center - outer / 100);
    const int right = std::min(config.count - 1, center + outer / 100);
    // A slow shimmer makes the pulse feel like a lit flame instead of a static
    // fade; zero keeps the original steady decay.
    const float flicker = 1.0f - config.pulse_flicker * 0.01f *
        (0.5f + 0.5f * sinf(static_cast<float>(now) * 0.012f + effect.note * 0.7f));
    for (int index = left; index <= right; ++index) {
        const int distance = (index > center ? index - center : center - index) * 100;
        constexpr int releaseEdge = 50;  // Half a pixel in the distance units above.
        const int innerGain = std::clamp(distance + releaseEdge - inner, 0, releaseEdge);
        const unsigned base = outer ? effect.velocity * (outer - distance) / outer : effect.velocity;
        const unsigned gain = static_cast<unsigned>(base * flicker);
        lighten(pixels[index], scaledHueSafe(color, gain * innerGain, 127 * releaseEdge));
    }
}

void PianoLights::renderStartup(LightRgb *pixels, LightRgb firstColor, uint32_t now) const {
    const uint32_t age = elapsed(now, startupAt);
    const unsigned maximum = peak(firstColor);
    if (!maximum || config.count < 2) return;
    const unsigned output = std::min(24u, maximum);
    constexpr int fixed = 16;
    const int span = (config.count - 1) * fixed;
    const float phase = std::min(age, startupTravelMs) / static_cast<float>(startupTravelMs);
    const int head = static_cast<int>(span * easedTravel(phase) / 2 + 0.5f);
    const int width = std::max(4, static_cast<int>(config.count) / 40) * fixed;
    const unsigned fade = age <= startupTravelMs ? 255 :
        smoothGain((startupDurationMs - age) * 255 / (startupDurationMs - startupTravelMs));
    for (int index = 0; index < config.count; ++index) {
        const int position = index * fixed;
        const int distance = std::min(abs(position - head), abs(position - (span - head)));
        const unsigned shape = softBand(distance, width);
        if (shape) pixels[index] = scaledAnimation(firstColor, output * shape * fade, maximum * 255 * 255);
    }
}

LightRgb PianoLights::scaledHueSafe(LightRgb color, unsigned gain, unsigned full) {
    if (!gain || !full) return {};
    const unsigned peak = std::max({color.r, color.g, color.b});
    const auto channel = [gain, full, peak](uint8_t value) -> uint8_t {
        if (!value) return 0;
        const unsigned scaled = static_cast<unsigned>(
            (uint64_t{value} * gain + full / 2) / full);
        return static_cast<uint8_t>(std::min<unsigned>(
            peak && value * 2 >= peak ? std::max(1u, scaled) : scaled, 255));
    };
    return {channel(color.r), channel(color.g), channel(color.b)};
}

unsigned PianoLights::standalonePaletteNote(unsigned index, unsigned count, uint8_t low, uint8_t high, bool reverse) {
    const unsigned position = reverse ? count - 1 - index : index;
    const unsigned span = high - low;
    return low + (count > 1 ? position * span / (count - 1) : 0);
}

uint8_t PianoLights::standbyNote(unsigned index) const {
    return static_cast<uint8_t>(standalonePaletteNote(
        index, config.count, config.note_min, config.note_max, config.reverse));
}

LightRgb PianoLights::standbyBaseColor(unsigned index) const {
    if (!config.standby_palette.inherit) return config.standby_palette.color;
    if (standbyInheritsRainbow()) {
        const unsigned position = config.reverse ? config.count - 1 - index : index;
        return scaledHueSafe(
            rainbowColor(rainbowPosition(position, std::max(1, config.count - 1))), config.brightness, 255);
    }
    const uint8_t note = standbyNote(index);
    if (config.color_mode == LightColorMode::NoteDensity) return densityColor(previewDensityAmount(note));
    // Velocity has no value while idle; show the palette's low-to-high range
    // across the keyboard so the standby colour matches the performance one.
    if (config.color_mode == LightColorMode::VelocityRainbow) return velocityRangeColor(note);
    return pitchColor(note, 127);
}

bool PianoLights::standbyInheritsRainbow() const {
    return config.standby_palette.inherit && config.color_mode == LightColorMode::Rainbow;
}

uint8_t PianoLights::standbyPalettePeak() const {
    if (config.standby_mode == LightStandbyMode::RainbowCycle) return config.brightness;
    if (!config.standby_palette.inherit) return peak(config.standby_palette.color);
    if (standbyInheritsRainbow()) return config.brightness;
    uint8_t maximum = 0;
    for (unsigned index = 0; index < config.count; ++index) {
        maximum = std::max(maximum, peak(standbyBaseColor(index)));
    }
    return maximum;
}

bool PianoLights::standbyHasColor() const { return standbyPalettePeak() != 0; }

unsigned PianoLights::smoothGain(unsigned value) {
    // 0–255 smoothstep keeps both ends of the breathing and scan bands calm.
    return value * value * (3 * 255 - 2 * value) / 65025;
}

float PianoLights::easedTravel(float phase) {
    return phase * phase * (3.0f - 2.0f * phase);
}
