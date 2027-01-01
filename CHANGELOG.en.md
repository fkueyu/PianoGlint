# Changelog

[中文](CHANGELOG.md) | **English**

All notable PianoGlint changes are recorded here, following [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## Versioning

- **Firmware**: `<build-date>.<build-number>`, for example `20261124.025`. It is written by `make firmware` and shown on the device page and OTA screen.
- **Control panel**: shipped embedded with the firmware; the package version is in `web/control-panel/package.json`.

## [0.5.3] - 2027-01-01

### Fixed

- The control panel's CSP hashed only the compiled main script and omitted the two early language and theme bootstraps in `index.html`, so the browser blocked them and the first paint could not honour the saved locale or dark theme. The build now hashes every inline script and verifies that the policy precedes them.
- The Lighting page's sticky heading background now uses the page paper `--pgl-canvas` instead of `--pgl-bar-bg` (the white used by the bottom save bar), matching the headings on the other pages while remaining opaque over scrolling cards.

## [0.5.2] - 2027-01-01

### Fixed

- Missing section gap between the Device page's two overview cards and the onboard LED card: `.device-overview` is a grid wrapper, so the shared `.panel + .panel` margin did not apply. Restored the 16px gap.
- The Lighting page's sticky heading divider sat flush against the Performance card: `.lighting-toolbar` cleared its inner heading's bottom margin without restoring it. Restored the 24px gap used by the other pages while keeping "Test palette" sticky.

## [0.5.1] - 2027-01-01

### Removed

- Removed the 0.5.0 first-run setup checklist on the Device page, the four-step progress strip on the Calibration page, and the numbered step list for local firmware installation: they repackaged existing device state and form actions as a wizard without adding information. Also dropped the static "settings saved to" row, the redundant static practice-drawer subtitle, and the narrow-screen "Go to library" jump.
- Management-panel descriptions are no longer hidden behind ⓘ popovers; removed the now-unused `web/management/hints.js` and its popover styles.

### Changed

- Recording length limit (5 minutes), custom preset cap (4), and pedal scene description now stay visible so constraints never require an extra click; narrow screens keep only the "Go to recording" jump, matching the interface specification.
- Updated the Chinese and English interface-design documents and embedded pages; the management page's embedded gzip dropped by about 1.6 KB in both languages.

## [0.5.0] - 2027-01-01

### Added

- Added minimal CI (`.github/workflows/checks.yml`) running host firmware and management page tests, settings/scene/route/budget/asset contracts, and control panel lint, typecheck, tests, and build on pushes and pull requests.
- Added a snapshot-derived four-step first-run checklist on the Device page and a persistent four-step progress bar with jump-to-step links on the Calibration page.
- Generate the firmware's `settings_contract.h` from `schemas/light-settings.json` via `tools/gen_settings_contract.py --check/--write`, so default settings and enum arrays are no longer hand-maintained in two places.
- The library now opens in a Performance mode with practice settings and the note preview in a collapsible drawer; centralised `DISABLED_REASONS` gives eight disabled conditions a shared bilingual reason (tooltip, `aria-description`, status line), and the note chart has a screen-reader summary plus time-labelled A/B point buttons.
- Added route contract checking (`tools/check_routes.py`) and embedded-page/partition size budgets (`tools/check_budget.py`), and extracted HTTP guards, MIDI bridge batching, and online manifest parsing into host-tested pure modules.
- Documented the canonical Ed25519 signed online-update manifest format and migration plan (`SECURITY.md`); signature verification is not enabled yet, and the device notice states the current HTTP + SHA-256 trust boundary.

### Changed

- Chart and hand colours now read `--pgl-chart-*` / `--pgl-hand-*` tokens from `web/shared/theme.css` in both themes, removing hardcoded colours from `library.js`.
- Destructive actions use a deep crimson outline with an ✕ mark, visually separated from the solid vermilion primary button; solid red is reserved for the final action inside confirmation dialogs.
- Naive theme overrides now read the shared body type tokens, unifying both front ends at 16 px / 1.7 body and 14 px controls, with expanded dark-mode token coverage and an automated contrast baseline.
- Both front ends share a styled leave confirmation dialog and 3 s transient feedback; Chinese and English interface-design and architecture documents were updated accordingly.

## [0.4.1] - 2027-01-01

### Fixed

- Fixed the left navigation on the Lighting and Calibration pages not matching the layout on the Presets & pedals, Recording & library, Connections, and Device & backup pages: nav labels inherited each front end's body font (14 px / 1.6 on the Vue page due to Naive UI's global style, 16 px / 1.7 on the management page), so the same menu rendered with different type sizes and row heights. `.app-sidebar` in `web/shared/mast.css` now pins the navigation type to 14 px / 1.6 so both front ends render it identically.

## [0.4.0] - 2027-01-01

### Added

- Synthesia follow mode: once the first guide note (`note_on` with velocity 1) arrives on the Bluetooth MIDI link, guide notes drive the LEDs only and pick the left/right color group from the guide channel; sound notes still go to the piano over USB. A guide light-off never cuts short the same note sounding again, and a partially pressed chord keeps its cues until the whole chord advances. The 弹琴吧 SysEx cue protocol is unchanged, and the device status now includes a `synthesia` field.

## [0.3.3] - 2026-12-31

### Fixed

- The LED strip no longer flashes fully lit during a firmware update: OTA flash writes disable interrupts for several milliseconds, starving (and misaligning) the strip's RMT DMA refill. Each flash operation now waits for the frame in flight, pauses output, and resumes afterwards, so the progress bar advances smoothly. Upload chunks also grew from 2 KB to 8 KB to reduce pauses and update time.
- Management-page selects no longer tile their chevron across the whole field while disabled or focused: the disabled and focus rules use `background-color` and no longer reset `background-repeat`.

## [0.3.2] - 2026-12-31

### Changed

- Finer dropdowns: control-panel select menus match the trigger width and gain an 8 px radius with a 1px divider edge, with 36 px rows; only the selected row carries the pale steel-blue fill, a 1 px outline, and 500 weight, while hover is a flat inset tint so the two no longer blur together. Management-page native selects use the same hairline chevron that follows the theme, matching the control panel's look.

## [0.3.1] - 2026-12-31

### Fixed

- The LED strip progress bar no longer flickers during a firmware update: it eases toward the latest written position at about 50 Hz instead of jumping with each network chunk, and the head LED ramps continuously. The last pixel stays dark while writing, the bar turns blue while verifying, and the strip fills green when verification succeeds.

## [0.3.0] - 2026-12-31

### Changed

- The control panel moves from Element Plus to Naive UI: buttons, inputs, selects, switches, sliders, cards, dialogs, alerts, and collapse sections are now rendered by Naive UI, with the theme built from the `web/shared/theme.css` tokens by `web/control-panel/src/ui-theme.ts` so the palette still has one source. The Element Plus dependency is removed and the offline embedded pages and third-party licence list are regenerated.
- Five visual and accessibility gaps are closed: segmented controls regain a visible keyboard focus ring, the save bar shows a status dot and semantic colour for saved/pending/offline/busy states, colour swatches match the 36 px control height, native scroll containers use tokenised scrollbars, and loading skeletons mirror the real card grid.
- A second visual pass: card and panel titles drop to 17 px (`--pgl-text-title`); negative tracking applies to English headings only; input, select, button, and switch boundaries move to `#8A94A6` / `#646E8C` for 3:1 on white cards; every outline focus ring is unified at 2 px; the keyboard legend adds hollow/tall/underlined marks that match the keys; and explanatory copy moves behind 24 px info icons (click or Enter opens, Escape closes), leaving only hints that change the next action visible.
- The F-pattern layout stays, with visual refinements: 12 px / 500 form labels, tabular numerals, tinted alerts with matching borders and status icons, cool-tone shadows on dropdowns and dialogs, and keyboard focus outlines on buttons and collapse headers. The rules are documented under "Naive UI skin" in `docs/interface-design.en.md`.
- Closing polish on the control panel and management page: adjacent actions in per-key calibration and segment rows now share an `NButtonGroup`; a successful save shows a short toast while the save bar's live region keeps screen-reader announcements; Naive's 300 ms colour transitions are shortened to 150 ms and `prefers-reduced-motion` drops every transition and animation (including Naive's own) to 0.01 ms; management-panel descriptions move behind the same 24 px info icon beside the panel title, with the paragraph staying inline when scripts are unavailable.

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
