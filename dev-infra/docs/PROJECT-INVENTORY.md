# Local project inventory - 2026-12-11

Collected on the local Apple Silicon Mac (macOS 27.3, `arm64`) using `dev-infra/bin/devctl inventory`. The snapshot includes 13 paths: six GitHub repositories, three additional SpoolmanScale worktrees, and four other Codex-registered paths. Sizes are logical file totals; APFS clones/compression and shared Git worktree storage mean they are not reclaimable-space estimates. Machine-readable details are in [projects-2026-12-10.json](../inventory/projects-2026-12-10.json) (filename retained for compatibility; contents refreshed 2026-12-11).

| Path / project | Branch | Dirty entries | Stack markers | Logical size | Notes |
|---|---|---:|---|---:|---|
| `Documents/GitHub/SpoolmanScale` | `private/u1-bssid-integration` | 0 | PlatformIO | 2.1 GiB | Main local integration at firmware fix `ebaec67`; governance and audit infrastructure are committed locally. Fresh full validation passed. |
| `Documents/GitHub/SpoolmanScale/worktrees/qidi-tag-write` | `codex/qidi-tag-write` | 26 | PlatformIO | 1.1 GiB | Existing user edits and untracked files; retained untouched. |
| `~/.codex/worktrees/snapmaker-u1/SpoolmanScale` | `codex/snapmaker-u1` | 0 | PlatformIO | 1.2 GiB | U1-only branch; fresh build passed. |
| `~/.codex/worktrees/wifi-bssid-selection/SpoolmanScale` | `feature/wifi-bssid-selection` | 0 | PlatformIO | 1.1 GiB | Clean at `776e92d`: BSSID feature `0464fc2` plus separate `esp-dl` 3.3.13 build pin. Host checks and commit-mapped firmware build passed; original recovery stash retained. |
| `Documents/GitHub/BoxRFID` | `main` | 0 | Node.js | 31.3 MiB | npm lockfile; package has no standard test/typecheck script, so `devctl validate` reports no supported profile. |
| `Documents/GitHub/BoxRFID-Touch` | `codex/spoolman-touch-v5-1-0` | 1 | Arduino | 1.7 GiB | Arduino CLI/toolchain pinned in project docs; V5.1.0 environment check and build passed; pre-existing untracked directory retained. |
| `Documents/GitHub/Snapmaker-U1-improvements` | `main` | 1 | none detected | 2.9 MiB | No root project manifest detected. |
| `Documents/GitHub/U1-Argus-Remote-RFID` | `main` | 0 | PlatformIO, Arduino | 1.4 GiB | PlatformIO ESP32-C3 subproject built successfully (81.0% app flash, 11.8% RAM); no source changes. Other Arduino variants not freshly built. |
| `Documents/GitHub/layerling` | `feature/codex-ai-assistant` | 24 | Node.js | 1.6 GiB | Extensive local modifications; no source changes made. `npm run ci` reported 385 passing test files and 2 failing files (5 failed tests). |
| `Documents/Docotolib Bot` | `main` | 6 | Python (source inspection) | 27.1 MiB | Untracked local files preserved; scripts and JSON config inspected. No dependency manifest or documented automated test was found. |
| `Documents/Resinator3D` | (not Git) | 0 | .NET 5 runtime files | 72.1 MiB | Contains a Windows desktop `.NET 5.0.9` app payload; no project source/build manifest detected. Not buildable from this directory. |
| `Documents/Codex/2026-06-04/analysiere-diese-repo-und-berlege-ob` | (not Git) | 0 | none detected | 0 B | Registered empty analysis directory. |
| `Documents/K40 Whisperer Mac` | (missing) | 0 | none detected | 0 B | Codex registration points to a path that does not currently exist. |

## Shared tools and effects

- Apple Silicon Homebrew is under `/opt/homebrew`; PlatformIO Core 6.2.1 is under `~/.platformio`; Node 26.12.0, Python 3.14.7 and Git 2.55.0 were observed. Project manifests and lockfiles remain the source of project-specific tool selection.
- `pio pkg outdated` reported newer versions for LovyanGFX, NimBLE-Arduino and LVGL in the main SpoolmanScale project. No project package was changed.
- `brew outdated --quiet` displayed installed packages with updates. During that check Homebrew refreshed itself from 7.0.13 to 7.0.20 and refreshed tap metadata; no other package was intentionally upgraded. This is a side effect of the check and should be considered when running it in a restricted environment.
- The U1-Argus ESP32-C3 build added missing RISC-V compiler/debugger, Arduino framework libraries, ArduinoJson and NeoPixel packages to the shared PlatformIO directory. Its measured logical size rose from 7.0 GiB before that build to 12.3 GiB afterward. No cache or build directory was deleted. `devctl cleanup --dry-run` is the only supported cleanup operation and cannot apply deletions. Its current preview lists four branch-specific `.pio` directories totaling 2.0 GiB logical; this is not a promise of safely reclaimable or physically recoverable space. No physical storage savings were measured or achieved.
- The final Git bundle and current local-source tar archive were independently cloned/extracted to temporary paths and checked; they do not include PlatformIO caches or generated release directories. Keep all other source changes, private branches and existing user data in place.

## Limits

`devctl inventory` includes worktrees and configured Codex paths, but its source-marker scan is bounded to three directory levels and skips hidden/vendor/cache folders. For example, BoxRFID-Touch contains Arduino sketches in nested paths; marker detection therefore does not enumerate every firmware variant. Treat this list as a navigation inventory, not a fully resolved dependency graph.

Project markers are searched at the repository root and up to three directory levels, excluding common generated/vendor directories. A missing marker does not mean a directory contains no code. Disk totals include generated data and should be interpreted as inventory, not cleanup instructions. The inventory includes configured Codex paths, but detailed inspection/validation is bounded and does not imply the agent is authorized to act as maintainer in those repositories. No foreign project was modified. No push, pull request, issue, release, flash or deletion was performed.
