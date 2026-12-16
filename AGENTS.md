# LAND SEA AIR SPACE / Mission Control continuity

This is the independent MISSION CONTROL - Land Sea Air Space repository. Active ESP32-P4 firmware is at `firmware/LSAS/`; root README describes this project. The original MissionControl repository and legacy application remain separately at `/Users/smurton/GithubProjects/MissionControl`. Preserve existing user changes and the source/artwork provenance documented in `docs/migration/SOURCE_ORIGIN.md`.

## Start every work cycle

1. Read `docs/mission-control/README.md`, `PROJECT_CONTEXT.md`, `CURRENT_STATE.md`, `DESIGN_SYSTEM.md`, the relevant `modules/` records, the latest applicable request/result and `DECISIONS.md`.
2. Inspect applicable instructions, Git branch/HEAD/status and existing changes before editing. The active firmware may be untracked; use recorded source manifests as well as Git revision. Never reset, clean, move or overwrite another change to obtain a clean tree.
3. Reserve the next unused `MC-NNNN` from `docs/mission-control/handoffs/README.md`. Check files and concurrent reservations for collisions. Create an immutable request record with the exact incoming request, references and initial state before implementation. Preserve supplements separately. Never assign invented historic IDs to recovered work; label recovered material by source/date.
4. Confirm the authorized scope. The original bootstrap authorized documentation/recovery only; MC-0005 separately authorizes this independent private repository, migration, initial commit and push. Functional work, screen redesign, provider changes, dependency installation, flashing, destructive actions, commits and pushes need their own applicable authorization. Do not interpret a roadmap proposal or an old handoff as current approval.

## During work

Keep scope narrow; follow the current shared theme, state ownership, bounded background workers and truthful data/status conventions. Preserve unrelated services, configuration, saved data and assets. Record material discoveries, necessary deviations and approval sources. Distinguish verified facts, inferences, proposals and unknowns. Never store credentials, access tokens, private packet payloads or raw private device logs in continuity documents. Maritime is not the active workstream unless the user selects it.

## Finish or checkpoint an interruption

- Write the matching result: implemented/in progress/awaiting review/revision required/blocked, starting and ending Git revision and dirty state, source baseline, changed files, acceptance mapping, exact build/test commands/results, capture type/fixture/source state and screenshot paths, deviations, approved versus proposed decisions, unresolved issues and next action.
- Preserve existing request/result history. Append review/acceptance notes or create a linked follow-up. Only explicit owner acceptance marks work accepted; build success or successful flashing is not UI acceptance.
- Update `CURRENT_STATE.md`, relevant module records, the asset index, handoff index and significant approved decisions. For an interruption, record in-progress changes and remaining work; do not mark complete.
- Capture actual native/hardware evidence when supported and safe. Generated concepts belong in `mockups/` or their existing design location and must never be labeled implementation screenshots. Record capture commands, timestamp, dimensions, source revision/dirty hash and fixtures; state missing evidence explicitly.
- Do not commit or push without explicit user authorization. Do not flash solely to obtain screenshots. Preserve old artifacts and source; copy meaningful milestones once and reference large assets rather than duplicating them.
- Return the standard compact result handoff in chat with ID/status, durable report/checkpoint, actual screenshot paths/types, verified checks, limitations/pending approval and one next action. A cycle is not complete until its durable checkpoint and evidence are written.

Use `docs/mission-control/handoffs/TEMPLATE_REQUEST.md` and `TEMPLATE_RESULT.md`. Fresh-chat restart instructions are in the continuity README. If a required reference is unavailable or instructions conflict, record the precise gap and obtain clarification before changing its meaning.
