# PianoGlint device interface guidelines

[中文](interface-design.md) | **English**

These rules cover the device console's six entry points. PianoGlint is used at the piano: the page must make piano and strip state obvious, start practice quickly, and preserve changes after a preview. The web UI runs offline from embedded assets and system fonts.

## At-the-piano flow

| What the player needs to know | How the UI answers |
| --- | --- |
| Can I play now? | Report console-to-device and device-to-piano connections separately. Show "Piano not connected" only after a device snapshot arrives. When disconnected, mark piano and playback state unknown and pause live progress and note animation. |
| Where is my edit? | Distinguish local draft, applied device preview, and saved settings next to Save. Preview feedback and unsaved state may appear together; keep the draft when saving fails. |
| What do I do next? | Put common tasks on the first screen. The single-column library offers a recording jump; calibration keys occupy one Tab stop, arrow keys move focus, Enter or Space previews, and Home/End reach the ends of the usable range. Moving focus leaves the strip unchanged. |
| Why is an action unavailable? | State the condition next to the action: preset bank full, firmware partition too small, piano not ready. Progress and step text follow file validation, upload, and device replies. |

## Navigation and layout

| Scene | Rule |
| --- | --- |
| Global navigation | Both front ends use the same six links, order, icons, and active rules. The current page uses `aria-current="page"` and the page title matches the link. |
| Desktop | A 232 px left rail holds brand, piano, navigation, and online status (English labels need the extra width). Content scrolls independently with a centered max width. |
| Phone | At 680 px and below, use a three-column, two-row top navigation. At 320 px keep full Chinese labels; at 360 px and below hide decorative icons. |
| Tablet and split view | Choose form columns from the content width. Below 700 px, lighting and calibration cards are single-column. Connections and device overview merge below 680 px; recording and library sit side by side at 840 px. The piano keyboard may scroll horizontally within its own area. |
| Page changes | In-page links support browser back/forward and scroll to the content top. After keyboard activation, focus moves to the page heading. |
| Theme switch | A single icon button at the bottom of the sidebar (top status row on phones) cycles System → Light → Dark. The icon reflects the mode, and the title and `aria-label` state it. The choice is stored in the browser and shared by both front ends. |
| Language switch | The EN/中 button next to the theme control switches between Chinese and English; its label shows the target language. The choice is stored in the browser and a language cookie and shared by both front ends. The management page is served in the selected language by the firmware; the Vue page localizes at render time. Switching updates in place without reloading or discarding drafts, with no first-paint hiding. |
| Lighting settings | Four sections appear in order on one page, with no in-page jumps; the preview toggle stays reachable at the top. Short screens give that space back to the form. |

## Visual tokens

Type sizes, spacing, radii, and status colors live in [theme.css](../web/shared/theme.css); shared navigation and page headings live in [mast.css](../web/shared/mast.css). Element Plus controls use the same semantic colors and dimensions.

| Item | Values and use |
| --- | --- |
| Text | Body 15 px / 1.55, fields and buttons 14 px, helper text 13 px, short status labels 12 px. Page titles 25–34 px, card titles 20 px, card subsections 16 px. |
| Scale | 4, 8, 12, 16, 24, and 32 px are the common gaps. Card padding 20 px, gaps between cards 16 px, action gaps 12 px within and between rows. |
| Radius | 6 px for compact controls, 8 px for cards and regular buttons, 12 px for dialogs, pills for short status. |
| Primary and status | In light mode: primary blue-gray `#304B63`, focus `#4C6D89`, ready green `#286047`, attention amber `#845620`, error red `#A03748`. Status always includes text. |
| Night practice | Theme can follow the system, or be pinned to Light or Dark; the choice is restored before styles paint to avoid flashing. Note charts and waterfall use the same theme background and grid; left hand is cyan-blue, right hand orange. A/B ranges use a translucent fill while notes remain legible. |

## Components and feedback

| Component | Rule |
| --- | --- |
| Action groups | Actions for one step share a row and wrap naturally. One primary action per group. Long filenames, versions, errors, and results each take a line. |
| Targets and focus | Common desktop actions are at least 36 px high; narrow screens or coarse pointers use 44 px. Piano keys and chart points keep their shape and also offer a form or keyboard path. Focus and current-page state are independently visible. |
| Collapsible sections | Keep headings clear. First-use actions are directly reachable; diagnostics and advanced effects expand on demand. Expanded content gets spacing; collapsed content takes no blank space. |
| Form help | Stay next to the control. Explain current state and the next action. Keep the action position while running; local feedback appears near its source. |
| Save bar | **Revert changes** left, **Save settings** right. Lighting and calibration show save state. The management page shows a save bar on the relevant page when a device preview is pending. Status can wrap and content can scroll above the bar. |
| Confirmation dialog | Name the action and object; order is Cancel, Confirm. Management dialogs focus Cancel and support Esc. Destructive actions are red and keep an explicit label. |
| Progress | Upload follows bytes sent by the browser and shows restart only after the device confirms verification. Playback time stays visible, and screen-reader status announces stage changes. |

## Page acceptance

| Page | Interaction and state |
| --- | --- |
| Lighting | Expand sections and advanced effects, switch colors, preview, and preview standby. Verify preview can be closed and failures can be retried. |
| Calibration | Overall and per-key calibration, segment entry, full-key preview, and RGB tests. Check keyboard/control relationships; on phones only the piano area may scroll horizontally. |
| Presets & pedals | Preview, add/remove custom presets, save, and revert. Persisted presets can join pedal scenes. Imported scenes are inspected before saving with lighting settings. |
| Recording & library | Initial load, empty library, load errors and retry, playback, follow, finish, and retry. Check A/B feedback, measure validation, and review markers, and verify controls with scrolling or long titles. |
| Connections | Piano card combines USB, iPad Bluetooth, and practice hints; the strip is a separate card with driver state, confirmed by full-key preview in Calibration; Wi-Fi is separate. Check USB pause/retry, Wi-Fi scan/save/reconnect/forget, offline/error text, and actual disabled controls. Free-play applies to preview; saving writes to the device. |
| Device & backup | Import, preview, save, revert, and restore-defaults preview. Firmware flow: file, confirm, upload, wait for write/verify, restart, and failure. Selected filenames may wrap; choose/install stay on one row when space allows. |

Visual acceptance covers 320, 390, 768, 1024, and 1280 px, plus short landscape and the Light, Dark, and System combinations. Check page headings, overflow, download/upload grouping, and save bars first, then keyboard order, focus, disabled, running, and failure states. Verify embedded pages with `make check-all`; device writes, restarts, and LED timing require hardware acceptance.
