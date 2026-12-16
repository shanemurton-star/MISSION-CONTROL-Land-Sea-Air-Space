# MC-0004 — RF-first GitHub project presentation

- Status: **implemented awaiting owner review**. Checkpoint: 2026-12-16T18:32:19.012473-05:00. [Exact request](MC-0004-request.md).
- Starting/ending branch and HEAD: `codex/lsas-tracked-baseline` / `f0a097c1356e57880e27c279dfc1c4a0c4f687b3`. Started clean; ending changes are this documentation draft, six screenshot copies and continuity updates. No new commit, remote, repository, push, flash or firmware changes.

## Delivered

Prepared [repository README draft](../../../firmware/LSAS/docs/repository/README.md) with the exact display title **MISSION CONTROL - Land Sea Air Space**, RF Operations first, an RF hero screenshot, explanations of the eight radio areas plus Ham Alerts, Weather/Maritime/Aircraft/Fleet Watch/Satellites/System Health, shared controls, source limitations, setup/build links and hardware requirements. Existing original-project and application READMEs are preserved.

[Publishing notes](../../../firmware/LSAS/docs/repository/PUBLISHING.md) preserve the requested display title, suggested About description/topics and proposed GitHub name `MISSION-CONTROL-Land-Sea-Air-Space`. Verified GitHub naming documentation permits ASCII letters/digits/period/hyphen/underscore, not spaces: https://docs.github.com/en/repositories/creating-and-managing-repositories/creating-a-new-repository. Name availability was not checked/reserved. Owner/visibility/create/push remain future decisions/actions.

Hardware section names Waveshare ESP32-P4-WIFI6-Touch-LCD-7B, seven-inch 1024x600 MIPI-DSI touch display, current pre-v3 P4 revision 1.3, 32-MB flash/PSRAM, C6 SDIO Wi-Fi, SD storage, ESP-IDF 6.1, LVGL 9.5.0 and BSP 3.0.1. It distinguishes this verified development target from untested board variants. No generic compatibility promise or fabricated radio/source capability.

## Actual screenshot evidence

Six unchanged actual native 1024x600 LVGL **host-fixture** images were copied into `firmware/LSAS/docs/repository/screenshots/`: RF Operations, Mission Control, Signal Reach, APRS, Contact Lookup and Weather. These are not generated concepts, live observations or new LCD photographs. [Per-image hashes, original locations and capture limits](../../../firmware/LSAS/docs/repository/screenshot-provenance.json). All six were visually opened/inspected and match the stated page identities. No UI was altered or rerendered.

Signal/APRS capture timestamps and harness/source identity are retained from MC-0001 metadata. Other four are archived native fixture captures from the prior correction package; exact original capture timestamps are not established and not invented. Their original bytes remain unchanged. Demo callsigns, counts and live/status text are clearly labeled illustrative in the overview.

## Checks / limitations

[Checks](../verification/MC-0004-checks.json): README/publishing local links valid (11); six native dimensions/hash checks PASS; implementation source paths verified for 14 feature groups. No font/theme/runtime changes or dependency additions. The fresh-source/working builds and ten offline groups from MC-0003 remain the latest firmware checks; no redundant firmware rebuild or physical test for documentation-only edits. App size/headroom remains 5,668,640 bytes / 622,816 bytes free per MC-0003, not a newly measured image.

This is a reviewable local draft, not a newly created/published GitHub repository. Before promoting it to a standalone repository root, adjust image/guide paths for the final layout and carry the screenshot bundle; do not link into ignored builds. Credentials, personal histories and private device logs remain excluded. Existing asset/license/SD-bundle gaps remain; no blanket redistribution license was added.

## Continuity / next

Current checkpoint, handoff index, decisions, screenshot asset index and portable export record this owner-selected identity/presentation. One next action: review the draft, then create/migrate the independent repository when owner/visibility and publishing are authorized. Next unused ID MC-0005.
