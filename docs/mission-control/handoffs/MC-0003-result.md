# MC-0003 — tracked LSAS baseline and future updates

- Request: [exact instruction and scope](MC-0003-request.md). Owner: user. Checkpoint: 2026-12-16T18:00:30.255818-05:00.
- Status: implemented awaiting owner review; baseline commit/tag created after the checks described below. No UI acceptance inferred.
- Starting revision: `main` / `d5a8aa621447ba20d6198de62698b60b1e56783b`, with LSAS, root AGENTS and continuity docs untracked and no tracked/staged changes.
- Ending revision: the local baseline commit identified immutably by `refs/tags/lsas-baseline-MC-0003^{commit}` on `codex/lsas-tracked-baseline`. Resolve its full hash with `git rev-parse lsas-baseline-MC-0003^{commit}`; a self-containing commit cannot embed its own hash. Exact commit receipt is also retained locally under `firmware/LSAS/build/tracked-baseline-MC-0003/commit-receipt.json`.
- Original `main` revision and `origin` URL remain unchanged. No nested repository, separate GitHub repository, push, release, flash or device access.

## Outcome and preserved scope

The first baseline tracks the active firmware, all 1,167 pre-existing main/component/test source and artwork files, dependency lock, working board defaults, source artwork/font licenses, synthetic fixtures, concepts and continuity records. All 1,167 preserved source/artwork/test files remain byte-identical. See [manifest](../verification/MC-0003-source-preservation-manifest.json) and [verification](../verification/MC-0003-verification.json). The original legacy tracked application remains intact.

Updated application `.gitignore` to exclude generated builds, downloaded components, SDK/editor state, credentials, real ADIF/database records, private device logs and the historical `STABILITY_BASELINE.md` log notebook; nothing deleted locally. Added exceptions for the synthetic ADIF/two binary fixtures. Removed the dependency-lock exclusion. Added `.gitattributes`, a versioned board-configuration snapshot, a build-only helper and an offline check wrapper that avoids overwriting historic evidence. Current README and [development guide](../../../firmware/LSAS/docs/DEVELOPMENT.md) replace obsolete bring-up instructions as the active entry point.

A versioned local pre-commit hook invokes a staged-content guard for private/generated paths, oversized files and obvious credential/key/token patterns. Enabled through repository-local `core.hooksPath=firmware/LSAS/.githooks`. No global configuration changed. Guard self-tests pass; all staged content inspected without printing credential values. This bounded guard is not a comprehensive security or license audit. Local hooks need enabling again in another checkout.

## Important cache correction

During this cycle the primary build cache showed `MC_DISPLAY_DIRECT_TRIAL=OFF`, while the preserved pre-rename cache had ON. The MC-0002 reconfigure had lost that cache-only flag; its report's implication that the build retained the display setting was incorrect. That image was never flashed. No production source fix is needed: `tools/build_firmware.sh` now explicitly passes `MC_DISPLAY_DIRECT_TRIAL=ON` and `MC_POTA_CONNECTION_PROBE=OFF`. Both fresh and working verification builds contain those flags. MC-0002's report is preserved as history; this finding supersedes that particular configuration claim.

The minimal-default export alone omitted settings inheriting historical defaults. The committed `sdkconfig.defaults.panel` therefore snapshots the complete working board configuration (no credentials found), while generated `sdkconfig` remains local. Fresh and working configurations match **all 2,326 symbols**, with zero differences. No source, SDK-setting semantics, provider request rates, UI or runtime behavior was redesigned.

## Commands and evidence

From `firmware/LSAS`:

- `python3 tools/check_staged.py --self-test`: PASS. Python compile checks and `sh -n` for the helpers/hook: PASS.
- `python3 tools/check_offline.py`: PASS, ten existing ASan/UBSan model groups; fresh timestamped `build/offline-checks/` output. No serial/network.
- Staged-index export via `git checkout-index --all --prefix=/private/tmp/lsas-source-MC-0003-dsechdo3/`; **no old build or SDK configuration copied**. Installed `managed_components` was copied as an offline dependency cache. Fresh registry-only dependency retrieval was not tested and no dependency installation/update was requested.
- In that exported application's directory and the working application: activate installed ESP-IDF 6.1 (`fff9895c82d744c7237be8847347bdd1b07c6643`) then `./tools/build_firmware.sh`: **both full firmware builds PASS**. Local environment: `ESP_IDF_VERSION=6.1`, `DEVELOPER_DIR=/Library/Developer/CommandLineTools`, `IDF_PYTHON_CHECK_CONSTRAINTS=no`, `IDF_PYTHON_ENV_PATH=/Users/smurton/.espressif/tools/python/v6.1/venv`, source `/Users/smurton/.espressif/v6.1/esp-idf/export.sh`.
- Both apps: **5,668,640 bytes**, **622,816 bytes / 9.90% free** in each 6-MiB app slot. Binary hashes differ across exports/build paths/metadata; no byte-reproducible image claim. Existing unused-code/Kconfig notifications remain.
- `python3 tools/check_staged.py`: PASS over the staged baseline; known fake SRP test password is explicitly test-only. Generated/private exclusion assertions, complete source tracking and preservation checks PASS. Final hook reruns the guard against the actual commit contents.
- `git diff --cached --check`: existing first-import files produce whitespace warnings (historical Markdown trailing spaces, imported vendor/source formatting and EOFs). Preserved rather than mass-reformatted; full output at `build/tracked-baseline-MC-0003/whitespace-check.log`. Newly authored setup files are checked separately. This is not reported as a clean whole-tree whitespace result.

Local detailed logs/receipts: `firmware/LSAS/build/tracked-baseline-MC-0003/` (`clean-build.log`, `working-build.log`, `fresh-config-comparison.json`, `tracking-preservation.json`, staged audits, guard and source manifests). [Compact durable verification](../verification/MC-0003-verification.json).

## Screenshots, limits and next

No rendering/controller changes, so no new UI captures. Existing genuine native 1024x600 host-fixture [gallery](../screenshots/index.html) remains tracked with provenance. No hardware/live-source/long-run tests are claimed.

Git does not back up ignored SD histories, account state or installed/generated map/art packs. Source masters are tracked, but some historical asset-pack inputs remain in local build archives/external handoff directories. Keep SD/build archives backed up separately; this baseline is not a complete self-contained SD release bundle. Public redistribution rights for all historical artwork are not established. Nothing has been published.

Next: with the local tracked baseline in place, prepare the independent LSAS repository when authorized, carrying continuity/assets and updating paths deliberately; keep the original MissionControl remote/history separate. MC-0004 is next unused. No automatic push or flash.
