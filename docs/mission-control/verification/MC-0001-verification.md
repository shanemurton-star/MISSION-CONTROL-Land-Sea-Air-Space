# MC-0001 — actual recovery verification

Date: 2026-12-16, America/Detroit. Existing code/configuration/assets preserved; no device session, flash, dependency installation, commit or push. [Source identity and binary hashes](MC-0001-source-identity.json), [actual commands/outcomes](MC-0001-checks.json), [screenshot metadata](MC-0001-screenshot-metadata.json), [display audit](MC-0001-display-cache-audit.txt).

## Production-source identity / preservation

Starting/ending source baseline: branch `main`, HEAD `d5a8aa621447ba20d6198de62698b60b1e56783b`, active `firmware/SportsTracker/` untracked. Root AGENTS/continuity docs are new additions; pre-existing tracked diff remains empty. All fourteen production file hashes recorded by the prior flashed package match current files. A separate pre-task hash inventory covers **1,222 pre-existing application source/test/doc/design/config/asset files**, excludes build/vendor/private environment/database files, and verifies every recorded file unchanged. Its aggregate hash and local location are recorded in the source-identity JSON; sensitive content is not copied.

## Full firmware target

Actual command in the already-installed ESP-IDF 6.1 environment, working directory `firmware/SportsTracker`:

```sh
idf.py build
```

**PASS**, incremental full-project build target; not a fresh clean firmware rebuild. Existing cached `MC_DISPLAY_DIRECT_TRIAL=ON` and `MC_POTA_CONNECTION_PROBE=OFF` preserved; no `set-target` or option changes. The resulting app is byte-identical to the prior verified flashed package:

- App: **5,668,640 bytes**, SHA-256 `eba696ae5336647ce056f611126b1d4e24b0811a7c6a0f350928cc6fbaf2df33`.
- ELF: **30,722,800 bytes**, SHA-256 `40d611b29e724a41ab127aacae6b3bd1db18d716c596642e95f66240a09113f9`.
- Smallest app partition: **6,291,456 bytes**; free **622,816 bytes (9.90%)**.
- Local raw build log: `firmware/SportsTracker/build/continuity-recovery-MC-0001/evidence/firmware-build.log`. No private runtime log was copied into durable docs.

Existing display audit executed against that ELF with the installed RISC-V objdump:

```sh
python3 test/host/audit_display_cache_safe.py build/MissionControl.elf "$(command -v riscv32-esp-elf-objdump)"
```

**PASS: eleven required / fifty-four reachable symbols**. Indirect DMA callback targets/data remain runtime/manual verification requirements; this audit is not physical white-flash or touch acceptance.

## Fresh native host build and captures

A separate host build directory was configured/built from current production and test sources; it did not overwrite old screenshot/log evidence or fetch dependencies:

```sh
cmake -S test/host/ham_ui -B build/continuity-recovery-MC-0001/host
cmake --build build/continuity-recovery-MC-0001/host -j6 --target signal_controller_test signal_observatory_test aprs_map_test aprs_detail_test aprs_map_worker_test
```

Both commands **PASS**. Host compiler uses existing Command Line Tools and test ASan/UBSan settings. Duplicate-library linker notices were warnings; no failed check is hidden. Set `ASAN_OPTIONS=detect_leaks=0` as in the existing harness. Retained LVGL caches mean this is not a complete leak audit.

With working directory `firmware/SportsTracker`, create output folders and reuse only the already-present map fixtures:

```sh
mkdir -p build/continuity-recovery-MC-0001/screens/signal build/continuity-recovery-MC-0001/screens/aprs
export ASAN_OPTIONS=detect_leaks=0
export MC_SHARP_MAP_ROOT="$PWD/build/editorial-recovery/map-pack/sd/missioncontrol"
export MC_RECOVERY_ART_ROOT="$PWD/build/editorial-recovery/sd/missioncontrol/art/editorial-v2"
build/continuity-recovery-MC-0001/host/signal_controller_test build/continuity-recovery-MC-0001/screens/signal "$MC_SHARP_MAP_ROOT"
build/continuity-recovery-MC-0001/host/signal_observatory_test build/continuity-recovery-MC-0001/screens/signal/map-stress.png build/continuity-recovery-MC-0001/screens/signal/no-data.png build/continuity-recovery-MC-0001/screens/signal/scrolled.png
MC_APRS_TILE_ROOT="$PWD/build/reach-aprs-polish/map-tiles" build/continuity-recovery-MC-0001/host/aprs_map_test build/continuity-recovery-MC-0001/screens/aprs/overview.png
build/continuity-recovery-MC-0001/host/aprs_detail_test build/continuity-recovery-MC-0001/screens/aprs/station-detail.png
build/continuity-recovery-MC-0001/host/aprs_map_worker_test build/pota-preview-tiles/6-15-22.png
```

**All five runs PASS**: four UI/production-controller native LVGL runs and one worker/cache fault-injection run. Nine selected **actual 1024×600 native host-fixture** milestones are stored durably; additional frames remain under the local MC-specific build folder. These commands overwrite their named MC output; use a fresh ID/output on the next cycle. If a referenced asset directory is absent, report it and follow the existing asset notes; do not install/download/reflash solely to fake equivalent evidence.

## Model checks

All ten existing cases from `test/host/run_health_map_checks.py` were compiled/run separately into the MC-specific build folder, preserving that runner's historical output directory. Exact compiler/run argv and outcomes are in the checks JSON. Common flags: `cc -std=c11 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I main -I test/host ... -lm -lpthread`.

PASS: viewport endpoints/inverse/old and enlarged canvases; health history/resource models; fixed dot preparation/clipping; APRS view-diff state; map feedback/retained frame; immutable tile ownership; APRS store/expiry/trails/favorites; parser/position/weather semantics; cache migration/validation; overview scope/count handling.

Total fresh check groups: **15/15 PASS**. The prior December report's 22 checks are historical corroboration, not a claim that all 22 were rerun here. Deliberate truncated-tile inputs print libpng errors; associated assertions verify rejection/recovery and the target succeeds. No live provider requests were made.

## Recovered physical evidence and remaining checks

Prior manifest and preserved local flash/startup logs corroborate an explicitly authorized flash at `2026-12-15T07:25:59.840599+00:00`, write-hash verification, running ELF prefix `40d611b29`, initial power-on and splash completion. That is prior hardware startup evidence, not a new MC-0001 device test or owner acceptance. Raw logs remain at their existing local location to avoid copying private packet/service information. Existing unrelated aircraft TLS errors were reported then; current live service availability is unknown.

Fresh native overviews/dossier/trail were visually inspected. Actual APRS trail remains an older boxed/cyan modal while overview/dossier use the editorial family; unchanged visual debt, not a bootstrap redesign. The overview fixture preloads aggregate counters separately from synthetic displayed rows; it is evidence of rendering/interaction paths, not a proof of live aggregate equality or provider completeness. Physical touch/LCD appearance, real source/SD restore and sustained concurrent-service behavior remain unverified in this cycle.

## Observed status-copy defect / test coverage limits

In the fresh production-controller no-data capture, the Signal Reach footer says “Saved data retained” while the body says no saved reception data. `signal_observatory_freshness()` selects this rate-limit footer phrase without a `has` guard. This is an observed unresolved defect; no fix was made under the documentation-only request. A passing existing assertion suite does not establish correctness of all visible copy.

The separate manually populated Signal Reach stress/pan fixture can carry a no-saved-reports footer alongside its 512 synthetic dots; it is a geometry stress scene, not a coherent live freshness state. Likewise APRS overview fixtures preload counters independently from row models. These fixture limitations are recorded instead of claiming provider-level consistency from their screenshots.

## Installed-document validation

[Final document checks](MC-0001-document-checks.json) verify required files, relative Markdown/HTML links, exact bootstrap preservation, screenshot hashes and the unchanged 1,222-file baseline. Root AGENTS and all continuity records are present. No tracked/staged source diff or Git history change was created.
