# Contact history reliability and saved crash — November 7, 2026

Historical Batch92 implementation below. The later persistent-worker change
supersedes per-request task creation and its48KiB gate; see
`CONTACT_HISTORY_WORKER_LIFETIME.md`. Index/cache/storage/TX fixes remain.

User reports missing/slow Previous Contacts and two reboots over about four
hours. Existing visual layout is retained. No SQL migration or changes to the
SD logbook format, QRZ synchronization, callbook/photo lookup or WSJT-X source.
Maritime remains panel-only.

## Findings

The panel restored 7,791 contacts, logbook generation14. Data is in the existing
checksummed fixed-record binary `logbook/qsos.bin`, not a text/ADIF scan at
lookup time. Previously every new call spawned a full-file history scan. The
worker allowed just50ms to acquire the shared SD lock and5s for a scan. Once a
request was accepted, the UI remembered its callsign/generation even if that
worker failed. It did not retry that same key, leaving history unavailable
until a different contact or logbook generation. That is a confirmed logic
defect; a database migration would not correct that state machine.

Before changing firmware, captured90s without a panic and read the existing
64KiB coredump partition from the verified panel (read briefly reset it).
`esp_coredump` validated and decoded the dump using the archived prior-image
ELF e508fbb001923252; the loader checks embedded app SHA. The saved panic is:

```
assert failed: transport_drv_sta_tx transport_drv.c:239 (copy_buff)
```

The crashed task is `tcpip`. The installed ESP-Hosted1.4.7 STA transmit callback
asserts if `mempool_alloc` cannot provide its packet buffer. The stack was
sending a TCP reset; the other recorded task was writing Aircraft's SD cache.
This establishes one concrete allocation-failure crash path, not the cause of
every historical reboot. It is not evidence of a Contact Lookup layout crash,
SQL problem, SD corruption or photo use-after-free. No speculative image/cache
ownership refactor was made.

## Changes

- `contact_history_needs_request` retries failed, invalid, wrong-generation or
  wrong-call results with the existing two-second UI backoff. Successful same-
  contact results remain stable through TX/monitoring changes. Busy work is not
  duplicated. Unknown/unavailable history is never presented as zero QSOs.
- A worker-owned PSRAM callsign-to-record-ordinal index is built during the
  first successful scan for a logbook generation. It uses24bytes per record,
  capped at16,384records/384KiB; this log uses186,984bytes. Binary search finds
  the exact normalized call; only matching records are read and checksummed.
  Unknown calls return a valid empty result without scanning all records.
- Index lifetime is keyed to logbook generation and validated record count.
  Normal storage is append/deduplicate; a changed generation/count rebuilds it.
  No persistent index file is written. Logs beyond the cap, unavailable index
  memory or requests requiring global worked-country/state/grid semantics fall
  back to a full scan, preserving those semantics. A cold scan permits30s and
  yields every64records, off the UI task. SD-lock acquisition is250ms in the
  background worker. The index never silently truncates logbook coverage.
- An eight-result PSRAM LRU cache serves successful exact query/generation
  results, including valid zero-contact results, without starting a worker or
  acquiring SD. Hits also work below the existing48KiB internal-DMA reserve.
  Cache misses keep that reserve guard. Query copies are bounded before cache
  comparison, and task arguments use PSRAM. Failures are not cached.
- `logbook_storage_read_record` seeks within an existing locked/validated file
  iterator and reuses the existing record checksum validation. No schema or
  record content changes. UI reports temporary failure and automatic retry.
- The project-local `wifi_tx_backpressure.c` adapter replaces only STA/AP TX
  callbacks at registration. It preserves the installed buffer/header layout,
  station throttling, zero-copy submission and transport/free ownership. On
  allocation failure it returns `ESP_ERR_NO_MEM` rather than asserting. The
  caller retains its original packet; TCP can recover/retry normally. It does
  not claim delivery success or allocate emergency buffers. Rejected and
  accepted copied buffers follow the original transport cleanup contract.
- CMake links the registration wrapper and compiles the adapter in the Hosted
  target against its actual private headers. No SDK/managed source is patched.
  Compatibility is gated to ESP-IDF6.1 and ESP-Hosted1.4.7; changing the Hosted
  version requires re-audit. The previous RX ownership wrapper remains intact.
  A periodic counter reports guarded TX allocation failures; there is no
  allocation, logging or waiting in the new failure path itself.

Worker diagnostics report BUILD/INDEX/SCAN, records read, matches, elapsed time,
result validity, error and remaining stack. Cached hits do not create a worker.
The initial lookup after reboot/log update can still take a full scan. The
optimization applies after that successful scan; it is not an instant cold-
start guarantee. SQL remains an option if future query/scale needs justify a
migration, but is not required for this fix.

## Checks

- ASan/UBSan harness extracts and executes the actual contact worker and request
  function from `logbook_service.c`, using injected storage/task/heap failures.
  With8,000records: cold scan8,000reads; next call8reads; cached repeat0reads and
  no task, even under memory pressure. Tests include missing calls, LRU churn,
  generation invalidation, lock contention, read/task failure, timeout, empty
  log, above-cap fallback and full-scan preservation for global-query fields.
- Actual production binary writer/reader tested in a temporary host directory:
  random ordinal reads match records; lookup leaves file bytes unchanged;
  out-of-range ordinals and checksum corruption are rejected.
- ASan/UBSan runs the actual TX adapter with10,000 injected allocation failures,
  no assertion, preserved caller memory, throttling, bounds, deferred success,
  failure cleanup, AP handling and unchanged RX/serial callbacks.
- Existing contact aggregation, WSJT-X contact state, Wi-Fi RX ownership,
  standalone Maritime model and native three-page UI regressions pass.
- Disassembly confirms `esp_hosted_add_channel` calls the linked registration
  wrapper. The linked ELF contains the new index/retry and TX counter symbols.
- Full linked ESP-IDF build passes: application0x488fb0,24% app partition free;
  only existing unused-code/Kconfig warnings. No new dependencies.

Reproduce new host checks from the project directory:

```
python3 test/host/extract_contact_worker.py main/logbook_service.c build/contact_worker.inc
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -pthread -fsanitize=address,undefined -Ibuild -Itest/host -Imain test/host/test_contact_history_worker.c main/contact_history_index.c main/ham_contact.c -o build/test-contact-history-worker
build/test-contact-history-worker
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -D_DARWIN_C_SOURCE -fsanitize=address,undefined -Itest/host/contact_storage -Imain test/host/test_contact_storage.c main/logbook_storage.c main/logbook_types.c -lm -o build/test-contact-storage
build/test-contact-storage
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -fsanitize=address,undefined -Itest/host/wifi_tx -Itest/host -Imain test/host/test_wifi_tx_backpressure.c main/wifi_tx_backpressure.c -o build/test-wifi-tx-backpressure
build/test-wifi-tx-backpressure
```

Archive: `build/contact-history-reliability-ez9kawxc/`, including the preserved
crash dump, decoded backtrace, prior diagnostics, final binary/ELF/config/source.
Firmware SHA256:
`b5dff5dd70bbcf11217ff8414c75a60ad6cf77915a438e55623e84af1bd15490`.

Flashed/hash verified to the known ESP32-P4 bridge, MAC e8:f6:0a:e4:27:3b;
radio ports untouched. New ELF a90f97f5577582a7, splash5051ms. The hardware
capture records the7,791-contact cold BUILD completing in2703ms, valid, with
3652stack bytes free. A later INDEX lookup read exactly3records, returned3QSOs
in6ms, valid, with3680stack bytes free. These are measured worker/data timings,
not end-to-end touch/render latency. The user confirmed history loads,
switching is faster and touch remains responsive.

At122s: internal free83047bytes, sampled minimum70003, largest internal block
31744, PSRAM free28124088, RX rejections0. No new TX-backpressure event had been
reported. There are still render/delay outliers: Ham first frame1629ms/UI
delay1682ms during navigation near39s; Contact steady787ms near123s. This change
does not claim to eliminate those rendering costs. No extra reset/panic seen
through this sample. The full180-second capture completed with one expected
power-on reset and no additional reset, panic, assertion, brownout or watchdog.

Short hardware captures cannot establish four-hour stability or prove all
possible OOM/assertion paths are eliminated. The saved dump proves one driver
allocation assertion; the new adapter passed injected failures, but this run
has not itself forced a real driver OOM. A several-hour normal-use soak remains
the appropriate next hardware check.
