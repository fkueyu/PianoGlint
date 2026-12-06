// Light settings model: colours, modes, standby effects and calibration.
#pragma once


#include <stddef.h>
#include <stdint.h>

struct LightRgb {
    uint8_t r = 0, g = 0, b = 0;

    bool operator==(const LightRgb &other) const {
        return r == other.r && g == other.g && b == other.b;
    }
    bool operator!=(const LightRgb &other) const { return !(*this == other); }
};

enum class LightMode : uint8_t { Custom, Normal, Fading, Velocity, Pedal, Pulse, Disabled };
enum class LightColorMode : uint8_t { Single, Gradient, Rainbow, VelocityRainbow, Scale, Zones, NoteDensity };
enum class LightRainbowPalette : uint8_t { Spectrum, Warm, Cool, Pastel, Neon, Forest, Sunset, Ice };
enum class LightStandbyMode : uint8_t {
    Disabled, Off, Breathe, Scan, DualScan, Aurora,
    Wave, LavaLamp, ColorRipple, Stardust, Fireworks, RainbowCycle,
};
enum class LightColorOrder : uint8_t { Rgb, Rbg, Grb, Gbr, Brg, Bgr };

inline void writePixel(LightRgb color, LightColorOrder order, uint8_t *wire) {
    constexpr uint8_t channelOrder[][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2},
                                           {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
    const uint8_t channels[] = {color.r, color.g, color.b};
    const auto &sequence = channelOrder[static_cast<uint8_t>(order)];
    for (size_t i = 0; i < 3; ++i) wire[i] = channels[sequence[i]];
}
constexpr LightRgb practiceLeftColor{37, 174, 242};
constexpr LightRgb practiceRightColor{245, 166, 35};

enum class FollowLightMode : uint8_t { Legacy, Inherit, Custom };

struct FollowLighting {
    FollowLightMode mode = FollowLightMode::Legacy;
    uint8_t brightness = 32;
    LightRgb color_a{0, 0, 255};
    LightRgb color_b{255, 96, 0};
    LightRgb color_wrong{255, 0, 0};
};

struct StandbyPalette {
    bool inherit = true;
    LightRgb color{0, 128, 255};
};

struct RainbowFlow {
    bool enabled = false;
    uint8_t speed = 100;  // Percent of one hue rotation per eight seconds.
};

struct AdjacentPalette {
    bool inherit = true;
    LightRgb color{0, 128, 255};
};

struct NoteDensityPalette {
    LightRgb low{0, 128, 255};
    LightRgb high{255, 72, 32};
};

struct GradientStop {
    uint8_t note = 0;
    LightRgb color;
};

struct LightAppearance {
    static constexpr size_t maxGradientStops = 6;

    uint8_t brightness = 32;
    LightRgb color_a{0, 0, 255};
    LightRgb color_b{255, 96, 0};
    LightRgb color_wrong{255, 0, 0};
    LightRgb hand_left_color = practiceLeftColor;
    LightRgb hand_right_color = practiceRightColor;
    LightRgb background{255, 255, 255};
    uint8_t background_level = 25;
    bool background_enabled = false;
    bool velocity = false;
    uint16_t fade_ms = 0;
    uint8_t adjacent = 0;
    uint8_t adjacent_level = 25;
    LightMode light_mode = LightMode::Custom;
    uint16_t mode_ms = 1000;
    uint8_t pulse_radius = 10;
    uint8_t pulse_flicker = 0;
    LightColorMode color_mode = LightColorMode::Single;
    LightRgb palette_low{0, 128, 255};
    LightRgb palette_high{255, 32, 128};
    // 0 keeps velocity linear; larger values reach the high colour with a lighter touch.
    uint8_t velocity_curve = 0;
    GradientStop gradient_stops[maxGradientStops]{};
    uint8_t gradient_stop_count = 0;
    uint8_t scale_key = 0;
    uint8_t zone_limits[2]{59, 83};
    LightRgb zone_colors[3]{{0, 128, 255}, {0, 255, 128}, {255, 96, 32}};
    RainbowFlow rainbow_flow;
    LightRainbowPalette rainbow_palette = LightRainbowPalette::Spectrum;
    uint8_t rainbow_scale = 100;
    uint16_t rainbow_offset = 0;
    AdjacentPalette adjacent_palette;
    NoteDensityPalette note_density_palette;
};

struct LightOffset {
    uint8_t note = 0;
    int16_t offset = 0;
};

struct LightSettings : LightAppearance {
    static constexpr uint8_t firstNote = 21;
    static constexpr uint8_t lastNote = 108;
    static constexpr size_t noteCount = lastNote - firstNote + 1;
    static constexpr size_t maxPixels = 512;
    static constexpr size_t maxOffsets = 16;
    static constexpr int16_t unmapped = -2;
    static constexpr int16_t ignored = -1;

    uint16_t count = 176;
    LightColorOrder pixel_order = LightColorOrder::Grb;
    // LED index of the lowest configured key. Density stretches the keys above
    // it instead of moving the keyboard, so calibration survives a density edit.
    uint16_t start = 2;
    bool reverse = false;
    uint16_t density = 144;
    uint8_t note_min = firstNote;
    uint8_t note_max = lastNote;
    LightOffset offsets[maxOffsets]{{55, 1}, {92, 2}};
    uint8_t offset_count = 2;
    int16_t note_map[noteCount]{};
    bool freeplay = false;
    FollowLighting follow;
    LightStandbyMode standby_mode = LightStandbyMode::Disabled;
    uint16_t standby_seconds = 300;
    uint8_t standby_speed = 100;  // Percent of the normal animation speed.
    uint8_t standby_brightness = 100;  // Percent of each effect's dimming limit.
    StandbyPalette standby_palette;

    LightSettings() {
        for (auto &pixel : note_map) pixel = unmapped;
    }
};
