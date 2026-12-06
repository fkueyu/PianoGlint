#!/bin/bash
# Build and flash one commit, then report whether the device boot-loops.
# usage: tools/bisect_boot.sh <commit>
set -e
cd /Users/pengyu/Project/AINX/PianoGlint
CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
PORT=/dev/cu.usbmodem5D330495131
ESPTOOL=$(ls ~/Library/Arduino15/packages/esp32/tools/esptool_py/*/esptool | head -1)
git checkout -q "$1"
echo "COMMIT $(git log -1 --format='%h %s' | cut -c1-64)"
rm -rf build/bisect
if ! "$CLI" compile --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PartitionScheme=default_8MB,DebugLevel=warn,PSRAM=opi" \
    --build-path build/bisect \
    --build-property "compiler.cpp.extra_flags=-DPIANOGLINT_BUILD_DATE=20261124 -DPIANOGLINT_BUILD_NUMBER=900" \
    firmware/piano_glint > build/bisect-build.log 2>&1; then
  echo "RESULT BUILD_FAILED"; exit 0
fi
"$ESPTOOL" --chip esp32s3 -p "$PORT" -b 921600 write-flash 0x10000 build/bisect/piano_glint.ino.bin > build/bisect-flash.log 2>&1 || { echo "RESULT FLASH_FAILED"; exit 0; }
python3 - <<'PY'
import os, select, termios, time
port = "/dev/cu.usbmodem5D330495131"
fd = os.open(port, os.O_RDWR | os.O_NONBLOCK)
a = termios.tcgetattr(fd)
a[0] = 0; a[1] = 0
a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
a[3] = 0
a[4] = termios.B115200; a[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, a)
deadline = time.time() + 8
buf = b""
while time.time() < deadline:
    r, _, _ = select.select([fd], [], [], 0.3)
    if r:
        try: buf += os.read(fd, 8192)
        except OSError: pass
os.close(fd)
t = buf.decode("utf-8", errors="replace")
print("RESULT", "PANIC" if ("Guru" in t or t.count("Rebooting") > 1) else "OK",
      "| panics:", t.count("Guru"), "| reboots:", t.count("Rebooting"))
PY
