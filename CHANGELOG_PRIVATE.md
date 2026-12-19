# Private firmware changelog

## Unreleased

- Add QIDI Plus 4 tag reading, blank tag writing and readback verification.
- Add the embedded Plus 4 catalog, web catalog updates, and QIDI profile selection.
- Reuse the Spoolman UID workflow for two tags on a spool without changing its filament metadata.
- Device acceptance remains pending. See the [QIDI hardware test plan](docs/qidi/hardware-validation.md).

## v0.9.4-private.1 - 2026-12-18

Base: upstream `dev`, `v0.9.4-beta.7` (`db3eda89b2b9a1cdc7defa74f13ac7f2d5a04447`). Upstream stable is `v0.9.3`.

- Includes the upstream PSRAM list fixes, filament database capacity and color/product-line changes, saved label printers and faster printing, AMS job information and restart fix, improved Snapmaker tag decoding, and experimental RS485 load cell support.
- Retains private U1 and BSSID features, preferences and manual-only firmware update behavior.
- Integrates the U1 status row into upstream AMS refresh, redraws when a U1 vendor changes, and clears U1 AMS state in place to avoid the new stack-copy hazard. Adds a host regression assertion.
- Keeps upstream and private translations in a single ordered table, regenerated with the translation tool.
- All 86 host test files passed. French table: 1,982 translated rows, no errors; strict width gates passed. `scripts/check.sh` passed with warnings (including unavailable transient IDF component directory).
- PlatformIO build succeeded: browser OTA 4,258,688 bytes; application flash 4,136,231 bytes (65.7%), RAM 134,224 bytes (41.0%). The temporary toolchain copy used the documented POSIX parent-PID fallback to avoid a sandbox process-enumeration error. Project dependencies were unchanged.
- Hardware validation is pending.

## v0.9.2-private.1 - 2026-12-10

Base: upstream SpoolmanScale `v0.9.2`, commit `ce225fd88d71e160182dfe8bb264abe296e492c9`.

Combined local extensions:

- Snapmaker U1 source branch `origin/feature/snapmaker-u1`: original commits `e4f6aa9` (integration) and `f3ef374` (setup documentation). Applied locally as `8df1527` and `99979ce`.
- Wi-Fi BSSID selection from the uncommitted working tree on `feature/wifi-bssid-selection`, based at `5cd0224c1c0b79095ec6b8c5e811b885ae576350`. Its preserved pre-integration snapshot is stash `f9b34d5d6fbbcfa44ce5102c3fd1c28ddd57ac36`.

Integration notes:

- Started from upstream `dev` and cherry-picked the two U1-only commits, keeping the private history linear and leaving the existing branches untouched.
- Resolved the appended language-table overlap by retaining the U1 and BSSID string IDs and rows, rebuilding the French working table with `tools/lang_fr.py seed`, and emitting the generated C++ table. The translation roundtrip succeeded.
- Kept existing NVS values. New BSSID configuration defaults to automatic selection; U1 configuration defaults to disabled and uses the existing NVS defaults for host and port.
- Versioned this build as `v0.9.2-private.1`. The post-build script names the browser image `SpoolmanScale_v0.9.2-private.1.bin`.
- Disabled the background upstream update check and restored update badge in private builds. Manual upstream OTA remains an explicit user action.

Validation status:

- Language parser roundtrip: passed; final French check and emit completed with 1,972 rows and no errors.
- `scripts/check.sh`: passed with warnings. It reported the existing UTF-8 truncation and large-file warnings, plus that the stale generated `managed_components/` cache was absent. The old cache (dated December 4 and inconsistent with the current lock) is preserved at `/tmp/spoolmanscale-preintegration-build/managed_components`.
- All host tests in `test/test_*.py` passed, including the new BSSID rules test.
- Clean PlatformIO build passed for `wt32-sc01-plus`. The OTA binary is 4,220,528 bytes; PlatformIO reports 4,100,007 bytes (65.2% of the 6,291,456-byte app slot) and 132,896 bytes RAM (40.6% of 327,680 bytes). DIRAM is 234,915 of 341,760 bytes (68.74%). The saved pre-integration BSSID-only binary was 4,138,208 bytes, so the combined image is 82,320 bytes larger.
- Local images: `.pio/build/wt32-sc01-plus/firmware.bin`, `.pio/build/wt32-sc01-plus/firmware.factory.bin`, and `releases/v0.9.2-private.1/` (browser OTA, GitHub-format OTA, complete web-flasher files and a private manifest). No device was flashed.
- The compiler reported warnings in existing LVGL/PN7160 sources and existing `volatile` increments; no compiler error occurred.
- Physical scale, actual BSSID roaming/fallback, U1 assignment, printer-offline behavior and persisted-settings upgrade: not yet tested on hardware.

## Updating and recovery

Use the workflow in [README_PRIVATE.md](README_PRIVATE.md): fetch and review `upstream/dev`, merge it into the private branch, resolve language changes with the translation tooling, increase the private version, run the checks and build, then validate on the scale. Keep a copy of each known-good versioned firmware image. Recovery is a manual install of that image; the public updater is not a private rollback service.
