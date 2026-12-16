# Great Lakes Maritime Command Center

## Inspection and implementation plan

The P4 project uses ESP-IDF 6.1 and LVGL 9, with a 1024 x 600 panel and
28 px shared screen padding. main.c owns navigation, screen replacement and
service polling. Maritime includes a legacy regional AIS dashboard, global
map, fleet/history/search, alerts, cameras and gateway settings. These services
share state and are retained pending a separate dependency-led retirement.

1. Replace the overview with an isolated LVGL dashboard and bounded demo model.
2. Keep shared navigation, screen lifecycle and all other modules unchanged.
   Remove global/legacy traffic destinations from the Maritime drawer.
3. Build a geographic five-lake basemap from Natural Earth shorelines, with
   projected vessel markers, lake selectors and a status legend.
4. Add traffic totals, five waterway cards, featured vessel, lake conditions,
   port activity and touch detail overlays. Clearly mark every operational
   view as simulated, and never write fixtures into live service snapshots.
5. Render and inspect the actual LVGL UI on the host, exercise drilldowns and
   repeated screen destruction, and build the ESP32-P4 firmware.
6. Assess feeds and record a phase 2 boundary. Do not switch to live mode or
   claim verified coverage without provider and licensing validation.

## Performance budget

Static geometry asset, bounded fixtures and native LVGL objects; no tile
networking, WebSocket parsing, background animation or new periodic timers in
the demo dashboard. Map decoding and screen object memory require hardware
measurement before release. Touch controls should be at least 44 px high.

## Phase 1 result

Implemented `maritime_command.c` as a native, static LVGL view with isolated
`maritime_demo.c` fixtures: ten fictional vessels, five lakes and five waterways.
The geographic map is a 5,825-byte PNG; the shoreline subset and reproducible
Python generator are included. The UI itself is native labels, cards, vessel
symbols, heading transforms, ship silhouette and clickable controls. Only the
geographic basemap is an image. The lake geometry and markers share the same
projection (longitude scaled by approximately cos(45 degrees)). This is a
regional display, not a navigation chart. Waterway queue examples are independent
illustrations, not additional vessels summed into the ten sample map targets.

Every operational view is marked simulated. Fixtures have no real MMSIs or
observation timestamps. No fixture enters `maritime_service` or the gateway.
The legacy refresh cannot overwrite the demo header, and live passage alert
popups are suppressed while the demo is visible. Existing services continue to
support shared overview/settings infrastructure. Old Maritime pages and their
service dependencies remain compiled but are absent from the Maritime drawer.
The only retired helper is the obsolete overview instrument builder, which had
no remaining callers. Other modules and common navigation remain unchanged.

The new view allocates no timers, workers, networking or per-frame object trees.
The current embedded PNG decoder expands the map to ARGB8888, approximately
582 KiB plus decoder/cache overhead. This needs measurement on hardware; the
compressed asset size alone does not represent runtime memory. Markers and lake
selectors have 44 px touch dimensions; waterway cards are 86 px high. Modal cards
capture outside taps and are owned by the screen, including nested vessel views.

## Phase 2 architecture and feasibility assessment (2026-11-06)

Keep streaming, provider credentials, parsing, history and geofencing on the
existing Python gateway. Send a bounded, versioned dashboard snapshot to P4;
reuse the current C service transport after adding an explicit new schema.
Do not map this dashboard to the existing v1 three-element waterway array.

Proposed v2 envelope: schema version, generated UTC, source id, provider connection,
coverage summary, truncation flag and separate arrays for lakes (5), waterways
(5), vessels (bounded at 40), and ports (bounded at 12). Stable waterway ids:
`soo`, `welland`, `detroit`, `st_clair`, `st_lawrence`. Each observation carries
its source, observed UTC, received UTC, validity and quality (observed/derived).
Each section has its own missing/stale/current status. Unknown values are null,
never zero. A connected socket is not proof of fresh vessel positions. Counts
must identify their time window and whether they describe full coverage or a
truncated sample. Demo selection must be explicit and separate from offline
live mode; failed live feeds must never silently revert to fixtures.

| Data | Candidate and assessment | Work before integration |
|---|---|---|
| Vessel AIS | [AISStream documentation](https://aisstream.io/documentation) describes server-side subscriptions, credentials, compression and delivery limitations. The existing gateway already uses geographic boxes and deflate. | Measure Great Lakes reception and message age. Extend coverage to the required Seaway corridor; current five lake boxes do not cover its full extent. Validate reuse, display and retention rights with the provider; accessible API documentation is not a redistribution license. Add reconnect jitter and per-vessel freshness. |
| Water levels | [NOAA CO-OPS API](https://api.tidesandcurrents.noaa.gov/api/prod/) and [Great Lakes station context](https://www.glerl.noaa.gov/data/wlevels/) provide a viable station-based path; the existing gateway already queries CO-OPS. | Verify stations, units, vertical datum, observation time, missing data and quality flags. A point gauge is not a lake-wide level or local clearance. |
| Wind/waves | [NDBC realtime access](https://www.ndbc.noaa.gov/faq/rt_data_access.shtml) documents downloadable station observations. | Select representative lake stations, respect seasonal outages and missing measurements, and label station location/age. Do not invent a uniform lake-wide observation. Review usage conditions. |
| Lock/Seaway traffic | [USACE LPMS](https://www.iwr.usace.army.mil/About/Technical-Centers/NDC-Navigation-and-Civil-Works-Decision-Support/NDC-Locks/) describes lock monitoring. [Official Seaway transit information](https://www.seaway-greatlakes.com/vessel-transit/order-of-turn) is a candidate source. | Confirm specific locks, machine-readable access, polling limits and reuse permission. Availability of a public page does not authorize scraping. Keep official operating status distinct from estimated AIS queue or wait. |
| Port activity | Derived arrivals/departures can use retained AIS and port geofences. | Define dwell, arrival/departure and coverage rules; label inferred events. Do not call a nearby vessel a confirmed berth occupancy. |
| Map | [Natural Earth terms](https://www.naturalearthdata.com/about/terms-of-use/) put the shoreline data in the public domain. | Included five-lake subset records the source URL, retrieval date and upstream SHA-256. Regenerate using `python3 test/host/generate_great_lakes_map.py`. |

These are feasibility findings and a proposed contract, not completed live
integrations. No new credentials, purchases, external subscriptions or scraping
were performed. Provider-specific licensing remains unresolved for live feeds.

## Verification and remaining work

Host target: `maritime_ui_test` in `test/host/ham_ui`. Address/undefined-behavior
sanitizers cover new view code. It checks sample count consistency, screen bounds,
all 23 touch target centers through LVGL hit testing, modal capture, all detail
callbacks, nested lake-to-vessel drilldowns, and 30 create/destroy cycles including
navigation with an open modal. Rendered previews use actual LVGL dashboard code;
shared header chrome is reproduced in the standalone host harness.

Existing `ham_style_test`, `ham_ui_test` and `aircraft_ui_test` pass. The ESP-IDF
6.1 ESP32-P4 application builds successfully. Build output includes existing
unused-function/variable warnings in main.c and SDK configuration notices.

Not flashed as part of this request. Next: flash and check actual 7-inch text
legibility, touch accuracy, redraw duration, peak/free heap and repeated navigation
alongside the existing network services. Validate performance before adding
animation. Then implement and test the v2 gateway contract, obtain/verify provider
rights and coverage, and introduce live sections one at a time with explicit
source/age indicators. Existing direct AIS mode and legacy code retirement need
a separate dependency review before deletion.

Repository note: Git currently reports SportsTracker as an untracked subtree of
MissionControl. No commit, reset, clean or destructive deletion was performed.

Final phase 1 build: app size `0x49a820` bytes; `0x1657e0` bytes (23%)
free in the smallest OTA app partition. Firmware SHA-256:
`6211591907694e89385bf4b0f2d9340f62a04b7bbc0272d2f637a7b3d0b673d6`.

Changed integration files: `main/main.c`, `main/CMakeLists.txt`,
`test/host/ham_ui/CMakeLists.txt`. New implementation: `main/maritime_command.*`,
`main/maritime_demo.*`, `main/great_lakes_basemap.c`, shoreline/PNG assets,
`test/host/generate_great_lakes_map.py`, `test/host/ham_ui/maritime_test.c`,
and this report. No backend, shared navigation implementation, managed dependency
or unrelated module source was intentionally changed.
