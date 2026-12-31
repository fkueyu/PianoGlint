# User guide

[中文](user-guide.md) | **English**

See [Setup and wiring](setup.en.md) for wiring, firmware upload, and first-time Wi-Fi setup. Use the sidebar or the top navigation on a phone to switch pages. Phones, tablets, and computers can access the device through its hotspot or the same LAN. The theme button at the bottom of the sidebar cycles through System / Light / Dark; the language button next to it switches the interface between Chinese and English. Both choices are stored in the current browser and shared by both front ends.

## Lighting

1. Enable **Free-play lighting**, set master brightness, then choose a light mode and performance colors. Normal mode follows key press/release; fading, velocity, pedal, and pulse modes are refined under **Background & more effects**.
2. Click **Preview colors** to light every mapped key with the current colors. Click **Close color preview** when done. To play and observe the real performance effect, close the preview first.
3. Under **Strip standby**, choose an idle effect: Breathe, one-way/two-way Scan, Aurora, Wave, Lava lamp, Color ripple, Stardust, Fireworks, or Rainbow cycle. Set the idle delay, 50%–200% animation speed, and 5%–100% standby brightness; the brightness applies only to standby and 100% is each effect's tuned ceiling. Except for Rainbow cycle, colors follow the performance colors by default; a separate standby color is also available. **Preview standby** runs for about 10 seconds and stops when you play.
4. Click **Save settings** to write them to the device. To restore the last saved state, click **Revert changes**.

With **Range gradient**, add up to 6 stops between the low and high colors. Pick a key and color for each stop; lighting blends smoothly between adjacent stops. Use **Preview colors** to check the strip; stops are saved with presets.

- **Keyboard rainbow** offers palettes (Spectrum, Warm, Cool, Pastel, Neon, Forest, Sunset, Ice), a hue span (25%–200%), and a starting hue (0–359°). At 100% span the whole key range covers one palette cycle. Enable Flow and adjust its speed if desired; 100% takes about 8 seconds per revolution.
- **Velocity rainbow** sets separate soft and hard colors plus a **velocity curve**: 0 is linear, and higher values make soft notes approach the hard color. Standby and preview use the two endpoint colors across the range.
- **Pulse** exposes spread radius, duration, and flicker strength. Flicker 0 keeps the original steady spread.
- When Breathe inherits the rainbow palette, the whole strip breathes in one slowly rotating hue. An independent standby color can pin the breathing color.
- Enable neighbor LEDs under **Background & more effects** to inherit the key color or choose a separate color for the LEDs on both sides. Play a few notes to check the glow.
- **Note density** sets colors for sparse and dense passages. Lighting blends between them based on the number of keys pressed in roughly the last second. **Preview colors** shows both endpoints.

## LED mapping calibration

1. In **Overall calibration**, set the LED count and actual key range. Set **First LED** to the LED index of the lowest key (which LED the first key starts on), then adjust LEDs per meter and direction: a density change only stretches the high end and leaves the first LED alone, while reversing the strip flips the keys to the other side, so move the first LED to the other end as well. Use the red/green/blue test to confirm color order.
2. The markers above the keys update with the calibration draft: each vertical tick is the LED assigned to that key, and hovering shows its LED index. A red key has no valid LED, amber means multiple keys share one LED, and a green tick marks a segment start. Click **Full-key preview** to apply the draft and light all mapped positions with free-play colors. Click **Close full-key preview** when done.
3. Click a web key to test its LED. Playing the real piano highlights the corresponding key and marker on screen.
4. If all keys after a point are shifted, use **Segment correction**. Choose the starting key, direction, and number of LEDs to move, or use **Pick from piano** to select the starting key. Each segment affects the starting key through the highest note; multiple segments add up.
5. For individual misaligned keys, use **Per-key calibration**, choose a key, and enter the LED index. Indexes start at 0; −1 ignores the key. Per-key overrides take precedence over overall and segment mapping. **Restore automatic LED** removes the override for the current key.
6. After test lighting, save the settings and check a few keys in the low, middle, and high ranges.

## iPad playback and follow mode

Confirm the USB piano is ready on **Connections**, then select `PianoGlint` in the piano app's Bluetooth MIDI list. Playback sends notes to the piano over USB MIDI. In follow mode, the strip shows the app's cues and uses the wrong-note color for feedback.

Synthesia needs no manual switch: once the app sends its first guide note (a `note_on` with velocity 1), the device routes guide notes to the lights only and sound notes to the piano, using the guide channel to pick the left/right color group, until Bluetooth disconnects. Guide notes never reach the piano, so a late light-off cannot cut short the same note sounding again, and a partially pressed chord keeps its lights until the whole chord advances. The 弹琴吧 app keeps its own SysEx cue protocol.

**Lighting → Follow cues** can inherit free-play colors and brightness, or set separate colors for the two cue groups and wrong notes, with independent brightness. When inheriting performance colors with Velocity rainbow, app cue frames use the velocity of the adjacent MIDI note (subject to the velocity curve), while waiting cues use a fixed velocity. If playback or follow mode is silent, check the USB piano state, whether forwarding is paused, and the Bluetooth device selected in the app.

## Presets and pedals

On **Presets & pedals**, add the current colors as a custom preset, then click **Save settings** at the bottom. After selecting a preset, use preview to check it and close the color preview manually.

**Pedal lighting scenes** hold up to 6 named scene groups, each with its own pedal and up to 4 preset slots. Create one, name it, choose sustain (CC64), sostenuto (CC66), or soft (CC67), then add saved presets in order. Click **Save scene group** to activate it; switch groups later from the **Scene group** menu.

**Trigger** can switch on press or release. Each complete pedal action advances one slot; **Next scene** does the same. The last slot wraps to the first, and changing groups starts at the first slot. With CC64 selected, normal sustain-pedal use also rotates the lighting. Older scenes default to press; a single-group setup appears as **Default scene**.

## Recording and song library

1. With the USB piano ready, click **Start recording** and play. Recording captures notes, velocity, sustain pedal, and other MIDI events. Each take is limited to 5 minutes; dense playing can fill the buffer earlier.
2. Click **Stop and save**. The recording is added to the library and can be played, renamed, downloaded, or deleted. If the piano disconnects or the buffer fills, **Save recorded part** keeps what was captured. To start over, click **Discard take** and confirm.
3. **Upload MIDI** accepts standard MIDI format 0 or 1 PPQN files up to 96 KiB each. Playback sends notes to the USB piano and synchronizes lighting. Starting playback or follow mode in the piano app stops local playback and follow.
4. Select a song and inspect time versus pitch in **Note preview**. Click the chart to seek, then choose **Set A** or **Set B**. The markers populate **Speed & loop**. You can also type original-time values or capture the current position during playback. Leaving B empty loops to the end; changes apply on the next playback or follow session.
5. Click **Follow** and play the lit keys. Notes starting at the same time form a group and may be played in any order; wrong notes use the configured wrong color (red by default). Release and press again for repeated notes. Follow mode uses **Lighting → Follow cues** colors, skips keys without an LED and standard MIDI drum tracks, and reuses the A/B loop. **Preview the next group** can be enabled; current keys stay fully lit and the next group is dim. At the end of an A/B loop, the first group of the range is pre-lit.
6. **Search songs** filters the library; sort by add order or name. Clearing the search restores the full selection.
7. **Speed & loop** sets playback or rhythm-follow speed from 25% to 200%. After stopping, click **Save song settings** to remember speed, A/B points, and loop state. Re-selecting the song restores them, and renaming the song preserves them.
8. Each song stores up to 8 **practice presets**. Set A/B points, speed, follow mode, part, backing, and metronome options, name the range, and click **Save as practice preset**. You can also save a preset directly from wrong/missed-note review. Select a preset and click **Apply preset** to fill the settings, then **Follow**.

- When multiple tracks or MIDI channels exist, **Practice part** can select one for **part practice**. Even when both hands share one MIDI channel, tracks can still be isolated. Both follow modes can enable **Play other parts**. In **Wait for correct keys**, backing advances to the cue at the chosen speed and waits for the lit group. Channels owned by backing restore the MIDI sustain state at A and are silenced on jumps or stop.
- **Rhythm follow**: choose **Rhythm follow** under **Follow mode**, then **Follow**. A one-bar count-in is played at the start by default; it can be disabled or repeated before each A/B loop. **Metronome during practice** keeps the beat audible after entering the song. Accented and normal beats differ and follow the MIDI meter, tempo changes, and practice speed. If the MIDI has no meter or tempo, 4/4 and 120 quarter-notes per minute are assumed. The page reports on-time, early, late, and missed notes. A/B loops accumulate results; restarting the session clears them. Afterward, click wrong or missed markers in the note preview, or choose a position under **Wrong/missed-note review**. The device keeps the latest 64 review entries.
- **Note waterfall**: enable **Note waterfall** in **Note preview**. During playback and rhythm follow, notes fall toward the key line; in wait-for-keys follow, they advance after correct input. After stopping, seek in the note preview or set A/B points.
- Under **Note preview → Select A/B by measure**, enter start and end measures and click **Set A/B loop**. The end measure is included. Measures follow the MIDI meter and tempo, numbered from the start of the file. Second-based selection still works.
- After rhythm follow, the **timing deviation chart** shows how many milliseconds each correct note was early or late. The x-axis maps to song position and shows up to the latest 256 correct notes. Selecting a deviation, wrong note, or missed note sets its whole measure as the A/B range. If timing data is unavailable, review selects about ±2 seconds around the note and stays within the session range.
- With **Preview the next group** enabled, **Preview brightness** can be set to 5%–50% of the current cue brightness, default 30%. The value is stored in the browser and used the next time follow starts.
- During follow, **Restart from A** jumps back to A immediately. Without a loop it reads **Restart from beginning**. Speed, part, and backing from the session are kept. Rhythm follow resets its counters and schedules a count-in according to the current settings.
- Under **Hands and restart pedal**, assign a track or MIDI channel to each hand. The note waterfall, cue lights, and follow mode use the left/right marker colors from **Lighting → Follow cues**, cyan and orange by default. If both hands use one key at the same time, press it once; the cue uses the left-hand color.
- **Restart pedal** is off by default. Once selected, pressing it during local follow restarts from A, or from the beginning without a loop. During practice, that pedal is reserved for restart. Hand and pedal options can be saved together in practice presets.

## Device and backup

Export a JSON file from **Device & backup** containing current lighting settings, LED mapping, custom presets, and all pedal scene groups. After importing, preview the strip and check scene groups under **Presets & pedals**. Click **Save settings** to write everything to the device, or **Revert changes** to restore the last saved configuration.

Under **Library backup**, click **Export library** to save uploaded MIDI files, recordings, per-song defaults, and named practice presets as one `.pgl` file. To restore, choose the backup and confirm; songs merge into the current library. Items with identical name, source, file, and practice settings are skipped; same-name items with different content are both kept. Backups containing hand or restart-pedal settings require firmware that supports them. Individual MIDI files can also be downloaded from the library.

For troubleshooting, inspect the latest error and MIDI monitor, or export a diagnostics snapshot.

**Onboard status LED** controls the RGB LED on the controller board. The pin is usually GPIO48 or GPIO38, and a custom pin can be entered. Press **Test** to show red, green, and blue for 1.2 s each and confirm the pin and colour order. Every state gets its own colour and display mode (off, steady, breathe, blink): when several states hold at once the highest priority wins in this order: firmware update, settings save, boot, network failing, setup hotspot, connecting, piano ready, network connected. A state set to off stays dark. Brightness scales all states; choose the off pin to disable the LED.

**Firmware update** offers two paths. When the device is online, click **Check for updates**; if a newer release exists, **Update now** downloads the official app image, verifies the manifest SHA-256, and writes it to the inactive slot. You can also choose a local PianoGlint application image and click **Install and restart**. The page shows progress; after the restart prompt, reconnect and refresh the management page to check the version. The device uses A/B application partitions; **Running slot A/B** identifies the active slot. Updates write to the other slot; lighting settings and the library live in the data partition and are unaffected. See [Web firmware update](setup.en.md#web-firmware-update).

When configuration is complete, choose **End this session** to turn off Wi-Fi and the management page; Bluetooth piano play continues. Restart the board to configure it again.
