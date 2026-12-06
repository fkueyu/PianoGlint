#!/usr/bin/env python3
"""Check that the scene document contract is implemented consistently.

schemas/scene-document.json is the authoritative spec for the pedal-triggered
scene groups. The firmware parser (scene_config.h / scenes.h), the management
page editor (index.html + index.js) and the /api/scenes handlers each carry a
copy of the version, key lists, enums and limits; this script fails when one of
them drifts from the spec.
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCHEMA = ROOT / "schemas/scene-document.json"
SCENE_CONFIG = ROOT / "firmware/piano_glint/src/scene_config.h"
SCENES = ROOT / "firmware/piano_glint/src/scenes.h"
WEB_CONFIG = ROOT / "firmware/piano_glint/src/web_config.h"
WEB_CONFIG_IMPL = ROOT / "firmware/piano_glint/src/web_config.cpp"
WEB_SETTINGS = ROOT / "firmware/piano_glint/src/web_settings.cpp"
PAGE = ROOT / "web/management/index.html"
SCRIPT = ROOT / "web/management/index.js"
TOOLS = ROOT / "tools"

problems: list[str] = []


def differ(where: str, expected, actual) -> None:
    if expected != actual:
        problems.append(f"{where}\n  expected: {expected}\n  actual:   {actual}")


def need(pattern: str, text: str, where: str, expected):
    match = re.search(pattern, text, re.S)
    if not match:
        problems.append(f"{where}: pattern not found")
        return None
    return match


def main() -> int:
    spec = json.loads(SCHEMA.read_text(encoding="utf-8"))
    config = SCENE_CONFIG.read_text(encoding="utf-8")
    scenes = SCENES.read_text(encoding="utf-8")
    web_config = WEB_CONFIG.read_text(encoding="utf-8") + "\n" + WEB_CONFIG_IMPL.read_text(encoding="utf-8")
    settings = WEB_SETTINGS.read_text(encoding="utf-8")
    page = PAGE.read_text(encoding="utf-8")
    sys.path.insert(0, str(TOOLS))
    from build_management import SCRIPTS  # the page script is built from these sources

    script = "".join(path.read_text(encoding="utf-8") for path in SCRIPTS)

    # 1. Firmware parser implements the spec.
    differ("scene_config.h: sceneDocumentVersion",
           spec["version"],
           int(need(r"sceneDocumentVersion\s*=\s*(\d+)", config, "scene_config.h", None).group(1)))
    differ("scene_config.h: maxSceneGroups",
           spec["maxGroups"],
           int(need(r"maxSceneGroups\s*=\s*(\d+)", config, "scene_config.h", None).group(1)))
    differ("scene_config.h: defaultSceneGroup",
           spec["defaultGroup"],
           need(r'defaultSceneGroup\[\]\s*=\s*"([^"]+)"', config, "scene_config.h", None).group(1))
    triggers = sorted(set(re.findall(r'strcmp\(edge,\s*"([^"]+)"\)', config)))
    differ("scene_config.h: trigger enum", sorted(spec["triggers"]), triggers)
    pedals = sorted({int(value) for value in re.findall(r"control\s*!=\s*(\d+)", config)})
    differ("scene_config.h: pedal enum", sorted(spec["pedals"]), pedals)
    differ("scene_config.h: document key count",
           len(spec["documentKeys"]),
           int(need(r"size\(document\)\s*!=\s*(\d+)", config, "scene_config.h", None).group(1)))
    differ("scene_config.h: group key count",
           len(spec["groupKeys"]),
           int(need(r"size\(group\)\s*!=\s*(\d+)\s*\+", config, "scene_config.h", None).group(1)))

    # 2. Scene bank capacity and the name limits.
    differ("scenes.h: SceneBank::capacity",
           spec["maxNamesPerGroup"],
           int(need(r"static constexpr size_t capacity\s*=\s*(\d+)", scenes, "scenes.h", None).group(1)))
    differ("web_config.h: PresetName max bytes",
           spec["name"]["maxBytes"] + 1,
           int(need(r"struct PresetName\s*\{\s*char text\[(\d+)\]", web_config, "web_config.h", None).group(1)))
    differ("web_config.h: PresetName max characters",
           spec["name"]["maxCharacters"],
           int(need(r"characters\s*>\s*(\d+)", web_config, "web_config.h", None).group(1)))

    # 3. Management page editor implements the spec.
    differ("index.html: scenePedal options",
           spec["pedals"],
           [int(value) for value in re.findall(
               r'value="([^"]*)"',
               need(r'<select[^>]*id="scenePedal"[^>]*>(.*?)</select>', page, "index.html", None).group(1))])
    differ("index.html: sceneTrigger options",
           spec["triggers"],
           re.findall(r'value="([^"]*)"',
                      need(r'<select[^>]*id="sceneTrigger"[^>]*>(.*?)</select>', page, "index.html", None).group(1)))
    slots = re.findall(r'["\'](sceneSlot\d)["\']', script)
    differ("index.js: scene slots", spec["maxNamesPerGroup"], len(slots))
    draft = need(r"const next=\{([^}]*)\};", script, "index.js", None).group(1)
    draft_keys = [
        re.match(r"\s*([A-Za-z_$][\w$]*)", part).group(1)
        for part in draft.split(",")
        if part.strip()
    ]
    differ("index.js: scene draft keys",
           sorted(spec["groupKeys"] + [spec["groupTriggerKey"]]),
           sorted(draft_keys))
    differ("index.html: scene group name maxlength",
           spec["name"]["maxCharacters"],
           int(need(r'id="sceneGroupName"[^>]*maxlength="(\d+)"', page, "index.html", None).group(1)))

    # 4. /api/scenes implements the spec.
    differ("web_settings.cpp: POST body key count",
           len(spec["http"]["postScenesRequestKeys"]),
           int(need(r"size\(body\)\s*!=\s*(\d+)", settings, "web_settings.cpp", None).group(1)))
    response_keys = set(re.findall(r'cJSON_Add\w+ToObject\(out\.get\(\),\s*"([^"]+)"', settings))
    built = set(spec["documentKeys"]) | response_keys
    differ("/api/scenes response keys", sorted(spec["http"]["getScenesKeys"]), sorted(built))

    if problems:
        print("Scene document contract is inconsistent:\n")
        for problem in problems:
            print(f"- {problem}")
        return 1
    print("Scene document contract is consistent across firmware, page and API.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
