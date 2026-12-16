# Current checkpoint — 2026-12-16T18:57:40.303158-05:00

- Latest cycle: **MC-0006 documentation/access**, [request](handoffs/MC-0006-request.md) / [result](handoffs/MC-0006-result.md). Saved GitHub access still works after the website password reset; private API and Git HTTPS reads pass. Root README now explicitly requires a QRZ XML Subscription for full QRZ details/profile-photo lookup. Documentation only, no firmware change or flash. Previous source migration: **MC-0005**, [request](handoffs/MC-0005-request.md) / [result](handoffs/MC-0005-result.md). Implemented and published privately; no hardware/UI acceptance inferred.
- Authoritative local project: `/Users/smurton/GithubProjects/LSAS`; firmware `firmware/LSAS/`. Private GitHub: https://github.com/shanemurton-star/MISSION-CONTROL-Land-Sea-Air-Space . Branch `main` tracks the new origin. The original MissionControl project remains separate.
- Independent initial source commit: `091f202d325ffd195fab379651cd6fc22376f7cd`, stable tag `lsas-standalone-MC-0005`. This follow-up checkpoint changes documentation only. Confirm exact current revision with `git rev-parse HEAD` and `git ls-remote origin refs/heads/main`.
- Source origin: original local baseline `f0a097c1356e57880e27c279dfc1c4a0c4f687b3` plus approved MC-0004 presentation; original branch/tag stay in the old repository. [Source/provenance](../migration/SOURCE_ORIGIN.md), [historical archive paths](../migration/HISTORICAL_PATHS.json).

## Completed and verified

Standalone source/art/tests/config/dependency lock, continuity, root RF-first README, six genuine native host-fixture screenshots and local commit guard are present. GitHub private visibility, main/default branch, source commit, topics and README were checked after pushing. [Remote receipt](verification/MC-0005-remote-publication.json).

A clean standalone firmware build and ten existing ASan/UBSan model groups pass. All 2,326 effective board settings match the original working configuration; `MC_DISPLAY_DIRECT_TRIAL=ON`, `MC_POTA_CONNECTION_PROBE=OFF` are explicit. App 5,668,640 bytes; 622,816 bytes (9.90%) free. [Local checks](verification/MC-0005-local-checks.json).

The build caught legacy includes for Weather/Aircraft artwork. Copied 32 exact payloads into `main/assets/dashboard/` and changed include prefixes in two source files only; the other 1,165 original source/test/art files are byte-identical. No feature, rendering, geometry, request schedule, provider or saved-data changes. No flash, serial or live-source testing.

## Existing implementation / remaining limits

Signal Reach and APRS state is documented in [module records](modules/SIGNAL_REACH.md) and [APRS](modules/APRS.md). Native [capture gallery](screenshots/index.html) and the six root README pictures are host fixtures, not current live data or LCD photos. Latest physical acceptance for the recovered correction remains unknown. Known Signal Reach rate-limited/no-snapshot footer may claim “Saved data retained” despite no saved data; not fixed in migration. Settings compact/Advanced and saved-network priority remain proposals, not implemented here.

Private credentials, personal databases and ignored original build/release/SD packs remain local in the original project or on the SD card; they are not pushed. Source masters/licenses remain versioned, but Git is not a complete SD-image backup. Registry-only dependency restore and hardware behavior were not newly tested. Old archive links map to the original repository and may not resolve in a fresh clone.

**Next:** open the standalone `/Users/smurton/GithubProjects/LSAS` project for further work. Reserve **MC-0007** for a new task; commit/push/flash authorization for MC-0005 does not automatically authorize later actions.
