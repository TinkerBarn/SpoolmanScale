# Independent audit baseline - 2026-12-10

## Scope and method

Audit performed on the user's local Apple Silicon Mac, macOS 27.3 (`arm64`). The original conversation's first uploaded file was not preserved in the thread history. Requirements were reconstructed from the supplied detailed clarification (sections 1-16) and extended assignment (sections 17-34), repository instructions, current files and Git state. This is a section-level traceability baseline; a section containing multiple subrequirements is marked partial unless all are evidenced. No claim is made that absent historical requirements were reconstructed.

Independent read-only review was performed by a separate audit agent on current files and Git state. It identified a broken host-test runner, incomplete worktree scope, cleanup scope broader than SpoolmanScale, incomplete project discovery, nonfunctional update/bootstrap semantics, and absence of an independent BSSID branch. The findings were used to correct the command runner and restrict cleanup to SpoolmanScale worktrees. This file records the baseline before further corrective work.

Status definitions: PASS, PARTIAL, FAIL, UNVERIFIED, BLOCKED, N/A. A documentation statement alone is not proof of implementation.

## Summary before corrective work

Baseline matrix count: 42 separately identified rows, 2 PASS, 24 PARTIAL, 9 FAIL, 4 UNVERIFIED, 3 BLOCKED, 0 N/A. Under the strict formula (PASS / all applicable rows), the recalculated baseline is **4.8%**. The first version of this summary had inconsistent counts; these are now recalculated directly from the matrix. This is the pre-remediation snapshot and must not be used as the final result.

## Traceability matrix

| ID | Requirement | Expected result | Baseline state and evidence | Status | Open action |
|---|---|---|---|---|---|
| REPO-001 | Preserve upstream contribution requirements while defining fork governance | AGENTS distinguishes upstream and owner fork | Root `AGENTS.md` contains new scope section; upstream `.github/CONTRIBUTING.md` intact | PARTIAL | Ensure Codex actually loads it globally; verify PR diff exclusion |
| REPO-002 | Inventory SpoolmanScale refs, remotes, history, stashes, worktrees | Reproducible complete state map | `git branch -avv`, `git stash list`, `git worktree list`; Qidi dirty worktree retained | PARTIAL | Record full matrix and all refs/tags/status |
| REPO-003 | Safeguard local state before cleanup | Recoverable bundle, source snapshot and firmware images | Git bundle 82 MiB and local archive in `/private/tmp`; firmware copies 34 MiB | PARTIAL | Verify restore into temporary location; document archive integrity |
| BRANCH-001 | Independent BSSID feature branch | BSSID-only commits, docs and build | Branch `feature/wifi-bssid-selection` remains at base 5cd0224; implementation only in stash `f9b34d5d...` | FAIL | Recover stash to a new topic branch without losing snapshot; build |
| BRANCH-002 | Independent U1 feature branch | U1-only branch, docs and build | `codex/snapmaker-u1` at f3ef374; separate worktree, clean | PARTIAL | Rebuild this branch and verify docs against source |
| BRANCH-003 | Private combined integration | Private branch on upstream base with both changes | `private/u1-bssid-integration` at d776fbd, ancestor upstream/dev ce225fd; private docs/version | PARTIAL | Run final build and verify BSSID/U1 behavior; ensure artifact maps to current commit |
| BRANCH-004 | Prevent accidental publication/private branch leak | Technical plus documented separation | Branch name/docs private; no push observed | PARTIAL | Check GitHub/publish hooks and diff scope; no actual technical publish guard proven |
| BSSID-001 | Functional BSSID selection and fallback | Implemented behavior and tests | Source includes rules/manager/web; `test_wifi_bssid_rules.py` passed earlier | PARTIAL | Review implementation independently and build BSSID-only branch |
| U1-001 | U1/Moonraker/Spoolman assignment | Verified feature behavior | U1 implementation/docs exist in commits 8df1527/99979ce; previous host/firmware validation claims in changelog | PARTIAL | Independent source/caller review and branch build; hardware remains untested |
| PRIVATE-001 | Versioned private firmware and updater behavior | Private semver/build outputs and no silent updater crossover | v0.9.2-private.1; copy_release guards manifest; check.sh accepts suffix | PARTIAL | Verify generated output freshly and commit/artifact association |
| DOC-001 | BSSID, U1 and private operational documentation | Complete and source-accurate docs | README sections, README-U1.md and README_PRIVATE.md exist | PARTIAL | Independent source-to-doc review |
| TEST-001 | Source quality and host tests | House checks/tests green | `scripts/check.sh` and host suite previously passed; current user-requested build later succeeded with escalated access | PARTIAL | Re-run final after devctl changes; record exact output/commit |
| INFRA-001 | Full local project inventory | All relevant repos and Codex projects | Six GitHub repos inventoried; Codex config shows extra K40, Resinator3D, Docotolib Bot and dated project not inspected | PARTIAL | Targeted inspect these relevant project paths, no unrelated scans |
| INFRA-002 | Central manager with working status/doctor/inventory | Commands detect real workstation state | `devctl` implemented and run; inventory initially missed worktree and submodule repos | PARTIAL | Correct repo-root/worktree logic and test exit/error behavior |
| INFRA-003 | Bootstrap missing prerequisites | Actually prepare environment or clearly support it | `bootstrap` only calls doctor, installs nothing | FAIL | Rename to bootstrap-check or implement safe manifest-driven provisioning |
| INFRA-004 | Project inspect/init | Recognize requirements and prepare project | `inspect` and `init` both report JSON; init changes nothing | PARTIAL | Explicitly label inspect-only or add tested non-mutating setup output |
| INFRA-005 | Validate relevant projects | Run appropriate tests/builds | Initial validate absent; now basic profiles added but not yet verified | FAIL | Test profile detection and run appropriate validations |
| UPDATE-001 | Check available tool updates and affected projects | Real update discovery with project impact | `update-check` only prints versions and says no check performed | FAIL | Implement actual read-only checks or record explicit blocked capability |
| UPDATE-002 | Controlled updates with rollback/log/validation | Pin-aware, reversible updates | No update implementation; documentation cautions only | FAIL | Implement no blanket updates; add concrete supported update workflows |
| TOOLCHAIN-001 | Central reuse with project version pins | Shared managed tools/caches; project pins respected | Homebrew, PlatformIO, npm observed; PIO platform URL and package pins; no second version manager | PARTIAL | Broader project requirements/version compatibility inventory |
| TOOLCHAIN-002 | Detect duplicates and preserve needed parallel versions | Evidence-based safe cleanup | No duplicate proven or removed | UNVERIFIED | Map package versions to all project demands |
| STORAGE-001 | Measure before/after and optimize safely | Actual physical savings reported | Current logical measurements; no deletion, no baseline before work; APFS physical delta not measured | FAIL | No safe deletion candidates yet; capture physical measure if cleanup approved |
| STORAGE-002 | Safe cleanup preview and cleanup | Dry-run plus path-scoped confirmed execution | Dry run reports 4.1 GiB across several repos; initial code could delete other project builds | PARTIAL | Restrict to owner repo, validate target paths, don't delete recovery artifacts |
| CODEX-001 | Global Codex guidance/skills | Loaded guidance in new sessions | `~/.codex/AGENTS.md` empty and direct write denied; repo-level AGENTS changed | BLOCKED | Ask exact escalation for global file; verify new session load behavior |
| CODEX-002 | Avoid redundant install and honor project pins | Durable startup instructions | Repo-local note exists; global effect unverified | UNVERIFIED | Verify supported mechanism and effective loading |
| BACKUP-001 | Reproducible configs and restore | Working restore path; no secrets | Git bundle/archive/firmware copy created, not restore-tested | PARTIAL | Test bundle clone and archive manifest/checksums |
| SECURITY-001 | No secrets in manifests/backups and no unrelated mutations | Sensitive paths excluded; changes scoped | No known credential content intentionally added; no secrets scan performed | UNVERIFIED | Inspect only newly authored files for token/key patterns; preserve private config |
| GOVERNANCE-001 | Upstream vs own fork vs foreign repos | Correct rules durable and scoped | Repo AGENTS and GOVERNANCE doc clarify fork; foreign repos remain unchanged | PARTIAL | Global load/effect remains blocked; ensure other repos' local rules read before testing |
| BUILD-001 | BSSID-only build | Successful PIO build, binaries mapped to commit | No independent branch exists; no build | FAIL | Restore branch then build |
| BUILD-002 | U1-only build | Successful PIO build mapped to commit | Prior result reported in private changelog, no independent re-run | UNVERIFIED | Build U1 worktree |
| BUILD-003 | Private combined build | Current source compiles and artifacts map to HEAD | A subsequent elevated attempt succeeded at flash 4,100,007/6,291,456 and RAM 132,896/327,680; outputs timestamp remained earlier in listing | PARTIAL | Confirm fresh ELF/bin timestamp/hash and HEAD metadata |
| HARDWARE-001 | No flash; hardware behavior acknowledged | Physical operation tests when hardware available | No flash; physical U1, roaming, NFC runtime unverified | BLOCKED | Hardware tests remain owner/device dependent |
| STORAGE-003 | Preserve old firmware versions/recovery | Known-good artifacts retained with commits | Versioned release and duplicate backup exist, commit relation documented | PARTIAL | Checksum/restore mapping; avoid redundant backup inflation |
| GOVERNANCE-002 | No push, PR, issue, publishing | Local-only changes | Commands/history show no publication action | PASS | Continue local-only |
| INFRA-006 | Test future project onboarding | Temp representative projects succeed | No fixture tests performed; init is read-only | FAIL | Add temp fixtures for package markers and validate, clean temp dirs |
| INFRA-007 | Interactivity/noninteractive/path/permissions | Predictable output and useful exit codes | Status/doctor/cleanup dry run run interactively; limited error behavior | PARTIAL | Test missing path, missing tool simulation and cleanup rejection |
| UPDATE-003 | Update log and restore on failure | Auditable changes and recovery | No actual updates run; no logs | FAIL | Add log only if actual targeted updates supported |
| DOC-002 | Exact commands, paths and maintenance guide | User can operate real tools | `dev-infra/README.md` documents commands but several overstated manager capabilities | PARTIAL | Correct claims and map blocked functions |
| DOC-003 | Full inventory with sizes, versions, issues | Per-project technical record | Initial inventory lists six GitHub repos and basic framework markers | PARTIAL | Include additional Codex projects and worktrees; fuller project versions/status |
| PRIVACY-001 | No remote publishing | No remote mutation | No push/PR performed; local commits unchanged by this audit | PASS | Continue to avoid remotes |
| HIST-001 | Recover original initial chat request | All initial details available | Referenced prior chat has only an attachment stub; later clarification reconstructs major requirements, not exact original text | BLOCKED | Keep explicit historical limitation |
| AUDIT-001 | Independent audit and re-audit | Separate reviewer validates findings/fixes | Independent agent performed read-only audit; no post-fix re-audit yet | PARTIAL | Re-audit changed manager and documents |

## Baseline critical issues

1. No standalone BSSID feature implementation branch exists; its source state is in a stash. Therefore the original three-way branch definition is not met.
2. No actual storage cleanup or net savings were achieved. A broad cleanup preview previously included other repositories and would have been unsafe to apply as written.
3. `update-check`, `bootstrap`, and `project init` initially described capabilities that were not implemented. Later work added read-only Homebrew/PlatformIO checks; bootstrap and project init remain checks/reports only.
4. Project discovery was incomplete: Codex config includes projects outside `~/Documents/GitHub`; the first scanner omitted the separate Codex U1 worktree.
5. Global Codex instructions could not be written under current sandbox/macOS controls; repo-local instructions do not prove global future-session behavior.
6. Original initial user attachment is unavailable in conversation history, so exact requirements cannot be certified complete.

## Baseline cleanup policy

No deletion has been performed. The large `.build` directories in BoxRFID-Touch and U1-Argus-Remote-RFID are outside SpoolmanScale and are not assumed disposable. SpoolmanScale `.pio` caches contain currently useful build/dependency state; registered U1 branch artifacts provide validation value. Preserve all until an explicit, per-path review is complete.
