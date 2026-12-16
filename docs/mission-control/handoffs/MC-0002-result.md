# MC-0002 — LSAS directory rename result

- Status: **implemented awaiting owner review**; completed 2026-12-16T12:02:22.442707-05:00. [Exact request](MC-0002-request.md).
- Starting/ending branch and HEAD: `main` / `d5a8aa621447ba20d6198de62698b60b1e56783b`. Tracked diff unchanged (none); root AGENTS, continuity docs and active firmware remain untracked. No commit, push, flash or device access.

## Outcome

Renamed `/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker` to `/Users/smurton/GithubProjects/MissionControl/firmware/LSAS` on the same drive. No old-path duplicate or compatibility symlink. Application CMake project remains `MissionControl`. All 43,285 inventoried original file paths remain present under the new prefix; active generated build outputs were regenerated normally. The 1,222-file source/test/config/artwork preservation baseline is byte-identical after the build. Existing saved files and archived packages remain in the moved directory.

Updated `.vscode/settings.json`, root AGENTS and active continuity links/instructions. Repaired primary and bootloader CMake caches, generated CMake system metadata and toolchain flag paths, then regenerated the primary build. Originals of manually repaired generated/editor files are preserved under `build/directory-rename-MC-0002/`. No application C/H, feature, UI, source setting, asset, SDK configuration, dependency lock or partition changes.

Historical request/result/verification records and archived builds retain original absolute path strings as evidence. Three archived fault-fixture symlinks in `build/reach-contact-editorial/` still have the old absolute targets; these historical fault fixtures are not the active firmware build. Historical host-build caches should be configured into a new MC-specific output directory when next needed; do not run or rewrite archived evidence blindly. Current default build, compile commands, project description and editor configuration contain the new path only.

## Verification

- ESP-IDF 6.1 `idf.py reconfigure` and full firmware `idf.py build`: **PASS** from `firmware/LSAS`. Recompiled 2,236 build steps. Existing unused-code warnings and Kconfig default notifications remain; no warning cleanup attempted.
- Command environment: `ESP_IDF_VERSION=6.1 DEVELOPER_DIR=/Library/Developer/CommandLineTools IDF_PYTHON_CHECK_CONSTRAINTS=no IDF_PYTHON_ENV_PATH=/Users/smurton/.espressif/tools/python/v6.1/venv`; source `/Users/smurton/.espressif/v6.1/esp-idf/export.sh` before the commands.
- Initial reconfigure attempts failed on remaining generated CMake-system/toolchain absolute paths. Those were repaired with originals saved; final reconfigure and build passed. All attempt logs remain in `firmware/LSAS/build/directory-rename-MC-0002/` (`reconfigure.log`, `reconfigure-final.log`, `reconfigure-verified.log`, `build.log`).
- [Preservation](../verification/MC-0002-source-preservation.json), [move inventory verification](../verification/MC-0002-move-verification.json), [canonical path checks](../verification/MC-0002-final-checks.json), [new binary identity](../verification/MC-0002-build-verification.json).
- New binary **5,668,608 bytes**; **622,848 bytes / 9.90% free** in the 6-MiB app partition. SHA-256 `f1969ef76d2ea116c29c0028e50bf3a0c80c60fb5aefe3c4a119672362c53e7f`. Rebuilt artifacts differ from the previously flashed package after relocation/rebuild; do not claim binary identity. Prior flash package is preserved unchanged; this new build is not flashed.
- No UI screenshots or repeated runtime suites: there are no rendering/controller changes. MC-0001's native screenshot gallery and test results remain available as prior evidence, not newly rerun tests. No new physical touch, SD-card or live-source verification.

## Continuity / next

Active documentation, module links, design/reference indexes, project context, decisions, current checkpoint and portable recovery export now resolve to LSAS. Immutable earlier evidence retains historic paths, with a relocation note in the current README and export.

Next: open `firmware/LSAS` for future work. The active application is still untracked; a versioned source backup remains advisable but requires separate approval. No automatic commit/push. MC-0003 is the next unused ID.
