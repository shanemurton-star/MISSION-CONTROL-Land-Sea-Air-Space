# My POTA DX entity explorer — 2026-11-25

Hunter DX and Activator DX now open the same native 1024×600 LVGL explorer instead
of a description-only popup. Existing metric totals, account settings, refresh
credentials, QRZ synchronization and other My POTA drilldowns remain intact.

## Data and meaning

The signed-in POTA web stats component uses:

- `GET /user/stats/hunter/park?grouped=1`
- `GET /user/stats/activator/park?grouped=1`

This is compatibility with the observed official client, not a published
third-party API contract. Existing personal account authentication is reused;
there are no new accounts, services, subscriptions or Mac runtime processes.

The decoder accepts the observed column/locations/park-array structure, plus
flat park objects. Entity names and park references come from POTA. Each credited
park is counted once per entity, even when it appears in multiple locations;
conflicting duplicate totals reject the update. Activator rows require a positive
completed-activation count; incomplete attempts do not earn entities. Invalid,
truncated, paged or oversized summaries do not replace the previous snapshot.
The award total and park-summary entity count are compared; discrepancies are
shown rather than forcing the datasets to agree.

The right-hand list contains **partial QRZ-linked POTA history**, not an official
POTA QSO ledger. Exact park references from the selected official entity are
joined to the existing role-qualified QRZ sidecar. No country is inferred from
the other operator's callsign. A unique QSO involving multiple matching parks
appears once, with its number of park credits in the detail view. Official QSO
credits and linked unique QSO counts are deliberately labeled separately.

Individual official POTA QSO access has not been established by the grouped
summary endpoint. No QSO rows are synthesized from summary counts, and absent
local records do not imply zero official QSOs. Historic renamed references are
not guessed; unmatched records remain outside the exact-reference join.

## Interface

- Shared borderless navy surfaces, centralized typography, centered metrics,
  canonical Wi-Fi-to-Settings control and back navigation to My POTA.
- Entity search with keyboard, name/QSO-credit/park-count sorting and five rows
  per page; no widgets proportional to the full record count.
- Five linked contact rows per page, date/time in UTC, park, band and mode.
- Contact detail with actual stored callsign, precise UTC, band/mode/submode,
  sent/received reports and matched park-credit count.
- Secondary source help; explicit no-record and retained-data error states.

## Runtime and storage

`pota_account_park_stats` is worker-only and uses the existing account-operation
mutex, credential renewal, TLS verification, memory admission and shared network
gate. Only these grouped reads get a 512 KiB response cap; existing account
requests retain their 32 KiB cap. Response JSON is freed after normalization.

The explorer requests data on demand, reuses summaries for one hour, and guards
manual/failed network attempts to at least 60 seconds per role. Search, sorting,
selection and paging reuse the snapshot instead of refetching a healthy summary.
A failed source or busy account retains available cached data; Refresh retries
within that budget. There is no new always-on feed. Transient network/memory failures retry only
while this explorer is open, at least 60 seconds after the prior attempt ends.
The worker publishes the monotonic retry deadline; UI ticks do not invent a
countdown or bypass the transport gate. A busy SD read can retry locally after
30 seconds without refetching a healthy summary. Closing the page cancels those
UI-driven retries.

Official summaries are atomically cached via the existing SD helper:
`pota/dx-{callsign}-{hunter|activator}-v1.json`. The envelope validates station,
role, schema and update time, including offline loading before time sync. It
contains park statistics only—no login tokens or passwords. The existing QRZ
binary sidecar, credit provenance and logbook formats are unchanged.

Bounds: 512 entities, 10,000 provider park rows, 512 KiB provider JSON per role;
two normalized role snapshots in PSRAM. Exceeding a bound is an explicit failure,
not a silently capped complete result. Linked-contact work is bounded by the
existing 100,000-relation limit. SD work runs outside LVGL; no SD lease is held
while requesting network access. Closed pages delete their timer and widgets;
an in-flight worker may finish the bounded snapshot/cache operation.

## Verification and artifacts

- `test/host/test_pota_dx.py`: actual decoder and QRZ join; grouped/flat shapes,
  duplicate locations, invalid/paged response retention, completed activations,
  entity search/sort/paging, exact role/operator joins, multi-park deduplication,
  contact paging and four-digit ADIF UTC precision. ASan/UBSan.
- `test/host/test_pota_dx_cache.py`: actual cache helpers; station/role isolation,
  malformed timestamps and sizes, restore and failed-save retention. ASan/UBSan.
- `test/host/test_pota_account.py`: existing authentication/device/renewal tests
  plus 40 KiB authenticated stats responses and the 512 KiB boundary rejection.
- Native `pota_dx_ui_test`: entity, contact detail, keyboard, help, retained-error
  and no-linked-record states, bounded layouts and 20 teardown cycles.
- Existing POTA history, recovery and native history UI regression tests pass.

Actual LVGL fixture renders: `build/pota-dx/previews/`. These are real widget
screenshots with explicitly illustrative test data, not live personal readings.
Full firmware build, cache-safe display audit and hardware observations are
recorded in the build manifest/logs after final deployment. Actual provider
response compatibility, touch and first cold-open behavior remain hardware
checks until observed. Existing POTA authentication storage must not be erased
or reinitialized during this application-only flash.

Deployment: application-only flash hash verified, factory boot ELF
`8cf47ef2d6af2c38` confirmed. The existing saved POTA session restored successfully
(71 used /1,945 free credential-store entries). Splash completed with no captured
panic. The first on-panel entity fetch and physical touch checks are pending.

Cold-open observation: the first on-panel grouped lookup timed out after30s
waiting behind the regular POTA service's shared transport lease. No provider
summary was received in that attempt. The follow-up adds the bounded active-page
retry above and distinguishes a busy account operation from rejected credentials.
Cached QSO details remain clickable during an update. Native retry-boundary and
busy-account/no-extra-request tests pass; actual provider decoding remains a
first-successful-fetch check.

Retry update deployed2026-11-26: application-only flash hash verified; factory
ELF `06333e5516a0b25f` booted, the saved POTA account restored, and splash
completed without a captured panic. Current artifacts: `build/pota-dx-retry/`.
First successful grouped provider response and physical touch check remain
pending; the initial shared-queue timeout is not claimed as a data-access test.
