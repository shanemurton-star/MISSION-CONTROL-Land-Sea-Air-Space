# Standalone source origin — MC-0005

This repository separates **MISSION CONTROL - Land Sea Air Space** from the original
MissionControl project. It starts new Git history and does not import the original
legacy application's history, credentials, databases or device/build archives.

- Original local repository: `/Users/smurton/GithubProjects/MissionControl`
- Original remote: `https://github.com/shanemurton-star/MissionControl.git`
- Local source baseline: `f0a097c1356e57880e27c279dfc1c4a0c4f687b3`
- Original branch/tag: `codex/lsas-tracked-baseline` / `lsas-baseline-MC-0003`
- Included owner-approved follow-up: MC-0004 presentation, screenshot bundle and
  continuity records, plus the exact MC-0005 migration request.
- New local project root: `/Users/smurton/GithubProjects/LSAS`
- Firmware path retained: `firmware/LSAS/`
- New private remote: `https://github.com/shanemurton-star/MISSION-CONTROL-Land-Sea-Air-Space.git`

Existing production code, tests, artwork, font licenses, map source geometry,
dependency lock and board defaults are preserved. Continuity requests/results and
verification records from MC-0001 through MC-0004 retain original historical paths,
Git hashes and capture provenance. Their references to legacy code/history or old
branch identity describe the original repository, not this new one.

## Local archives and SD assets

The original application's ignored `build/`, backend account/database files and
other private local state stay preserved in the original repository folder.
They are not uploaded to the new private repository. In particular, some generated
SD map/art packs and historical release inputs live under
`/Users/smurton/GithubProjects/MissionControl/firmware/LSAS/build/`.
A source checkout does not replace an SD-card or local archive backup.

Current source masters are versioned. Known local pack retrieval/generation notes
remain in `firmware/LSAS/docs/SHARP_SD_MAPS.md`; a fresh installation still needs the
appropriate SD pack. Previously recorded ignored-build links may not resolve in a
fresh clone. Use the original archive location for those artifacts rather than
inventing a replacement or treating a missing archive as a firmware defect.

The migration does not grant a new blanket license to third-party or historical
artwork/map data. Keep per-source licenses and attribution, including Roboto/OFL,
SGP4's existing license and OpenStreetMap attribution. No public release is made.

## Recovery and future updates

Read root AGENTS and `docs/mission-control/CURRENT_STATE.md`. Build through
`firmware/LSAS/tools/build_firmware.sh`; preserve the explicit display/probe flags.
Enable the local staged-content guard in another checkout with:

```sh
git config --local core.hooksPath firmware/LSAS/.githooks
```

Use a `codex/` branch for changes. Keep provider credentials in device settings or
ignored local files, and private SD histories outside Git. Do not flash simply
because a source commit or repository push succeeds.

## Shared illustration dependency extracted

The first standalone build exposed hourly Weather and aircraft illustration arrays
included from the old application's `firmware/src/ui/`. All 32 required include
assets are copied byte-for-byte into `firmware/LSAS/main/assets/dashboard/`.
Only include paths in `weather_icons.c` and `aircraft_art.c` change; the payloads,
classifiers and rendering logic are identical. This removes the hidden dependency
on legacy firmware without copying that application. The original files remain
untouched in the original repository.
