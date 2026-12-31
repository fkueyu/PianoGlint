# Architecture

[中文](architecture.md) | **English**

## Layers

```text
                ┌─────────────── Browser ──────────────┐
                │ /            management (native JS)  │
                │ /lighting    control panel (Vue)     │
                └───────────────────┬──────────────────┘
                                    │ HTTP JSON
                ┌───────────────────┴──────────────────┐
                │ web_server.cpp  routing + responses  │
                │ web_wifi / web_settings / web_library│
                │ web_firmware    resource handlers    │
                │ web_config.h    contract + validation│
                └───────────────────┬──────────────────┘
                                    │ in-memory state
                ┌───────────────────┴──────────────────┐
                │ device_state    shared objects       │
                │ web_api         commands/status/hooks│
                │ piano_lights    light composition    │
                │ midi_library / recording / smf / …   │
                └───────────────────┬──────────────────┘
                                    │
                USB MIDI / BLE MIDI / RMT strip / LittleFS
```

Firmware runs in one Arduino loop: USB/BLE MIDI enters through `web_api`/`session_controller`, lighting is composed in `piano_lights`, and the HTTP server serves the embedded pages and JSON API in the same process. The web UI needs no external service and works offline once the device boots.

## Single sources of truth

Each definition is written once and referenced elsewhere. Update this table before adding or moving a contract.

| Item | Source | Consumers |
| --- | --- | --- |
| Light-settings contract (fields, defaults, enums) | `schemas/light-settings.json` | Firmware validation, both front ends; `tools/check_settings_schema.py` checks consistency |
| Settings validation rules (ranges, combinations) | `firmware/piano_glint/src/web_config.h` | Firmware |
| Design tokens (colors, spacing, control heights) | `web/shared/theme.css` | Control panel, management page |
| Device endpoint paths | `web/shared/endpoints.ts` | Control panel, management page |
| Scene document (version, fields, enums, limits) | `schemas/scene-document.json` | Firmware parser, management scene editor, `/api/scenes`; `tools/check_scene_schema.py` checks consistency |
| Shell/header structure (brand, logo, status chip) | `web/shared/mast.css` | Control panel, management page |
| Theme mode (System/Light/Dark) | `web/shared/theme-mode.js` | Both front ends; the resolved result is written to `<html data-theme>`, and a boot script restores it before CSS paints |
| UI language (Chinese/English) | `web/shared/ui-language.js` + `tools/build_management.py` | Vue renders localized copy directly; the management page is built in both languages and the firmware selects one by cookie/Accept-Language. Dynamic copy uses `t()`; switching updates in place and re-renders |
| Embedded pages | `firmware/piano_glint/src/{control_panel_ui,management_ui}.h` (generated) | Firmware; `make check-assets` verifies the sources match |
| Firmware version | `firmware/piano_glint/src/firmware_version.h` | Device page, OTA |
| LED mapping rule | `PianoLights::position` | Front-end preview, calibration page |

## Module boundaries

- **Firmware web layer**: `web_server.cpp` owns routing, response headers, and device tasks; `web_wifi`, `web_settings`, `web_library`, and `web_firmware` handle provisioning, settings/scenes, the library, and OTA respectively. Shared declarations live in `web_internal.h`.
- **Lighting**: `piano_lights.cpp` owns state, commands, and MIDI routing. Rendering is split across `piano_lights_render/effects/colors/standby/compose`; standby effects are isolated in `piano_lights_standby.cpp`.
- **App cue routing**: `synthesia_router.h` is plain C++ with no Arduino dependency. It splits Synthesia's guide stream (`note_on` velocity 1, lights only) from its sound stream (velocity > 1, forwarded to the piano) and maps guide channels to the left/right color group; `piano_glint.ino` detects the session and writes the route result into the queues. The 弹琴吧 SysEx cue protocol lives in the `.ino` unchanged.
- **Library**: `midi_library.cpp` handles entries and files, `practice_presets.cpp` handles practice presets, and `library_backup.cpp` handles library backup/restore. They share `midi_library_internal.h`.
- **Control panel**: Vue + Naive UI serves `/lighting` and `/calibration`, the only pages that need complex forms and live preview.
- **Management page**: native HTML/JS for connections, device/backup, scenes, recording, and the library. Scripts under `web/management/` are concatenated in `qr → index → device → presets → connection → library → scenes → monitor → practice → panels` order; shared helpers are in the earliest shell, panel refresh and leave protection in the last `panels.js`.
- **Shared front end**: both pages use the `mast.css` shell, `theme.css` tokens, and `theme-mode.js`. Change shared files when touching navigation, themes, or card scale so the two UIs cannot drift.

## Persistence and OTA

- Lighting settings are stored in LittleFS at `/pgl_settings.json` and scene groups at `/pgl_scenes.json`. Wi-Fi and MIDI configuration have their own files.
- Settings use defaults plus overrides. Firmware caches the parsed defaults and returns clones for validation/reset.
- The device has two equal OTA application partitions, `app0`/`app1` (shown as running slot A/B), plus a data partition. OTA writes the inactive slot, verifies it, then switches the boot target; the ESP-IDF/Arduino OTA flow rolls back on failure. The data partition does not move with the application slot.
- A web update uploads only the application image; lighting settings, Wi-Fi, and the library are untouched.

## Build and verification

```sh
make test         # firmware host tests, management interaction tests
make check        # settings/scene contracts
make check-assets # embedded page headers match web sources
make firmware     # OTA image
```

See [Development](development.en.md) for the toolchain and [Interface design](interface-design.en.md) for UI constraints.

## Current risks

1. `web/management/library.js` is still the largest management script. Its scope is now limited to the song library; split it if preview, practice, or backup logic keeps growing.
2. Embedded page headers are generated but committed so the firmware builds without the front-end toolchain. Run `build_control_panel.py --check` and `build_management.py --check` before committing or releasing to prevent drift; this repository does not configure CI.
3. The management page uses local HTTP without TLS. Run the device only on a trusted network; see [Security](../SECURITY.en.md).
4. LED mapping exists in both firmware `PianoLights::position` and the front end `web/control-panel/src/mapping.ts`. `tests/firmware/fixtures/pixel-positions.txt` is the shared golden fixture; changing one side requires updating the other.
5. Firmware changes must be validated on hardware. Host tests cannot catch Xtensa code generation, USB enumeration, or RMT timing problems.

## Boot and rollback lessons

PianoGlint once showed "OTA succeeded but the version did not change": the new image panicked during boot and the bootloader rolled back to the previous application slot. The cause was `parseLightSettings` returning a large `LightSettings` by value; on Xtensa at `-O2`, the return-slot pointer was clobbered by code generation. Filling a caller-provided reference fixed it.

Host tests cannot catch this class of bug. Always treat the build number shown on the device page as authoritative, and when troubleshooting inspect the serial boot log, running slot A/B, and OTA rollback state together.
