# Spotting source diagnostics follow-up — November 16, 2026

User confirmed the prior DNS failure was a wrong saved Host and corrected it. The subsequent on-panel messages were Waiting for resources, followed by Retry. No remote outage or authentication failure was assumed from those generic states.

## Change

Added a RAM-only source failure cause to the safe copied status. The footer and Source Status now distinguish host lookup, server connection, local socket setup, unconfirmed login, closed connection and memory reserve withdrawal. Changing the source configuration clears the obsolete failure state; successful authentication also clears it. This metadata is not persisted in NVS or SD and does not change record/rule schemas.

Added resolver return and connection error diagnostics to the existing worker. A failed local socket allocation (for example EMFILE) is separated from a failed TCP connection; select timeout is recorded as ETIMEDOUT. No request intervals, admission thresholds, stream lease behavior, gate hold limits or reconnection backoff were changed. No new data source, account or runtime dependency was added.

Changed production: main/spotting_service.h, main/spotting_service.c, main/spotting_footer.c. Checks: test/host/test_spotting_footer.c, test_spotting_socket.py, test_spotting_config.py and ham_ui/spotting_ui_test.c.

## Checks and renders

Passed ASan/UBSan footer cause and recovery cases, actual repeated-source-save acknowledgement and stale-error clearing, actual socket admission/cleanup/descriptor failure/DNS failure/timeout tests, native Spotting interactions and Settings regressions, full ESP-IDF 6.1 firmware build and display ISR code-placement audit. Actual native DNS/error/detail fixtures are in build/spotting-source-diagnostics/source-dns-error.png and source-dns-details.png; these are labeled host fixtures, not live observations.

## Authorized flash / initial hardware result

The tested image SHA-256 9947e6c4753fad16617a3e13f5eb808d07b2c2d7b9fc90cdbd4b5d4acba6aeaf was flashed at factory address 0x20000, verified by esptool, then confirmed running with ELF prefix 5fbf326116873065. Settings and SD were not erased. Startup restored three watches.

The capture now establishes the corrected saved endpoint on the panel itself: TCP connected to dx.ea7jxh.eu:7600 at uptime 77.689 seconds, valid login KF8EFV-14 was sent, and the server replied Hello KF8EFV-14, this is EA7JXH-6 in Malaga. Subsequent telemetry shows cluster_state=2, auth=1, one connected descriptor, resolver=0 and connect_errno=0. Login is therefore verified, beyond a successful flash or a development-only endpoint test. It ran from Mission Control/Home, demonstrating the connection is not dependent on the Spotting page being open.

A short network-admission wait (reason 3) preceded the successful connection; the worker did not retain the ordinary networking gate for the stream lifetime. Received bytes subsequently rose from 934 to 1,171, and the aggregate accepted report count reached 137 after POTA and PSK publication. Aggregate counts alone do not attribute all reports to Cluster. Further capture and user layout/touch confirmation are recorded in the artifact manifest when available.

Artifacts: build/spotting-source-diagnostics/. The previous v2 visual build remains archived separately. This follow-up diagnoses failures; it does not claim new global coverage or improved provider update latency. Longer-run resource behavior remains a hardware soak check.

### Continued-stream evidence

At uptime 184.441 seconds, accepted reports=137 and cluster receive bytes=1,171. At 244.484 seconds, accepted reports=140 and cluster receive bytes=1,408. The only POTA publication in this capture was at 148.371 seconds and the only regional PSK publication was at 176.734 seconds; neither adapter published during the 184–244-second interval. Thus this interval also verifies accepted incremental Cluster reports on the panel, rather than only a login banner. Connection state remained authenticated with zero resolver/connect errors.

The completed 300-second capture contains one expected boot, no additional reset/panic/assertion, zero display-submit errors and no ingest-queue drops. The last source sample (274.558 seconds) has 141 retained reports, three watches, an authenticated connection, zero resolver/connect error, 104,235 bytes internal free and 4,852 bytes unused worker stack. The minimum sampled internal free was 96,943 bytes. These are bounded capture observations, not a feature-incremental memory measurement or extended soak certification. Physical touch confirmation for the diagnostic image remains pending.


## 2026-11-17: PSK parsing and transport memory placement

A later passive capture reproduced Cluster sessions closing during AIS TLS setup,
with no socket read error. The first bounded-grace image confirmed emergency
internal-memory lows of 21,263 and 23,383 bytes, so the 32 KiB emergency floor
and 48 KiB sustained reserve have not been relaxed further.

The PSK parser now accepts a validated empty receptionReports document as a
successful empty result. It still rejects HTML, error messages, malformed and
truncated XML without replacing the previous cache. The flashed parser accepted
a real 168,136-byte response containing 506 reports. Polling rates are unchanged.

The next image explicitly places two main Maritime UI snapshots (25,976 bytes)
and the Maritime live-page state (14,208 bytes) in PSRAM instead of internal BSS.
Main snapshots are initialized before UI startup and checked for allocation
failure; the live-page allocation is bounded to one reusable instance, with an
allocation-failure message and null-safe inactive/update paths. No service data,
map projection, or page layout is changed.

Spotting retains an internal NVS-capable stack but moves receive/parser scratch
into one checked PSRAM allocation and reduces its stack from 12 to 8 KiB. Its
compiled worker frame is 672 bytes; runtime high-water telemetry must still be
checked. NOAA and the one-shot regional PSK network workers use external stacks;
those paths were audited for absence of flash/NVS writes. PSK task teardown uses
vTaskDeleteWithCaps. AIS and Spotting NVS-writing workers remain internal because
cache-disabled flash operations require an internal stack on this target.

Checks: Maritime live rendering/lifecycle and Mission Control native tests pass;
PSK XML, memory guard, network fairness, socket cleanup, persistence and unchanged
scheduler tests pass. Full ESP-IDF build and display ISR placement audit pass.
The display audit is static, not a physical flash/touch certification. Hardware
results for this placement image are recorded after flashing. Artifacts:
build/spotting-memory-placement/. Prior images remain archived.


### Placement-image panel observations

Factory image ELF 0b29729f946c8ad1 is running; flash hash verified. At
uptime 66 seconds EA7JXH accepted the existing KF8EFV-14 login. The same session
remained authenticated through uptime 274 seconds, including multiple AIS TLS
reconnections and the PSK fetch: 171,391 response bytes, 512 reports at 178
seconds. Receive bytes rose from 1,170 to 2,750; retained records reached 79.
No Cluster reserve withdrawal or socket closure occurred in this interval.
Sampled internal minimum was 145,663 bytes (previous failing image showed
instantaneous lows of 21,263/23,383). This is a bounded startup comparison with
variable service timing, not a controlled per-feature allocation benchmark.
Spotting unused stack was 3,176 bytes after ingestion, queue drops zero. Initial
startup free internal bytes increased from 186,515 to 230,663. Display submit
errors remained zero. The boot white-candidate probe is not evidence of a
physical flash. A maximum 1.2-second UI scheduler delay was logged during startup;
physical touch and longer-running reliability remain user/soak checks. No extra
PSK requests, disabled feeds or relaxed memory floors were used for this test.
