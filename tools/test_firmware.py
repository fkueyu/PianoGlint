#!/usr/bin/env python3
"""Compile and run the firmware regression tests on the host computer."""

import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = ROOT / "firmware/piano_glint"
TESTS = ROOT / "tests/firmware"
STORAGE_TESTS = {"midi_library_test", "recording_test"}


def main():
    compiler = os.environ.get("CXX", "c++")
    suites = sorted(TESTS.glob("*_test.cpp"))
    if not suites:
        raise SystemExit("No firmware tests found.")

    with TemporaryDirectory(prefix="pianoglint-tests-") as directory:
        for suite in suites:
            executable = Path(directory) / suite.stem
            sources = [suite, FIRMWARE / "src/playback.cpp"]
            if suite.stem == "piano_lights_test":
                sources.extend(sorted((FIRMWARE / "src").glob("piano_lights*.cpp")))
            if suite.stem in STORAGE_TESTS:
                sources.extend([
                    FIRMWARE / "src/midi_library.cpp",
                    FIRMWARE / "src/practice_presets.cpp",
                    FIRMWARE / "src/library_backup.cpp",
                    FIRMWARE / "src/recording.cpp",
                ])
            if suite.stem == "smf_test":
                sources.append(FIRMWARE / "src/smf.cpp")

            includes: list[str] = []
            if suite.stem in {"web_config_test", "online_manifest_test"}:
                # The contract validator needs cJSON; vendored under tests/ for the host.
                sources.extend([FIRMWARE / "src/web_config.cpp", TESTS / "third_party/cjson/cJSON.cpp"])
                includes = ["-I", str(TESTS / "third_party/cjson")]

            objects = []
            for source in sources:
                if source.suffix == ".c" or "third_party" in str(source):
                    # Vendored cJSON is not warning-clean under -Werror.
                    obj = Path(directory) / (source.stem + ".o")
                    subprocess.run([compiler, "-std=c++17", "-c", "-I", TESTS / "fixtures",
                                    *includes, str(source), "-o", str(obj)], check=True)
                    objects.append(obj)
                else:
                    objects.append(source)
            subprocess.run(
                [compiler, "-std=c++17", "-Wall", "-Wextra", "-pedantic", "-Werror",
                 "-I", TESTS / "fixtures", *includes, f'-DPIANOGLINT_TEST_FIXTURES="{TESTS / "fixtures"}"',
                 *[str(item) for item in objects], "-o", executable],
                check=True,
            )
            command = [executable]
            if suite.stem == "piano_lights_test":
                sources.append(FIRMWARE / "src/piano_lights.cpp")
            if suite.stem in STORAGE_TESTS:
                storage = Path(directory) / (suite.stem + "-storage")
                storage.mkdir()
                # The device uses a short LittleFS mount point. Keep the
                # fixture path short even when the system temp path is long.
                command.append(storage.name)
            subprocess.run(command, cwd=directory, check=True)
            print(f"PASS {suite.stem}", flush=True)


if __name__ == "__main__":
    main()
