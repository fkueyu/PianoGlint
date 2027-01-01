#!/usr/bin/env python3
"""Check that the light settings contract is implemented consistently.

schemas/light-settings.json is the authoritative spec. The firmware validator,
the Vue control panel and the embedded management page each carry a copy of the
field and enum lists; this script fails when one of them drifts from the spec.
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCHEMA = ROOT / "schemas/light-settings.json"
CONTRACT = ROOT / "firmware/piano_glint/src/settings_contract.h"
FIRMWARE = ROOT / "firmware/piano_glint/src/web_config.h"
FIRMWARE_IMPL = ROOT / "firmware/piano_glint/src/web_config.cpp"
LIGHTING = ROOT / "web/control-panel/src/lighting.ts"
MAPPING = ROOT / "web/control-panel/src/mapping.ts"
MANAGEMENT = ROOT / "web/management/index.html"

problems: list[str] = []


def differ(where: str, expected, actual) -> None:
    if expected != actual:
        problems.append(f"{where}\n  expected: {expected}\n  actual:   {actual}")


def firmware_arrays(text: str) -> dict[str, list[str]]:
    arrays = {}
    for name in ("appearanceKeys", "optionalKeys", "structuralKeys",
                 "lightModes", "colorModes", "standbyModes", "pixelOrders", "rainbowPalettes"):
        match = re.search(rf"const char \*{name}\[\] = \{{([^}}]*)\}};", text)
        if not match:
            raise SystemExit(f"web_config.h: missing {name}")
        arrays[name] = re.findall(r'"([^"]*)"', match.group(1))
    return arrays


def firmware_defaults(text: str) -> dict:
    # The parsed defaults are cached; the canonical document lives in a
    # constexpr string but older revisions returned parse(R"(...)") directly.
    match = re.search(r'constexpr const char \*defaultSettingsJson = R"\((\{.*?\})\)";', text, re.S)
    if not match:
        match = re.search(r'return parse\(R"\((\{.*?\})\)"\);', text, re.S)
    if not match:
        raise SystemExit("web_config.cpp: missing default settings JSON")
    return json.loads(match.group(1))


def module_enum_values(text: str, name: str) -> list[str]:
    match = re.search(rf"export const {name} = \[(.*?)\] as const", text, re.S)
    if not match:
        raise SystemExit(f"lighting.ts: missing {name}")
    return re.findall(r"value: '([^']+)'", match.group(1))


def main() -> int:
    schema = json.loads(SCHEMA.read_text(encoding="utf-8"))
    config = (CONTRACT.read_text(encoding="utf-8") + "\n" +
              FIRMWARE.read_text(encoding="utf-8") + "\n" +
              FIRMWARE_IMPL.read_text(encoding="utf-8"))
    arrays = firmware_arrays(config)

    # 1. Firmware implements the spec.
    for group, name in (("appearance", "appearanceKeys"), ("optional", "optionalKeys"),
                        ("structural", "structuralKeys")):
        differ(f"firmware {name}", schema["keys"][group], arrays[name])
    for enum, name in (("light_mode", "lightModes"), ("color_mode", "colorModes"),
                       ("standby_mode", "standbyModes"), ("pixel_order", "pixelOrders"),
                       ("rainbow_palette", "rainbowPalettes")):
        differ(f"firmware {name}", schema["enums"][enum], arrays[name])

    # 2. Defaults only use declared keys and declared enum values.
    known = {key for group in schema["keys"].values() for key in group}
    differ("defaults keys not declared", sorted(set(schema["defaults"]) - known), [])
    differ("schema defaults", schema["defaults"], firmware_defaults(config))
    for field, options in schema["enums"].items():
        value = schema["defaults"].get(field)
        if value is not None and value not in options:
            problems.append(f"defaults.{field} = {value!r} is not one of {options}")

    # 3. Vue control panel copies.
    lighting = LIGHTING.read_text(encoding="utf-8")
    for enum, name in (("light_mode", "lightModes"), ("color_mode", "colorModes"),
                       ("standby_mode", "standbyModes"), ("rainbow_palette", "rainbowPalettes")):
        differ(f"lighting.ts {name}", set(schema["enums"][enum]), set(module_enum_values(lighting, name)))
    mapping = MAPPING.read_text(encoding="utf-8")
    orders = re.search(r"export const pixelOrders = \[([^\]]*)\]", mapping)
    if not orders:
        raise SystemExit("mapping.ts: missing pixelOrders")
    differ("mapping.ts pixelOrders", set(schema["enums"]["pixel_order"]),
           set(re.findall(r"'([^']+)'", orders.group(1))))
    keys = re.search(r"const lightingKeys = \[(.*?)\] as const", lighting, re.S)
    if not keys:
        raise SystemExit("lighting.ts: missing lightingKeys")
    differ("lighting.ts unknown keys", sorted(set(re.findall(r"'([^']+)'", keys.group(1))) - known), [])

    # 4. Management page select options (only the selects it still renders).
    page = MANAGEMENT.read_text(encoding="utf-8")
    for enum in schema["enums"]:
        select = re.search(rf'<select id="{enum}">(.*?)</select>', page, re.S)
        if select:
            differ(f"management page #{enum}", set(schema["enums"][enum]),
                   set(re.findall(r'value="([^"]*)"', select.group(1))))

    if problems:
        print("Settings contract drift:")
        for problem in problems:
            print(" - " + problem)
        return 1
    print("Settings contract is consistent across firmware and both web apps.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
