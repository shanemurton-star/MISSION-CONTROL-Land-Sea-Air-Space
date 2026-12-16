# Coordinated Mission Control refinement — November 9, 2026

This change implements stages A–F of `mission-control-next-polish-codex-handoff.md`. The six supplied references were opened before editing. Native LVGL previews are rendered at 1024×600 from production views/controllers with explicitly synthetic provider fixtures. No HTML/image-generation substitute is used. **Not flashed.**

## Shared visual coverage

`ui_theme.h/.c` remains the palette and border authority: blue `00BFFF`, navy page/card/inner surfaces, structural border **0 px**. Semantic page, section, hero, instrument, body, caption, table and dense roles reuse the existing Mission Control family; generated 44 px instrument and 14 px dense faces are in flash. Values fit through a coherent size ladder, rather than dropping directly from a hero to body size. Common native icons replace unrelated font symbols in Settings, the drawer and RF tiles.

RF Operations now has the requested 4×2 order: Solar, Band Activity, Parks, Logbook / Reach, My POTA, Contact Lookup, APRS. All eight tiles retain their actual model bindings and whole-tile navigation. Summaries do not fetch new data. Band totals retain **Reports / Last Hour** rather than an incorrect selected-mode claim. Logbook source is SD; My POTA only uses a profile matching the configured station. The inbox count is real or unavailable. Local and UTC dates/clocks remain independent.

Solar has six centered instruments, separate units, centered scales and informational category rails, with all ten bands/nine explanation actions retained. My POTA and Logbook use centered metric zones; Logbook retains five metrics/seven continents. Band Activity keeps all eleven bands/eight multi-select mode controls and the existing full-feed aggregate. Weather removes LOCAL WEATHER and centers the location vertically. Aircraft and Satellite profiles retain their actions/data, with the requested Profile & Status titles. Identity-only aircraft show unknown position/motion values, rather than default zero coordinates/altitude/speed.

Other modules retain the existing borderless theme and functionality. The accepted cache-safe/two-buffer display fixes, network manager, contact history index, and splash policy are preserved.

## Settings coverage

One persistent category rail, one scrollable form, one shared keyboard and bounded drafts. The lower categories scroll into view rather than shrinking touch targets. Save operations capture draft values and run in a worker; results carry category/revision, never widget pointers. Switching category or closing Settings does not navigate on late completion. Newer unsaved edits survive earlier saves. Secrets are masked, blank replacement fields are intentional, and successful saves clear entered secret drafts. A changed callbook provider/account requires its own password.

| Category | Bound settings/actions | Persistence/service |
|---|---|---|
| Wi-Fi | Scan, choose/type SSID, masked password, connect, result/error; saved network restored after failed connection | Existing ESP Wi-Fi configuration and app preferences; worker |
| Location & Units | Five-digit US ZIP, lookup, Fahrenheit/Celsius, current fallback location | app_state save, Weather/POTA/Satellite/Radio/WSJT-X/APRS location fanout; no forced Weather navigation |
| Alerts | Vessel alert/horn enable, volume 10–100, horn test, Grid Alerts preference/inbox; all saved-vessel passage/horn/camera/lead-time policies | Existing app-state masks/lead times and radio-spots preference; captured draft and worker Save; cooldown unchanged |
| Ham Station | Callsign, 4/6-character Maidenhead grid, RF-home/ZIP fallback | Existing radio station NVS setters; Signal Reach/APRS restart with station identity |
| AIS Provider | Masked key, reveal, live character count, fingerprint/saved status, replacement Save | Existing direct AISStream key setter; changed key takes effect after panel restart; no Mac |
| Contact Lookup | WSJT-X multicast address/port, NONE/HamQTH/QRZ, username/password | Existing listener and callbook setters; separate from Logbook credentials |
| Logbook | QRZ Logbook key, Sync Now, full resync, SD ADIF check/import, statistics/status | Existing read-only QRZ/local-logbook services |
| APRS | Enabled, server, port, radius, expiration; shared callsign/location | Existing APRS config; receive-only semantics retained |
| Fleet History | Enabled, 4–512 MiB budget (default 128), usage/drop/error status and retention/coverage disclosure | New `air_history` NVS namespace and existing SD ownership |
| Storage | Worker capacity/free/status refresh; explicit erase/format confirmation | Existing sd_storage mount/format; opening Settings never formats |
| Device & Firmware | Current image/version/partition/IDF, restart/reset confirmations | Existing app/Wi-Fi reset semantics; no invented OTA release channel |

The format/restart/reset confirmation uses a full-screen input-blocking scrim. Existing operational controls such as Trends, search, filters, park switching and profile/track actions remain. Page-local Configure/Settings/QRZ Link shortcuts are removed from the supported pages. Wi-Fi indicators are passive; the drawer's gear is the shared Settings route. Unreachable older settings callbacks remain in main.c for now and generate unused-function warnings; supported entry points are all routed through the new shell.

## Navigation and satellites

One 780 px drawer: independent MAIN/HAM scrolling columns, one white Mission Control title, active-page fill and fixed Settings/Screen off footer. Main RF and Ham RF intentionally share a destination, as specified. Aircraft retains contextual Fleet Watch. Supported real Maritime lake, vessel, waterway and station drilldowns remain on its operational page. Screen off calls the existing sleep/touch-wake flow.

Satellite scope names, pointing labels and leaders are no longer allocated. Eight native glyph/dot accents are assigned by NORAD catalog identity; surviving passes keep their colors across sorting/horizon changes. Released colors are reused. IN PASS badges use the identical palette value. Current geometry remains independent of future-pass prediction success, and profiles still resolve by catalog. Color does not imply transmitter availability.

## Removed functionality / dependency audit

- Removed HF Forecast controller, page, settings, startup workers/probes/diagnostics, include/global/teardown hooks and all HF/VOACAP shipping CMake sources/options.
- Unreferenced legacy overview raster art (including the old HF tile) is excluded from the shipping build and preserved as `legacy-overview-art.c` in the removal archive. Current Mission Control assets and native RF icons remain.
- Exclusive production sources are preserved under `test/archive/removed-hf`; older host HF research tools are explicitly marked historical in `test/host/README.md`, excluded from the current suites. The former mixed radio-band/HF-settings test now tests only retained band aggregation.
- Retained Solar's existing HF outlook heuristic, band aggregation, geodesy, station/grid, network, storage and navigation utilities. No new external library is required.
- Removed Maritime simulated demo route/flag/build entries and its exclusive renderers; archival sources are in `test/archive/removed-maritime-demo`. The real direct AIS+NOAA service and accurate Natural Earth asset remain.
- Reserved render telemetry slot 16 keeps old numeric page IDs stable. No old HF SD file or NVS namespace is automatically deleted. No user SD/NVS migration/wipe runs at startup.

## Fleet Watch and SD behavior

See [FLEET_HISTORY.md](FLEET_HISTORY.md) for the schema and recovery policy. Selecting a saved aircraft reads local history without a network request. Locate Now explicitly performs the existing global query. Edit focuses the friendly-name field; Remove uses confirmation and does not delete history. Eight saved identities, keyboard/search/error/identity-only states, profile and old recent-track access remain.

Received favorite positions are archived from the current regional feed and successful exact-identity manual lookups. Cached replay, identity-only results, absent position fields, invalid coordinates and stale reported positions are rejected. Legitimate provider-present 0,0 is allowed. Observation time is derived from valid seen_pos age and marked estimated; receipt time is separate. Current labels expire rather than remaining Live indefinitely after a manual lookup.

One low-priority PSRAM worker uses the shared SD mutex, a 16-item bounded queue, up to four same-aircraft observations per flush and six-record indexed pages. Reads are prioritized and revision-bound. The UI does no archive file IO. SD usage is re-inventoried after storage mount/format generation changes/errors. Full budget pauses writes, never purges; the worker retries at most once per minute, or after a settings change. SD errors do not stop live UI.

## Native visual comparison and deliberate differences

The supplied six targets and approved Mission Control style were compared with rendered pixels. Refinements corrected the Contact tile's overlapping identity/name, Fleet bottom controls being clipped, source-label truncation, missing glyphs, Solar unit/value alignment and Maritime connector status wrapping.

- Actual source badges/status text replace invented states in the art. Supported operational actions remain; Fleet includes confirmation-backed Remove, Save, Profile, Track and paging, which need space absent in the illustrative reference.
- Fleet displays six dense, color-separated records per page instead of the concept's three illustrative records. Absolute observation UTC is retained above the table; unknown times stay explicit. It does not claim complete flight history.
- Settings uses 11 comfortable scrolling categories and larger real input fields/keyboard. The concept's all-categories-at-once rail would otherwise reduce targets. Long field instructions scroll, and unsaved/error text replaces an illustrative “saved” claim.
- Icons are restrained native LVGL line drawings, not the mockups' shaded raster illustrations. Surfaces are flat navy, with no raster glow/shadow overlays. Existing flash fonts use Montserrat fallback for supported characters; this is not a new general-purpose CJK font.
- Maritime uses the actual affine Natural Earth map, not the distorted illustrative shoreline. The source raster is **564×264**; 2×/4× captures demonstrate visible pixelation. No extra high-resolution decode allocation or new tile backend was added. A 2×-dimension ARGB decoded map would increase the map buffer from about 0.57 MiB to 2.27 MiB; target memory/redraw performance of such an asset is not established. Existing zoom keeps that allocation bounded and glyph sizes fixed. Vessel family artwork is generic, not an exact ship photograph. No lock queue/berth/wave data is invented.

## Validation and limitations

Native UI tests cover current production renderers/controllers with deterministic fixtures, including loops/pooled object counts, drafts, masked secrets, late saves, keyboard/scroll, drawer callbacks, all band modes/continents, eight active satellite colors/badges and actual Maritime pointer drag/overlap selection. Storage/model tests cover 12,000 streamed records, restart/paging, partial/corrupt tails, batching/dual summaries, exact identity, position validity, observation/receipt age, duplicate/stale/sampled records and budget/no-SD paths. Relevant retained model tests and default/2 px theme-variant regressions are run separately.

The firmware is fully compiled and linked for ESP32-P4 with the accepted display trial enabled. The cache-safe display ISR placement audit is run on the resulting ELF. See the release manifest/logs for the final binary hash, size and test totals.

**Hardware checks are pending because this change must not be flashed yet.** Host Settings save hooks do not prove actual Wi-Fi/NVS/provider persistence. Physical SD removal/full-media behavior, FAT power-loss durability, SD/logbook contention/latency, repeated sleep/wake and target touch/render performance require panel testing. The initial archive inventory uses the existing shared SD lock; extremely many old aircraft directories can lengthen that first scan. Journal filesystem/fsync behavior on the actual card is not inferred from host success. Some older unused callbacks still produce compiler warnings; they are not newly connected product paths. No serial/hardware acceptance or white-flash cure is claimed by this visual change.

## Final recorded result

- Full ESP-IDF 6.1 ESP32-P4 link: PASS; image 4,877,472 bytes, 1,413,984 bytes / 22% free in the 6 MiB app partition.
- Native UI suites: 15/15 PASS; 2 px theme variant: 8/8 PASS; retained model suites: 10/10 PASS.
- ASan/UBSan archive/geometry/palette tests: PASS, including 12,000 records and batch summaries.
- Theme/removal source guards: PASS. Display ISR code placement: 11 required / 54 reachable symbols PASS; indirect callback/data runtime checks remain pending.
- Image SHA-256: `bb033cf85f23cecaa522f281e364808da38964f000f6e3a977f4249e941fb844`.
- [Release manifest](../build/next-polish-20261109/manifest.json), [all native previews/reference comparisons](../build/next-polish-20261109/PREVIEWS.md), [changed-file inventory](../build/next-polish-20261109/changed-files.json).
- **No flash or hardware acceptance performed.**
