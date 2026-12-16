# My POTA: official hunted parks — December 3, 2026

> Current scope: Parks Hunted and Parks Activated are now **official-summary-only**. Individual QRZ contact joins, contact buttons and linked dates were removed from both pages at the user’s request. The later section below supersedes the earlier QSO-link description.


The overview's Unique Parks metric used the public POTA profile, while Parks Hunted defaulted to a different, partial QRZ index. The lower-left source selector could switch to yet another imported dataset. Its small map showed only the selected park. Those were different scopes presented too similarly; neither 247/248 locally identified parks nor one selected marker represented the user's official 394-park total.

## Corrected data path

Parks Hunted (metric 9) now has a fixed authenticated POTA-account source. It reuses the existing Hunter DX worker, snapshot, station/role validation, saved JSON cache, authentication renewal, one-hour freshness and one-minute request admission. No new credentials, account endpoints, Mac service or provider subscription was added. The existing compatibility interface remains `/user/stats/hunter/park?grouped=1`, already used by Hunter DX; this is not claimed to be a published, guaranteed third-party API.

The official list contains actual credited park references and provider QSO-credit counts. Search, reference/name/QSO-count sorting and paging operate on that full summary, independently of QRZ coverage. Duplicate references are deduplicated; conflicting credit counts produce an explicit error. Unknown dates are not used as an official sorting option. A remembered pre-upgrade QRZ/import source is migrated to the official source with stale source-specific region/page/selection cleared.

The first metric remains the official POTA profile total where available, the second is the number of parks loaded from the account summary, and the third counts located matching results. If profile and account totals disagree, both are retained and the discrepancy is stated; the code does not force a match. A failed account read retains existing official cached data, and never silently substitutes a partial QRZ list. No total is hardcoded to 394.

QRZ supplies only separate, partial QSO history joined by the exact selected park reference and hunter role. A different local park's fallback selection cannot leak into the selected official park. Official park rows do not synthesize individual QSOs; unavailable linked details and dates remain unavailable. Existing local ADIF/summary/QRZ file formats and indexes are unchanged.

## Interface and map

- The lower-left source dropdown is removed from the shared history explorer. Its replacement is a read-only source label. My POTA's Hunted Parks cannot switch back to the inconsistent source scopes.
- **All parks map** shows all matching parks with verified coordinates, using the existing world asset/shared SD detail loader and native markers. It fits the collection while retaining the established fourfold zoom ceiling and shared image/marker geometry.
- The small right-side map remains explicitly the **selected park**. Its detail status is prefixed `Selected /`; it is not presented as the distribution of all hunted parks.
- The overview map reports the number located out of the matching park total. Missing coordinates are never inferred from callsigns, country centers, ZIP codes or live spots. Coordinates are representative park locations, not QSO GPS tracks.
- Geometry/name enrichment reuses the existing validated park-metadata cache. Worker reads are released in batches of at most 16 files. At most one missing park is offered to the existing globally throttled metadata loader per job; its 30-second successful and five-minute failed-request budgets remain authoritative. A round-robin cursor avoids repeatedly choosing the same missing background reference, while a newly selected missing park receives preference. The UI can request another pass every 30 seconds while geometry is pending; it does no SD/network work itself.
- Map snapshots hold at most 1,024 actual coordinate pairs. A larger located collection states that a map limit applies; list coverage is not reduced by this graphics bound. Source bounds remain 10,000 parks, as before.

The map/footer overlap found during native render inspection was corrected. Shared borderless styling, Wi-Fi/settings, return navigation, search keyboard, Awards/Honors, activation records and DX drilldowns are preserved. Other My POTA metrics retain their existing data meaning.

## Verification

Artifacts: `build/pota-official-parks/`.

- `test_pota_dx.py`: actual parser and new official-list adapter under ASan/UBSan, including a 394-park fixture, unknown coordinates without dropping official parks, scoped search/sort/paging, duplicate/conflicting references and the bounded 1,024-point map.
- `test_pota_official_service.py`: compiles the production official-list/local-QSO join adapter against a real temporary 248-park QRZ index and a separate 394-park official fixture. It verifies the 394 total, exact-reference QSO joins, no false QSO fallback for an unindexed official park, total discrepancies, unavailable storage and provider failures.
- Existing official DX cache scope/failed-save/recovery tests and local history recovery tests passed.
- Actual native LVGL history and DX explorers passed ASan/UBSan lifecycle, layout, search, source, empty/detail, keyboard and UTC tests. The former source dropdown is absent. Opening from remembered QRZ state is explicitly tested to request the new account source.
- Actual 1024×600 screenshots: `previews/official-parks-list.png` and `previews/official-parks-map.png`. These use clearly named deterministic fixture parks, not the user's actual account records. The latter was also rendered through the actual shared SD map worker with the prepared pack.
- Full firmware build passed with the accepted display configuration. Application size: 6,151,856 bytes; 139,600 bytes remain in the 6 MiB slot. Existing unrelated unused legacy-function warnings remain.
- Display cache-safe placement audit passed: 11 required and 54 reachable symbols. Indirect callback/data and physical sustained-runtime behavior remain hardware qualifications.

Application SHA-256: `91caf44e9b53b6cf0814c7ae9765c590af2771694093623d6e8d312b9bf54ead`.

The user’s live account response, actual located count, and physical touch behavior must be checked after the update. The fixture's 394 value is not claimed as a newly verified live provider response. SD map assets, credentials, saved settings and logbook data were not reformatted or migrated.

## Firmware deployment

The connected ESP32-P4 bridge was verified as `1A86:55D3`. Following the user's standing completed-build flash preference, only the archived application was written at `0x20000`; esptool verified the written hash and reset the panel. No bootloader, partition table, NVS credentials/settings or SD data was written by the flash. The previously working map build remains archived separately.

The startup log identifies ELF `79e3a2df6…`, matching the archived ELF, and reached the first displayed frame. Actual account totals and located counts are not inferred from the fixture; post-flash user checking of Unique Parks and All parks map is requested.

## Footer refinement — December 3, 2026

After the user confirmed the official-list behavior looked better, the two redundant account-source captions were removed specifically from the account-backed Parks Hunted page. The lower-right timing caption is empty and the lower-left source label is empty. Existing coverage/error messages remain available. The refresh control is aligned to the shared 12-pixel left margin, 248 pixels wide, and says **Refresh Park Summary**; its adjacent notice starts at x=272. The existing official-summary refresh behavior and request limits are unchanged. Its transient notice now says “Refreshing park summary…” rather than incorrectly describing an SD import.

Native render inspection and the existing ASan/UBSan history UI regression passed, including absence of both captions and actual button position/vertical text alignment. Full firmware build and final 11-required/54-reachable display audit passed. Actual updated native screenshots and archived binaries are in `build/pota-footer-polish/`; screenshots contain fixture data.

Application SHA-256: `e8df36f941c44a9279f7b969f408bba5fae23f0bf8f87c9aab25b6b0f1cefc62`.

The footer refinement was flashed application-only at `0x20000`. Written hash verification passed. A 35-second passive capture identified the expected running ELF `0452571c1…`, reached the first frame and completed the existing splash/provider wait without a critical error match. No settings or SD writes were performed by the flash. Physical visual acceptance remains the user’s check.

## Official summaries only — December 3, 2026

At the user's request, both Parks Hunted (metric 9) and Parks Activated (metric 10) now use the same fixed official-account summary explorer. Activated parks use the existing authenticated activator summary and completed-activation validation. Pre-upgrade public/import/QRZ selections migrate to the correct official role.

The park worker no longer reads or joins QRZ QSO history for either of these pages. The frontend also explicitly suppresses contact mode and contact buttons for account-backed park views, even if a stale supplied snapshot contains contact data. Linked-QSO first/last dates, unavailable-QRZ messages and partial-QRZ disclaimers are removed from these pages. Names, locations, official totals, search/sort/paging, all-parks maps and per-park POTA QSO-credit totals remain. Credits are plain summary values, not contact links. The Credits header was checked in a native render and fits without truncation.

The simplified footer and left-aligned Refresh Park Summary button are preserved. The refresh schedule, shared cache, account credentials and throttled map metadata loader are unchanged. Other Logbook/QRZ functionality and the separate DX entity explorer are outside this change and remain available; no local contact records were deleted.

The actual service-adapter test verifies official park totals remain independent of an existing 248-park QRZ index and that no individual QSO rows/dates are returned. Native ASan/UBSan checks cover both roles, stale-contact suppression, route migration, maps, layout and lifecycle; existing DX/parser tests pass. Full firmware build and final cache-safe display audit pass. Native fixture renders, logs and archived binaries are in `build/pota-parks-summary-only/`.

Application SHA-256: `4f2c15d1dde83f7ab4e60967e3ef3059a54dbd00945b9abaa7d7cef41fe57006`.
