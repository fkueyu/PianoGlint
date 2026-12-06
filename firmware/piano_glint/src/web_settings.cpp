// Settings and scene documents: loading, validating, persisting and applying
// the light configuration. Split out of web_server.cpp; the interface is
// web_internal.h.
#include "web_internal.h"

#include "settings_backup.h"

const char *settingsSource = "defaults";
Json current = own(nullptr);
Json saved = own(nullptr);
Json sceneDocument = own(nullptr);
Json savedScenes = own(nullptr);
uint32_t scenesRevision = 1;
bool settingsPrimaryValid = false;


SavedSettings readSettings(const char *path) {
  auto doc = readDocument(path, maxSettingsBackupBytes);
  if (!validVersion(doc.get())) {
    SavedSettings result;
    if (decodeSettingsBackup(doc.get(), result.config, result.groups)) return {};
    return result;
  }
  auto config = own(cJSON_DetachItemFromObjectCaseSensitive(doc.get(), "config"));
  if (validate(config.get(), true)) return {};
  return {std::move(config), own(nullptr)};
}

bool persistSettings(const cJSON *config, const cJSON *groups) {
  // The document clone below is the busiest allocation of a save, so keep the
  // primary's validity in RAM instead of re-reading and parsing the file here.
  const auto document = makeSettingsBackup(config, groups);
  if (!document) return false;
  const bool stored = persist(settingsFiles, document.get(), settingsPrimaryValid, maxSettingsBackupBytes);
  settingsPrimaryValid = stored;
  return stored;
}

bool scenesDirty() {
  return !cJSON_Compare(sceneDocument.get(), savedScenes.get(), true);
}

Json settingsDocument(const cJSON *config) {
  auto doc = object();
  if (!doc || !cJSON_AddNumberToObject(doc.get(), "version", 1) ||
      !set(doc.get(), "config", clone(config))) return own(nullptr);
  return doc;
}

Json configStatus() {
  auto result = settingsDocument(current.get());
  if (result && !cJSON_AddBoolToObject(result.get(), "dirty",
                                     scenesDirty() || !cJSON_Compare(current.get(), saved.get(), true))) {
    return own(nullptr);
  }
  return result;
}

LightAppearance parseAppearance(const cJSON *config);

Json readScenes(const char *path) {
  return normalizeSceneDocument(readDocument(path));
}

const cJSON *findPreset(const cJSON *settings, const char *name) {
  const cJSON *preset;
  cJSON_ArrayForEach(preset, get(settings, "presets")) {
    const char *label = string(get(preset, "name"));
    if (name && label && strcmp(label, name) == 0) return get(preset, "appearance");
  }
  return nullptr;
}

SceneBank sceneBank(const cJSON *sceneConfig, const cJSON *settings, cJSON *names) {
  SceneBank bank;
  bank.pedal = number(sceneConfig, "pedal");
  const char *trigger = string(get(sceneConfig, "trigger"));
  if (trigger && strcmp(trigger, "release") == 0) bank.edge = PedalEdge::Release;
  const cJSON *label;
  cJSON_ArrayForEach(label, get(sceneConfig, "names")) {
    const char *name = string(label);
    if (const auto *appearance = findPreset(settings, name)) {
      bank.appearance[bank.count++] = parseAppearance(appearance);
      if (names) cJSON_AddItemToArray(names, cJSON_CreateString(name));
    }
  }
  return bank;
}

Json sceneStatus() {
  auto out = clone(sceneDocument.get());
  if (!out) return out;
  auto *names = cJSON_AddArrayToObject(out.get(), "names");
  if (!names || !cJSON_AddNumberToObject(out.get(), "revision", scenesRevision) ||
      !cJSON_AddBoolToObject(out.get(), "dirty", scenesDirty()) ||
      !cJSON_AddNumberToObject(out.get(), "max_groups", maxSceneGroups)) return own(nullptr);
  const auto bank = sceneBank(selectedSceneGroup(sceneDocument.get()), current.get(), names);
  if (!cJSON_AddNumberToObject(out.get(), "pedal", bank.pedal)) return own(nullptr);
  const int active = hooks.activeScene ? hooks.activeScene() : -1;
  const char *name = active >= 0 && active < size(names) ? string(at(names, active)) : "";
  if (!cJSON_AddStringToObject(out.get(), "active", name ? name : "")) return own(nullptr);
  return out;
}

const char *applySceneConfig(const cJSON *sceneConfig, const cJSON *settings) {
  return hooks.applySceneBank ? hooks.applySceneBank(sceneBank(selectedSceneGroup(sceneConfig), settings)) : nullptr;
}

const char *storeScenes(const cJSON *body) {
  if (busy()) return "请先停止练琴，再保存场景";
  if (!mounted) return "设备存储不可用";
  if (scenesDirty()) return "请先保存或撤回已导入的备份";
  Json candidate = own(nullptr);
  if (size(body) == 2 && validSceneOrder(body)) {
    if (sceneBank(body, current.get()).count != size(get(body, "names"))) return "所选灯光预设已不存在";
    candidate = clone(sceneDocument.get());
    auto *group = selectedSceneGroup(candidate.get());
    if (!group || !set(group, "pedal", clone(get(body, "pedal"))) ||
        !set(group, "names", clone(get(body, "names")))) return memoryError;
  } else {
    const auto *revision = get(body, "revision");
    if (size(body) != 3 || !cJSON_IsNumber(revision)) return "场景组请求无效";
    if (revision->valuedouble != scenesRevision) return "场景组已在其他页面更新，请撤回草稿后再试";
    candidate = clone(body);
    if (!candidate) return memoryError;
    cJSON_DeleteItemFromObjectCaseSensitive(candidate.get(), "revision");
    if (!cJSON_AddNumberToObject(candidate.get(), "version", sceneDocumentVersion)) return memoryError;
    candidate = normalizeSceneDocument(std::move(candidate));
    if (!candidate) return "请检查场景组名称、踏板和预设顺序";
  }
  if (cJSON_Compare(candidate.get(), sceneDocument.get(), true)) return nullptr;
  auto committed = clone(candidate.get());
  if (!committed) return memoryError;
  const bool selectedChanged =
      !cJSON_Compare(selectedSceneGroup(candidate.get()), selectedSceneGroup(sceneDocument.get()), true);
  if (selectedChanged) {
    if (const char *error = applySceneConfig(candidate.get(), current.get())) return error;
  }
  if (!persistSettings(saved.get(), candidate.get())) {
    if (selectedChanged) applySceneConfig(sceneDocument.get(), current.get());
    return "场景保存失败，请重试";
  }
  sceneDocument = std::move(candidate);
  savedScenes = std::move(committed);
  settingsSource = "saved";
  ++scenesRevision;
  return nullptr;
}

const char *activate(Json candidate, Json candidateScenes) {
  if (!candidate) return memoryError;
  const bool structural = structurallyDifferent(current.get(), candidate.get());
  if (structural && busy()) return "请先停止练琴并退出模式，再修改灯珠或键位参数";
  const bool groupsChanged = candidateScenes && !cJSON_Compare(sceneDocument.get(), candidateScenes.get(), true);
  if (groupsChanged && busy()) return "请先停止练琴，再应用备份中的场景组";
  const bool presetsChanged = !cJSON_Compare(get(current.get(), "presets"), get(candidate.get(), "presets"), true);
  const auto *groups = candidateScenes ? candidateScenes.get() : sceneDocument.get();
  if (hooks.applyConfig && (groupsChanged || !cJSON_Compare(current.get(), candidate.get(), true))) {
    SceneBank bank;
    if (groupsChanged || presetsChanged) bank = sceneBank(selectedSceneGroup(groups), candidate.get());
    if (const char *error = hooks.applyConfig(candidate.get(), structural, groupsChanged || presetsChanged ? &bank : nullptr))
      return error;
  }
  if (groupsChanged) {
    sceneDocument = std::move(candidateScenes);
    ++scenesRevision;
  }
  current = std::move(candidate);
  return nullptr;
}


inline LightRgb jsonColor(const cJSON *value) {
  return {static_cast<uint8_t>(number(at(value, 0))),
          static_cast<uint8_t>(number(at(value, 1))),
          static_cast<uint8_t>(number(at(value, 2)))};
}


LightAppearance parseAppearance(const cJSON *config) {
  LightAppearance result;
  result.brightness = number(config, "brightness");
  result.color_a = jsonColor(get(config, "color_a"));
  result.color_b = jsonColor(get(config, "color_b"));
  result.color_wrong = jsonColor(get(config, "color_wrong"));
  result.hand_left_color = jsonColor(get(config, "hand_left_color"));
  result.hand_right_color = jsonColor(get(config, "hand_right_color"));
  result.background = jsonColor(get(config, "background"));
  result.background_level = number(config, "background_level");
  result.background_enabled = flag(config, "background_enabled");
  result.velocity = flag(config, "velocity");
  result.fade_ms = number(config, "fade_ms");
  result.adjacent = number(config, "adjacent");
  result.adjacent_level = number(config, "adjacent_level");
  const auto *adjacent = get(config, "adjacent_palette");
  const LightRgb adjacentColor = jsonColor(get(adjacent, "color"));
  result.adjacent_palette.inherit = flag(adjacent, "inherit");
  result.adjacent_palette.color = adjacentColor;
  result.light_mode = static_cast<LightMode>(indexOf(get(config, "light_mode"), lightModes));
  result.mode_ms = number(config, "mode_ms");
  result.pulse_radius = number(config, "pulse_radius");
  result.pulse_flicker = number(config, "pulse_flicker");
  result.color_mode = static_cast<LightColorMode>(indexOf(get(config, "color_mode"), colorModes));
  result.palette_low = jsonColor(get(config, "palette_low"));
  result.palette_high = jsonColor(get(config, "palette_high"));
  result.velocity_curve = number(config, "velocity_curve");
  const auto *rainbow = get(config, "rainbow_flow");
  result.rainbow_flow = {flag(rainbow, "enabled"), static_cast<uint8_t>(number(rainbow, "speed"))};
  result.rainbow_palette = static_cast<LightRainbowPalette>(indexOf(get(config, "rainbow_palette"), rainbowPalettes));
  result.rainbow_scale = number(config, "rainbow_scale");
  result.rainbow_offset = number(config, "rainbow_offset");
  const auto *density = get(config, "note_density_palette");
  const LightRgb densityLow = jsonColor(get(density, "low"));
  const LightRgb densityHigh = jsonColor(get(density, "high"));
  result.note_density_palette.low = densityLow;
  result.note_density_palette.high = densityHigh;
  const cJSON *stop;
  cJSON_ArrayForEach(stop, get(config, "gradient_stops")) {
    result.gradient_stops[result.gradient_stop_count++] = {
        static_cast<uint8_t>(number(at(stop, 0))), jsonColor(at(stop, 1))};  // keep literal
  }
  result.scale_key = number(config, "scale_key");
  for (int i = 0; i < 2; ++i) result.zone_limits[i] = number(at(get(config, "zone_limits"), i));
  for (int i = 0; i < 3; ++i) result.zone_colors[i] = jsonColor(at(get(config, "zone_colors"), i));
  return result;
}

void parseLightSettings(const cJSON *config, LightSettings &result) {
  using namespace pianoglint;
  static_cast<LightAppearance &>(result) = parseAppearance(config);
  result.count = number(config, "count");
  const int order = indexOf(get(config, "pixel_order"), pixelOrders);
  if (order >= 0) result.pixel_order = static_cast<LightColorOrder>(order);
  result.start = number(config, "start");
  result.reverse = flag(config, "reverse");
  result.density = number(config, "density");
  result.note_min = number(config, "note_min");
  result.note_max = number(config, "note_max");
  const auto offsets = get(config, "offsets");
  result.offset_count = size(offsets);
  for (int i = 0; i < result.offset_count; ++i) {
    const auto row = at(offsets, i);
    result.offsets[i] = {static_cast<uint8_t>(number(at(row, 0))), static_cast<int16_t>(number(at(row, 1)))};
  }
  const cJSON *item;
  cJSON_ArrayForEach(item, get(config, "note_map")) {
    result.note_map[atoi(item->string) - LightSettings::firstNote] = number(item);
  }
  result.freeplay = flag(config, "freeplay");
  if (const auto follow = get(config, "follow"); cJSON_IsObject(follow)) {
    result.follow.mode = flag(follow, "inherit") ? FollowLightMode::Inherit : FollowLightMode::Custom;
    result.follow.brightness = number(follow, "brightness");
    result.follow.color_a = jsonColor(get(follow, "color_a"));
    result.follow.color_b = jsonColor(get(follow, "color_b"));
    result.follow.color_wrong = jsonColor(get(follow, "color_wrong"));
  }
  result.standby_mode = static_cast<LightStandbyMode>(indexOf(get(config, "standby_mode"), standbyModes));
  result.standby_seconds = number(config, "standby_seconds");
  if (const auto *speed = get(config, "standby_speed")) result.standby_speed = number(speed);
  if (const auto *level = get(config, "standby_brightness")) result.standby_brightness = number(level);
  if (const auto *standby = get(config, "standby_palette"); cJSON_IsObject(standby)) {
    const LightRgb standbyColor = jsonColor(get(standby, "color"));
    result.standby_palette.inherit = flag(standby, "inherit");
    result.standby_palette.color = standbyColor;
  }
}
