# Consolidated refinement — 10 November 2026

Implemented and built for the Waveshare ESP32-P4 1024×600 panel. **Not flashed.**
Native previews use explicitly labeled deterministic fixtures. They are actual
LVGL renders, not generated mockups or photographs of the panel.

## Audit and preserved work

The accepted borderless theme, Balanced/down-one fonts, RF Operations, unified
Settings/navigation, indexed Contact Lookup, aircraft SD history, redesigned
Weather/Aircraft/Satellites and their dossiers were already implemented. Their
runtime routes remain intact. HF Forecast and the Maritime product demo remain
excluded from production. No credentials, favorites, user logbook files, SD
contents or hardware settings were erased. No Mac runtime service was added.

## Delivered changes

- **Shared metrics and type:** `ui_metric_create` gives caption/value/unit/note
  one centered axis and chooses a font that fits the available value height.
  My POTA's Awards/Honors and operating totals now use it. Solar, Logbook
  summaries/regions and new Maritime metrics use centered content bounds.
  Audited observatory text uses the accepted font roles; icon glyphs retain
  their appropriate symbol font. The accepted generated font file is unchanged.
- **Band Activity:** eight persisted multi-select modes remain. Each button shows
  its available feed count. The actual main callback and refresh function are
  tested together with FT8/FT4/CW fixtures: totals, rows, farthest sender/distance,
  zero-count modes, last-mode guard, failed-save rollback, new source data and
  refresh deferred until touch is released. Persistence now changes the active
  mask only after a successful settings write. No extra request per toggle.
  Bars are relative; absolute counts and last-hour receiver-area/max-500 scope
  remain visible.
- **Signal Reach:** ordinary dots have one central default of **3 physical
  pixels**, independent of SNR. The original 576×288 projection, all reports,
  counts, band colors and detailed SNR are retained. Station markers and legend
  bullets are separate. Exact inclusive bounds, clipping, overflow/invalid
  coordinates, extreme SNR and 2/3/4-pixel variants are checked. A dense 512-point
  North America/Europe capture is included.
- **Maritime Profile & Status:** native borderless identity, generic family art,
  reported particulars, position/destination, speed/course/true heading and
  receipt age. Unknown/reserved values are `--`, not fabricated zeros. Position
  age refers to position receipt, not later static metadata; the detail is a
  snapshot with age at opening. Hemisphere labels work in either hemisphere.
  Class-B A/B and extended-static fields now populate when actually present.
  Type/length never establishes a laker subtype.
- **Reusable graphics:** a shared registry owns vessel-family canvas, fitting,
  caption and decoded-size bounds. Cargo uses the supplied illustration;
  tanker/tug/passenger/sail use original editable SVG family artwork prepared
  offline. Unknown types use a neutral native symbol. All are illustrative,
  never exact vessel identification. Each profile canvas is 540×176, at most
  380,160 decoded ARGB bytes. The existing 6 MiB image-cache limit is unchanged.
- **Five waterway details:** Soo, Welland, Detroit, St. Clair and St. Lawrence
  share Traffic/Conditions/Notices tabs. Recent regional counts reconcile across
  moving/anchored/moored/unknown; zero speed does not establish anchoring.
  Region counts are independent of viewport zoom. Map/roster choices use copied
  MMSI identities; coincident map contacts get a chooser. Profile Close returns
  to the retained waterway view. Refresh copies the panel's latest snapshot
  while preserving tab, zoom/pan and scroll; it does not resubscribe or fetch.
  Map and contact coordinates share Web Mercator bounds/transform.
- **NOAA conditions:** freshness is independent of AIS credentials/connectivity.
  Existing stations are retained and verified Detroit/St. Clair stations added
  to the existing ten-minute worker (five bounded requests, gate released after
  each). IDs/observation time/metric units/IGLD85/preliminary status are explicit.
  Niagara Intake is labeled a **Niagara River reference, not Welland canal
  level**. No reading establishes local clearance. Unconnected notices,
  official operating status, berth occupancy, queues/waits/ETAs remain unavailable.
- **Ham Alerts:** one bounded rule engine replaces the page-scoped grid inbox.
  It observes existing PSK, POTA, Solar and raw favorite APRS positions in a
  background worker across pages; source services must already be running.
  Rules cover complete-index unlogged grid, watched call, listed POTA activity,
  solar category change and favorite radius arrival/departure. Band/mode filters
  are independent of Band Activity. Read/dismiss, expiry, cooldown and a
  256-key ledger prevent inbox eviction from repeating old observations.
  If that ledger is full, new candidates are suppressed until space expires.
  There are at most 16 inbox entries. No missing index means “unworked”; no
  POTA aggregate means unworked parks; no internet observation means local RF.
  Rules default quiet. Optional sound uses saved volume, quiet hours and a
  one-minute global sound limit. Settings → Alerts exposes the inbox/rule editor.
- **APRS:** receiving-gateway `qAR/qAO` paths no longer misclassify the origin as
  an IGate. Symbols distinguish infrastructure; decoded weather appears only
  when present. Actual position time is separate from last packet heard, so
  status packets cannot refresh old position age. Focus on Map preserves
  correct tile/marker geometry and projects the home marker to its real location.
  Home returns to the accepted default zoom. Favorites' recent available
  observations join the selected trail. Radius events require fresh positions,
  dwell and 10% hysteresis; first position, feed gaps, expiry, home/favorite
  changes and startup re-baseline without claiming departure. Receive-only
  APRS-IS behavior is preserved; no RF, messaging or transmit feature was added.

## Storage and scheduling

All new I/O runs outside LVGL. The alert worker uses an internal-memory stack
for settings writes; larger state, snapshots and history buffers use bounded
external-memory allocations. UI rules read only a small config; inbox allocation
is released on Close. Lists defer rebinding while touch/scroll is active.

- Small Ham rule preferences: NVS `ham_alerts/rules_v1`.
- Inbox/read/dismiss/cooldown state: `/missioncontrol/cache/ham_alert_inbox_v1.bin`,
  version/size/checksum guarded, coalesced writes (normally 30 seconds).
- Favorite APRS observations: `/missioncontrol/cache/aprs_favorite_history_v1.bin`,
  128 records across favorites; up to 32 available fixes shown per trail;
  checksummed, writes at most once per minute. This is limited panel-observation
  history, not a complete external station archive. A 16-job queue has an exposed
  drop counter. SD unavailable/pending state is visible; RAM continues to work.
- Maritime snapshot: SD `cache/maritime_live_v2.bin` with existing NVS fallback.
  The newest valid cached generation wins. The old three-gauge snapshot is
  migrated without changing identities/counters. No second large NVS cache is
  required.
- APRS v1 cache is read/migrated to v2 without deleting the old file. Old positions
  are retained with **unknown position age**, rather than treating last-heard as
  a fresh fix. Restoring an unknown-age position does not manufacture a track.
- Optional local waterway assets: `/missioncontrol/waterways/{soo,welland,detroit,
  stclair,seaway}.wmap`. Region/projection identity, size, source tag, checksum and
  normalized coordinates are validated. Limit 2,048 segments per map, roughly
  16 KiB each / 80 KiB total. A boot worker loads immutable assets; draw never
  reads SD. Missing/corrupt assets use the built-in fallback. Restart reloads
  changed SD assets. `prepare_waterway_maps.py` is an explicit offline pack tool.

## Visual comparison and remaining departures

The supplied mockups and detailed briefs were inspected before editing. Actual
captures were reviewed against My POTA, Band Activity, Solar, profile and waterway
references, using the accepted borderless/Balanced theme as the newer override.
Caption alignment, short-metric clipping, mode count overlap and a waterway
footer overlap were refined after rendering.

**The detailed waterway maps do not yet match the approved shoreline/chamber
mockups.** No mockup shoreline was traced and no overview bitmap was enlarged.
Built-in local vectors are real **Natural Earth 1:10m** river/lake extracts, but
are coarse and incomplete at canal/lock scale. Their label says so. The sources,
bounds, projection and hashes are in `assets/waterways/FALLBACK_PROVENANCE.json`.

Detailed OSM extracts were attempted through the documented Overpass primary,
legacy alternate and current alternate hosts. This environment received HTTP
502/406 errors and timeouts, including a final river-only query. NOAA's map
service description was accessible, but the investigated per-layer interface
returned “Invalid URL”; Canadian chart rights/coverage were not established.
Those are concrete access/data blockers, not an LVGL limitation. The SD asset
path is ready for reviewed high-detail geometry, but no high-detail pack is
claimed delivered. The fallback is awareness-only, **not for navigation**.

Cargo closely follows the supplied family illustration. Other ship families are
coherent original SVG illustrations, not photorealistic or exact ship portraits.
Waterway detail is an explicit timestamped snapshot with Refresh rather than a
continuously changing roster. Current condition/notices screens show truthful
available/unavailable states, not the mockups' illustrative healthy/queue values.

## External-source assessment

No additional spotting, official transit or queue feed was enabled, no account
created and no subscription purchased.

- [Seaway order of turn](https://www.seaway-greatlakes.com/vessel-transit/order-of-turn)
  exposes vessel/direction/last location/ATA/next location/ETA in a public page.
  A supported machine interface, reuse conditions, timestamp semantics and
  bounded direct-panel client remain unverified. It does not establish Soo
  coverage.
- [USACE Corps Locks](https://ndc.ops.usace.army.mil/ords/f?p=108%3A1%3A%3ASET_SESSION_SCREEN_READER_OFF%3A%3A%3A%3A)
  advertises queue reports, updated every 15 minutes. Soo-specific coverage and
  an approved stable machine endpoint were not verified. No queue was inferred.
- [RBN's official connection guidance](https://www.reversebeacon.net/pages/Telnet%2Bservers%2B30)
  provides unfiltered upstream ports intended for retail clusters. A suitable
  filtered retail endpoint/operator conditions should be selected before putting
  that stream on this panel.
- [HamAlert help](https://hamalert.org/help) and the
  [operator's API explanation](https://forum.hamalert.org/t/api-key-generation-limited-access/683)
  describe account/destination and Telnet credentials rather than a general
  anonymous polling API. None were requested or created.
- [SOTA API documentation](https://api2.sota.org.uk/docs/index.html) was not
  accessible through the research tool; current terms/account/rate and panel
  client behavior remain unverified.
- [WWFF's official Spotline page](https://wwff.co/spotline/) explicitly permits
  integration of its public JSON files and requests intervals of at least 30
  seconds. A bounded direct HTTPS read succeeded: 16,396 bytes / 39 rows, newest
  record `2026-11-10T10:49:44Z`. This is a promising next opt-in source. Its TLS,
  parser/heap budget and scheduling have **not been validated on the ESP32-P4**,
  so it was assessed rather than silently enabled in this refinement.
- [Natural Earth terms](https://www.naturalearthdata.com/about/terms-of-use/)
  establish public-domain reuse of the fallback. Future OSM packs must retain
  [OpenStreetMap/ODbL attribution](https://www.openstreetmap.org/copyright).
- NOAA station references were checked against its
  [station list](https://www.tidesandcurrents.noaa.gov/stations.html?type=Water+Levels):
  9076070 S.W. Pier; 9063012 Niagara Intake; 8311030 Ogdensburg; 9044030 Wyandotte;
  9014080 St. Clair State Police. These are specific stations, not waterway-wide
  averages. The [CO-OPS API](https://api.tidesandcurrents.noaa.gov/api/prod) remains
  the existing direct source.

## Validation and next steps

Machine-readable results and actual PNGs: `build/consolidated-next/`.
The final manifest records source/artifact hashes and final build size.

Native host/controller/model checks and the full ESP-IDF build are required for
this pass; their final outcomes are recorded alongside this report. The ISR
placement audit checks code placement, not every runtime indirect target or
physical flash event.

**Hardware checks are blocked by the explicit no-flash instruction.** Physical
touch latency, real SD removal/format/power interruption, cold restore timing,
long-duration concurrent service behavior, audio and display flashes are not
claimed tested by host renders. After review, flash the final image and test
those interactions. Obtain reviewed detailed waterway geometry before claiming
map fidelity; then consider an explicit opt-in WWFF panel client and verified
lock/transit access separately.

## Final results

Full ESP-IDF firmware build: **PASS**. Native UI/controller regressions, retained model suites, sanitizer checks, dot-size variants, typography/style audits and the eight-suite shared-border variant: **PASS**. Final Maritime overlap chooser and Ham Alerts contrast/navigation rechecks: **PASS**.

Display ISR placement: **PASS**, 11 required / 54 reachable symbols; indirect callback targets and runtime data remain manual/hardware checks.

Application: **5,052,480 bytes**, within the 6 MiB application partition. SHA-256: `bd877b428162ac3c10dbda4c08b75f325c4eb94d0c721704e8a3e082d68fb766`.

[Actual native screenshots](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/docs/CONSOLIDATED_NEXT_PREVIEWS.md) · [Artifact/source manifest](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/consolidated-next/manifest.json). Final application and ELF are copied into `build/consolidated-next/`. **No flash was performed.**

## Settings keyboard follow-up

Fixed the keyboard anchor: LVGL defaults keyboards to bottom-center, while the settings redesign supplied top-left coordinates. The keyboard was therefore outside the display despite its hidden flag being cleared. It now uses an explicit top-left anchor. Fields also accept focus and ordinary/long clicks, and the keyboard detaches before category fields are deleted or rebuilt after Save. Done/Cancel restores the full pane and detaches the target.

Native pointer regression passes for all **17 editable text fields** across the settings categories: opening, actual rendered Q-key taps, draft updates, masked credentials, repeat/long taps, Done/Cancel, visible keyboard/field/Save bounds, category changes and successful-save rebuilds. Existing save-hook/late-revision tests pass. The full firmware build and display placement audit pass again. Hardware touch and actual stored-setting readback remain untested; **not flashed**.

## Authorized flash follow-up

Latest keyboard-fixed application (`bd877b428162ac3c10dbda4c08b75f325c4eb94d0c721704e8a3e082d68fb766`) flashed to the verified ESP32-P4 bridge, application offset 0x20000. Esptool hash verification passed, followed by a hard reset. Startup capture contains one POWERON boot, expected ELF prefix `9604e62d4`, cache-safe display enabled, 5007 ms splash, Wi-Fi connection and WSJT-X listener. No logged panic, assertion, watchdog, brownout or UI stall during the 45-second capture. The display probe recorded one startup white candidate; this does not establish an observed physical flash. Physical settings typing/save confirmation is pending.

## Maritime illustration consistency follow-up

Missing/unhandled AIS vessel types formerly used a native line symbol while supported types used family artwork. Added an original editable unspecified-vessel SVG, prepared into the same embedded 540×176 asset format as other families. It is explicitly illustrative and does not infer vessel class. Maritime Overview Featured Vessel now uses this shared registry instead of its old line sketch; it only replaces the image when the reported family changes. Native checks cover all family assets, 27 metadata/type switches with constant widget count, and existing Maritime lifecycle/interaction regressions. Full firmware build passes; latest unflashed artwork image and previews are archived in `build/maritime-art-20261110/`. The previously flashed keyboard build remains separately archived in `build/consolidated-next/`.

Maritime artwork update subsequently flashed on user request: app SHA `49b9812bb4a1b65d8d257edcea924b0565eb920676ea3787abc6de81929a27df`, application 0x20000, esptool hash verified/reset. The 35-second capture has one startup, expected ELF prefix `a748bb90f`, 5007 ms splash and no fatal markers. Physical artwork/touch confirmation pending.
