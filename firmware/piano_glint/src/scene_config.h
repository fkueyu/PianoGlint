// Scene bank persistence in JSON.
#pragma once

#include "scenes.h"
#include "web_config.h"

namespace pianoglint {

inline constexpr int maxSceneGroups = 6;
inline constexpr int sceneDocumentVersion = 2;
inline constexpr char defaultSceneGroup[] = "默认场景";

inline bool validSceneOrder(const cJSON *value) {
  const auto *pedal = get(value, "pedal");
  const auto *names = get(value, "names");
  if (!cJSON_IsObject(value) || !integer(pedal, 0, 67) ||
      !cJSON_IsArray(names) || size(names) > static_cast<int>(SceneBank::capacity)) return false;
  const int control = number(pedal);
  if (control != 0 && control != 64 && control != 66 && control != 67) return false;
  for (int i = 0; i < size(names); ++i) {
    PresetName name{};
    const auto *entry = at(names, i);
    if (!presetName(entry, name)) return false;
    for (int j = 0; j < i; ++j) {
      if (std::strcmp(string(entry), string(at(names, j))) == 0) return false;
    }
  }
  return true;
}

inline cJSON *selectedSceneGroup(const cJSON *document) {
  const char *selected = string(get(document, "selected"));
  if (!selected) return nullptr;
  cJSON *group;
  cJSON_ArrayForEach(group, get(document, "groups")) {
    const char *name = string(get(group, "name"));
    if (name && std::strcmp(name, selected) == 0) return group;
  }
  return nullptr;
}

inline bool validSceneDocument(const cJSON *document) {
  const auto *groups = get(document, "groups");
  if (!cJSON_IsObject(document) || size(document) != 3 ||
      !integer(get(document, "version"), sceneDocumentVersion, sceneDocumentVersion) ||
      !cJSON_IsArray(groups) || size(groups) < 1 || size(groups) > maxSceneGroups) return false;
  for (int i = 0; i < size(groups); ++i) {
    const auto *group = at(groups, i);
    const auto *label = get(group, "name");
    const auto *trigger = get(group, "trigger");
    const char *edge = string(trigger);
    PresetName name{};
    if (trigger && (!edge || (std::strcmp(edge, "press") && std::strcmp(edge, "release")))) return false;
    if (size(group) != 3 + (trigger != nullptr) || !validSceneOrder(group) || !presetName(label, name) ||
        std::strcmp(name.text, string(label)) != 0) return false;
    for (int j = 0; j < i; ++j) {
      if (std::strcmp(name.text, string(get(at(groups, j), "name"))) == 0) return false;
    }
  }
  return selectedSceneGroup(document) != nullptr;
}

inline Json normalizeSceneDocument(Json document) {
  if (validSceneDocument(document.get())) {
    cJSON *group;
    cJSON_ArrayForEach(group, get(document.get(), "groups")) {
      if (!get(group, "trigger") && !cJSON_AddStringToObject(group, "trigger", "press")) return own(nullptr);
    }
    return document;
  }
  if (size(document.get()) != 2 || !validSceneOrder(document.get())) return own(nullptr);
  auto out = object();
  if (!out || !cJSON_AddNumberToObject(out.get(), "version", sceneDocumentVersion) ||
      !cJSON_AddStringToObject(out.get(), "selected", defaultSceneGroup) ||
      !cJSON_AddStringToObject(document.get(), "name", defaultSceneGroup) ||
      !cJSON_AddStringToObject(document.get(), "trigger", "press")) return own(nullptr);
  auto *groups = cJSON_AddArrayToObject(out.get(), "groups");
  if (!groups || !append(groups, std::move(document))) return own(nullptr);
  return out;
}

}  // namespace pianoglint
