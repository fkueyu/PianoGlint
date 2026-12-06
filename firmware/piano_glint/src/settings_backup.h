// Settings backup and restore document.
#pragma once

#include "scene_config.h"

namespace pianoglint {

inline constexpr int settingsBackupVersion = 2;
inline constexpr size_t maxSettingsBackupBytes = 8192;

inline Json makeSettingsBackup(const cJSON *config, const cJSON *scenes) {
  auto doc = object();
  if (!doc || !cJSON_AddNumberToObject(doc.get(), "version", settingsBackupVersion) ||
      !set(doc.get(), "config", clone(config)) || !set(doc.get(), "scenes", clone(scenes))) return own(nullptr);
  return doc;
}

inline const char *decodeSettingsBackup(const cJSON *doc, Json &config, Json &scenes) {
  if (!integer(get(doc, "version"), settingsBackupVersion, settingsBackupVersion)) return "不支持的备份版本";
  if (!cJSON_IsObject(doc) || size(doc) != 3) return "备份内容不完整或含有未知字段";
  auto settings = clone(get(doc, "config"));
  if (const char *error = validate(settings.get(), true)) return error;
  const auto *groups = get(doc, "scenes");
  if (!validSceneDocument(groups)) return "备份中的踏板场景组无效";
  auto normalized = normalizeSceneDocument(clone(groups));
  if (!normalized) return memoryError;
  config = std::move(settings);
  scenes = std::move(normalized);
  return nullptr;
}

}  // namespace pianoglint
