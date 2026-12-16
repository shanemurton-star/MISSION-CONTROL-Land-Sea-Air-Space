# Significant decisions — append only

Newer records may supersede meaning prospectively, with an explicit link; do not rewrite original decisions, fabricate historic MC IDs or infer acceptance from successful builds.

## Recovered source/date: 2026-12-14 — three-page correction specification

Owner: user. Approved development scope: Signal Reach header/metric/unit/map/list corrections, APRS supplied-reference layout preserving real behavior, RF bell/badge repair; no flash during implementation. Rationale: actual panel/layout problems and inconsistent geometry/readability. Evidence: [exact recovered request](handoffs/recovered/2026-12-14-reach-aprs-polish.md), [reference index](mockups/README.md), current source and prior package source hashes. Supersedes older layout guidance for those page elements; does **not** establish owner acceptance of the implementation. No historical MC ID assigned.

## Recovered source/date: 2026-12-15 — explicitly authorized flash

Owner: user, request “flash it” in the available conversation. Artifact corroboration: prior verified package manifest records `2026-12-15T07:25:59.840599+00:00`, matching app/ELF hashes and startup evidence. Rationale: inspect implemented corrections on the physical panel. Supersedes that request's no-flash restriction for that package only; not blanket approval for later flashing, redesigns, commits or pushes. Physical UI acceptance remains unknown. See [verification](verification/MC-0001-verification.md).

## Recovered source/date: 2026-12-15 — Settings organization/preferences

Owner: user; explicit questionnaire choices retained in [existing concept record](../../firmware/LSAS/design/settings-compact-2026-12-15/CONCEPT.md). Direction: compact main pages plus Advanced details; saved Wi-Fi priority; use priority at startup/reconnection and keep a working connection. Rationale: readable settings with less scrolling and easier location changes. Status: confirmed requirements/design choices; screenshots remain proposed concepts, and functional implementation is pending separate approval.

## MC-0001 / 2026-12-16 — repository-owned continuity

Owner: user; [exact request and bootstrap](handoffs/MC-0001-request.md). Decision: repository documents, original request/result records, source identity and honestly classified screenshots become the permanent restart/handoff system. Rationale: unavailable chat must not erase continuity. No application/source/assets behavior changes, automatic commit/push or flash. This installs the policy; completion acceptance still belongs to the owner. This recovery uses root `docs/mission-control/` because root docs had no existing continuity equivalent, while linking/preserving all existing firmware module notes.

## MC-0002 / 2026-12-16 — active directory renamed to LSAS

Owner explicitly requested the local `firmware/SportsTracker/` directory become `firmware/LSAS/`, then requested resume. This is a directory/path-only change; application/project identity remains MissionControl. Current documentation/editor paths and primary generated build metadata are repaired. Historical requests, verification records, captures and archived builds retain their original path strings and content; resolve historic `firmware/SportsTracker` references against `firmware/LSAS` after this date. No compatibility duplicate directory or symlink is created. No feature edits, commit, push or flash are authorized by this cycle. [Request](handoffs/MC-0002-request.md); [result](handoffs/MC-0002-result.md).

## MC-0003 / 2026-12-16 — local source baseline and reproducible update entry points

Owner's explicit instruction to get the project properly tracked authorizes this local source baseline commit and tag. Preserve original main and origin; use `codex/lsas-tracked-baseline` and `lsas-baseline-MC-0003`. No new remote, push, feature changes or flash. Source/art/fixtures and continuity are tracked; private/generated state stays local. Pin the dependency lock and working panel defaults, make the cache-safe display flag explicit in a build-only helper, and enable a local staged-content guard. This corrects the MC-0002 cache-only flag loss without changing production source. Separate GitHub repository creation/publishing remains a later scope. [Request](handoffs/MC-0003-request.md) / [result](handoffs/MC-0003-result.md).

## MC-0004 / 2026-12-16 — future repository presentation

Owner requested **MISSION CONTROL - Land Sea Air Space**, leading with RF Operations, explanations of all features, screenshots and supported hardware. Preserve that exact display title; the proposed GitHub-compatible name is `MISSION-CONTROL-Land-Sea-Air-Space` because spaces are unsupported. Native fixture screenshots may illustrate the implementation with explicit demo-data provenance. This authorizes local documentation preparation, not remote creation, publishing, licensing changes or a new commit. [Request](handoffs/MC-0004-request.md) / [result](handoffs/MC-0004-result.md).

## MC-0005 / 2026-12-16 — private standalone repository authorized and published

Owner approved MC-0004 presentation and explicitly requested creation/migration to a new private GitHub repository. Created `shanemurton-star/MISSION-CONTROL-Land-Sea-Air-Space`, with fresh main history at local `/Users/smurton/GithubProjects/LSAS`, RF-first root README, screenshots/hardware and local guards. Source layout stays `firmware/LSAS/`; original MissionControl main/origin/source/private archives remain separate and preserved. Exactly shared legacy illustration arrays were relocated with include-prefix changes only to eliminate a hidden build dependency. User authorization covers initial commit/tag/push, not a flash or future unapproved actions. [Request](handoffs/MC-0005-request.md), [result](handoffs/MC-0005-result.md), [publication receipt](verification/MC-0005-remote-publication.json).
