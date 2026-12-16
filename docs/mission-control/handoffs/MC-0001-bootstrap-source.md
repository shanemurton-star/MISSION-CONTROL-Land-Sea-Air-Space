# LSAS — Codex continuity infrastructure and recovery handoff

**Requested by Shane Murton, 2026-12-15.** This is an approved documentation-only task. Run in the existing LAND SEA AIR SPACE / Mission Control repository; do not create a new code project.

## Objective

The development conversation containing recent implementation handoffs and screenshots became unavailable. Establish a repository-owned knowledge, handoff, screenshot, and recovery system so loss of a chat never again means loss of project continuity. The most recent work was SIGNAL REACH and APRS; reconstruct those modules first. Do not redesign, revert, or implement features.

## 1. Inspect before modifying

Locate the repository root and read all applicable AGENTS.md files. Inspect existing documentation/notes, recent Git commits and diffs (and any uncommitted changes without modifying them), project build/config files, source, handoff artifacts, screenshots, and screenshot capture scripts. Search repository and accessible existing project artifacts without traversing unrelated personal directories. Reuse existing equivalent documentation paths and numbering conventions; do not overwrite user edits or invent historic records. Distinguish verified, inferred, and unknown facts. Note conflicts with prior instructions and ask before changing their meaning.

## 2. Establish continuity structure

Use existing conventions or the following default:

    AGENTS.md
    docs/mission-control/
      README.md
      PROJECT_CONTEXT.md
      CURRENT_STATE.md
      DESIGN_SYSTEM.md
      ROADMAP.md
      DECISIONS.md
      ASSET_INDEX.md
      modules/
        SIGNAL_REACH.md
        APRS.md
      handoffs/
        README.md
        TEMPLATE_REQUEST.md
        TEMPLATE_RESULT.md
      screenshots/
      mockups/

README links to the records and exact restart steps. PROJECT_CONTEXT records verified target hardware, resolution, toolchain, architecture, services, constraints, build/test/capture commands and storage/performance constraints (never secrets). DESIGN_SYSTEM documents current shared visual and interaction conventions, including layout, typography, colors, navigation, touch behavior, accessibility and status handling. ROADMAP separates accepted priorities from proposals. DECISIONS is append-only for significant approved design/architecture decisions, including date, owner, rationale, source/evidence and supersession. ASSET_INDEX lists each historical/current useful asset with module, type, date/capture method, source revision/fixture and path. Modules record implementation, behavior, sources, edge states, limitations and tests. Preserve existing handoff/history files and historical art.

Populate only from evidence. Keep documentation concise; link source files and evidence rather than duplicating large code dumps. Confirm actual hardware and framework from source/config, rather than assuming historical ESP32-P4 or LVGL/C++ details. Use relative links, avoid machine-specific assumptions, and add placeholder markers for unavailable context. Never copy passwords, API keys, access tokens, sensitive packet data, or private logs into docs.

## 3. Make AGENTS.md enforce continuity

Extend the root AGENTS.md without changing unrelated guidance. Point to the continuity README and CURRENT_STATE, and specify:

**At start:** read project context, checkpoint, design system, relevant module docs and latest handoff/decisions. Check Git status and preserve existing work. Assign next available unique ID in the existing series (default MC-0001, MC-0002, etc.); avoid collisions with existing records. Archive the exact user/ChatGPT request and mark its status before implementation. Never fabricate past identifiers; recovered historical evidence without IDs gets a source/date label.

**During work:** keep scope narrow and follow established conventions, preserve unrelated behavior, record necessary deviations, new discoveries and material decisions. Functional changes need an approved development scope, not this bootstrap.

**At conclusion or interruption:** record results, changed code/docs, actual build/test commands and outcomes, screenshots or explicit reasons unavailable, deviations, approved versus proposed decisions, unresolved issues, working tree and source revision, pending approval, and next action. Update CURRENT_STATE and relevant module/docs/asset index. Keep history intact. Issue the standardized return handoff in chat. If work is interrupted, checkpoint in-progress changes rather than marking complete. Do not commit or push unless expressly authorized or an existing accepted repository policy allows it.

Each cycle is not complete until its durable checkpoint and evidence have been written. Implementation completion is distinct from user acceptance.

## 4. Archive and standardize the handoff cycle

Create templates containing the following fields.

Request (immutable original plus separate supplemental notes if necessary):
- ID, date, module, requester, prior handoff/reference/revision, state.
- Exact incoming instructions preserved verbatim.
- Scope/non-goals, constraints, approved goals, acceptance criteria, screenshot/test states, dependencies and open questions.

Result (append review/approval or link follow-up rather than silently rewriting history):
- ID, date, module, request link, status (in progress / implemented awaiting review / revision required / accepted / blocked; only owner acceptance can mark accepted).
- Starting and ending source revision, dirty status, changed files, implementation summary mapped to acceptance criteria, decisions/deviations.
- Build/test commands, pass/fail/not run, hardware vs simulator vs generated concept/fixture, screenshot paths/metadata.
- Known issues, blockers, questions, next action; pending approval.
- Documentation updated and checkpoint links.

Use names such as handoffs/MC-0042-request.md and handoffs/MC-0042-result.md only as examples. Follow actual existing sequence. For initial setup, assign the first unused ID for this documentation task, without falsely assigning IDs to prior history.

## 5. Screenshot and asset management

Use actual capture mechanism(s) if available and safe; do not fake output or label conceptual art as implementation evidence. Record source revision and dirty state, screen/state, capture method, date/time, simulator/hardware or other type, data source/fixture and dimensions where obtainable. Save meaningful milestone captures once, naming them e.g. MC-0042-signal-reach-overview.png; keep references relative. Store conceptual art only in mockups or existing asset location. Do not duplicate binaries unnecessarily; preserve large existing assets using accepted repository conventions and note how to retrieve them. Do not commit or publish secrets or private data shown in captures. If no capture mechanism, provide commands or precise reproduction steps and state what was not captured. Do not install new dependencies or flash hardware solely to make screenshots unless approved.

## 6. Recover the actual recent work

Read code, current working changes, Git history, local existing handoffs and evidence for SIGNAL REACH (including any My Signal Reach/PSK reporting references) and APRS. For both:
- Locate exact relevant source paths, most recent commits/changes, existing screenshots, prior handoffs and design references.
- Summarize verified implemented functionality, navigation, layout, controls and secondary states; distinguish implemented from planned.
- Document current data sources, ingest/refresh, filtering, caching/storage, offline/loading/empty/error behavior and what is live vs simulated.
- Identify observed defects, limitations or unknowns, and any pending design decisions. Verify any historic receiver-count-48 symptom instead of assuming it remains a problem.
- Inventory actual screenshots; capture current overview and relevant drilldown, map/station detail, popup, or other relevant states where the existing capture process supports it.
- Record build/test status using existing safe mechanisms. Do not claim device verification without device evidence.
- Do not modify firmware, UI, configuration, data-source behavior, or existing code.
- Do not treat Maritime as the active workstream.

## 7. CURRENT_STATE checkpoint (must be compact)

Begin with date, latest applicable handoff(s), branch/HEAD and working-tree status, current module and task, and baseline source link. Include verified completed work, in-progress/blocked tasks, pending approvals, unresolved issues, recent screenshots/capture types, relevant code/document paths, last actual build/test results and the single recommended next action. Label unknowns explicitly. Link history. Avoid retaining obsolete instructions after they are superseded; keep history in its original record.

## 8. Consolidated report back to ChatGPT

Create or update a short self-contained export, e.g. docs/mission-control/LSAS_RECOVERY_HANDOFF.md, suitable for saving as a source in the LSAS ChatGPT project. This is the portable bridge between the existing repository and ChatGPT. Include:
1. Continuity ID and timestamp, Git branch/HEAD/dirty status, and documentation paths.
2. What existed, what was created/updated, and what was preserved.
3. Verified current SIGNAL REACH state, actual capture links, build/test evidence, gaps/unknowns, pending approval and proposed next step.
4. Verified current APRS state, actual capture links, build/test evidence, gaps/unknowns, pending approval and proposed next step.
5. Previous handoff(s) and accepted decisions actually recovered, without inventing history.
6. New workflow, how to reopen from a fresh chat, exact files to bring back to ChatGPT (report, screenshot files and relevant design refs), and next handoff identifier.
7. Confirmation that no application functionality changed and continuity policy was installed, or list any blocker to doing so.

Print the report path plus meaningful screenshot paths and a compact copy-ready return handoff in your final Codex response. If actual screenshots cannot be captured, give the precise reason and a reproducible capture instruction. Do not just output a plan: write the documentation infrastructure in the repository, verify the status of every file you created/changed, and report any gap.

## Acceptance criteria
- Existing repository, code, user changes, history and assets preserved; no firmware changes, feature development, automatic commits/pushes, or secrets shared.
- Durable read/start/finish instructions are installed in AGENTS.md or its confirmed equivalent.
- Reusable request/result templates, current state, design/decision history, and screenshot indexing exist or already-existing equivalents are integrated.
- Latest actual Signal Reach and APRS status is grounded in repository evidence; unknowns and non-hardware captures are labeled.
- A fresh ChatGPT conversation can use the consolidated handoff and supplied screenshots to recover context without relying on the old chat.
