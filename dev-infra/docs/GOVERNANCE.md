# SpoolmanScale governance boundaries

`upstream` identifies the official Nico SpoolmanScale repository. `origin` identifies the user's TinkerBarn fork. Confirm the configured URLs with `git remote -v`; names alone can be changed locally.

- For a contribution intended for upstream, follow `.github/CONTRIBUTING.md` and `AGENTS.md`, target a fresh `dev`, keep one topic per PR, run the prescribed checks, and obtain upstream's requested issue/OK for larger work.
- For the user's fork, private branches and local infrastructure, an explicit task from its maintainer is sufficient authorization. Do not open an upstream issue or publish unless asked.
- This fork exception does not apply to other repositories. Follow their own instructions and preserve pre-existing local changes.
- Private combined firmware is `private/u1-bssid-integration`, based on `upstream/dev` plus Snapmaker U1 and BSSID changes. It is not for publication. The U1-only worktree is `codex/snapmaker-u1`; the BSSID-only worktree is `feature/wifi-bssid-selection` and is clean at `776e92d`. The original stash `f9b34d5d...` remains as an additional recovery copy.
- When preparing an upstream contribution, start from the topic-only branch and inspect `git diff upstream/dev...HEAD`; never submit private README sections, version identifiers or private updater behavior by accident.

The clarification is in both the SpoolmanScale repository's `AGENTS.md` and the global `~/.codex/AGENTS.md`. The global file was written with narrowly escalated access after confirming it was empty. This changes Codex guidance only; it does not change macOS permissions or grant a persistent elevated-access capability. Future behavior is subject to the active Codex surface and host approval policy.

## Branch and firmware record (updated 2026-12-11)

| Purpose | Branch / ref | Commit or state |
|---|---|---|
| Official released base | `upstream/dev` | `ce225fd` (v0.9.2); ancestor of private combined branch |
| BSSID-only | `feature/wifi-bssid-selection` | clean at `776e92d`; feature `0464fc2`, esp-dl build pin `776e92d`; stash `f9b34d5d...` retained |
| U1-only | `codex/snapmaker-u1`, worktree `~/.codex/worktrees/snapmaker-u1/SpoolmanScale` | `f3ef374`, tracks `origin/feature/snapmaker-u1` |
| Private combined | `private/u1-bssid-integration` | `ebaec67`, firmware `v0.9.2-private.1` |
| Qidi work | `codex/qidi-tag-write`, nested worktree | `3ef36e6`, 26 modified/untracked entries, must remain isolated |

The private commits are `8df1527` (U1), `99979ce` (U1 docs), `4087332` (combine BSSID), `d776fbd` (private docs), and `ebaec67` (preserve preferred Wi-Fi selection during fallback recovery). The BSSID changes were restored from the retained stash into a separate worktree, independently reviewed, committed, and mapped to a successful firmware build. The private firmware build is also mapped to `ebaec67`. No remote writes were made.
