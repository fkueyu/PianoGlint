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

## Signed online-update migration plan

`firmware/piano_glint/src/online_manifest.h` extracts manifest parsing into a host-tested pure module (`tests/firmware/online_manifest_test.cpp`) and defines the schema for a future `signature` field:

1. Canonical signed bytes: `version + "\n" + file + "\n" + size + "\n" + sha256` (`signingPayload()`), matching the v1 manifest fields. `signature` is the 88-character base64 encoding of a 64-byte Ed25519 signature at the manifest's top level.
2. Maintainers keep the Ed25519 private key offline. The firmware verifies the signature against an embedded public key before streaming the image into the standby OTA slot; a failed verification must reject the update rather than falling back to an unsigned manifest.
3. **No public key is embedded and no verification is enabled yet**; the device still treats SHA-256 as an integrity check only. Follow the trusted-network guidance above until signing ships. When enabling signing, update the device notice and this document, and bump the manifest schema version so unsigned manifests are rejected.
