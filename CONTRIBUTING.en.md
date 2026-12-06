# Contributing

[中文](CONTRIBUTING.md) | **English**

## Report issues

Include the firmware version, board model, piano model, LED strip specification, and reproduction steps. For playback or follow-mode issues, also include the app name/version and whether the problem occurs while connecting, playing, or following. The device page can export a diagnostics snapshot; remove device identifiers and personal information before submitting.

## Submit changes

- Read the single-source table in [Architecture](docs/architecture.en.md), then build using [Development](docs/development.en.md) and run the relevant tests (`make test`, plus `make check` for web changes). When reporting hardware validation, name the device and the operations checked.
- Regenerate the embedded page headers after web changes. When updating front-end dependencies, check the lockfile and third-party licenses as well.
- For changes to LED mapping, MIDI forwarding, or settings storage, explain how old configurations, reconnect, and concurrent operations are handled.
- Only upload MIDI test samples that you created or have clear permission to distribute. Do not commit Wi-Fi credentials, personal recordings, device backups, or local build artifacts.
- Keep the Chinese and English documentation in sync. User-facing behavior, setup steps, and contracts should be updated in both language versions.

By participating, you agree to follow the [Code of Conduct](CODE_OF_CONDUCT.en.md). Contributions use the project's [MIT License](LICENSE).
