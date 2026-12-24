# Private SpoolmanScale firmware

This is a private, unofficial firmware based on upstream SpoolmanScale development version `v0.9.4-beta.7` (`db3eda8`). It combines the Snapmaker U1 integration from `feature/snapmaker-u1` with Wi-Fi access-point selection by BSSID from the local `feature/wifi-bssid-selection` working tree. It is not part of the upstream project and this branch is not intended for publication.

The firmware version is `v0.9.9-private.1`, based on the development branch rather than an official stable release. QIDI MIFARE Classic tag reading, writing and erasing are supported. This version also adds optional backend-independent dashboard embedding. When the upstream base changes, update the upstream version and changelog.

## Dashboard embedding

Under **Settings**, enable **Embed from any address** to let dashboards frame the web interface with any backend, including Spoolman. It is disabled by default. With it disabled, the existing FilaMan and BamBuddy backend embedding exception remains available. The any-origin setting removes the firmware's frame restrictions; only enable it on a trusted network because another page in a browser could overlay controls on the scale interface. Existing authentication and maintenance gates still apply.

Example for a dashboard served over HTTP or HTTPS:

```html
<iframe src="http://spoolmanscale.fritz.box/" title="SpoolmanScale"></iframe>
```

A locally stored dashboard can use the same iframe with a `file://` page as its parent. Browsers treat local files as opaque origins, so the firmware omits both `X-Frame-Options` and CSP `frame-ancestors` in this opt-in mode. Browser policies can still block mixed content, insecure HTTP from an HTTPS dashboard, or local file access. If the console reports an `X-Frame-Options` or CSP error, verify the option is on and inspect the response headers; browser-level restrictions cannot be changed by the firmware.

### Dashboard-Einbettung

Unter **Einstellungen** schaltet **Dashboard-Einbettung erlauben** die Einbettung für alle Backends einschließlich Spoolman frei. Die Option ist standardmäßig aus. Im ausgeschalteten Zustand bleibt die bisherige Einbettungsausnahme für FilaMan und BamBuddy erhalten. Im eingeschalteten Zustand kann jede Website die Weboberfläche in einem iframe anzeigen. Aktiviere sie deshalb nur in einer vertrauenswürdigen Umgebung. Anmeldung und Wartungssperren bleiben aktiv.

Beispiel:

```html
<iframe src="http://spoolmanscale.fritz.box/" title="SpoolmanScale"></iframe>
```

Das funktioniert auch mit einem lokal gespeicherten Dashboard (`file://`), sofern der Browser es zulässt. Bei aktivierter Option sendet die Firmware weder `X-Frame-Options` noch CSP `frame-ancestors`. Browser können Einbettung trotzdem wegen gemischter HTTP/HTTPS-Inhalte oder lokaler Sicherheitsregeln blockieren. Bei einer CSP- oder `X-Frame-Options`-Meldung die Option und die tatsächlichen Antwortheader prüfen.

## Snapmaker U1

The scale can show all four U1 toolheads and assign a Spoolman spool from the screen or web interface. Before assignment, it requires a fresh, readable printer status that is not `printing`; standby and paused states are allowed. It checks the selected toolhead and reads back the result. The integration uses Moonraker and is available only with the local Spoolman backend.

Requirements and setup steps are in [README-U1.md](README-U1.md). In short, the U1 needs paxx12 Extended Firmware, Spoolman/SpoolLink enabled, and Filament Detection set to External. The scale and printer must use the same Spoolman URL. Configure the printer host and Moonraker port on the scale's **Snapmaker U1 → Settings** page. Port `7125` is the default. A `.local` host depends on working mDNS; use the printer's IP address if name resolution fails.

If the printer or Spoolman is unavailable, the scale does not send an assignment. A failed or unconfirmed assignment should be checked in the U1 Filament Manager before retrying.

## Wi-Fi BSSID selection

On the web interface's Wi-Fi settings page, a scan lists access points on the preferred SSID with their BSSID, signal strength and channel. Choose **Automatic** to keep strongest-signal selection, or save one BSSID to prefer a particular router or mesh node.

At connection time the scale scans for the saved access point. If it is absent, it falls back to another visible access point on the same SSID. If the selected access point is visible but its connection fails, the scale does not immediately retry without the BSSID. Automatic roaming stays on the selected access point while that preference is active. Choosing a different preferred SSID clears the BSSID preference.

The BSSID is stored in NVS under `wifi_bssid`. Existing devices that do not have this key use automatic selection. U1 settings use `u1_enabled`, `u1_host` and `u1_port`; they default to disabled, empty host and port `7125`. No factory reset or manual configuration migration is needed. Existing Wi-Fi credentials, backend settings and other saved preferences remain in NVS.

## Build and install

Build the WT32-SC01 Plus firmware with the repository's pinned PlatformIO environment:

```sh
pio run -e wt32-sc01-plus
```

The normal build output is `.pio/build/wt32-sc01-plus/firmware.bin`. The post-build script also makes local versioned files under `releases/v0.9.6-private/`, including `ota_browser/SpoolmanScale_v0.9.6-private.bin` and a complete `webflasher/` image set. These files are local build artifacts and are ignored by Git. On a private build, the script leaves the root public `manifest.json` untouched and writes the private version only into the local release folder.

To install this private build, manually upload the versioned browser OTA image from the firmware page, or use the generated local web flasher image for a USB installation. A USB installation is needed only when moving from an older partition layout; ordinary firmware OTA keeps the saved settings. This repository does not flash a connected scale automatically.

The private build disables the automatic daily check and update badge for upstream GitHub firmware, and the automatic-check row is disabled on the scale. This prevents a public upstream release from being offered as an unattended update to this private firmware. The manual GitHub update screen and browser firmware upload remain available; using the manual GitHub update screen can intentionally install an upstream build.

## Updating the private branch

1. Fetch the upstream development branch: `git fetch upstream dev`.
2. Review upstream changes from the current base with `git log --oneline HEAD..upstream/dev` and inspect overlapping files before merging.
3. Merge `upstream/dev` into `private/u1-bssid-integration`. Keep the U1 and BSSID changes, resolving language-table conflicts with `tools/lang_fr.py` as described in `tools/FRENCH_TRANSLATION.md`.
4. Increase `FW_VERSION` in `src/app_config.h`, the version comment in `src/main.cpp`, and the version line in `CHANGELOG_PRIVATE.md`. Keep private releases distinct from upstream versions and update the version check in `scripts/check.sh` if the scheme changes.
5. Run `scripts/check.sh`, `pio run -e wt32-sc01-plus`, and every `test/test_*.py` host test. Check the build's flash and RAM report.
6. Test the firmware on the scale, including Wi-Fi reconnect, BSSID fallback, U1 offline/online behavior, and spool assignment. Keep the previous working build file for recovery.

To recover, manually install a previously built firmware image. Keep the corresponding local Git commit as the source for that image; do not rely on the public upstream updater to restore a private build.

## Known limits

- The combined firmware still needs validation on a physical scale and with the intended U1, Spoolman server and Wi-Fi mesh.
- The U1 integration is local-Spoolman-only; it is not supported with FilaMan, BamBuddy, or online inventory profiles.
- BSSID selection depends on the ESP32 Wi-Fi scan and the access point continuing to use the selected BSSID.
- The standard manual upstream GitHub OTA action is intentionally still available to the user.

## Source and attribution

Upstream source: [Niko11111/SpoolmanScale](https://github.com/Niko11111/SpoolmanScale). The U1 integration retains its own setup and attribution notes in [README-U1.md](README-U1.md). The firmware keeps the upstream license and existing credits; see [LICENSE](LICENSE) and [README.md](README.md).

## QIDI Plus 4 tags

See the [QIDI setup and tag workflow](docs/qidi/usage.md), the [source comparison](docs/qidi/source-comparison.md), and the [device test plan](docs/qidi/hardware-validation.md).
