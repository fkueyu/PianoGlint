# Setup and wiring

[中文](setup.md) | **English**

## Hardware

| Part | Reference configuration |
| --- | --- |
| Controller | ESP32-S3 N16R8, 16 MB flash and 8 MB OPI PSRAM, with a USB host port and a separate USB-to-UART port |
| Digital piano | Roland FP-90 is verified, using its `USB COMPUTER` port for USB MIDI |
| LED strip | 12 V WS2815 RGB, default 176 LEDs, 144 LEDs/m, GRB. The actual count and color order are configurable in the web UI |
| Power | A 12 V supply sized for the strip's rated power and length, plus USB power for the board |
| Cables | Two USB data cables and an adapter suitable for the board's host port |

## Connect the piano and strip

1. Connect the piano's `USB COMPUTER` port to the S3 native `USB` port. The host port needs 5 V VBUS according to the board documentation. Connect the port marked `COM` or `UART` to the computer for flashing and serial monitoring.
2. Connect the strip with power off. Mark the input end first and follow the table below. Handle the backup-data line BI according to the strip vendor's instructions. If the data input requires a 5 V level, use a level shifter suitable for unidirectional high-speed digital signals between GPIO18 and DIN.
3. Verify polarity and common ground before powering up. Size the supply for the strip's peak current with margin. The 12 V positive rail goes only to the strip; the S3 and USB VBUS keep their own specified voltages.

| Strip input | Connect to |
| --- | --- |
| `+12V` | Positive terminal of the independent 12 V supply |
| `GND` | 12 V negative terminal and ESP32-S3 GND |
| `DIN` | Data signal from ESP32-S3 `GPIO18` |

See the [Worldsemi WS2815 series documentation](https://www.world-semi.com/web/index.php?classid=306&id=0&lanstr=en&topclassid=16) for different WS2815 variants and assembled strips.

## Upload the firmware

1. Install `esp32 by Espressif Systems` **3.3.12** in Arduino IDE following the [Espressif installation guide](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html), and install `EspUsbHost` **2.10.1** through the Library Manager.
2. Open [piano_glint.ino](../firmware/piano_glint/piano_glint.ino) and select the settings below under **Tools**. The sketch folder includes a [partition table](../firmware/piano_glint/partitions.csv) for 16 MB flash, used for web settings and the MIDI library.
3. Select the serial port for `COM` and click Upload. Before upgrading an existing device, export the lighting settings in the web UI and download any MIDI files to keep.

| Arduino IDE menu | Option |
| --- | --- |
| Board | ESP32S3 Dev Module |
| Flash Size | 16MB (128Mb) |
| PSRAM | OPI PSRAM |
| Partition Scheme | 8M with spiffs (3MB APP/1.5MB SPIFFS) |
| USB CDC On Boot | Disabled |

## Web firmware update

After the first installation through the COM port, later updates can be installed from **Device & backup → Firmware update**. When the device is online, it can check the official release directly; local `.bin` upload remains available.

### Online update

1. Make sure the device is connected to a Wi-Fi network with internet access, then open **Device & backup → Firmware update**.
2. Click **Check for updates**; the device reads the official manifest and shows the latest version.
3. If a newer version exists, click **Update now** and confirm. The device downloads the app image, verifies the manifest SHA-256, writes it to the inactive slot, and restarts.
4. Reopen the management page and confirm the version. Online updates write only the application slot; lighting settings, Wi-Fi, and the library are preserved.

### Local update

1. Choose the `piano_glint-YYYYMMDD.NNN.bin` file from the project root. In Arduino IDE, use **Sketch → Export Compiled Binary** to obtain the `piano_glint.ino.bin` application image.
2. Stop playback and recording, and save any pending settings. Open the device management page, choose the firmware file, click **Install and restart**, then confirm.
3. The strip fills with amber as bytes are written, turns blue during verification, and turns solid green before the device restarts. Keep power connected. When upgrading from an older version for the first time, follow the confirmation shown on that page.
4. Reopen the management page, check the firmware state, and verify lighting settings and the song library. Web updates write only to the inactive application partition; lighting settings, Wi-Fi, and the song library remain in their data partitions.

## First checks

1. Use the serial monitor at **115200** baud. Confirm `SELFTEST_EFFECTS OK`, `LED_READY`, and `USB_READY 1` at boot.
2. Join the `PianoGlint` hotspot (default password `88888888`) and open the [device management page](http://192.168.4.1). Add a 2.4 GHz home Wi-Fi network on the Connections page. Once an address is assigned, switch the phone or computer back to the same network and open the management address. The device also answers to the fixed address `pianoglint.local`, which keeps working when the router hands out a new address.
3. In LED mapping calibration, test middle C and the red/green/blue channels, then enable free-play lighting and verify key press and release.
4. Select `PianoGlint` in the piano app, play a song, and test follow cues and wrong-note feedback.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Piano not connected | Piano is on, the data cable is in `USB COMPUTER`, the S3 native USB port has VBUS, and forwarding is enabled in the web UI |
| Strip stays dark | 12 V power is present, the board and strip share ground, data reaches DIN, and master brightness is above zero. Send lowercase `l` on the serial port to locate the low/middle/high test LEDs |
| Wrong colors | Verify RGB in **LED mapping calibration → Strip and range**, then select the actual color order |
| Web UI not reachable | Confirm the same Wi-Fi network, try `http://pianoglint.local`, look for `WIFI_STA_READY` on serial, or join the device hotspot |
| Last LED blinks red | The device cannot reach the saved Wi-Fi network and is retrying with backoff. Check the router and the 2.4 GHz band; to change networks, restart the device and configure it through the `PianoGlint` hotspot |

The management page uses local HTTP. Configure the device only on a trusted network, and close the configuration service from the device page when finished.
