# Development

[中文](development.md) | **English**

## Environment

- Arduino-ESP32 **3.3.12** and EspUsbHost **2.10.1**. Boards and wiring are covered in [Setup and wiring](setup.en.md).
- The front end requires Node.js **22.18.0 or newer** and pnpm **10 or newer**.
- Web packaging and host tests use Python **3.9 or newer**. Firmware host tests need a C++17 compiler on macOS or Linux.

Run every command from the repository root. The root `Makefile` wraps them into these targets:

```sh
make test         # firmware host tests and management-page interaction tests
make web          # install web deps, typecheck, unit tests, and build
make assets       # regenerate embedded page headers after make web
make check        # settings/scene contracts
make check-assets # generated page headers match the web sources
make firmware     # build the OTA image; ARDUINO_CLI=... selects arduino-cli
```

## Build the web UI

Read the [Interface design](interface-design.en.md) before changing buttons, copy, or spacing.

```sh
pnpm --dir web/control-panel install --frozen-lockfile
pnpm --dir web/control-panel typecheck
pnpm --dir web/control-panel test
pnpm --dir web/control-panel build
python3 tools/build_control_panel.py
python3 tools/build_management.py
```

The Vue app in `web/control-panel/` provides lighting settings and LED mapping calibration at `/lighting` and `/calibration`. The management page in `web/management/` provides connections, device/backup, presets, and recording; the Lighting/Calibration tabs simply navigate to the Vue pages and no longer contain a fallback editor. `index.html` is the page skeleton; `index.css` and the responsibility-split scripts are inlined by the build script, together with the theme, connection, and device styles. The packers compress the result into `control_panel_ui.h` and `management_ui.h` under `firmware/piano_glint/src/`.

Both front ends share design tokens from `web/shared/theme.css`, shell/header rules from `web/shared/mast.css`, theme preference handling from `web/shared/theme-mode.js`, and the Chinese/English UI catalog from `web/shared/ui-language.js`. A small boot script writes `<html data-theme>` before the stylesheets paint; the management packer strips ES-module `export` keywords before inlining the same module. Both pages use the logo from `docs/assets/`: the management page replaces `{{favicon}}`/`{{logo}}` with data URIs, and the control panel imports it through Vite, so each page stays a single file with no external requests. The firmware uses the committed generated headers and builds without the front-end toolchain. Update the generated files and the front-end third-party licenses whenever web sources change.

## Regression tests

```sh
python3 tools/check_settings_schema.py
python3 tools/build_control_panel.py --check
python3 tools/build_management.py --check
python3 tools/test_firmware.py
node tests/web/management.test.cjs
```

The settings-contract check compares `schemas/light-settings.json` with firmware validation, control-panel types, and management-page fields; any enum or field drift fails. The firmware parses the default settings JSON once, caches it, and returns clones for validation/reset instead of re-parsing on every preview or save. Host tests cover MIDI parsing and forwarding, lighting effects, presets, recording, the song library, and MIDI file parsing. The web interaction test runs the management page embedded in firmware. Changes involving USB, Bluetooth, or the LED strip still need checking on the [reference hardware](setup.en.md#hardware).

### Effect checklist

| Scene | Checks |
| --- | --- |
| Boot | The two side points decelerate, meet, and fade through the center without changing shape. |
| Standby | Brightness ceilings are for standby brightness 100%; the slider scales them and never exceeds them. Same-color breathing is frame-synchronized; with rainbow inheritance, the whole strip shares one slowly changing hue. Breathing spans roughly 8..64/255 (the low end is about 1/8 of the peak). One-way/two-way Scan is a solid bar about `count/14` long, with a single sub-pixel head transition (crisp) and a tail fading over about `count/22` (soft); one sweep takes about 8 seconds at 100% speed. Near an end, the tail retracts before reversing. Aurora caps at 32/255 and layers three soft curtains drifting at different speeds with a faint moving texture; overlaps are brighter. Rounding remainders alternate between frames (~75 Hz, above flicker fusion) so each frame has one uniform color/brightness across the strip. The darkest four levels do not alternate because one code is most of the light there; they hold the nearest level instead. |
| Standby · Wave | A single peak about 16% of the strip travels back and forth (about 8 seconds one way), with ~10% base light and a 40/255 cap. |
| Standby · Lava lamp | Four blobs 11–24% wide drift and pulse on 19–33 second periods; overlaps take the brighter value; 6% base light, 40/255 cap. |
| Standby · Ripple | Three rings 1.4 seconds apart expand from random positions and fade; ring width is about `count/30`; 40/255 cap. |
| Standby · Stardust | Each LED has an independent 2.6–7.8 second cycle, fades over 0.5–1.2 seconds after lighting, and about 15% are lit at once; 56/255 cap. |
| Standby · Fireworks | Two bursts alternate about every 2.6 seconds: a bright core, an expanding ring, then extinction over ~1.6 seconds; 56/255 cap. |
| Standby · Rainbow | A 9-second rotation spreads and moves a rainbow along the strip using the Keyboard rainbow palette, span, and start hue, independent of the standby palette source; 48/255 cap. |
| Playback and preview | Check immediate key response, fading, velocity, pedal, rainbow, and neighbor LEDs. Pulse release fades from the inner edge frame by frame. Velocity rainbow blends soft to hard colors; a higher velocity curve brings soft notes closer to the hard color. Standby and preview show both endpoints across the range. |
| Follow and finish | Check current cues, next-group preview, wrong notes, and restart. Key, group, disconnect, and clear events switch immediately. |
| Calibration, presets, preview | Calibration targeting and RGB tests follow actions. During preview, color edits keep the settings cross-fade. |
| OTA | Lit length eases toward the written position at about 50 Hz, so the bar glides instead of jumping with network chunks and the head LED ramps continuously to show sub-LED progress. Verifying keeps the length in blue, and the whole strip turns green after verification. Each flash operation waits for the frame in flight, pauses output while flash is written, and resumes afterwards, so interrupts being disabled cannot starve the DMA. |

## Build the firmware

Configure the board index and dependencies following the [Arduino-ESP32 installation guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html), or open the sketch in Arduino IDE.

```sh
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli lib install EspUsbHost@2.10.1
python3 tools/build_management.py
python3 tools/build_firmware.py
```

The script writes the OTA application image to the project root as `piano_glint-YYYYMMDD.NNN.bin`. Dates use Beijing time; the daily build number starts at `001` and increments from existing files in the root. The filename and device status show the same version. Building directly in Arduino IDE shows the compile date and `.000`.

Use `--arduino-cli` to select a CLI and `--build-path` to reuse a build directory.

## Firmware layout

`firmware/piano_glint/` contains only the Arduino sketch entry and partition table; other modules live in `firmware/piano_glint/src/`, which the Arduino build adds to the include path automatically.

| File | Responsibility |
| --- | --- |
| `piano_glint.ino` | Initialize USB, Bluetooth, lighting, and the web server; dispatch events |
| `ble_midi.h`, `midi_flow.h` | Bluetooth MIDI codec and forwarding queue |
| `piano_keys.h`, `piano_lights.h`/`.cpp`, `led_strip.h` | Key mapping, light composition, and LED output |
| `web_server.cpp`, `web_config.h` | HTTP routes, settings validation, and device persistence |
| `web_api.h`/`.cpp`, `device_state.h`/`.cpp`, `device_actions.h` | Shared device state, web commands/status/hooks, cross-file helpers |
| `recording.cpp`, `midi_library.cpp`, `smf.cpp` | MIDI recording, song-library storage, file parsing, and playback |

Lighting settings and scene groups are stored in LittleFS at `/pgl_settings.json` and `/pgl_scenes.json`. Wi-Fi and MIDI keep their own files at `/pgl_wifi.json` and `/pgl-midi/`. When changing a persistence format, test loading existing device settings and recovery from a failed write. For USB enumeration issues, use the [USB MIDI probe sketch](../tools/usb_midi_probe/usb_midi_probe.ino).
