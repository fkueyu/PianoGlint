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

Type sizes, spacing, radii, and status colours live in [theme.css](../web/shared/theme.css); shared navigation and page headings live in [mast.css](../web/shared/mast.css). The control panel uses Naive UI, and [ui-theme.ts](../web/control-panel/src/ui-theme.ts) resolves the CSS tokens into theme overrides at runtime, so the palette has a single source. Change tokens first, then components.

### F-pattern layout

The page follows the eye-tracking scan: a full top sweep across the heading and primary actions, a shorter second sweep, then a vertical read down the left edge through cards and lists. Everything is left-aligned, important content sits top-left, body measure stays at 65–75 characters, and emphasis appears once: vermilion for the primary CTA and the current navigation item, steel blue for links and controls, one hue each for ready, attention and error; the rest is paper, white, ink and 1px cool hairlines. No gradients, washes, glass blur or resting shadows; sections separate with hairlines and space.

| Role | Light | Dark | Use |
| --- | --- | --- | --- |
| Paper | `#F8F9FA` | `#12131F` | Page ground |
| White card | `#FFFFFF` | `#1B1D2D` | Cards, inputs, sidebar, save bar |
| Inset | `#F1F3F5` | `#232639` | Hover fill, groups, status chips |
| Hairline | `#E2E8F0` | `#2E3348` | Dividers, card outline, heading rule |
| Control edge | `#8A94A6` (hover `#7C8799`) | `#646E8C` (hover `#6F7896`) | Input, select, button, and switch outlines; at least 3:1 on white cards and paper |
| Ink | `#1A1A2E` | `#F2F3F8` | Headings and key values |
| Text | `#2E3242` | `#DCDFE9` | Paragraphs, controls, tables |
| Muted | `#5F6877` | `#A7AEC0` | Help text, placeholders, secondary labels |
| Disabled | `#9AA2AE` | `#7A8298` | Disabled text on inset |
| Vermilion | `#E63946` (solid buttons `#D02B3A`) | `#FF6B78` | Single high emphasis: primary CTA, current nav bar |
| Deep crimson | `#9E1B32` on `#FCF2F3` / border `#D9A7B0` | `#FFA3AB` on `#3A1F29` / border `#7A414C` | Destructive actions and errors: outline + cross mark, solid fill only for the final confirmation action |
| Steel blue | `#457B9D` (text and controls `#3A6A89`) | `#8AB6D4` | Links, secondary headings, switches and sliders |
| Pine | `#2A9D8F` (text `#1F7A70`) | `#5AC9BB` | Ready state and played marks |
| Sand | `#E9C46A` | `#F0CF7F` | Inline highlight and selection (45% / 30%) |
| Overlay shadow | `0 8px 24px rgba(26, 26, 46, 0.12)` | `0 12px 32px rgba(0, 0, 0, 0.5)` | Dropdown menus, colour panels, and popovers |
| Backdrop | `rgba(26, 26, 46, 0.32)` | `rgba(8, 9, 16, 0.65)` | Dialog backdrop |

Body, helper, and button labels keep at least 4.5:1 contrast on the surface they actually sit on, and input, select, button, and switch boundaries keep at least 3:1 on white cards while card outlines and dividers stay light hairlines. Vermilion `#E63946` is for non-text marks only; when it carries text it deepens to `#D02B3A` (white label 5.1:1), and steel blue `#457B9D` deepens to `#3A6A89` (5.8:1 on white). Status always includes text. Destructive actions use deep crimson instead of vermilion: a neutral-surfaced outline with a cross mark and at least one 12 px action gap from the primary CTA, so Save and Delete are never told apart by label alone. Dark mode reuses the same token names and only overrides values under `:root[data-theme="dark"]`; components never add dark-only rules. In dark mode the note charts and waterfall use the same theme background and grid; left hand is cyan-blue, right hand orange, and A/B ranges use a translucent fill while notes stay legible. Canvas palettes read `--pgl-chart-*` and `--pgl-hand-left/right` from `theme.css` via `getComputedStyle` and refresh on `pianoglint-theme`, so no second colour table lives in `library.js`.

### Scale and type

| Item | Values and use |
| --- | --- |
| Family | One sans family across the product: local Inter when installed, otherwise system-ui / -apple-system / Segoe UI / PingFang / Microsoft YaHei / Noto Sans SC. The offline firmware never loads a webfont, so there is no first-paint font swap. Hierarchy comes from size and weight (400 body, 600 emphasis, 700 headings) — no serif, no italics. |
| Sizes | 12 px labels and helper text, 14 px controls and fields, 16 px body (line height 1.7), 17 px card and panel titles (600, line height 1.3), 20 px dialog titles, 28–36 px page titles (700, line height 1.15). Both front ends drive prose from `--pgl-text-base` (16 px) and `--pgl-leading-base` (1.7) — including Naive UI overrides — while `--pgl-text-body` (14 px) is reserved for controls, fields, navigation, and tables, so switching pages never changes the body size. Negative tracking is for English headings only — -0.02em on page titles and -0.01em on card titles — while Chinese headings use no tracking. Short labels may go uppercase with 0.06em tracking. |
| Spacing | 4, 8, 12, 16, 24, 32, and 48 px are the common steps. Card padding 20 px, card gaps 16 px, action gaps 12 px within and between rows, long-page section gaps 48 px. Paragraph spacing 20 px, no first-line indent. |
| Radius | 4 px for tags and status, 6 px for buttons, inputs, and navigation items, 8 px for cards and dialogs. No full pills except the switch track. |
| Measure | Body columns stay at 65–75 characters (about 65ch) and large blocks are never centred; settings forms keep their existing two-column/single-column breakpoints and go single-column, left-aligned on narrow screens. |

### Materials and depth

| Element | Rule |
| --- | --- |
| Canvas | Flat paper `#F8F9FA` with no background image, wash, or texture; content sits directly on it. |
| Cards | White, 1px `#E2E8F0` hairline, 8 px radius, 20 px padding; no shadow at rest, `0 2px 8px rgba(26, 26, 46, 0.06)` on hover. |
| Heading zone | Page title 28–36 px / 700, left-aligned, with a 1px rule across the content width beneath it; keywords go in the first three words and the lead stays within two lines. |
| Sidebar and bars | Solid white with a 1px hairline (right / top); no frosted glass. |
| Buttons | 6 px radius, 36 px high (44 px on touch). Primary CTA is solid vermilion with white text; secondary is white with an `#8A94A6` outline; hover only changes fill — no lift or scale. Destructive actions use a deep-crimson outline on the neutral button surface with a cross mark and are separated from primary actions by at least one 12 px gap; solid deep crimson appears only on the final action inside confirmation dialogs. |
| Inputs | White, 1px `#8A94A6`, 6 px radius; hover edge `#7C8799`, focus edge `#457B9D` with a 3 px `rgba(69, 123, 157, 0.18)` ring; disabled falls back to the inset fill. |
| Status fills | Ready pine `#1F7A70` on `#E6F4F2`; attention ochre `#8A6414` on `#FBF3DF`; error deep crimson `#9E1B32` on `#FCF2F3`. |
| Shadows | None at rest. Only two exceptions: card hover `0 2px 8px rgba(26, 26, 46, 0.06)` and dialogs `0 12px 32px rgba(26, 26, 46, 0.14)`. |
| Motion | 150 ms ease transitions on colour, border, and shadow only — no translation or scaling. Naive's built-in 300 ms colour transitions are shortened to 150 ms as well. Under `prefers-reduced-motion` every transition and animation drops to 0.01 ms, including Naive's own component transitions and the management page's keyframes. |

### Component skins

| Component | Rule |
| --- | --- |
| Navigation items | Left-aligned list at 14 px / 1.6 line height (pinned on `.app-sidebar` in `mast.css` so it cannot follow either front end's body size) with 4 px radius; hover uses the inset fill; the current page gets a 2 px vermilion left bar, inset fill, and 600 weight (the F's vertical stroke). |
| Theme and language buttons | 28 px rounded squares (6 px radius), white fill with a 1px outline; hover uses the inset fill. |
| Form controls | Inputs, selects, and textareas use 6 px radius; slider fill and checked switches use solid steel blue; segmented radio outer ends use 6 px radius. |
| Dialogs and alerts | Dialog: 8 px radius, white, `0 12px 32px` shadow, 20 px / 600 title; overlay `rgba(26, 26, 46, 0.32)`; alerts 6 px radius, tags 4 px radius. |
| Piano keys | Light: white `#FFFFFF`, ink accidentals `#1A1A2E`, edge `#CBD5E1`; dark: `#C9D0DC` / `#0C0D16` / `#3A4157`; held keys use pine `#1F7A70` with white text. |
| Charts and waterfall | Light: lanes `#F1F3F5`, sharp lanes `#E6EAF0`, notes `#457B9D`, played `#1F7A70`, grid `#D5DBE5`; dark: lanes `#1B1D2D`, notes `#7FB3D3`, played `#4FC3B4`, grid `#333950`. |
| Selection and highlight | Text selection uses sand at 45% (30% in dark) with no radius; timeline ranges reuse the same hue at 16% fill with a 1px border. |

### Naive UI skin

Buttons, inputs, selects, switches, sliders, cards, dialogs, alerts, and collapse sections in the control panel are rendered by Naive UI. [ui-theme.ts](../web/control-panel/src/ui-theme.ts) reads the active theme tokens from `theme.css` and builds the `NConfigProvider` `themeOverrides`; switching between light and dark swaps tokens rather than adding a second set of component styles. `styles.css` keeps only what tokens cannot express: card header and body rhythm, hairline collapse sections, form row alignment, focus rings, and the two-column/single-column grids.

On top of the F-pattern baseline, the control panel adds these refinements:

| Item | Rule |
| --- | --- |
| Form labels | 12 px / 500 weight in the secondary text colour — lighter than body copy without fading into grey. |
| Numerals | LED indexes, hex colours, slider readouts, and note names use tabular figures (`tabular-nums`) so values do not jitter. |
| Alerts | Tinted fill (`#E6F4F2` / `#FBF3DF` / `#FDECEE` / `#EDF3F7`) with a matching 1px border and a status icon; 600 title, 13 px body. |
| Overlays | Dropdown menus and dialogs use cool-tone shadows (`--pgl-shadow-popover`, `--pgl-shadow-hover`), and the backdrop uses `--pgl-mask` so it stays in the paper palette instead of turning black. |
| Select menus | The menu matches the trigger's width and adds an 8 px radius with a 1px `--pgl-divider` edge so it keeps a boundary even on white cards; options are 36 px rows with inset 4 px corners. Only the selected row fills with `--pgl-accent-fill`, a 1 px inset `--pgl-accent-outline` ring, and 500 weight; hover is a flat `--pgl-inset` tint, so the two read apart at a glance. Management-page native selects use the same 12 px hairline chevron with 30 px of room and swap stroke colour with the theme. |
| Focus | Outline rings are uniformly 2 px steel blue with `outline-offset: 2px` (buttons, collapse headers, navigation, theme and language buttons, info icons, and management-page controls); inputs and segmented controls (`NRadioButton`) use a 1 px steel-blue edge plus a 3 px soft halo, never relying on hover. |
| Card titles | Card and panel titles are 17 px / 600 (`--pgl-text-title`), between the 14 px form text and the 28–36 px page title; dialog titles stay 20 px. |
| Control boundaries | Input, select, button, switch, and status-chip outlines use `--pgl-control-border` / `--pgl-input-border` (light `#8A94A6`, dark `#646E8C`), at least 3:1 on white cards; card outlines and dividers stay light `#E2E8F0`, so hierarchy still comes from hairlines and space. |
| Info icons | Explanatory, secondary copy moves behind a 24 px ⓘ button next to the control or card title (32 px on coarse pointers): click or Enter opens the popover, Escape and outside clicks close it, and the button's accessible name is the hint text. Management-panel descriptions use the same button beside the panel title, with a fixed popover that scrolling panels cannot clip; without JavaScript the description stays inline. Only hints that change the next action (current mode description, follow source, keyboard controls) stay visible. |
| Dual-coded legend | Keyboard-status legend items carry a mark matching the key itself in addition to text colour: hollow short bar = no LED, solid tall bar = shared LED, steel bar with an underline = segment start. Colour is never the only cue. |
| Status tags | Ready uses a soft pine fill without a border; info and attention use white with a hairline border; 4 px radius, 12 px text. |
| Save-bar status | A 7 px dot plus 13 px text: saved is pine, pending edits or unsaved previews are sand, offline or errors are vermilion, and in-flight work is steel blue — the one thing to read before leaving a page is no longer grey. |
| Swatches and skeletons | The colour picker matches neighbouring controls at `--pgl-control-height` (36 px, 48 px on touch); loading skeletons mirror the real card grid (7:5 for lighting, keyboard card plus two columns for calibration) so the first paint does not jump. |
| Scrollbars | Native scroll containers (page, sidebar, keyboard strip) use thin `--pgl-control-border` scrollbars, the same token as Naive's own scrollbars. |
| Button groups | Adjacent actions for one step share an `NButtonGroup` (previous/next/restore auto LED and preview/apply-and-test-next in per-key calibration; pick-key/remove in a segment row): borders and radii join and spacing tightens, while narrow cards can still wrap. |
| Save receipt | A successful save shows a 3 s toast at the top of the page (white, cool shadow, pine icon, 13 px); the management page's inline notice also clears after 3 s. Screen readers hear the save bar's `role="status"` instead, so the toast is not announced twice. |
| Leave confirmation | Both front ends use the styled dialog (Cancel focused by default, Esc closes, names the action and object) rather than a native `window.confirm`, whose buttons follow the browser language. |
| Performance mode | Recording & library opens with song selection, play/follow and recording only; follow setup, note preview, A/B markers, tempo/loop and presets sit inside one collapsed "Practice settings and note preview" disclosure so advanced tools do not compete with the main path. |
| Disabled reasons | The management page keeps one `DISABLED_REASONS` condition-to-message catalogue. `setDisabled()` writes `data-disabled-reason`, tooltip `title` and `aria-description`, and feeds the visible playback guidance line, so every unblock condition is translatable and testable. |
| Chart screen-reader summary | The note chart and waterfall are canvases, so a `role="status"` text summary gives duration, note count, pitch range and A/B range, the canvases carry `aria-description`, and point-setting button `aria-label`s include the current time. |

## Components and feedback

| Component | Rule |
| --- | --- |
| Action groups | Actions for one step share a row and wrap naturally. One primary action per group. Long filenames, versions, errors, and results each take a line. |
| Targets and focus | Common desktop actions are at least 36 px high; narrow screens or coarse pointers use 44 px. Piano keys and chart points keep their shape and also offer a form or keyboard path. Focus and current-page state are independently visible. |
| Collapsible sections | Keep headings clear. First-use actions are directly reachable; diagnostics and advanced effects expand on demand. Expanded content gets spacing; collapsed content takes no blank space. |
| Form help | Stay next to the control. Explain current state and the next action; longer background explanations move behind the info icon beside the control. Keep the action position while running; local feedback appears near its source. |
| Save bar | **Revert changes** left, **Save settings** right. Lighting and calibration show save state. The management page shows a save bar on the relevant page when a device preview is pending. Status can wrap and content can scroll above the bar. |
| Confirmation dialog | Name the action and object; order is Cancel, Confirm. Management dialogs focus Cancel and support Esc. Destructive confirmations use solid deep crimson without a cross icon and keep an explicit label. |
| Progress | Upload follows bytes sent by the browser and shows restart only after the device confirms verification. Playback time stays visible, and screen-reader status announces stage changes. |

## Page acceptance

| Page | Interaction and state |
| --- | --- |
| Lighting | Expand sections and advanced effects, switch colors, preview, and preview standby. Verify preview can be closed and failures can be retried. |
| Calibration | A four-step strip (strip parameters / full-key preview / per-key fixes (optional) / apply and save) shows current and finished state; activating a step moves focus to its section. Overall and per-key calibration, segment entry, full-key preview, and RGB tests. Check keyboard/control relationships; on phones only the piano area may scroll horizontally. |
| Presets & pedals | Preview, add/remove custom presets, save, and revert. Persisted presets can join pedal scenes. Imported scenes are inspected before saving with lighting settings. |
| Recording & library | Initial load, empty library, load errors and retry, playback, follow, finish, and retry. Confirm the default performance mode keeps practice settings collapsed; when expanded, check A/B feedback, measure validation, review markers and the chart text summary, plus controls with scrolling or long titles. |
| Connections | Piano card combines USB, iPad Bluetooth, and practice hints; the strip is a separate card with driver state, confirmed by full-key preview in Calibration; Wi-Fi is separate. Check USB pause/retry, Wi-Fi scan/save/reconnect/forget, offline/error text, and actual disabled controls. Free-play applies to preview; saving writes to the device. |
| Device & backup | The first-time setup checklist derives from the device snapshot (piano and strip ready, saved strip parameters, optional per-key fixes, saved and tested lights) with no extra backend fields. Import, preview, save, revert, and restore-defaults preview. Firmware flow: file, confirm, upload, wait for write/verify, restart, and failure. Selected filenames may wrap; choose/install stay on one row when space allows. |

Visual acceptance covers 320, 390, 768, 1024, and 1280 px, plus short landscape and the Light, Dark, and System combinations. Check page headings, overflow, download/upload grouping, and save bars first, then keyboard order, focus, disabled, running, and failure states. Verify embedded pages with `make check-all`; device writes, restarts, and LED timing require hardware acceptance.

Dark-mode review follows three layers — tokens, contrast, components. `web/control-panel/tests/ui-theme.test.ts` and `tests/web/management.test.cjs` enforce the automated baseline: every visual token has a dark value, body/control/status text clears 4.5:1 against its real surface, control boundaries clear 3:1, danger stays distinct from the primary CTA, and prose stays 16 px / 1.7. Manual review still covers Naive overlays (select menus, dialogs, alerts, info popovers) on Lighting, Calibration, Recording & library, and Device & backup, plus left/right hand colours in dark note charts (graphical mark contrast depends on user colours, with the text summary as the screen-reader fallback).
