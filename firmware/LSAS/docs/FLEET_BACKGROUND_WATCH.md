# Fleet Watch background sampling

## Behavior

The existing Aircraft service now starts a low-priority Fleet Watch task regardless of the active page. It waits two minutes after startup, checks all saved ICAO identities (currently up to eight), then checks each again 30 minutes after its previous completed attempt. Attempts are separated by at least 15 seconds and yield to existing network users and the internal-memory reserve. This uses the existing ADSB.lol ICAO endpoint; no Mac process, new account, dependency or gateway is required.

Requests require a mounted SD card, valid UTC clock and the existing Save Observations preference. Disabling saving pauses background requests too. Unavailable/busy resources defer work; completed HTTP errors or rate limits wait until the next normal interval. Nothing attempts to backfill time while the panel was off.

Only matching, still-favorited aircraft with valid coordinates and a known position age no greater than five minutes can be offered to the SD worker. The provider's own snapshot time is also checked (seconds or milliseconds); stale/future snapshots are rejected. Absent aircraft are not declared landed/offline, and previous coordinates are never stamped as fresh. Manual lookup results and the regional aircraft snapshot are untouched by background checks.

## Storage and UI

The existing serialized SD worker writes a separate year archive at `MissionControl/aircraft/watch-year/<ICAO>/day-<UTC-day>.v1`. It uses validated 152-byte CRC records, at most one sample per UTC half-hour slot, with bounded indexing and six-row paging. Daily maintenance retains today and the previous 364 UTC calendar days, including history for removed favorites. Unrelated files and the original detailed archive are preserved. Partial/corrupt append tails can be recovered; read errors are reported.

The maximum raw record payload is 48 × 365 × 152 = 2,663,040 bytes per aircraft, or 21,304,320 bytes for eight, before FAT/filesystem overhead. Actual usage depends on successful observations. The year archive shares the existing archive storage budget (128 MiB by default). A full budget/card pauses writes rather than deleting the detailed archive. Existing errors and dropped-queue counts remain available in history status.

Fleet Watch defaults to the existing detailed observations and adds VIEW 30-MIN YEAR / VIEW ALL OBSERVATIONS. Its footer shows background progress and the next check when scheduled. The year view is sampled last-known history, not a complete flight track. Position counters refer to fresh positions offered during the current boot, not lifetime stored totals. Save failures remain explicit in archive status.

## Checks

- `python3 test/host/run_fleet_background.py`: production scheduler and archive models under ASan/UBSan; eight favorites/24 simulated hours, 30-minute deadlines, startup/pacing, favorite edits, malformed IDs, stale provider times, 365-day retention, 48-slot deduplication, restart, paging, partial/corrupt tails, midnight queue delivery, quota/no-card failures and preservation of unrelated/detailed files.
- Existing detailed-history regression: 12,000 records, restart/paging and tail recovery passed under ASan/UBSan.
- All 15 coordinated native LVGL suites passed. The actual Fleet Watch builder tests the new mode button/heading and produces `build/fleet-background/previews/fleet-watch-year.png`; its observations are explicit host fixtures, not live feed data.
- Full ESP32-P4 firmware build passed; the combined geography update leaves 7% of the 6 MiB app partition free.
- Cache-safe display ISR placement audit passed. Display settings were preserved.

Host tests simulate clock advancement and filesystem failures; they do not establish physical SD endurance, power-loss guarantees or an uninterrupted year on hardware. Hardware startup, first background request, active-page independence and long-run responsiveness must be checked on the panel.

![Actual native year-history view](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/fleet-background/previews/fleet-watch-year.png)

## Provider constraints

The existing ADSB.lol endpoint is best-effort receiver coverage, not guaranteed global tracking. Its documentation supports ICAO queries and warns of temporary rate limiting without publishing a universal request quota: https://api.adsb.lol/docs and https://www.adsb.lol/request. No additional feed was integrated.

Release binary, source/artifact hashes, build log, sanitizer logs, UI suite logs and screenshots are retained in `build/fleet-background/`. Flash/hardware results are recorded below after observation.

## Initial flash and startup

Flashed the archived app at 0x20000 on the connected ESP32-P4 at 230400 baud. Esptool verified its hash and reset successfully. App binary: 5,699,152 bytes; SHA256 `1b879fe8b8521def4f7baebe79655859c0b79eaa32439b96e5db833c39fa8a04`. Startup reports ELF prefix `23c3ae702`, the preserved cache-safe display setting and a 5057 ms splash. SD track history restored and the regional aircraft service returned live targets. The startup white-candidate probe alone does not establish a physical screen flash.

The 260-second post-flash capture contains one boot, successful live regional aircraft updates, and no panic/assertion/watchdog/brownout. The user confirmed touch remains responsive. No completed Fleet Watch attempt appeared during that capture; its footer/status is being checked before claiming live background samples have been saved. Full 30-minute recurrence and year-long SD retention have not been hardware-soak-tested.

## Offline history location column

Fleet Watch now derives a LOCATION (APPROX.) column from each stored coordinate. Labels use US/Canadian state/province plus country code, with country names elsewhere. It works retroactively for both detailed and year archives without changing v1 records, adding an online geocoding request or loading files from SD. Unknown/unsupported coordinates show Unmapped; they are never guessed from nearest land. Original lat/lon, altitude and speed remain visible. Existing subdivision abbreviations/ellipsis keep long names within the fixed column.

Public-domain Natural Earth polygons are verified against the publisher's terms and packed into read-only firmware data at 0.01-degree resolution. Sources/hashes are recorded in `main/assets/aircraft-geography/provenance.json`; the generator is `test/host/prepare_aircraft_geography.py`. All polygon rings/holes are preserved after quantization. Coasts/borders and small islands are limited by the original 1:110m/1:50m cartographic scales, so labels are explicitly approximate. Host checks cover Michigan, Washington, Texas, Alaska, Hawaii, Ontario, Quebec, BC, several countries, Fiji, Antarctica, Lesotho's enclave hole, ocean/unmapped and invalid coordinates.

The scheduler's shared-network acquisition was corrected to wait up to 30 seconds when due. An open AIS stream only yields when another service is waiting, so a nonblocking try could starve Fleet Watch despite spare network capacity. The bounded background wait joins the existing gate, allows AIS to yield, and runs entirely outside the UI task. Other queued users are given precedence before Fleet Watch joins.

## Combined geography/scheduling release

The combined binary is 5,855,568 bytes, SHA256 `bc4f2f2a101bbd92cd83f695d0d9f3b91a0a0f2dae042f8a1b07740440704cc4`. The native year-history preview above includes the new approximate location column. All 15 native suites, all three background/geography sanitizer models and the final display ISR placement audit passed. Existing unused-code warnings remain in main.c; there are no compiler errors. Live attempts and physical column readability are checked after this flash below.

The combined update was hash-verified and booted with ELF prefix `e1ab63a60` and a 5047 ms splash. Four scheduled favorite lookups completed in the capture (approximately 159, 218, 245 and 274 seconds after boot), confirming the bounded wait resolves network starvation. All returned no fresh position, so no year records were fabricated; a live SD append from an airborne favorite remains unobserved on hardware. The user confirmed the location column is readable and touch responsive. There was one boot and no panic/assertion/watchdog/brownout in this capture. These changes are retained in the subsequent Settings/My POTA firmware.
