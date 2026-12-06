# PianoGlint development entry points.
#
# Each target wraps the exact command documented in docs/development.md, so the
# documentation stays authoritative and contributors do not have to copy long
# command lines. Run `make help` for a summary.

PYTHON      ?= python3
NODE        ?= node
PNPM        ?= pnpm
ARDUINO_CLI ?= arduino-cli

.PHONY: help test web lint assets check check-assets check-all firmware clean

help:
	@printf '%s\n' \
	  'make test       run the firmware host tests and the management page test' \
	  'make web        install, lint, typecheck, test and build the control panel' \
	  'make lint       eslint the control panel and the management page script' \
	  'make assets     rebuild the embedded control panel and management headers' \
	  'make check      verify the settings and scene contracts (fast, no web toolchain)' \
	  'make check-assets  verify the generated page headers match the sources' \
	  'make firmware   compile the OTA image (ARDUINO_CLI=... if not on PATH)'

test:
	$(PYTHON) tools/test_firmware.py
	$(NODE) tests/web/management.test.cjs

web:
	$(PNPM) --dir web/control-panel install --frozen-lockfile
	$(PNPM) --dir web/control-panel lint
	$(PNPM) --dir web/control-panel typecheck
	$(PNPM) --dir web/control-panel test
	$(PNPM) --dir web/control-panel build

lint:
	$(PNPM) --dir web/control-panel lint

assets: web
	$(PYTHON) tools/build_control_panel.py
	$(PYTHON) tools/build_management.py

check:
	$(PYTHON) tools/check_settings_schema.py
	$(PYTHON) tools/check_scene_schema.py

check-lint:
	$(PNPM) --dir web/control-panel lint

check-assets:
	$(PYTHON) tools/build_control_panel.py --check
	$(PYTHON) tools/build_management.py --check

check-all: check check-assets

firmware:
	$(PYTHON) tools/build_firmware.py --arduino-cli "$(ARDUINO_CLI)"

# Keep the flashed image, drop the scratch build directory.
clean:
	rm -rf build/arduino
