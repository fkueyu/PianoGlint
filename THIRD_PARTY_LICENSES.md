# Third-party licenses

PianoGlint is released under the MIT License (see `LICENSE`). The firmware and
web UI include the following third-party components. This file is a notice, not
a replacement for the upstream license texts.

## Arduino-ESP32 core

- Component: Arduino-ESP32 core 3.3.12 (Espressif)
- License: LGPL-2.1 (the core also bundles components under their own licenses)
- Upstream: https://github.com/espressif/arduino-esp32
- License text: https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html

The firmware is built with the Arduino-ESP32 core. The source for the core and
the PianoGlint firmware is available from the upstream repository and this
repository. For a binary distribution, keep the LGPL notice and make the
corresponding core source available; this repository publishes the firmware
source so recipients can rebuild and relink it.

## EspUsbHost

- Component: EspUsbHost 2.10.1
- License: MIT
- Copyright (c) 2026 TANAKA Masayuki
- Upstream: https://github.com/tanakamasayuki/EspUsbHost

## cJSON

- Component: cJSON (bundled with the ESP32 Arduino core)
- License: MIT
- Copyright (c) 2009-2017 Dave Gamble and cJSON contributors
- Upstream: https://github.com/DaveGamble/cJSON

## MIT license text

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## Web UI dependencies

The control panel and management page bundle npm packages. Their license texts
are collected in `web/control-panel/THIRD_PARTY_LICENSES.md`. The static site
that hosts the web flasher has its own dependency tree in its separate
repository and is not part of this firmware repository.
