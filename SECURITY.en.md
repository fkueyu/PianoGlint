# Security

[中文](SECURITY.md) | **English**

PianoGlint runs on a home LAN: the ESP32-S3 serves the management pages directly over HTTP without TLS, and the default `PianoGlint` hotspot is password-protected. Read these boundaries before deployment.

## Report a vulnerability

Do not open a public security issue. Prefer GitHub **Security → Report a vulnerability** (private advisory), or contact the maintainers privately through the repository homepage. Include the firmware version, reproduction steps, and impact scope (for example, whether it can be triggered from the same LAN).

We will respond as soon as possible after confirming the issue and document the fix in the [changelog](CHANGELOG.en.md).

## Known design boundaries

- Management pages use HTTP without TLS termination. Use the device only on a trusted LAN and do not expose it to the public internet.
- The diagnostics snapshot exports runtime information such as Wi-Fi state and key counts, but **does not include** Wi-Fi SSID, address, password, or session tokens. Still review it before sharing.
- Session tokens are issued by `/api/session`; writes require the `X-PGL-Token` header. OTA uploads additionally require a one-time ticket.
- Online updates read the manifest and app image from `http://ainx.ink/pianoglint/firmware/` and verify the SHA-256 from the manifest. This channel has no TLS and no manifest signature; an attacker able to modify network traffic can replace both the manifest and the image. Use online updates only on a trusted network, or use local `.bin` upload instead.
