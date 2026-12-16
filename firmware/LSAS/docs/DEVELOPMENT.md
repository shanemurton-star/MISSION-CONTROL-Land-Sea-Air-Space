# LSAS development and source control

This is the independent **MISSION CONTROL - Land Sea Air Space** repository.
Active firmware remains in `firmware/LSAS/` so existing build/test paths remain
stable. The original repository and its local LSAS baseline are preserved
separately; this project starts fresh Git history on `main`. Its private remote is
`https://github.com/shanemurton-star/MISSION-CONTROL-Land-Sea-Air-Space.git`.
See root `docs/migration/SOURCE_ORIGIN.md` for baseline/provenance and local archive
locations. No firmware flash is part of repository migration.

## Open and build

Open `firmware/LSAS` for firmware work; run Git commands from either this directory
or the repository root. Read root `AGENTS.md` and `docs/mission-control/CURRENT_STATE.md`
before editing; reserve an MC request ID and preserve unrelated work.

Use the installed **ESP-IDF 6.1** toolchain. The verified local installation was
at ESP-IDF commit `fff9895c82d744c7237be8847347bdd1b07c6643`, with GCC
`esp-15.2.0_20251204`. Neither ESP-IDF nor downloaded component source is vendored.
Restore managed dependencies using `dependencies.lock` and `main/idf_component.yml`.
The lock pins versions and component content hashes; registry access is needed if
the installed dependency cache is unavailable. Do not update dependencies merely
to make a build pass.

```sh
cd firmware/LSAS
# Source the export.sh belonging to your installed ESP-IDF 6.1.
./tools/build_firmware.sh
```

The helper builds only. `sdkconfig.defaults.panel` snapshots the working hardware
configuration; `sdkconfig.defaults` remains the documented base. Generated local
`sdkconfig` stays ignored. `MC_DISPLAY_DIRECT_TRIAL=ON` and
`MC_POTA_CONNECTION_PROBE=OFF` are explicit build settings, no longer dependent on
an old cache. Do not bypass the helper for a new/reconfigured build without
passing those same flags. The directory-rename build had reset the display flag
to OFF in its cache; MC-0003 corrects the reproducible build command before any
subsequent flash. The prior image was not flashed.

For an isolated build without replacing the working SDK configuration:

```sh
LSAS_BUILD_DIR=build/isolated \
LSAS_SDKCONFIG=build/isolated/sdkconfig \
  ./tools/build_firmware.sh
```

Do not run `idf.py set-target` on a working checkout. This hardware is the pre-v3
P4, 32-MB flash/PSRAM model; production-v3 boards require a separately verified
configuration. Full firmware builds do not verify touch, screen appearance, SD
contents, live providers or long-duration stability.

## Source, assets and private records

Versioned: C/C++ source and generated font/artwork C arrays needed to build, local
components, partition table, configuration defaults, dependency lock, tools,
synthetic test fixtures, font licenses, artwork/map masters and continuity
documents/native fixture screenshots. Some original OSM geometry files are large
(largest about 23 MB); they are useful source inputs and remain regular Git files.
No individual source asset requires Git LFS under GitHub's 100-MiB limit.

Ignored and preserved locally: `build/`, `managed_components/`, local SDK/editor
settings, `.env`, virtual environments, personal ADIF/logbook databases, account
sessions, private device logs and the historical `STABILITY_BASELINE.md` notebook.
`test/data/sample_logbook.adi` and the two `test/fixtures/*.bin` inputs are explicit
synthetic fixtures and are included. `.env.example` is a template, not credentials.
Never use `git add -f` to bypass these exclusions without inspecting the content.

The SD card and old build archives are **not** backed up by Git. Keep a separate
owner-controlled backup of the SD card, especially logbooks, Fleet Watch history,
POTA account state and installed map/art packs. Existing map-pack/release builders
and their source artwork are retained; some historical pack inputs and generated
manifests live only under ignored `build/` or in external handoff folders. See
`SHARP_SD_MAPS.md` and the continuity asset index. This baseline does not claim a
complete portable SD-card/release bundle, nor public redistribution clearance for
all historical artwork. Review asset provenance before publishing publicly.

## Future update cycle

1. Start from the latest agreed LSAS baseline with `git status` clean. Preserve and
   investigate any changes first; do not reset or clean them away.
2. Create a `codex/<change-name>` branch from that baseline. Record the authorized
   request in the continuity handoffs before implementation.
3. Make the focused change, run appropriate existing checks and build using the
   helper. For logic changes, the lightweight offline suite is:

   ```sh
   python3 tools/check_offline.py
   ```

   This runs ten existing ASan/UBSan model groups in a new timestamped ignored
   directory. It does not use network/serial or overwrite historical evidence.
   Screen changes additionally need native 1024x600 comparisons and owner-approved
   hardware checks; the offline suite does not establish visual fidelity.
4. Review `git diff`, stage explicit source/doc paths, then inspect
   `git diff --cached --stat` and `git diff --cached --check`. Keep generated/private
   material out. Run `python3 tools/check_staged.py` from the application folder.
5. Update the durable result/current checkpoint and commit only within the owner's
   authorization. Reference the MC ID and record what was verified and not verified.
   Treat pushing, releases and flashing as separate authorized actions.

The versioned pre-commit hook runs the staged-content guard automatically in this
checkout. For another checkout of this same layout, enable it from repository root:

```sh
git config --local core.hooksPath firmware/LSAS/.githooks
```

It checks staged content (not just working files) for blocked private/generated
paths, files over 100 MiB, private key/provider token patterns and obvious literal
credentials. It never prints credential values. This small local guard is not a
complete secret scanner, license review or guarantee of publication safety.
Git does not automatically enable local hooks when cloning; rerun the command.

The standalone migration is authorized by MC-0005. Normal future work uses a
`codex/<change-name>` branch from this repository's `main`, focused checks and a
reviewed commit. Keep the original MissionControl remote untouched. Pushing,
releasing or flashing still needs authorization for that work; MC-0005 authorizes
only the initial private repository publication.
