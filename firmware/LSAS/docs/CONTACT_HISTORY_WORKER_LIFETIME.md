# Contact history stops after warm-up — November 8, 2026

User reports Previous Contacts works for a few calls after reboot, then remains
"Checking local history..." indefinitely. It sometimes works for two contacts
and fails on the next. Earlier index/cache/TX fixes remain present.

## Established failure path

An uncached request previously required at least48KiB of free INTERNAL|DMA
memory before creating a new6KiB PSRAM-stack task. With long-running network
feeds, that arbitrary admission threshold can stay unmet, even though most
lookup work uses PSRAM. The UI correctly retried every2seconds but incorrectly
rendered a mismatched old result as "Checking" regardless of the request's
NO_MEM return. No worker need be running for this spinner to persist.

This code path is reproduced in host fixtures, not proven to be the exact live
state of the user's already-stuck panel. Reopening diagnostic serial previously
started POWERON; the completed five-minute display capture only covered HOME.
Do not claim a captured history deadlock or a four-hour stability result.

## Change

Reserve a single6KiB PSRAM-stack contact worker during normal logbook service
initialization, before feed warm-up. It sleeps on task notifications. Requests
reuse it and the existing protected result/query slot; no new per-request
task/TCB or query allocation and no48KiB admission test. Existing network
reserves are untouched. If initial worker creation fails, requests retry
creation gracefully and report a memory wait; initialization does not newly
abort because this optional worker is unavailable.

There is still only one active scan and worker-owned index. Busy requests are
rejected for the existing UI retry path, not queued unboundedly or overlapped.
The existing eight-result cache, generation validation, random-record reads,
SD-lock250ms, scan30s/yield64records, checksum checks, semantics and no-write
policy remain. Worker stack/TCB remain reserved while idle (about6KiB PSRAM plus
TCB), trading a small fixed cost for avoiding repeated allocation/admission.

UI now rereads accepted results so cache hits appear immediately. It
distinguishes actual checking, finishing an older request, memory admission
wait, failed/retry state and SD-delayed work after35seconds. Busy work is not
cancelled or duplicated unsafely; a blocked SD call is not magically repaired
by changing its message. Unavailable history is never shown as zero. Callsign
selection and same-contact TX/monitoring retention remain unchanged.

No SQL migration, logbook/SD schema/write or QRZ/photo/WSJT-X/provider change.
No visual layout change. Maritime stays panel-only. Prior menu guard, stall
timer and read-only display probe retained; white flashes remain a separate
unresolved issue.

## Validation

Actual extracted worker/request functions run on a persistent native pthread
with mutex/notification fixtures under ASan/UBSan. Tests cover one worker
across200 uncached requests while simulated DMA memory is below the old limit,
8,000-record cold scan, warm indexed reads and zero-SD cache hits; creation
failure/retry, SD-lock/read/time/generation errors, empty and above-cap logs,
global-query fallback and busy-query ownership without overwrite/new tasks.

Actual main.c history controller compiled into a native LVGL test:100 rejected
memory retries never claim checking; genuine active/delayed/previous-query,
cache-hit, generation, failed/retry, zero, SD and transient snapshot-lock states;
100 same-contact TX changes do not re-request. Recent-row visibility and UTC
01:37 rendering verified. A missing error constant in the host fixture was
added before tests passed; production headers/build were unaffected.

Existing native Solar/POTA/Logbook, drawer, binary storage/checksum, Wi-Fi TX/RX
and display probe regressions pass. Full ESP-IDF6.1 build passes, app0x48a4a0,
24% application partition free; existing legacy warnings remain.

Archive: `build/history-worker-lifetime-tpfr368_/`.
SHA256: `d8d56f4e754aac5b344fb3212d15d5486a67b011cc17ed76d656a2637079b6fb`.
Flashed/hash verified; ELF `4a416cbe26be58b6`, splash5,056ms. The full180-second
capture has no further reset/panic/assert/watchdog. Hardware worker built the
7,810-record index with2matches in2,697ms, then completed indexed queries with
1match/5ms and3matches/8ms; unused stack3,504bytes. User confirmed QSOs and
previous contacts are displaying. At122s internal free89,239, sampled minimum
67,879, largest31,744, PSRAM free28,375,476, RX rejects0.

Not an all-clear: later the independent monitor reported a5,130ms UI gap with
APRS drawer open and no refresh in progress; recovered about4seconds later
during navigation to Satellites. Signal-reach cache allocation and TLS failures
also occurred during warm-up. No proven cause or new fix for that gap. User
reported several visible flashes on Contact Lookup; no post-startup near-white
submission candidate was logged. Long-session history reliability remains a
soak check. This archive is the rollback baseline for the subsequent opt-in
double-direct display trial, which retains the same history worker.
