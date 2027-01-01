#!/usr/bin/env python3
"""Build a numbered ESP32-S3 application image for web OTA."""

import argparse
from datetime import datetime, timedelta, timezone
import fcntl
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


ROOT = Path(__file__).resolve().parents[1]
BOARD = "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=default_8MB,DebugLevel=warn,PSRAM=opi"
BUILD_LOCK = ROOT / "build" / "firmware" / ".build.lock"
BUILD_TIMEZONE = timezone(timedelta(hours=8))


def build(cli, build_path):
    subprocess.run([sys.executable, str(ROOT / "tools" / "build_management.py"), "--check"], check=True)
    BUILD_LOCK.parent.mkdir(parents=True, exist_ok=True)
    with BUILD_LOCK.open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        date = datetime.now(BUILD_TIMEZONE).strftime("%Y%m%d")
        pattern = re.compile(rf"piano_glint-{date}\.(\d{{3}})\.bin")
        builds = (pattern.fullmatch(path.name) for path in ROOT.iterdir())
        number = max((int(match[1]) for match in builds if match), default=0) + 1
        if number > 999:
            raise ValueError("Build numbers for this date are exhausted.")
        version = f"{date}.{number:03d}"
        flags = f"-DPIANOGLINT_BUILD_DATE={date} -DPIANOGLINT_BUILD_NUMBER={number:03d}"
        subprocess.run([
            cli, "compile", "--fqbn", BOARD, "--build-path", str(build_path),
            "--build-property", f"compiler.cpp.extra_flags={flags}",
            str(ROOT / "firmware" / "piano_glint"),
        ], check=True, cwd=ROOT)
        image = build_path / "piano_glint.ino.bin"
        if version.encode() + b"\0" not in image.read_bytes():
            raise ValueError(f"The compiled image is missing firmware version {version}.")
        destination = ROOT / f"piano_glint-{version}.bin"
        with TemporaryDirectory(dir=BUILD_LOCK.parent) as temporary:
            staged_image = Path(temporary) / destination.name
            shutil.copyfile(image, staged_image)
            subprocess.run([sys.executable, str(ROOT / "tools" / "check_budget.py"),
                            "--image", str(staged_image)], check=True)
            staged_image.replace(destination)
        print(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arduino-cli", default="arduino-cli", help="path to arduino-cli")
    parser.add_argument("--build-path", type=Path, default=ROOT / "build" / "arduino")
    args = parser.parse_args()
    try:
        build(args.arduino_cli, args.build_path.resolve())
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Firmware build failed: {error}\n")


if __name__ == "__main__":
    main()
