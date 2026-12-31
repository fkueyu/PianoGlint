#!/usr/bin/env python3
"""Package the management panels as one offline firmware response."""

import argparse
import gzip
import json
import re
from io import BytesIO
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PAGE = ROOT / "web/management/index.html"
STYLES = ROOT / "web/management/index.css"
# The page script is kept as focused sources and concatenated in this order
# so the shipped page stays a single inline script.
THEME_MODE = ROOT / "web/shared/theme-mode.js"
UI_LANGUAGE = ROOT / "web/shared/ui-language.js"
SCRIPTS = [THEME_MODE, UI_LANGUAGE, *[ROOT / "web/management" / name for name in (
    "qr.js", "index.js", "device.js", "presets.js", "connection.js", "library.js", "scenes.js", "monitor.js",
    "practice.js", "panels.js", "hints.js",
)]]
MAST = ROOT / "web/shared/mast.css"
ENDPOINTS = ROOT / "web/shared/endpoints.ts"
THEME = ROOT / "web/shared/theme.css"
ASSETS = ROOT / "docs/assets"
CONNECTIONS = ROOT / "web/management/connections.html"
CONNECTION_STYLES = ROOT / "web/management/connections.css"
DEVICE = ROOT / "web/management/device.html"
DEVICE_STYLES = ROOT / "web/management/device.css"
HEADER = ROOT / "firmware/piano_glint/src/management_ui.h"
UI_LANGUAGE_FILE = ROOT / "web/shared/ui-language.js"
TEXT_ATTRIBUTES = {"placeholder", "title", "aria-label", "aria-valuetext", "alt"}


def load_ui_strings():
    source = UI_LANGUAGE_FILE.read_text(encoding="utf-8")
    start = source.index("const UI_STRINGS = {") + len("const UI_STRINGS = ")
    end = source.index("\n}\n\nconst UI_PATTERNS", start) + 2
    return json.loads(source[start:end])


def translate_static_html(source, strings):
    """Translate only static HTML text and attributes, never inline scripts/styles."""
    blocks = []

    def stash(match):
        blocks.append(match.group(0))
        return f"\x00BLOCK{len(blocks) - 1}\x00"

    source = re.sub(r"<script\b[^>]*>.*?</script>|<style\b[^>]*>.*?</style>", stash,
                    source, flags=re.S | re.I)

    def translate(value):
        text = value.strip()
        if not text or not re.search(r"[\u4e00-\u9fff]", text):
            return value
        return value.replace(text, strings[text]) if text in strings else value

    def attribute(match):
        name, quote, value = match.group(1), match.group(2), match.group(3)
        if name.lower() in TEXT_ATTRIBUTES:
            value = translate(value)
        return f"{name}={quote}{value}{quote}"

    source = re.sub(r"\b([\w-]+)=([\"'])(.*?)\2", attribute, source, flags=re.S)
    source = re.sub(r">([^<>]+)<", lambda match: ">" + translate(match.group(1)) + "<", source)
    for index, block in enumerate(blocks):
        source = source.replace(f"\x00BLOCK{index}\x00", block)
    return source


def server_language_page(html, language):
    """Mark which language the firmware selected for this response."""
    return re.sub(r"<html\b[^>]*>", f'<html lang="{language}" data-server-lang="{language}">',
                  html, count=1)


def data_uri(path):
    from base64 import b64encode

    return "data:image/png;base64," + b64encode(path.read_bytes()).decode("ascii")


def inline_endpoints():
    """Render the shared endpoint module as plain script statements."""
    source = ENDPOINTS.read_text(encoding="utf-8")
    source = re.sub(r"^export ", "", source, flags=re.M)
    return source.replace(" as const", "")


def render_page(source):
    slots = {
        '/* theme styles */': (THEME,),
        '/* mast styles */': (MAST,),
        '/* index styles */': (STYLES,),
        '/* panel styles */': (CONNECTION_STYLES, DEVICE_STYLES),
        '/* index script */': tuple(SCRIPTS),
        '<!-- connections -->': (CONNECTIONS,),
        '<!-- device -->': (DEVICE,),
    }
    source = source.replace("{{favicon}}", data_uri(ASSETS / "logo-32.png"))
    source = source.replace("{{logo}}", data_uri(ASSETS / "logo-64.png"))
    for marker, files in slots.items():
        if source.count(marker) != 1:
            raise ValueError(f"Management page must contain exactly one {marker!r} marker")
        if marker == "/* index script */":
            # The shared theme controller is an ES module for the Vue app; the
            # management page ships as one classic script, so drop exports.
            text = "".join(re.sub(r"^export ", "", file.read_text(encoding="utf-8"), flags=re.M)
                           if file in (THEME_MODE, UI_LANGUAGE) else file.read_text(encoding="utf-8")
                           for file in files)
        else:
            text = "".join(file.read_text(encoding="utf-8") for file in files)
        source = source.replace(marker, text, 1)
    # The script file carries a marker for the shared endpoint constants.
    return source.replace("/* shared endpoints */", inline_endpoints())


def render_header(payload, *, symbol="managementPage", generator="tools/build_management.py"):
    if isinstance(payload, str):
        payload = payload.encode("utf-8")
    output = BytesIO()
    # Keep the gzip header independent of the build time and host OS.
    with gzip.GzipFile(fileobj=output, mode="wb", compresslevel=9, mtime=0) as archive:
        archive.write(payload)
    data = output.getvalue()
    rows = ["    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ","
            for i in range(0, len(data), 16)]
    return (f"// Generated by {generator}.\n"
            "#pragma once\n\n#include <Arduino.h>\n\n"
            f"const uint8_t {symbol}[] PROGMEM = {{\n"
            + "\n".join(rows)
            + f"\n}};\nconstexpr size_t {symbol}Size = sizeof({symbol});\n")


def render_headers():
    chinese = server_language_page(render_page(PAGE.read_text(encoding="utf-8")), "zh")
    english = server_language_page(
        translate_static_html(chinese, load_ui_strings()), "en")
    static_english = re.sub(r"<script\b[^>]*>.*?</script>|<style\b[^>]*>.*?</style>", "",
                            english, flags=re.S | re.I)
    if re.search(r"[\u4e00-\u9fff]", static_english):
        raise ValueError("English management page still contains static Chinese text")
    return (render_header(chinese.encode("utf-8"), symbol="managementPage")
            + "\n" + render_header(english.encode("utf-8"), symbol="managementPageEn"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="reject a stale generated header")
    args = parser.parse_args()
    expected = render_headers()
    if args.check:
        if not HEADER.exists() or HEADER.read_text(encoding="utf-8") != expected:
            parser.exit(1, "S3 page header stale. Run tools/build_management.py.\n")
    else:
        HEADER.write_text(expected, encoding="utf-8")


if __name__ == "__main__":
    main()
