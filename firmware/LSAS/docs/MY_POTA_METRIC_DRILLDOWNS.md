# My POTA metric drilldowns — 2026-11-18

Status: this documents the original import-first pass, which was subsequently flashed. The automatic QRZ-linked follow-up supersedes its default workflow; see [MY_POTA_QRZ_AUTOLINK.md](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/docs/MY_POTA_QRZ_AUTOLINK.md).

## Access and input audit

The existing `pota_service.c` `/stats/user/{callsign}` profile supplies aggregate counts, not itemized hunted parks, QSOs, activation sessions, awards or certificates. No additional provider/network request was added. No authenticated page, account cookie or private endpoint was scraped.

The official [POTA Hunter Guide](https://docs.pota.app/docs/hunter_guide-english.html#logging) states that POTA credits come from activator-submitted logs. Local QSO attribution therefore must not be displayed as official credit. The [ADIF 3.1.5 specification](https://www.adif.org/315/ADIF_315.htm) defines POTA_REF, MY_POTA_REF, SIG/SIG_INFO and MY_SIG/MY_SIG_INFO. These support a real, permitted personal-file import now.

No supported personal-history machine API/authentication/limits were verified. Search results suggest a My Stats CSV export exists, but an actual account export and authoritative schema have **not** been obtained/verified. There is deliberately no guessed `hunter_parks.csv` parser or claimed official history retrieval. The awards documentation URL returned HTTP 403 during this audit. Next input for an official-export adapter: a real unmodified account export, with its origin and intended scope. A summary export alone cannot unlock QSO records.

The previously supplied `kf8efv.459347.20261015015429.adi` was processed through the production importer on the host: **7,311 QSO records examined; 228 attributed local QSOs/relations; 204 distinct hunted references** for exact station KF8EFV. Other records are not treated as POTA contacts. These are an old partial local snapshot, not the current credited POTA totals. Park names, regions and park coordinates are absent from that ADIF.

## Functional experience

- All eleven My POTA metric actions now route into a source-aware native explorer/access state; overview data and official aggregate calculations are unchanged.
- Parks Hunted: six-row paged list, case-insensitive name/reference search with a working keyboard, region filter when metadata exists, last observed/name/reference/contact-count sorting, selected reference/name/region/first/last observations, List/Map and source selection.
- Selection uses station + source + park reference + role, not a row slot. Local QSO identity is independent of park relation identity. P2P/multi-park records use separate hunted/own relations without inflating the cross-role unique QSO count.
- Contact history: paged newest-first UTC records for the selected park; band/mode filters; detail overlay with callsign, UTC date/time precision, band/mode/submode, signal reports, station, park and stable record identity. The underlying logbook is not modified. Summary-only imports show “Contact records not loaded” and have no dead View Contacts action.
- Back from contact history preserves the park query, selection and page. Closing/reopening the most recent metric for the same station restores its query. Different station/source data are cleared immediately; portable variants are not silently merged. The current filter dropdown selections are retained.
- `?` retains secondary metric explanations. Settings/Wi-Fi remains available through the canonical header control; UTC updates by minute.
- Unknown dates/counts/regions/coordinates stay unknown. Total loaded parks, filtered park rows, unique local QSOs and park-relation counts have distinct semantics. Summary sums are labeled **REPORTED PARK QSOs**, not unique contacts.
- Imported histories show import UTC date and Manual import, not a made-up remote refresh. Active errors/missing filenames appear in the footer. No feed request rates, source statuses, official profile totals or existing settings were changed.

## Coverage by metric

| ID | Metric | Delivered / exact limitation |
|---|---|---|
| 9 | Unique Parks Hunted | Functional imported local parks explorer, contacts and metadata-capable maps; actual 204-reference test dataset. No official-credits claim. |
| 8 | Park Coverage | Same explorer in map mode with supplied region counts/filtering; selected park map. No catalogue denominator/percent, and no claim that missing-location parks are plotted. An all-parks simultaneous coverage map is not included. |
| 2 | Hunter Contacts | Hunted park selection → actual local contact history and band/mode filters. Cross-park callsign/date QSO searching is not included. |
| 3 | Hunter Density | Per-park counts sorted most frequently worked first; source-local park-QSO/park denominator, unavailable if denominator/counts are unknown. No profile/local forced equality. |
| 10 | Unique Parks Activated | Separate own-operating-park explorer from MY_POTA_REF or MY_SIG attribution. Local operating evidence is not successful/credited activation status. |
| 5 | Activator Contacts | Own-park selection → local activating contact rows, distinct from contacted park relations. Actual supplied file has no own-park attribution. |
| 6 | Total Contacts | Both roles in one explorer; unique local contact IDs and canonical park references deduped across roles, rows remain role-qualified. The overview’s official aggregate remains untouched. |
| 4 | Successful Activations | Own-park evidence explorer with explicit **NOT VERIFIED SESSIONS** label. Qualifying session list blocked: no official sessions/status input; no arbitrary local success inference. |
| 7 | Activation Attempts | Same explicit evidence view. All official attempts include successes; no inferred failed-activation count. Official attempt/session rows are unavailable. |
| 0 | Awards | Dedicated itemized-access state, no invented award rows/certificates. Requires verified award names, levels, issue dates/source. |
| 1 | Honors / endorsements | Dedicated itemized-access state; requires verified award grouping and endorsement details. No estimates presented as earned. |

This is not a claim that all eleven official itemized datasets were retrieved. Derived activation-session candidates, issued certificates, official credits reconciliation, explicit alias management, and global cross-park contact search remain outside this pass.

## SD imports

Use the current station callsign; filenames replace `/` with `_`, while file headers/record matching preserve the full callsign. Different stations have separate files and strict header binding. No automatic historical `K-` → `US-` conversion or name-based reference merging occurs.

### Local ADIF (working with the supplied real file)

Place the original, unmodified file at:

`/missioncontrol/pota/KF8EFV-history.adi`

Open My POTA → Unique Parks Hunted → source **Local ADIF** → **Import SD**. A ready-to-copy, unchanged file is staged at `build/pota-history/sd-import/missioncontrol/pota/KF8EFV-history.adi`. It has not been copied to the panel/card.

Supported fields: STATION_CALLSIGN (required exact station binding), CALL, QSO_DATE, TIME_ON (HHMM or HHMMSS, explicit minute precision), BAND, MODE, SUBMODE, RST_SENT, RST_RCVD, POTA_REF, MY_POTA_REF. SIG_INFO is interpreted only with SIG=POTA; MY_SIG_INFO only with MY_SIG=POTA. Comma-separated multiple park references are retained as relations. QSO dates/times must be valid; no fictitious 1970 or midnight from a missing field. CALL/date/time and attribution lengths are checked. Unknown large COMMENT/NOTES fields are skipped using their actual ADIF lengths. Comments and nearby live spots never establish attribution.

Missing/other STATION_CALLSIGN records are not adopted under the configured station. Zero attributable records, empty/truncated/malformed files and invalid supported fields fail the import and retain the prior history. No merging into or destructive migration of the existing logbook occurs. New QRZ syncs do not automatically update this manual sidecar; reimport an updated attributed ADIF when desired.

### User park summaries / metadata (app-owned schema, not an official CSV claim)

File: `/missioncontrol/pota/KF8EFV-parks.jsonl`

Each JSON object is one physical UTF-8 line; JSON-escaped newlines are allowed in strings. Optional BOM on the header; maximum line 2,047 bytes. Schema 1 requires this header:

```json
{"format":"mission-control-park-summary","schema":1,"station":"KF8EFV","completeness":"partial"}
```

Each row requires `reference` and `role` (`hunted` or `activated`). Optional fields: name (95 bytes), region (47 bytes), contacts (nonnegative integer), first_date/last_date (YYYYMMDD), latitude/longitude (both together, valid decimal degrees). Omit unknown fields; a supplied 0 contact count is distinct from unknown. Duplicate reference+role rows fail validation rather than double-counting or guessing which count is authoritative. A source-reported region string is one region label; multiple locations are not expanded into duplicate parks.

These are **user park summaries, not verified official exports or credits**. There is no `official=true` mechanism. Summary counts do not generate QSO identities, bands, modes, reports or contact buttons. When the same exact reference exists in a summary for the same station, its name/region/representative coordinates may enrich the local ADIF view; counts, dates and credit semantics are never joined across sources. Metadata acquisition/verification is the remaining input for names/maps on the actual 204 ADIF parks. Do not rename an unknown CSV to JSONL; an official-format adapter needs an actual export fixture first.

## Store, capacity and scheduling

New `pota_history.c/.h` provide the pure streaming parser, store, compact query indices and model. The schema uses explicit little-endian fields, checked strings/bounds, UTC precision, header/record/payload CRC32 and exact operator/source binding; it does not read raw compiler structs from SD. Two generation slots plus a checked temporary candidate retain the last valid generation on interrupted/bad imports. Read CRC failures trigger one bounded revalidation/fallback pass. Validation is cached by path/full header/file size/mtime for the single worker, with visible record CRC checks as well. No NVS writes per record.

Capacity: 10,000 role-qualified park directory records and 100,000 park-QSO relations per source/operator generation. Local import dedupe tables + compact reference directory peak around 9.5 MiB PSRAM and are freed afterwards; the worst query name-sort indices are bounded to ~2.7 MiB plus optional reference/offset metadata indices. Full decoded lifetime QSO/park arrays and one-widget-per-record rendering are not used. Only six decoded list/contact rows and one selected park reach the UI.

One generation reserves 2,320,096 bytes for directory/header, plus 136 bytes per park relation (maximum 15,920,096 bytes; two generations ~31.9 MB; an import candidate temporarily adds a third generation, up to ~47.8 MB plus the input file). Summary-only files use the directory without fake relation records. More than the advertised capacity fails rather than silently truncating lifetime history. Region selector has a 128-label collection limit and a bounded options buffer; beyond that, exact complete region totals/selection are not claimed.

`pota_history_service.c` runs a coalesced one-shot worker (priority 2, 8 KiB external stack), with PSRAM snapshots and short publication lock. It owns SD work; UI callbacks only queue requests. CPU yields are inserted into long loops. No new network access or request scheduling. The SD lease is held across an import/query for generation consistency: competing SD users can return their existing busy/retry state during a large import. Import throughput, touch responsiveness under full SD load and actual SD-full/read-only/power-cut behavior need panel testing. The panel was not flashed for this work.

`pota_history_panel.c` builds reusable native LVGL surfaces with shared centered metrics, typography and canonical header symbols. Renders update only on a new view revision; application waits while a touch press is active. Search is debounced and later requests supersede stale worker publications. The My POTA aggregate timer avoids rebuilding its underlying page while the explorer is open.

## Visual review / remaining differences

All images below are **actual native LVGL 1024×600 renders**, not image-generation replacements. Compared directly with the approved concept: header/breadcrumb, three aligned metric axes, one-row toolbar, roughly 2/3 : 1/3 split, six list rows, selected row fill and borderless navy surfaces are implemented. Refinements corrected misplaced controls, an overlapping date/button region, small metric typography and close/keyboard lifecycle behavior.

Deliberate data/constraint differences:

- Shared installed Balanced fonts are retained, rather than introducing an unrelated font from raster artwork.
- Current datasets are local/partial, so labels say observed/local/reported instead of implying official hunted-credit dates or QSO completeness.
- Fictional Michigan-only artwork was not installed. For supplied Great Lakes coordinates, the existing registered Mercator/Natural Earth map is reused; other regions use the existing equirectangular world map with matching geometry. Missing coordinates remain unavailable. No new map feed or per-park fetch was introduced.
- The main Map view is a larger selected-park map, not an all-lifetime scatterplot. This is stated in the UI as PARK LOCATION.
- Accurate source/import controls and provenance occupy the footer; the illustrative VISUAL CONCEPT footer is absent.

Actual user-data screenshots:

![Actual imported park rows](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/actual-local-parks.png)
![Actual selected-park contact rows](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/actual-park-contacts.png)
![Actual contact detail](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/actual-contact-detail.png)

Clearly labeled fixture coverage (not user/live history):

![Summary-only park list](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/summary-list.png)
![Imported metadata with local contact records](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/fixture-local-with-map.png)
![Regional map view](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/summary-map.png)
![Filtered long UTF-8 name](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/filtered-long-name.png)
![Missing source / SD state](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/unavailable.png)
![Award access gap](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/award-access-gap.png)
![Search keyboard](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/pota-history/search-keyboard.png)

## Verification

- Production parser/store/query tests with AddressSanitizer + UndefinedBehaviorSanitizer: duplicate and multipark/P2P relations, strict own/contacted roles/operator scope, UTC precision, unknown fields, partial summary capabilities, source-separated counts, metadata-only joins, band/mode filtering, date/name/reference identity, corrupt/incomplete generation recovery, empty/malformed/truncated rejection.
- Capacity test imports **10,000 park records and 100,000 relations**, then queries the last four rows on page 1,667; sanitizer clean.
- Native LVGL tests: actual ADIF data, summary list, map and selected details, filtered UTF-8 long name, missing data, contacts, filters, award access gap, keyboard opening/typing/Ready, and 20 repeated teardown/reopen cycles.
- Existing Solar/Parks/Logbook native regression passes, including controllers, explanations, metric drilldowns, shared map lease/geometry and navigation.
- Full ESP-IDF 6.1 firmware build passes. Display cache-safe ISR placement audit passes (static audit; no physical certification).
- Hardware tests, removable-SD throughput/full/read-only/power loss, large-import coexistence with Contact Lookup and physical touch remain untested. No flash performed; no long-run stability claim is made for this uninstalled image.

## Changed files

`main/pota_history.{c,h}`, `main/pota_history_service.{c,h}`, `main/pota_history_panel.{c,h}`, `main/main.c` (metric routing + modal refresh guard), `main/CMakeLists.txt`, `test/host/test_pota_history.c`, `test/host/ham_ui/pota_history_ui_test.c`, `test/host/ham_ui/CMakeLists.txt`, and this report. Existing POTA live service, logbook records/schema, remote providers, Maritime panel-only operation and installed display/network fixes are preserved.
