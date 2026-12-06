<img src="docs/assets/logo.png" width="96" alt="PianoGlint logo">

# PianoGlint

[中文](README.md) | **English**

PianoGlint is an open-source LED strip controller for digital pianos. It maps MIDI notes to the LEDs above the physical keys and provides free-play lighting, follow-mode cues, and MIDI recording/playback.

- Product page: <https://ainx.ink/pianoglint/>
- Web flasher and firmware downloads: <https://ainx.ink/pianoglint/flash/>

```text
iPad / Sheet-music app  ←─ Bluetooth MIDI ─→  ESP32-S3  ←─ USB MIDI ─→  Digital piano
                                          │
                                       GPIO18
                                          ↓
                                      WS2815 strip
```

## Features

- Per-key calibration, segment correction, and support for different strip directions, densities, and key layouts.
- Single color, multi-stop gradients, flowing rainbow (8 palettes), scale colors, zone colors, and note-density colors, with independent neighbor LEDs, standby animations, and lighting presets.
- Local MIDI follow mode: play the lit group of keys to advance, with A/B loop practice; the note preview highlights along with playback.
- Separate colors and brightness for free play and follow cues. A pedal can rotate lighting presets.
- Record, upload, download, and play standard MIDI files on the device. Inspect note distribution, select practice ranges, and back up or restore the whole library.
- The web UI is bilingual (Chinese/English), with a language switch next to the theme control. The UI is embedded in the firmware and reachable through the device hotspot or the fixed address `pianoglint.local` on the local network.
- The device page can check the official release and update online: it downloads the app image, verifies its SHA-256, and writes it to the inactive slot. Local `.bin` upload remains available.

## Quick start

If you do not want to build from source, use the [web flasher](https://ainx.ink/pianoglint/flash/) in Chrome or Edge, or download the merged/app image. The GitHub repository contains source code only, not build artifacts.

The reference hardware is an ESP32-S3 N16R8, a 12 V WS2815 RGB strip, and a Roland FP-90. Other digital pianos need USB MIDI; confirm compatibility with the acceptance steps in [Setup and wiring](docs/setup.en.md).

1. Prepare the hardware as described in [Setup and wiring](docs/setup.en.md). Connect the piano to the S3 USB host port and upload the [firmware sketch](firmware/piano_glint/piano_glint.ino) through the other COM/UART port.
2. On first boot, join the `PianoGlint` hotspot (password `88888888`) and open [192.168.4.1](http://192.168.4.1). Add a 2.4 GHz Wi-Fi network on the Connections page.
3. In LED mapping calibration, set the LED count, direction, and color order, then click web keys to verify positions. Enable free-play lighting and play a few notes. To use a piano app, select `PianoGlint` from its Bluetooth MIDI list.

More details are in the [User guide](docs/user-guide.en.md).

## Repository layout

| Path | Contents |
| --- | --- |
| `firmware/piano_glint/` | Arduino sketch entry point and partition table; `src/` contains MIDI routing, lighting effects, library, settings service, and the embedded web UI |
| `web/control-panel/` | Vue and Element Plus lighting settings and LED mapping calibration |
| `web/management/` | Connections, device/backup, presets, recording, and song library pages |
| `web/shared/` | Shared design tokens and shell styles used by both front ends |
| `schemas/` | Machine-readable light-settings contract (`make check` verifies all implementations) |
| `tools/` | Web asset builders, firmware build/test scripts, LED selection page, and USB MIDI probe sketch |
| `tests/` | Firmware host tests and management-page interaction tests |
| `docs/` | Setup, usage, UI design, architecture, and development notes, in Chinese and English |
| `Makefile`, `.github/` | Common command entry points, issue/PR templates, and dependency-update config |

## Development

See [Development](docs/development.en.md) for the toolchain, `make` targets, and verification flow. Contribution rules are in [Contributing](CONTRIBUTING.en.md) and the [Code of Conduct](CODE_OF_CONDUCT.en.md); UI rules are in [Interface design](docs/interface-design.en.md). Changes are listed in the [Changelog](CHANGELOG.en.md); report security issues privately as described in [Security](SECURITY.en.md).

## Credits

- PianoGlint was inspired by onlaj's Piano LED Visualizer, which maps piano performance to LED effects on a Raspberry Pi. PianoGlint keeps the idea but turns the controller into an ESP32-S3 device with USB MIDI forwarding, follow lighting, and web calibration. [Original Piano LED Visualizer](https://github.com/onlaj/Piano-LED-Visualizer)
- The standby breathing curve and effect cross-fades were informed by WLED. [WLED](https://github.com/wled/WLED)

## License

The project source is released under the [MIT License](LICENSE), copyright AINX. The project was inspired by onlaj's Piano LED Visualizer; see [Credits](#credits). Firmware dependencies are [EspUsbHost](https://github.com/tanakamasayuki/EspUsbHost) and [Arduino-ESP32](https://github.com/espressif/arduino-esp32); see [third-party licenses](THIRD_PARTY_LICENSES.md) for notices. Front-end dependency licenses are listed in [third-party licenses](web/control-panel/THIRD_PARTY_LICENSES.md).
