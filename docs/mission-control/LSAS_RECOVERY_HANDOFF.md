# LSAS consolidated recovery handoff — MC-0003 tracked baseline

**MC-0006 documentation/access checkpoint:** saved GitHub authentication/private repository access succeeds after owner password reset. Root README Contact Lookup explicitly requires a QRZ XML Subscription for full QRZ contact details and profile-photo lookup, with the official source linked. [Result/checks](handoffs/MC-0006-result.md). No firmware, screenshot, service or flash changes. Next unused ID MC-0007; older next-ID statements below are historical.


**Authoritative MC-0005 standalone checkpoint:** active local root `/Users/smurton/GithubProjects/LSAS`; private repository https://github.com/shanemurton-star/MISSION-CONTROL-Land-Sea-Air-Space . Independent main/source commit `091f202d325ffd195fab379651cd6fc22376f7cd`, tag `lsas-standalone-MC-0005`, followed by documentation checkpoint. Source/build checks pass; README, private visibility and exact initial source SHA verified remotely. [Current state](CURRENT_STATE.md), [migration result](handoffs/MC-0005-result.md), [source origin](../migration/SOURCE_ORIGIN.md). Original MissionControl and ignored private/build/SD archives remain preserved separately. No flash. All older branch/untracked/remote statements below describe historical pre-migration context. Next unused ID MC-0006.


**MC-0004 documentation checkpoint:** prepared [MISSION CONTROL - Land Sea Air Space overview](../../firmware/LSAS/docs/repository/README.md), RF-first feature table, hardware and six native host-fixture screenshots. [Publishing/name notes](../../firmware/LSAS/docs/repository/PUBLISHING.md), [result/checks](handoffs/MC-0004-result.md). No repository/remote created, new commit, push, flash or firmware change. Proposed slug `MISSION-CONTROL-Land-Sea-Air-Space`; draft remains local for review. Firmware baseline remains f0a097c / MC-0003. Next unused ID MC-0005; older next-ID statements below are historical.


**Latest MC-0003 checkpoint:** local source baseline is tracked on `codex/lsas-tracked-baseline`, stable local tag `lsas-baseline-MC-0003` (resolve with `git rev-parse lsas-baseline-MC-0003^{commit}`). [Request/result](handoffs/MC-0003-result.md), [verification](verification/MC-0003-verification.json), [update guide](../../firmware/LSAS/docs/DEVELOPMENT.md). Both fresh-source and working builds pass, ten existing offline groups pass, 1,167 source/artwork/test files preserved, all 2,326 SDK symbols match. Explicit display flag is ON; MC-0002's cache had lost it and that image was not flashed. Source and continuity are now committed locally; original main/origin unchanged, no push or flash. Prior untracked/binary/next-action statements below describe MC-0001/MC-0002 history only and are superseded by this checkpoint. Next unused ID MC-0004. SD history and generated packs still require separate backups.


Latest checkpoint: **2026-12-16T12:02:22.442707-05:00**. MC-0002 renamed the active directory to `firmware/LSAS/`; current build passes, 1,222 baseline files unchanged. [Rename result](handoffs/MC-0002-result.md). All MC-0001 results below remain historical recovery evidence; old absolute path prefixes resolve under LSAS now. No flash/commit/push.

MC-0001 timestamp: **2026-12-16T06:35:34-05:00**. Status: **implemented awaiting owner review**, documentation/recovery only. Repository identity: existing LAND SEA AIR SPACE / Mission Control; branch `main`, HEAD `d5a8aa621447ba20d6198de62698b60b1e56783b`. Active `firmware/LSAS/` is **untracked**; HEAD alone does not identify or restore current firmware. New root `AGENTS.md` and `docs/mission-control/` are untracked additions; existing tracked diff and 1,222-file preservation baseline are unchanged.

## Continuity installed

[Start here](README.md), [compact state](CURRENT_STATE.md), [project/build context](PROJECT_CONTEXT.md), [design system](DESIGN_SYSTEM.md), [roadmap](ROADMAP.md), [decisions](DECISIONS.md), [asset index](ASSET_INDEX.md), [request/result workflow](handoffs/README.md). Root AGENTS mandates read/start/archive/checkpoint/finish; MC requests preserve exact instructions, results distinguish implementation from owner acceptance, and interruptions remain in progress. No automatic commit/push or flash.

Existing application, assets, user configuration/data, Git history, old notes, design art and build/flash artifacts were preserved. New content is documentation, metadata and selected unchanged screenshot/reference copies. No application functionality/source/configuration changed; no dependencies installed or hardware touched. [Verification and commands](verification/MC-0001-verification.md).

## Signal Reach — verified current state

[Module record](modules/SIGNAL_REACH.md). Existing PSK Reporter 30-minute sender query; configured five-minute successful refresh, 90-second error retry and 15-minute 429 backoff. Source request uses `rptlimit=300`; model retains up to 512 distinct receivers. Current controller fixture displays 128, stress exercises 512; **no current hard 48-entry cap was found**, but original symptom's cause and real live count remain unverified. Do not claim complete provider coverage.

Current native screen: aligned header, RECEIVERS/REPORTS/FARTHEST with real separate `mi`, 634×336 registered world map, fixed three-pixel band-colored dots, 1×/2×/4× and pan/World, twelve pooled receiver rows with five visible, real cached/error/source timing. Trends is absent; RF summary remains independent. Approximate countries retain `~`.

Actual native host-fixture PNGs: [overview](screenshots/MC-0001-signal-reach-overview.png), [zoom/pan](screenshots/MC-0001-signal-reach-zoom-pan.png), [no data](screenshots/MC-0001-signal-reach-no-data.png). Not live reports or physical LCD photos. Latest physical layout/touch acceptance is unknown. **Observed unresolved defect:** rate-limited/no-cache body correctly says no saved data, but footer incorrectly says “Saved data retained”; production source has no `has` guard on that phrase. Documented, not repaired. Existing tests pass without checking that conditional wording.

## APRS — verified current state

[Module record](modules/APRS.md). Receive-only APRS-IS raw TCP; station-centered range filter and reused station identity/location. Defaults 160-km radius/120-minute expiry. Bounded store 160, snapshot 64, markers 40, roster/favorites 16, tracks 32. Config/favorites use existing NVS; validated SD snapshot/migration and immutable map leases remain. Last decoded packet is real RAM-only reception time, not snapshot creation; after boot it stays Unknown until another packet.

Editorial overview has real type/favorites filters, native station symbols, centered tracked/packet metrics, v4 dark OSM maps, pan/zoom/Home, sixteen scrolling rows, dossier and retained trail. Source/count scope is explicit; no RF/TNC transmission, Mac gateway or global completeness claim. Existing trail popup retains older boxed styling; no redesign was made.

Actual host-fixture PNGs: [overview](screenshots/MC-0001-aprs-overview.png), [station detail](screenshots/MC-0001-aprs-station-detail.png), [trail](screenshots/MC-0001-aprs-trail.png), [scrolled list](screenshots/MC-0001-aprs-scrolled.png), [empty/error](screenshots/MC-0001-aprs-empty-error.png), [retained retry](screenshots/MC-0001-aprs-retry-retained.png). Live reconnect/SD/favorites behavior, sustained load and physical touch remain pending device review.

## Evidence, prior handoffs and limits

- Fresh incremental full ESP-IDF 6.1 firmware build **PASS**; separate fresh LVGL host compilation **PASS**; **15/15** existing host check groups **PASS**; display-placement audit **PASS** (11 required/54 reachable symbols; indirect/runtime caveats remain).
- App **5,668,640 bytes**, **622,816 bytes / 9.90% free**. App SHA-256 **`eba696ae5336647ce056f611126b1d4e24b0811a7c6a0f350928cc6fbaf2df33`**. Byte-identical to the prior verified flashed package; all fourteen recorded production-source hashes match.
- [Source/build identity](verification/MC-0001-source-identity.json), [actual commands/results](verification/MC-0001-checks.json), [capture metadata](verification/MC-0001-screenshot-metadata.json). All nine milestones are genuine 1024×600 native **fixture** captures; no current live feed or physical image was substituted.
- [Recovered exact December 14 handoff](handoffs/recovered/2026-12-14-reach-aprs-polish.md), December 15 package/flash record and existing module notes are linked; no historical MC numbers or original chat title were invented. Prior flash/startup is corroborated, not owner visual acceptance.
- Settings compact/Advanced and saved-network-priority preferences are retained as **concept-only** [design notes](../../firmware/LSAS/design/settings-compact-2026-12-15/CONCEPT.md); implementation was not authorized by this recovery. Maritime is not the active workstream.

## Reopen / bring back to ChatGPT / next action

A fresh Codex chat starts with root AGENTS, README, CURRENT_STATE, relevant module docs and latest request/result/decisions. To restore context in a ChatGPT project, save this **LSAS_RECOVERY_HANDOFF.md**, the native overview PNGs for Signal Reach/APRS plus relevant dossier/trail/edge-state PNGs above, and [Signal Reach target](mockups/signal-reach-refined.png) / [APRS target](mockups/aprs-user-reference.png) only when discussing design. The entire `docs/mission-control/` directory retains relative links and provenance; native screenshots and concepts are separated.

**Recommended single next action:** owner reviews MC-0001 and authorizes a versioned baseline/backup for the untracked active firmware before more development. Do not commit/push without that approval. Latest physical UI acceptance remains a separate review. **Next ID: MC-0003, not reserved.**