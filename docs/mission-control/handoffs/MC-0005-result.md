# MC-0005 — independent private repository migration

- [Exact request](MC-0005-request.md); owner: user. Checkpoint: 2026-12-16T18:39:10.103914-05:00.
- Status: **implemented and published privately; owner hardware review remains separate**. No physical UI acceptance inferred.
- Source: original `codex/lsas-tracked-baseline` / `f0a097c1356e57880e27c279dfc1c4a0c4f687b3`, with approved MC-0004 presentation. New local repository `/Users/smurton/GithubProjects/LSAS`, independent `main` history, initial source commit `091f202d325ffd195fab379651cd6fc22376f7cd` / tag `lsas-standalone-MC-0005`; original main/origin, source and private/generated files preserved.

## Local migration complete

Copied active firmware source, artwork, tests, dependency/config pins, continuity history and six native host-fixture screenshots. Promoted the approved RF-first README to the new root, adjusted links and build/development instructions, retained the `firmware/LSAS/` layout, source-origin notes, local commit guard and safe exclusions. No legacy application or original Git history copied. Original per-source licenses preserved; no blanket license added. [Source origin](../../migration/SOURCE_ORIGIN.md), [root README](../../../README.md).

A clean standalone build found hourly Weather and aircraft includes into the original application's `firmware/src/ui/`. Copied all 32 referenced assets byte-for-byte into `main/assets/dashboard/`, changing only include prefixes in `weather_icons.c` and `aircraft_art.c`. All other 1,165 original source/component/test/art files remain byte-identical; the two changed files are identical after reversing the include-prefix relocation. No classifiers, graphics payloads, layouts or runtime behavior redesigned. The original repository's copies were not changed.

## Verification

[Local checks](../verification/MC-0005-local-checks.json): firmware build PASS from a new build/SDK configuration with the existing installed dependency cache; all 2,326 board symbols match, explicit display ON / POTA probe OFF; ten existing ASan/UBSan offline groups PASS; staged-content guard/self-test PASS. Initial missing-shared-asset failure and final successful log both retained. No registry-only dependency install, firmware flash, serial access, live-provider or hardware test.

Commands: activate installed ESP-IDF 6.1 then `./tools/build_firmware.sh` from `firmware/LSAS`; `python3 tools/check_offline.py`; `python3 tools/check_staged.py --self-test` and staged audit. Existing unused-code/Kconfig notices remain. Whole-tree first-import whitespace warnings are historical, preserved rather than mass reformatted.

Detailed receipts/build logs are local in `firmware/LSAS/build/standalone-migration-MC-0005/`. App byte count/hash/headroom and actual limits are in the durable local-check JSON. No byte-identical firmware image claim across repository paths/build metadata.

## Screenshots / archives

No UI or artwork redesign and no new capture. Approved six actual native 1024x600 host-fixture images appear in the root README; [provenance](../../../firmware/LSAS/docs/repository/screenshot-provenance.json). They are not live reports or LCD photographs. The original ignored build/private files and SD histories remain outside the new GitHub source tree. Historical build-only links are mapped in [historical paths](../../migration/HISTORICAL_PATHS.json), with original local archives preserved separately.

## Verified remote publication

Created **[MISSION-CONTROL-Land-Sea-Air-Space](https://github.com/shanemurton-star/MISSION-CONTROL-Land-Sea-Air-Space)** under `shanemurton-star` with `private=true`; saved the approved About description and twelve topics. Configured only the new repository's origin and pushed independent `main` plus `lsas-standalone-MC-0005`. GitHub API confirms private visibility, default branch main, exact published source commit `091f202d325ffd195fab379651cd6fc22376f7cd`, and README HTTP 200. [Publication receipt](../verification/MC-0005-remote-publication.json).

This final documentation checkpoint records those verified facts; it is committed and pushed as a follow-up without changing firmware source. The final branch SHA is recorded by the local completion receipt and can be checked with `git rev-parse HEAD` / `git ls-remote origin refs/heads/main`. No GitHub release or firmware flash.

## Continuity / next

New root AGENTS, README, context, source-origin mapping, current checkpoint, handoff index, decisions and asset index identify this repository as authoritative for future LSAS work. Exact historic requests/results remain preserved; source/build identities from the original repository are labeled historical. Original source/main/origin and local private/build archives remain preserved; original continuity receives a forwarding checkpoint only.

One next action: open `/Users/smurton/GithubProjects/LSAS` for future work. Use a `codex/` branch and the existing guarded build/update workflow. SD histories/generated packs are separate local backups, not GitHub source. Next unused ID MC-0006.
