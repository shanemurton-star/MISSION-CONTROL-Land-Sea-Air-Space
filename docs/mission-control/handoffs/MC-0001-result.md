# MC-0001 — continuity bootstrap and recovery result

- Request: [exact request](MC-0001-request.md), [verbatim bootstrap](MC-0001-bootstrap-source.md).
- Completed/checkpointed: 2026-12-16T06:35:34-05:00. Module: project continuity, Signal Reach/APRS recovery.
- Status: **implemented awaiting review**. Owner acceptance pending; no acceptance inferred from build/flash history.
- Starting/ending source revision: `main` / `d5a8aa621447ba20d6198de62698b60b1e56783b`; active `firmware/SportsTracker/` untracked at both ends. Ending documentation adds untracked root AGENTS/`docs/mission-control/`; existing tracked diff unchanged.

## Acceptance mapping and preservation

Installed root continuity policy, immutable request/bootstrap and recovered historic request, request/result templates/index/next ID, compact state, context/design/decisions/roadmap, source-grounded module records, nine native screenshots with metadata, asset/reference index and portable handoff. Existing module docs/README/history/assets preserved. Fourteen prior production-source hashes still match, all 1,222 preserved files unchanged, app binary matches previously flashed package. No application source/configuration/behavior or saved user data changed; no dependency installation, device flash, commit or push.

Only new documentation/evidence/reference copies were written. Root docs required the normal filesystem approval because the initial writable workspace was the firmware subdirectory; the authorized bootstrap explicitly requested root AGENTS and repository continuity. No approval rejection or meaning-changing instruction conflict remained. Stale S3/Arduino/4-MiB/Trends notes were labeled historically rather than rewritten.

## Verification / captures

Existing ESP-IDF full target passes incrementally with unchanged configuration; a fresh isolated native host build compiled the current rendering/controllers. Four native UI runs, one map-worker/cache run and ten ASan/UBSan model checks pass. Display code-placement audit passes 11 required/54 reachable symbols, retaining indirect/runtime caveats. No clean firmware build, live data verification or physical LCD/touch acceptance is claimed. Actual commands and detailed scope: [verification](../verification/MC-0001-verification.md).

Nine unchanged 1024×600 actual native host-fixture milestones: [gallery](../screenshots/index.html), [metadata](../verification/MC-0001-screenshot-metadata.json), [Signal overview](../screenshots/MC-0001-signal-reach-overview.png), [APRS overview](../screenshots/MC-0001-aprs-overview.png), [APRS detail](../screenshots/MC-0001-aprs-station-detail.png). Concept art is separately indexed; no private runtime logs were copied.

## Discoveries / remaining issues

- Root Git HEAD does not include the active application; source manifest and prior binary identity are essential. A versioned source baseline/backup still needs explicit owner authorization.
- Current Signal Reach has no observed hard 48-entry cap in tested paths (128-receiver controller, 512-observation stress); actual provider query bound is separately 300 requested reports. Historical live cause is unknown.
- Signal Reach rate-limited/no-cache footer wrongly claims “Saved data retained,” contradicted by the production controller’s no-data body. Fresh capture and source corroborate it; no fix was made, and existing tests do not assert that wording’s conditional validity.
- APRS overview is implemented; trail modal still uses older boxed/cyan styling. No fix was attempted in this documentation scope. Synthetic overview aggregate counters are not evidence of live provider completeness.
- Prior December 15 flash/startup is corroborated. Latest physical layout, touch, sustained load and source behavior acceptance remain unknown.
- Settings preferences/concepts remain recorded without feature implementation. No other workstream was activated.

## Updated continuity / next action

[CURRENT_STATE](../CURRENT_STATE.md), [README](../README.md), [context](../PROJECT_CONTEXT.md), [design system](../DESIGN_SYSTEM.md), [roadmap](../ROADMAP.md), [decisions](../DECISIONS.md), [assets](../ASSET_INDEX.md), both module docs, handoff index/templates and [portable export](../LSAS_RECOVERY_HANDOFF.md).

**Next:** owner reviews this result and authorizes a source baseline/backup before further development. No automatic commit/push. MC-0002 is next available and unreserved. Append owner review/acceptance or link a follow-up; preserve this result's original evidence and date.
