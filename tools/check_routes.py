#!/usr/bin/env python3
"""Check that web/shared/endpoints.ts and the firmware routes agree.

The browser stops at compile time if it calls an endpoint that the firmware
does not implement, and a firmware route that no front end calls is dead API
surface. endpointBases are dynamic prefixes: they are allowed to have no exact
literal on either side, but must be used by dispatch code in the firmware.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENDPOINTS = ROOT / "web/shared/endpoints.ts"
FIRMWARE = ROOT / "firmware/piano_glint/src"

problems: list[str] = []


def endpoints_from_source(source: str, export: str) -> set[str]:
    start = source.index(f"export const {export} = {{")
    end = source.index("} as const", start)
    body = source[start:end]
    return set(re.findall(r"['\"](/api/[^'\"]+)['\"]", body))


def firmware_paths() -> set[str]:
    paths: set[str] = set()
    for source in sorted(FIRMWARE.glob("*.cpp")) + sorted(FIRMWARE.glob("*.h")):
        for match in re.findall(r'["\'](/api/[a-z0-9/_-]+)["\']', source.read_text(encoding="utf-8")):
            paths.add(match)
    return paths


def main() -> int:
    source = ENDPOINTS.read_text(encoding="utf-8")
    static = endpoints_from_source(source, "endpoints")
    bases = endpoints_from_source(source, "endpointBases")
    firmware = firmware_paths()

    for path in sorted(static - firmware):
        problems.append(f"endpoints.ts declares {path}, but no firmware route handles it")
    for path in sorted(firmware - static - bases):
        problems.append(f"firmware implements {path}, but endpoints.ts does not declare it")
    for base in sorted(bases):
        if base.endswith("/") and not any(other != base and other.startswith(base) for other in firmware):
            problems.append(f"endpointBases prefix {base} has no concrete firmware route")

    if problems:
        for problem in problems:
            print(f"FAIL {problem}", file=sys.stderr)
        return 1
    print(f"routes OK: {len(static)} endpoints, {len(bases)} dynamic bases, {len(firmware)} firmware paths")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
