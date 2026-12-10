# Local development infrastructure

This repository-local manager works on the current Mac. Toolchain selection remains owned by each project's manifests and lockfiles. The manager does not install or upgrade packages, publish code, or flash devices.

See the [independent re-audit and current traceability matrix](docs/AUDIT-REPORT-2026-12-11.md) and its [pre-remediation baseline](docs/AUDIT-BASELINE-2026-12-10.md). The work is not marked complete.

## Commands

Run from this repository:

```sh
dev-infra/bin/devctl status
dev-infra/bin/devctl doctor
dev-infra/bin/devctl inventory
dev-infra/bin/devctl inventory --json
dev-infra/bin/devctl project inspect ~/Documents/GitHub/layerling
dev-infra/bin/devctl project init /path/to/new-project
dev-infra/bin/devctl update-check
dev-infra/bin/devctl validate .
dev-infra/bin/devctl disk-usage
dev-infra/bin/devctl cleanup --dry-run
dev-infra/bin/devctl bootstrap
```

`project init` and `project inspect` are intentionally read-only inventory reports; they do not initialize or change a project. `bootstrap` is a prerequisite check only and installs nothing. `validate` currently supports this PlatformIO firmware repository and Node projects with `typecheck` and/or `test` scripts. Other projects require their own documented commands.

`cleanup` is dry-run only. It lists `.pio`, `.build`, `node_modules/.cache` and `.next/cache` directories in SpoolmanScale worktrees. Deletion is deliberately disabled because `.pio` may contain branch-specific dependency state and the last build artifacts. The command reports logical bytes and does not claim that the same physical APFS space can be freed.

## Updates

`update-check` queries installed Homebrew packages with `brew outdated --quiet` and PlatformIO project packages with `pio pkg outdated`. It does not upgrade project dependencies or installed packages. Homebrew or PlatformIO may refresh local metadata while checking; review any such tool behavior before running in a restricted environment. There is no blanket update command or automatic rollback workflow. Make any update separately, preserve the old toolchain, and validate every affected project before adopting it.

No unattended update or cleanup schedule is configured.

## Backup and recovery

The current inventory is at [PROJECT-INVENTORY.md](docs/PROJECT-INVENTORY.md), with machine-readable rows in `inventory/projects-2026-12-10.json`. A Git bundle is stored under `dev-infra/backups/` and is git-ignored. The final bundle was verified, mirror-cloned and checked with `git fsck --full`; a compact source snapshot (excluding Git metadata, build caches and the backup folder) was extracted to a separate temporary directory and spot-checked, with its SHA-256 recorded beside the archive. Firmware `v0.9.2-private.1` images and release files are separately copied under `dev-infra/backups/firmware-v0.9.2-private.1/`. These are point-in-time safety copies.

The infrastructure scripts and notes are versioned with SpoolmanScale. To reproduce the inventory on a new Mac, install only the tools required by a target project, install PlatformIO where needed, clone the repositories, and follow each project's pinned configuration. This manager has no third-party dependencies. Running it with Python may create a local `__pycache__`; it is ignored by Git.

## Current decisions and limits

- Use Homebrew for general macOS command-line tools, PlatformIO's own package manager for ESP32 toolchains, and project lockfiles for Node/Python dependencies. Do not add a competing version manager until a real incompatible project requirement appears.
- Keep `~/.platformio`, Homebrew, npm and uv caches shared. Current size alone is not a reason to clear reproducible downloads.
- Keep builds local to each worktree so builds cannot contaminate another branch.
- See [governance notes](docs/GOVERNANCE.md) for fork versus upstream rules.
- Global `~/.codex/AGENTS.md` now contains the user's fork-governance, narrow-permission, and shared-tool guidance. It was written with a narrowly escalated operation; it does not change macOS permissions or grant permanent elevation. The active session received this guidance. Codex CLI documents global instructions under `~/.codex`, but behavior in every future Codex surface has not been independently re-tested.
- `devctl` is read-only. `bootstrap` and `project init` are checks/reports only, not provisioning. Cleanup only previews and cannot delete. Update checks have been exercised for Homebrew and PlatformIO, but are not a controlled update workflow. Project validation is limited to SpoolmanScale and Node projects with `typecheck`/`test` scripts; foreign projects were not all built. No automatic update rollback, persistent update log, or broad language-specific validation exists.
