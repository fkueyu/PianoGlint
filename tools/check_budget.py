#!/usr/bin/env python3
"""Guard the firmware flash and embedded-page size budgets.

OTA requires two equal application slots; the app partition cannot grow
without repartitioning the device. Check both the generated embedded page
headers (committed, so CI can see them) and an optional freshly compiled
application image.
"""
from __future__ import annotations

import argparse
import gzip
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PARTITIONS = ROOT / "firmware/piano_glint/partitions.csv"
HEADERS = ROOT / "firmware/piano_glint/src"

# gzip payload ceilings for the pages embedded in the firmware (bytes).
PAGE_BUDGETS = {
    ("control_panel_ui.h", "controlPanelPage"): 460800,  # 450 KiB
    ("management_ui.h", "managementPage"): 143360,       # 140 KiB
    ("management_ui.h", "managementPageEn"): 143360,     # 140 KiB
}
WARN_RATIO = 0.90
APP_WARN_RATIO = 0.80
APP_FAIL_RATIO = 0.90


def app_partition_size() -> int:
    for line in PARTITIONS.read_text(encoding="utf-8").splitlines():
        fields = [part.strip() for part in line.split(",")]
        if len(fields) >= 5 and fields[0] == "app0":
            return int(fields[4], 0)
    raise ValueError("app0 partition not found in partitions.csv")


def header_payloads(header: Path) -> dict[str, bytes]:
    text = header.read_text(encoding="utf-8")
    payloads = {}
    for symbol, body in re.findall(r"const uint8_t (\w+)\[\] PROGMEM = \{(.*?)\n\};", text, re.S):
        payloads[symbol] = bytes(int(value, 16) for value in re.findall(r"0x([0-9a-f]{2})", body))
    return payloads


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path, help="freshly compiled application image to check")
    args = parser.parse_args()

    partition = app_partition_size()
    problems = 0

    for (filename, symbol), budget in PAGE_BUDGETS.items():
        payloads = header_payloads(HEADERS / filename)
        if symbol not in payloads:
            print(f"FAIL {filename}: missing embedded page {symbol}", file=sys.stderr)
            problems += 1
            continue
        data = payloads[symbol]
        plain = len(gzip.decompress(data))
        ratio = len(data) / budget
        label = f"{symbol} ({filename})"
        if len(data) > budget:
            print(f"FAIL {label}: {len(data)} B gzip exceeds {budget} B budget", file=sys.stderr)
            problems += 1
        elif ratio >= WARN_RATIO:
            print(f"WARN {label}: {len(data)} B gzip ({ratio:.0%} of budget, {plain} B plain)", file=sys.stderr)
        else:
            print(f"OK   {label}: {len(data)} B gzip ({ratio:.0%} of budget, {plain} B plain)")

    if args.image:
        size = args.image.stat().st_size
        ratio = size / partition
        label = f"application image ({args.image.name})"
        if ratio > APP_FAIL_RATIO:
            print(f"FAIL {label}: {size} B exceeds {APP_FAIL_RATIO:.0%} of {partition} B app partition",
                  file=sys.stderr)
            problems += 1
        elif ratio >= APP_WARN_RATIO:
            print(f"WARN {label}: {size} B ({ratio:.1%} of {partition} B app partition)", file=sys.stderr)
        else:
            print(f"OK   {label}: {size} B ({ratio:.1%} of {partition} B app partition)")

    return 1 if problems else 0


if __name__ == "__main__":
    raise SystemExit(main())
