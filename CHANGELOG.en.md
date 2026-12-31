# Changelog

[中文](CHANGELOG.md) | **English**

All notable PianoGlint changes are recorded here, following [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## Versioning

- **Firmware**: `<build-date>.<build-number>`, for example `20261124.025`. It is written by `make firmware` and shown on the device page and OTA screen.
- **Control panel**: shipped embedded with the firmware; the package version is in `web/control-panel/package.json`.

## [0.2.0] - 2026-12-31

### Changed

- The control panel and management page now use the F-pattern layout style: `#F8F9FA` paper, `#1A1A2E` ink headings, vermilion for the single high-emphasis accent (primary CTA and the current navigation bar), steel blue for links and controls, with 1px cool hairlines and 8 px card radii. Gradients, washes, frosted glass, and resting shadows are gone; headings move to bold sans and the layout scans top-left. Dark mode mirrors it on ink paper. Both front ends share the tokens in `web/shared/theme.css`. The palette, scale, materials, and component skins are documented under "Visual tokens" in `docs/interface-design.en.md`.
- The device serves the management page at the fixed mDNS address `pianoglint.local`; the Connections page shows that address plus a QR code for the current one, so a new router lease no longer means reading the serial log.
- When the saved Wi-Fi network keeps failing, the last LED blinks red while the device retries with backoff, explaining why the management page is missing. First-time setup and a deliberate shutdown stay dark.
- Standby animations now include Wave, Lava lamp, Color ripple, Stardust, Fireworks, and Rainbow cycle. Rainbow cycle always uses rainbow colors; the others keep the configured standby color source.
- Velocity rainbow now blends between soft and hard colors and adds a velocity curve (0–100): 0 is linear, and higher values make soft notes approach the hard color. Standby and preview show both endpoints across the key range.
- The light-settings contract adds `velocity_curve` and moves to version 2; old settings and presets are backfilled automatically.
- Keyboard rainbow gains 8 palettes (Spectrum, Warm, Cool, Pastel, Neon, Forest, Sunset, Ice), a hue span, and a start hue. Rainbow cycle shares the same palette and span.
- Pulse lighting gains flicker strength; follow cues gain left/right hand marker colors shared by the waterfall, cues, and follow mode.
- The light-settings contract moves to version 4 and adds `pulse_flicker`, `hand_left_color`, `hand_right_color`, `rainbow_palette`, `rainbow_scale`, and `rainbow_offset`; old settings and presets are backfilled.
- Standby gains independent brightness from 5% to 100%, scaling only idle effects. The contract moves to version 5; old settings default to 100%.
- The device page gains **Check for updates**: it reads the latest version from the official manifest, downloads the app image, verifies its SHA-256, and writes it to the inactive slot. Local `.bin` upload remains. The firmware directory is served through an HTTP exception and the device verifies the manifest SHA-256 (manifest signing is not implemented yet).
- Lighting gains an independent **Background light** switch and **Background brightness** slider: off by default, white at 25%, with color and brightness kept while off. The contract moves to version 7; old settings and presets are backfilled with `background_enabled=false`.
- Calibration markers are now aligned to key centers. Hovering a key or marker shows its LED index; shared LEDs, segment starts, and keys without an LED keep their color cues.
- Firmware caches parsed default lighting settings instead of re-parsing the same JSON for every preview and save, reducing heap churn.
- Management scripts are split by responsibility: scene state lives with scenes, the MIDI monitor moved to `monitor.js`, and panel refresh/leave protection moved to the last-loaded `panels.js`; shared helpers such as `offline` live in the earliest shell.
- The firmware-update summary shows internal `app0`/`app1` as running slot A/B and explains the A/B partitions; raw labels remain in the diagnostics snapshot.
- The control panel and management page gain a theme switch: follow system, light, or dark. The choice is stored in the browser and restored before styles paint; note previews and the waterfall follow the theme.
- Added English documentation (README, setup, user guide, development, architecture, interface design, and community policies), and removed internal implementation notes and stale references.
- The control panel and management page gain a Chinese/English UI switch next to the theme control; labels, forms, hints, and ARIA attributes translate in place, and the choice is stored in the browser.
- The sidebar default width grows from 200 px to 232 px so English navigation no longer causes horizontal scrolling.
- The management page is built in Chinese and English, and the firmware serves the matching page from the language cookie/Accept-Language. Vue localizes at render time and all dynamic management copy uses `t()`; the MutationObserver and first-paint hiding are gone.
- Rhythm practice gains visual beats: the count-in sweeps in from both strip ends and every beat flashes the ends (downbeats brighter), independent of the metronome clicks, on by default and switchable under **Playback speed & loop**.
- The strip marks an A/B loop with two small dots at its ends and flashes them when the loop restarts; the next-group preview during follow practice brightens as it approaches.
- **Onboard status LED** settings on the device page: the pin can be GPIO48, GPIO38, a custom pin, or off, and every state (boot, setup hotspot, connecting, connected, failing, piano ready, app connected, recording, playing, settings save, firmware update) gets its own colour and display mode (off, steady, breathe, blink) under a fixed priority (off states are skipped). Colour and display mode apply immediately and a chip shows the state driving the LED, or the highest-priority active state with a hollow dot while the LED is dark; Test shows red, green, and blue for 1.2 s each to confirm the pin and colour order.
- Calibration replaces **Overall shift** with **First LED**: enter which LED the lowest key sits on, and changing LEDs per meter now stretches the high end instead of moving the keyboard. The settings contract moves to version 6, replacing the pixel `shift` with the absolute `start`; old settings and backups convert on read, keeping every LED where it was.

### Fixed

- Saving light settings no longer resets the device and drops the change (for example after editing the LED count). The save path stops re-reading and parsing the settings file and takes its snapshots only after the write, keeping peak memory within the device's free heap.
- The sustain pedal (CC64) played during App audition is now recorded: it lands on the cue channel as a standard controller event without touching the piano's channels, so playback keeps the sustain it was played with.

## [0.1.1] - 2026-11-25

### Changed

- Both front ends share one shell, header, navigation, and visual tokens; menu, card, button, and form scales match across all six entry points.
- Lighting uses a persistent section toolbar; per-key calibration supports arrow keys and Home/End, and page changes return focus to the heading.
- Management navigation uses real links again, with a save bar, offline state, dark mode, and section jumps.
- Updated the interface design guidelines, README, and user guide.

### Fixed

- A trailing extra brace in the management stylesheet dropped shared design tokens, shrinking type, button height, and action spacing on the last four pages.
- The management page did not start status polling on first load, `firmwareText()` was undefined, deep links scrolled under the page heading, and preset buttons stayed disabled after configuration loaded.
- In dark mode, primary/danger button text lacked contrast and native controls still rendered in the light scheme.

## [2026-11-24.025]

### Changed

- The management page no longer embeds the lighting and calibration editors; those tabs only navigate to the Vue pages. About 580 lines of fallback code were removed and the script was split into `index/device/presets/connection/library/scenes/practice` source files (concatenated at build time).
- The 1253-line `piano_lights.cpp` engine was split into six implementation files; the library was split into storage, practice presets, and backup.
- Implementations in `web_config`, `playback`, and `led_strip` moved from headers to `.cpp` files, reducing rebuild scope after edits.
- Added host tests for validation behavior (`tests/firmware/web_config_test.cpp`, with vendored cJSON), covering ranges, enums, gradient/zone constraints, preset names, and per-key calibration limits.
- Reorganized cross-module state in `device_state` by domain.
- Added `.clang-format`, `ruff.toml`, eslint, Dependabot, and CI firmware compilation.

### Fixed

- After removing the embedded editors, practice/library/scene tabs did not refresh during status polling (now refreshed at the end of `renderStatus`).
- The management preset swatches sent hex colors directly to the device; they now send RGB arrays.
- Library/scene lists were rebuilt every 250 ms during playback; they now refresh at most once per second.

## Earlier

History before the initial open-source cleanup is available in `git log`.
