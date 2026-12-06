// Light settings JSON, validation and LittleFS persistence.
#pragma once

#include <cJSON.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include "light_config.h"

namespace pianoglint {

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

inline Json own(cJSON *value) { return Json(value, cJSON_Delete); }
inline Json object() { return own(cJSON_CreateObject()); }
inline Json clone(const cJSON *value) { return own(cJSON_Duplicate(value, true)); }
inline cJSON *get(const cJSON *value, const char *key) {
  return cJSON_GetObjectItemCaseSensitive(value, key);
}
inline cJSON *at(const cJSON *value, int index) { return cJSON_GetArrayItem(value, index); }
inline int size(const cJSON *value) { return cJSON_GetArraySize(value); }
inline const char *string(const cJSON *value) { return cJSON_GetStringValue(value); }
inline int number(const cJSON *value) { return value ? value->valueint : 0; }
inline int number(const cJSON *value, const char *key) { return number(get(value, key)); }
inline bool flag(const cJSON *value, const char *key) { return cJSON_IsTrue(get(value, key)); }

inline bool integer(const cJSON *value, int low, int high) {
  return cJSON_IsNumber(value) && value->valuedouble >= low &&
         value->valuedouble <= high && value->valuedouble == std::trunc(value->valuedouble);
}

inline bool storable(cJSON *value) {
  for (cJSON *child = value->child; child; child = child->next) {
    if (cJSON_IsObject(value) && get(value, child->string) != child) return false;
    if (!storable(child)) return false;
  }
  return true;
}

    Json parse(const char *text, size_t length);
    Json parse(const char *text);

constexpr const char *memoryError = "可用内存不足，请重试";

    Json defaults();

constexpr const char *appearanceKeys[] = {
  "brightness", "color_a", "color_b", "color_wrong", "hand_left_color", "hand_right_color",
  "background", "background_level", "background_enabled", "velocity", "fade_ms", "adjacent", "adjacent_level",
  "light_mode", "mode_ms", "pulse_radius", "pulse_flicker", "color_mode", "palette_low", "palette_high", "velocity_curve", "gradient_stops",
  "scale_key", "zone_limits", "zone_colors", "adjacent_palette", "rainbow_flow",
  "rainbow_palette", "rainbow_scale", "rainbow_offset", "note_density_palette"
};
constexpr const char *optionalKeys[] = {
  "note_map", "velocity", "fade_ms", "adjacent", "adjacent_level", "freeplay",
  "hand_left_color", "hand_right_color", "light_mode", "mode_ms", "pulse_radius", "pulse_flicker",
  "color_mode", "palette_low", "palette_high",
  "velocity_curve",
  "gradient_stops", "scale_key", "background_level", "background_enabled", "presets", "standby_mode", "standby_seconds",
  "standby_speed", "standby_brightness", "standby_palette", "zone_limits", "zone_colors", "follow", "pixel_order",
  "adjacent_palette", "rainbow_flow", "rainbow_palette", "rainbow_scale", "rainbow_offset",
  "note_density_palette"
};
constexpr const char *structuralKeys[] = {
  "count", "start", "reverse", "density", "note_min", "note_max", "offsets", "note_map"
};
constexpr const char *lightModes[] = {"custom", "normal", "fading", "velocity", "pedal", "pulse", "disabled"};
constexpr const char *colorModes[] = {"single", "gradient", "rainbow", "velocity_rainbow", "scale", "zones", "note_density"};
constexpr const char *standbyModes[] = {
  "disabled", "off", "breathe", "scan", "dual_scan", "aurora",
  "wave", "lava_lamp", "color_ripple", "stardust", "fireworks", "rainbow_cycle"
};
constexpr const char *pixelOrders[] = {"RGB", "RBG", "GRB", "GBR", "BRG", "BGR"};
constexpr const char *rainbowPalettes[] = {"spectrum", "warm", "cool", "pastel", "neon", "forest", "sunset", "ice"};


struct Bound {
  const char *key;
  int low;
  int high;
};

template<size_t N>
inline int indexOf(const cJSON *value, const char *const (&options)[N]) {
  const char *text = string(value);
  if (!text) return -1;
  for (size_t i = 0; i < N; ++i) {
    if (std::strcmp(options[i], text) == 0) return i;
  }
  return -1;
}

inline bool array(const cJSON *value, int length) {
  return cJSON_IsArray(value) && size(value) == length;
}
inline bool rgb(const cJSON *value) {
  return array(value, 3) && integer(at(value, 0), 0, 255) &&
         integer(at(value, 1), 0, 255) && integer(at(value, 2), 0, 255);
}
inline bool set(cJSON *object, const char *key, Json value) {
  if (!value) return false;
  const bool ok = get(object, key)
                    ? cJSON_ReplaceItemInObjectCaseSensitive(object, key, value.get())
                    : cJSON_AddItemToObject(object, key, value.get());
  if (ok) value.release();
  return ok;
}
inline bool append(cJSON *array, Json value) {
  if (!value || !cJSON_AddItemToArray(array, value.get())) return false;
  value.release();
  return true;
}

inline bool validFollow(const cJSON *value) {
  if (cJSON_IsNull(value)) return true;  // Settings and backups predating independent cues.
  return cJSON_IsObject(value) && size(value) == 5 && cJSON_IsBool(get(value, "inherit")) &&
      integer(get(value, "brightness"), 0, 255) && rgb(get(value, "color_a")) &&
      rgb(get(value, "color_b")) && rgb(get(value, "color_wrong"));
}

inline bool validColorSource(const cJSON *value) {
  return cJSON_IsObject(value) && size(value) == 2 && cJSON_IsBool(get(value, "inherit")) && rgb(get(value, "color"));
}

    const char *validateAppearance(const cJSON *value);

// Returns the number of UTF-8 scalar values, or -1 for a malformed string.
inline int utf8Length(const char *text, size_t length) {
  int decoded = 0;
  for (size_t i = 0; i < length; ++decoded) {
    const auto lead = static_cast<unsigned char>(text[i++]);
    if (lead < 0x80) continue;
    if (lead < 0xc2 || lead > 0xf4) return -1;
    const size_t trailing = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
    if (trailing > length - i) return -1;
    const auto next = static_cast<unsigned char>(text[i]);
    if ((lead == 0xe0 && next < 0xa0) || (lead == 0xed && next >= 0xa0) ||
        (lead == 0xf0 && next < 0x90) || (lead == 0xf4 && next >= 0x90)) return -1;
    for (size_t n = 0; n < trailing; ++n) {
      if ((static_cast<unsigned char>(text[i++]) & 0xc0) != 0x80) return -1;
    }
  }
  return decoded;
}

struct PresetName {
  char text[61]{};
};

    bool presetName(const cJSON *value, PresetName &name);

    const char *validatePresets(cJSON *value, const cJSON *factory);

    const char *validate(cJSON *value, bool upgrade = false);

    const char *merge(cJSON *target, const cJSON *patch);

    bool structurallyDifferent(const cJSON *from, const cJSON *to);

    const char *storePreset(cJSON *config, const cJSON *body);

    const char *removePreset(cJSON *config, const cJSON *body);

}  // namespace pianoglint
