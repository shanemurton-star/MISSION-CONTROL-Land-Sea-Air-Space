# Handoff index and lifecycle

| ID / source label | Scope | Status | Request / result |
| --- | --- | --- | --- |
| MC-0001 | Continuity bootstrap; Signal Reach/APRS recovery | Implemented awaiting owner review | [Request](MC-0001-request.md) / [Result](MC-0001-result.md) |
| MC-0002 | Rename active firmware folder to LSAS | Implemented awaiting owner review | [Request](MC-0002-request.md) / [Result](MC-0002-result.md) |
| MC-0003 | Track LSAS baseline and future updates | Implemented awaiting owner review | [Request](MC-0003-request.md) / [Result](MC-0003-result.md) |
| MC-0004 | Future GitHub identity, RF-first overview and screenshots | Accepted by owner for publication in MC-0005 | [Request](MC-0004-request.md) / [Result](MC-0004-result.md) |
| MC-0005 | Standalone private repository migration | Implemented; private source publication verified | [Request](MC-0005-request.md) / [Result](MC-0005-result.md) |
| MC-0006 | GitHub access after password reset; QRZ subscription note | Implemented; access verified and README updated | [Request](MC-0006-request.md) / [Result](MC-0006-result.md) |
| Recovered source/date 2026-12-14 | Signal Reach / APRS / RF corrections, before this ID series | Source implemented; prior flash/startup verified; physical UI acceptance unknown | [Original handoff](recovered/2026-12-14-reach-aprs-polish.md) / [Recovery evidence](../verification/MC-0001-verification.md) |

**Next available ID: MC-0007, not reserved.** Recheck this index and existing files/concurrent reservations before assignment. Never reuse an ID. Reserve one record per new authorized work cycle; do not retroactively relabel old work.

1. Archive the exact incoming request and reference authority using [TEMPLATE_REQUEST](TEMPLATE_REQUEST.md), mark its status and baseline before implementation.
2. Keep original requests immutable. Supplemental choices/questions belong in a dated supplement or linked follow-up.
3. Checkpoint progress or interruption in CURRENT_STATE and the result. At completion record actual outcomes, commands/evidence and pending review using [TEMPLATE_RESULT](TEMPLATE_RESULT.md).
4. Add owner review/acceptance or link a revision request; do not silently rewrite historic results. Only owner acceptance marks accepted. A successful build, flash or unanswered test question is not acceptance.
5. Update relevant modules, assets, decisions, current checkpoint and the portable recovery handoff when materially changed. Send the compact return handoff in chat.

The [bootstrap source](MC-0001-bootstrap-source.md) is an exact preserved user-provided document. Recovered documents keep their original wording, dates and any historic absolute-path references; current restart links are relative. Original chat titles/IDs unavailable in evidence must remain unknown.
