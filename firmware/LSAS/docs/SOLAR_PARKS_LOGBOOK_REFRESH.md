# Solar, live POTA and Station Logbook refresh — November 8, 2026

Implemented the November7 handoff after inspecting its three concept images
and latest repository code. The concepts are composition guides, not production
assets or measurements. Existing services, models, credentials, request cadence,
source/status handling, data storage, shared navigation and recent history/TX
crash fixes are preserved. Maritime stays panel-only.

## Native presentation

Extended the existing `main/ham_observatory.c/.h` presentation helpers rather
than creating new service architecture. Native LVGL frames/labels/buttons/bars
use the same navy interiors, one-pixel shared Ham blue borders, existing fonts,
white headings and meaningful data colors as the accepted Observatory pages.
Controllers in `main/main.c` retain startup, snapshot/generation guards, source
states, formatting/calculations and callbacks. No new firmware dependencies,
bitmap backgrounds, timers, workers or framebuffers were added.

Solar preserves the configured callsign/RF ENVIRONMENT title and fallback,
NOAA source states, six formatted metric values, ten existing DAY/NIGHT bands,
all nine educational dialogs, local/UTC clocks, date and30-minute countdown/DUE
behavior. Three six-position category rails mark only the actual R/S/G category;
they are read-only, not sliders/percentages. No category is selected before data
exists. Heuristic band guidance is explicitly labeled Estimated band guidance.
The B-field value remains magnitude, not Bz. Existing thresholds/colors remain.

Live POTA retains the exact596×368 viewport and zoom, real existing-provider
tiles, frame-owned projection geometry, tile-generation leases, background-only
tile layer, cache invalidation, heavy-refresh/backoff and retained press/dossier
snapshot. Only frames, static labels and pooled nearest-row presentation changed.
Five rows align reference/activator, miles/compass, mode and formatted frequency;
mode dots match the CW/phone/digital/other legend. The same total_active,
loaded-spot100MI and projected ON MAP calculations feed the three counts. ON MAP
still precedes the safe-hit-target edge margin. All32 marker hit targets and up
to six reference labels remain supported. Counts fit larger values; long labels
ellipsis safely while dossiers retain their complete source data. Reference,
HOME and ring labels get small dark backings on the existing light tiles. Ring
radii/fit rules are unchanged; labels move above their respective rings to
avoid colliding with each other. OSM attribution stays above markers.

Logbook retains five metric actions, seven continent actions in NA/SA/EU/AS/AF/
OC/AN order, exact counts and percentages, first eight source-order band/mode
buckets and first six recent contacts. Bars are relative counts normalized to
each displayed group's maximum, with an all-zero safeguard. Percentages retain
the original denominator/float rounding, including unknown-continent records;
they are not rescaled to force100%. Recent dates display YYYY-MM-DD without
changing values/order. Source/sync details retain their complete original text,
with a two-line status area. Unavailable values stay --; known empty data is0.
QRZ LINK, SEARCH CALL, browser/detail/breakdown/import flows are preserved.

## Actual previews

Archive: `build/solar-parks-logbook-5dv6rkvq/`.

- `solar-observatory-preview.png`, `solar-disturbed-preview.png`,
  `solar-unavailable-preview.png`
- `parks-observatory-preview.png`, `parks-empty-preview.png`,
  `parks-missing-map-preview.png`
- `logbook-observatory-preview.png`, `logbook-empty-preview.png`,
  `logbook-large-preview.png`

These are actual1024×600 native LVGL renders captured from the normal host
partial-display flush output. Values, station name and spots are explicitly
marked PREVIEW FIXTURE, not current user measurements. POTA's map uses twelve
real, cached OSM tiles at the unchanged zoom6/viewport geometry; sample spot
records are test fixtures. The tiles were downloaded once for host preview
only. They are not new firmware assets, a dark provider or a runtime Mac service.
Production renders the existing service snapshots and acquired map generations.

## Checks completed

`solar_parks_logbook_test` compiles the actual main.c Solar model/refresh and
POTA map/refresh/dossier code with host provider fixtures and real tile owners.
New presentation/test code runs under ASan/UBSan; LVGL uses the existing host
build. The extracted controller is not a hand-copied approximation.

- Solar: all ten day/night grades against actual model; category0and5; good/
  disturbed data; current/cached/loading/offline/waiting; countdown/DUE; clocks;
  all nine actual explanation open/close callbacks; repeated status updates
  without object growth; ten page lifecycles, fewer than240 objects.
- POTA: exact map dimensions, actual PNG tiles, current/transient/stale acquired
  generations, rejection after home changes, retained leases after publisher
  replacement, repeated installation/cache cleanup/navigation; correct copied
  dossier during a deferred feed update and while open; all five nearest-row
  actions;32spots including overlapping and edge markers, ON MAP versus visible
  margin semantics, long references, mode colors, empty/map-unavailable states,
  attribution foreground order. Fewer than300 objects after the marker pool
  fills, stable repeated refresh and ten lifecycle cycles. Existing projection
  tests additionally cover dateline, invalid data, zoom-independent geometry and
  range fit; tile-owner tests exercise concurrent retain/release and adoption.
- Logbook: five metrics and all seven continent callback identities, empty/
  unavailable/large values, unknown-continent denominator, safe bar normalization
  at UINT32_MAX, eight band/mode rows, six recent rows, long labels and source
  text, repeated refresh without growing objects; ten navigation cycles and
  fewer than240 objects. Existing stats/query tests pass, including state
  ceiling/aliases, generation, paging, ties, reverse navigation and filters.
- Native header/navigation targets are48pixels high; metric/row targets are at
  least44pixels. Bounds checks include headers, footers and labels. Intentional
  tile overhang is clipped inside the unchanged map viewport.
- Existing Ham style, RF/Mission, Aircraft, Signal Observatory, previous three
  Ham pages and standalone Maritime regressions pass. MY POTA, Band Activity and
  Contact Lookup renders are byte-identical to the accepted archive. RF/Mission
  hashes remain3e83dcb6... andc1aa882e... respectively.
- Recent contact-history worker/index/cache, actual storage/checksum, Wi-Fi TX
  fault injection and RX ownership regressions pass. Their source files are
  byte-identical to the accepted reliability build.

Preservation audit against `build/solar-pota-logbook-before/main.c`: Solar's six
model/color/detail helpers and both explanation callbacks are unchanged. POTA
service refresh/backoff, dossier/copy/close, compass/frequency/mode functions are
unchanged. Logbook continent, metric, search, import, QRZ and contact-detail
callbacks are unchanged. Logbook's full source/sync/status/generation gate and
remaining refresh branches are identical after replacing only stat presentation
with the new renderer. No service/model/SD format files were modified.

Reproduce:

```
env DEVELOPER_DIR=/Library/Developer/CommandLineTools cmake --build build/ham-ui-host -j8
build/ham-ui-host/solar_parks_logbook_test build
```

Host POTA previews require the twelve cached tiles in `build/pota-preview-tiles`.
The host test does not perform network requests. Existing pure projection and
tile-owner tests do not require tiles/network.

Full ESP-IDF6.1 linked firmware build passed, application0x489a20bytes,24% of
application partition free. Existing unused legacy-code/Kconfig warnings remain.
Firmware SHA256:
`886cf531ec6fda9bbe592aa6e07389d09167c282d1555b5b34310685cb09302f`.

Flashed and hash-verified to the known ESP32-P4 panel under the user's separate
standing auto-flash instruction. ELF `7ec53e16bc1a4f84`; the 120-second startup
capture completed with one expected POWERON reset, a 5,046 ms splash and no
additional reset, panic, assertion or watchdog. User confirmed Solar metric
explanations, POTA park rows/MY POTA, and Logbook total/continent drilldowns and
Search look right and remain responsive without rebooting.

The capture is not a clean latency/network bill of health: Solar had a 1,100 ms
steady render and UI delay reached 1,002 ms. At 62 seconds internal free memory
was 37,011 bytes, sampled minimum 30,111, largest block 19,456; PSRAM free was
28,382,376 bytes, RX rejections zero. Eight recoverable allocation attempts were
reported, and an Aircraft cache save returned NO_MEM. QRZ and AIS had TLS
connection failures; AIS subsequently reconnected and subscribed. No causal
link to the presentation changes is established. Logs are archived alongside
the image. These observations remain follow-up stability concerns.

Native host rendering does not establish physical touch timing,
target-decoder memory peaks, real-provider failures/late results, all live tile
replacement cases or multi-hour stability. Those remain hardware limitations;
unchanged async browser/provider code was not newly fault-injected end-to-end.

Follow-up: user subsequently reported a frozen POTA hamburger drawer, so the
initial acceptance does not establish stability. Captured another 90 seconds
in `pota-menu-freeze.log`. Capture begins with POWERON; whether the user reset
before capture is not confirmed. No additional reset/panic/assertion/watchdog
appeared. LVGL heartbeat continued; peak 1,069 ms Contact render and 1,047 ms UI
delay were observed, not a recorded POTA hang. At 62 seconds internal free was
79,675 bytes (sampled minimum 66,059), largest block 31,744, RX rejections zero.
User retried POTA hamburger, menu scrolling and Ham Radio Overview and reported
"It works now." Freeze remains intermittent and unresolved; no firmware change
or reflash was made based on this non-reproducing capture.
