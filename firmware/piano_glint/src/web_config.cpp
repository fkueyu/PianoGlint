// Light settings validation and JSON helpers (declared in web_config.h).
#include "web_config.h"

namespace pianoglint {

Json parse(const char *text, size_t length) {
  if (!text || !length || std::memchr(text, '\0', length)) return own(nullptr);
  // Bound cJSON recursion and reject an escaped NUL, which cJSON's C strings
  // would silently truncate in property names, presets and credentials.
  int depth = 0;
  bool quoted = false;
  for (size_t i = 0; i < length; ++i) {
    const char ch = text[i];
    if (quoted && static_cast<unsigned char>(ch) < 0x20) return own(nullptr);
    if (quoted && ch == '\\') {
      if (++i >= length) return own(nullptr);
      if (length - i >= 5 && std::memcmp(text + i, "u0000", 5) == 0) return own(nullptr);
    } else if (ch == '"') {
      quoted = !quoted;
    } else if (!quoted && (ch == '{' || ch == '[')) {
      if (++depth > 12) return own(nullptr);
    } else if (!quoted && (ch == '}' || ch == ']')) {
      if (--depth < 0) return own(nullptr);
    }
  }
  const char *end = nullptr;
  auto value = own(cJSON_ParseWithLengthOpts(text, length, &end, false));
  if (!value || !storable(value.get())) return own(nullptr);
  while (end < text + length &&
         (*end == ' ' || *end == '\r' || *end == '\n' || *end == '\t')) ++end;
  if (end != text + length) return own(nullptr);
  return value;
}

Json parse(const char *text) { return parse(text, std::strlen(text)); }

constexpr const char *defaultSettingsJson = R"({
    "brightness":32,"color_a":[0,0,255],"color_b":[255,96,0],"color_wrong":[255,0,0],
    "hand_left_color":[37,174,242],"hand_right_color":[245,166,35],
    "background":[255,255,255],"background_level":25,"background_enabled":false,"velocity":false,"fade_ms":0,
    "adjacent":0,"adjacent_level":25,"light_mode":"custom","mode_ms":1000,"pulse_radius":10,
    "pulse_flicker":0,
    "adjacent_palette":{"inherit":true,"color":[0,128,255]},
    "color_mode":"single","palette_low":[0,128,255],"palette_high":[255,32,128],"velocity_curve":0,
    "gradient_stops":[],"scale_key":0,
    "rainbow_flow":{"enabled":false,"speed":100},"rainbow_palette":"spectrum",
    "rainbow_scale":100,"rainbow_offset":0,"note_density_palette":{"low":[0,128,255],"high":[255,72,32]},
    "zone_limits":[59,83],"zone_colors":[[0,128,255],[0,255,128],[255,96,32]],
    "count":176,"start":2,"reverse":false,"density":144,"note_min":21,"note_max":108,
    "offsets":[[55,1],[92,2]],"note_map":{},"freeplay":false,"presets":[],
    "standby_mode":"disabled","standby_seconds":300,"standby_speed":100,"standby_brightness":100,"standby_palette":{"inherit":true,"color":[0,128,255]},
    "follow":null,"pixel_order":"GRB"
  })";

Json defaults() {
  // The defaults document is immutable: keep one parsed copy and hand out
  // clones so slider previews and saves do not re-parse the same JSON (and
  // churn the heap) on every request. If the first allocation fails, fall
  // back to parsing again so a later request can still recover.
  static Json cached = parse(defaultSettingsJson);
  return cached ? clone(cached.get()) : parse(defaultSettingsJson);
}
const char *validateAppearance(const cJSON *value) {
  static constexpr Bound bounds[] = {
    {"brightness", 0, 255}, {"background_level", 0, 100}, {"fade_ms", 0, 2000},
    {"adjacent", 0, 3}, {"adjacent_level", 0, 100}, {"mode_ms", 200, 10000},
    {"pulse_radius", 1, 10}, {"pulse_flicker", 0, 100}, {"scale_key", 0, 23},
    {"velocity_curve", 0, 100},
    {"rainbow_scale", 25, 200}, {"rainbow_offset", 0, 359}
  };
  for (const auto &bound : bounds) {
    if (!integer(get(value, bound.key), bound.low, bound.high)) return "灯光参数超出范围";
  }
  if (!cJSON_IsBool(get(value, "velocity"))) return "力度亮度需要开关值";
  if (!cJSON_IsBool(get(value, "background_enabled"))) return "背景灯需要开关值";
  if (indexOf(get(value, "light_mode"), lightModes) < 0) return "未知的演奏灯光模式";
  if (indexOf(get(value, "color_mode"), colorModes) < 0) return "未知的演奏配色模式";
  if (!validColorSource(get(value, "adjacent_palette"))) return "邻灯配色无效";
  const auto *flow = get(value, "rainbow_flow");
  if (!cJSON_IsObject(flow) || size(flow) != 2 || !cJSON_IsBool(get(flow, "enabled")) ||
      !integer(get(flow, "speed"), 25, 200)) return "彩虹流动速度应为 25%–200%";
  if (indexOf(get(value, "rainbow_palette"), rainbowPalettes) < 0) return "未知的彩虹调色板";
  const auto *density = get(value, "note_density_palette");
  if (!cJSON_IsObject(density) || size(density) != 2 || !rgb(get(density, "low")) ||
      !rgb(get(density, "high"))) return "演奏密度配色无效";
  for (const char *key : {"color_a", "color_b", "color_wrong", "hand_left_color", "hand_right_color",
                          "background", "palette_low", "palette_high"}) {
    if (!rgb(get(value, key))) return "颜色必须是三个 0–255 整数";
  }
  const auto *stops = get(value, "gradient_stops");
  if (!cJSON_IsArray(stops) || size(stops) > static_cast<int>(LightAppearance::maxGradientStops)) {
    return "渐变配色最多设置 6 个中间色点";
  }
  int previousNote = LightSettings::firstNote - 1;
  const cJSON *stop;
  cJSON_ArrayForEach(stop, stops) {
    if (!array(stop, 2) || !integer(at(stop, 0), previousNote + 1, LightSettings::lastNote)) {
      return "渐变色点需要按 MIDI 键号 21–108 递增排列，键号不可重复";
    }
    if (!rgb(at(stop, 1))) return "颜色必须是三个 0–255 整数";
    previousNote = number(at(stop, 0));
  }
  const auto limits = get(value, "zone_limits");
  if (!array(limits, 2) || !integer(at(limits, 0), 21, 106) ||
      !integer(at(limits, 1), number(at(limits, 0)) + 1, 107)) {
    return "低音区和中音区的末键必须按音高递增";
  }
  const auto colors = get(value, "zone_colors");
  if (!array(colors, 3) || !rgb(at(colors, 0)) || !rgb(at(colors, 1)) || !rgb(at(colors, 2))) {
    return "请设置有效的低音区、中音区和高音区颜色";
  }
  return nullptr;
}

bool presetName(const cJSON *value, PresetName &name) {
  const char *text = string(value);
  if (!text) return false;
  const auto whitespace = " \t\r\n\v\f";
  const size_t start = std::strspn(text, whitespace);
  size_t end = std::strlen(text);
  while (end > start && std::strchr(whitespace, text[end - 1])) --end;
  const size_t length = end - start;
  if (length < 1 || length >= sizeof(name.text)) return false;
  const int characters = utf8Length(text + start, length);
  if (characters < 1 || characters > 20) return false;
  for (size_t i = start; i < end; ++i) {
    if (static_cast<unsigned char>(text[i]) < 32) return false;
  }
  std::memcpy(name.text, text + start, length);
  name.text[length] = '\0';
  return true;
}

const char *validatePresets(cJSON *value, const cJSON *factory) {
  if (!cJSON_IsArray(value) || size(value) > 4) return "最多保存 4 组自定义灯光预设";
  PresetName names[4];
  size_t count = 0;
  cJSON *row;
  cJSON_ArrayForEach(row, value) {
    PresetName name;
    cJSON *label = get(row, "name");
    cJSON *appearance = get(row, "appearance");
    if (!cJSON_IsObject(row) || size(row) != 2 || !presetName(label, name) ||
        !cJSON_IsObject(appearance)) return "灯光预设格式无效";
    for (size_t i = 0; i < count; ++i) {
      if (std::strcmp(names[i].text, name.text) == 0) return "灯光预设名称重复";
    }
    names[count++] = name;
    if (std::strcmp(name.text, string(label)) != 0 && !cJSON_SetValuestring(label, name.text)) return memoryError;
    for (const char *key : {"zone_limits", "zone_colors", "gradient_stops", "adjacent_palette", "rainbow_flow",
                            "note_density_palette", "velocity_curve", "rainbow_palette", "rainbow_scale",
                            "rainbow_offset", "pulse_flicker", "hand_left_color", "hand_right_color"}) {
      if (!get(appearance, key) && !set(appearance, key, clone(get(factory, key)))) return memoryError;
    }
    if (size(appearance) != static_cast<int>(sizeof(appearanceKeys) / sizeof(appearanceKeys[0]))) {
      return "灯光外观字段无效";
    }
    if (const char *error = validateAppearance(appearance)) return error;
  }
  return nullptr;
}

const char *validate(cJSON *value, bool upgrade) {
  if (!cJSON_IsObject(value)) return "配置必须是对象";
  auto factory = defaults();
  if (!factory) return memoryError;
  if (upgrade) {
    // Contract v6 replaced the relative pixel shift with the absolute LED index
    // of the lowest key. Settings and backups from earlier firmware still carry
    // `shift`; convert it once so an existing calibration keeps every position.
    if (const auto *legacy = get(value, "shift"); legacy) {
      if (!get(value, "start")) {
        const int count = number(value, "count");
        const bool reverse = cJSON_IsTrue(get(value, "reverse"));
        const int noteMin = number(value, "note_min");
        const int anchor = (number(value, "density") * (noteMin - 20)) / 72;
        int offset = 0;
        const cJSON *row;
        cJSON_ArrayForEach(row, get(value, "offsets")) {
          if (array(row, 2) && noteMin > number(at(row, 0))) offset += number(at(row, 1));
        }
        int start = anchor + number(legacy) - offset;
        if (reverse) start = count - start;
        if (start < 0) start = 0;
        if (start > 511) start = 511;
        if (!set(value, "start", own(cJSON_CreateNumber(start)))) return memoryError;
      }
      cJSON_DeleteItemFromObjectCaseSensitive(value, "shift");
    }
    for (const char *key : optionalKeys) {
      if (!get(value, key) && !set(value, key, clone(get(factory.get(), key)))) return memoryError;
    }
  }
  if (size(value) != size(factory.get())) return "配置字段不完整或含有未知字段";
  const cJSON *field;
  cJSON_ArrayForEach(field, value) {
    if (!get(factory.get(), field->string)) return "配置字段不完整或含有未知字段";
  }

  static constexpr Bound bounds[] = {
    {"count", 1, 512}, {"start", 0, 511}, {"density", 30, 300},
    {"note_min", 21, 108}, {"note_max", 21, 108}, {"standby_seconds", 5, 3600}, {"standby_speed", 50, 200},
    {"standby_brightness", 5, 100}
  };
  for (const auto &bound : bounds) {
    if (!integer(get(value, bound.key), bound.low, bound.high)) return "灯带或待机参数超出范围";
  }
  if (!cJSON_IsBool(get(value, "reverse")) || number(value, "note_min") > number(value, "note_max")) {
    return "方向或琴键范围无效";
  }
  if (!cJSON_IsBool(get(value, "freeplay"))) return "自由演奏需要开关值";
  if (!validFollow(get(value, "follow"))) return "跟弹灯光参数无效";
  if (indexOf(get(value, "pixel_order"), pixelOrders) < 0) return "未知的灯带通道顺序";
  if (indexOf(get(value, "standby_mode"), standbyModes) < 0) return "未知的灯带待机模式";
  if (!validColorSource(get(value, "standby_palette"))) return "待机配色无效";
  if (const char *error = validateAppearance(value)) return error;
  if (const char *error = validatePresets(get(value, "presets"), factory.get())) return error;

  const cJSON *offsets = get(value, "offsets");
  if (!cJSON_IsArray(offsets) || size(offsets) > 16) return "分段修正最多 16 项";
  const cJSON *row;
  cJSON_ArrayForEach(row, offsets) {
    if (!array(row, 2) || !integer(at(row, 0), 20, 108) || !integer(at(row, 1), -512, 512)) {
      return "分段修正格式无效";
    }
  }
  const auto mapping = get(value, "note_map");
  if (!cJSON_IsObject(mapping) || size(mapping) > 88) return "逐键校准最多 88 项";
  cJSON_ArrayForEach(row, mapping) {
    const char *key = row->string;
    const size_t digits = std::strlen(key);
    if ((digits != 2 && digits != 3) || key[0] == '0' || std::strspn(key, "0123456789") != digits ||
        std::atoi(key) < 21 || std::atoi(key) > 108 || !integer(row, -1, number(value, "count") - 1)) {
      return "逐键校准需要 MIDI 21–108 与有效灯珠索引，-1 表示忽略";
    }
  }
  return nullptr;
}

const char *merge(cJSON *target, const cJSON *patch) {
  if (!cJSON_IsObject(patch)) return "配置必须是对象";
  if (!target) return memoryError;
  const cJSON *item;
  cJSON_ArrayForEach(item, patch) {
    if (!get(target, item->string)) return "配置含有未知字段";
    if (!set(target, item->string, clone(item))) return memoryError;
  }
  return nullptr;
}

bool structurallyDifferent(const cJSON *from, const cJSON *to) {
  for (const char *key : structuralKeys) {
    if (!cJSON_Compare(get(from, key), get(to, key), true)) return true;
  }
  return false;
}

const char *storePreset(cJSON *config, const cJSON *body) {
  PresetName name;
  auto patch = get(body, "appearance");
  if (size(body) != 2 || !presetName(get(body, "name"), name) || !cJSON_IsObject(patch)) {
    return "灯光预设参数无效";
  }
  auto appearance = object();
  auto row = object();
  if (!row || !appearance) return memoryError;
  for (const char *key : appearanceKeys) {
    if (!set(appearance.get(), key, clone(get(config, key)))) return memoryError;
  }
  if (const char *error = merge(appearance.get(), patch)) return error;
  if (const char *error = validateAppearance(appearance.get())) return error;
  if (!set(row.get(), "name", own(cJSON_CreateString(name.text))) ||
      !set(row.get(), "appearance", std::move(appearance))) return memoryError;
  auto presets = get(config, "presets");
  for (int i = 0; i < size(presets); ++i) {
    if (std::strcmp(name.text, string(get(at(presets, i), "name"))) == 0) {
      if (!cJSON_ReplaceItemInArray(presets, i, row.get())) return memoryError;
      row.release();
      return nullptr;
    }
  }
  if (size(presets) >= 4) return "最多保存 4 组自定义灯光预设";
  return append(presets, std::move(row)) ? nullptr : memoryError;
}

const char *removePreset(cJSON *config, const cJSON *body) {
  PresetName name;
  if (size(body) != 1 || !presetName(get(body, "name"), name)) return "请选择要删除的预设";
  auto presets = get(config, "presets");
  for (int i = 0; i < size(presets); ++i) {
    if (std::strcmp(name.text, string(get(at(presets, i), "name"))) == 0) {
      cJSON_DeleteItemFromArray(presets, i);
      break;
    }
  }
  return nullptr;
}

}  // namespace pianoglint
