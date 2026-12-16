# My POTA — automatic QRZ link (2026-11-18)

> December 3, 2026: Parks Hunted and Parks Activated now use signed-in POTA summaries only. These two pages no longer link QRZ contacts or dates. See [MY_POTA_OFFICIAL_PARKS.md](MY_POTA_OFFICIAL_PARKS.md). Other history metrics retain their existing source meaning.


This supersedes the import-only default described in MY_POTA_METRIC_DRILLDOWNS.md. File imports remain optional. No SD removal, Mac server, new account or additional subscription is required for a station whose QRZ Logbook API is already configured.

## Automatic data path

1. The existing QRZ worker fetches lossless ADIF through its saved Logbook API key and normal 250-record pagination/network gate.
2. A new QRZ-specific POTA source backfills previously discarded structured POTA fields once. It uses a local zero cursor for that scan without prematurely resetting the existing saved QRZ cursor. A successful full scan is marked in the checked SD generation; failed automatic backfill attempts have a one-hour budget, while explicit existing Full Sync remains available.
3. After ordinary logbook import, the raw QRZ ADIF backup is indexed into a separate operator-bound POTA sidecar on an external-stack worker. The existing logbook schema/records are not rewritten to add park fields. QRZ cursor NVS work stays on its original internal stack.
4. Later ordinary incremental syncs merge new attributed QSOs with the saved POTA relations. Retries are deduplicated; batches without park attribution do not erase the previous history. Full Sync replaces the QRZ-specific snapshot, allowing corrected/deleted attribution to be reflected. Manual imported history remains a different source.
5. The explorer defaults to **QRZ-linked logbook** and its lower action is **Sync QRZ**, not an ADIF upload requirement. On first use it explains the automatic backfill. UI revisions refresh when indexing completes; footer timing comes from the real QRZ worker. QRZ also starts in the existing background warm-up loop once configured, so the Logbook/POTA pages need not stay open.

Only explicit POTA_REF / MY_POTA_REF (or SIG=POTA/SIG_INFO and corresponding own fields) establish park attribution. Station matching remains exact; portable variants and other operators are not silently adopted. Unknown park attribution is not reconstructed from comments, callsign/time proximity or live spots. The page is QRZ-linked local evidence, not the official POTA credit ledger. QSO dates, counts and qualifying activation status are not taken from park-wide metadata.

The QRZ source has its own versioned/CRC generation slots (`<station>-qrz-{0,1}.ph1`), distinct from manual ADIF and park-summary snapshots. It inherits the existing 10,000 role-qualified park / 100,000 park-QSO relation capacity and recoverable commits. An empty successful full QRZ scan is a known empty QRZ source, not a fabricated official zero. POTA indexing errors are shown separately and do not roll back a successful ordinary QRZ logbook import. Existing QRZ incremental polling sees new log IDs; old edited/deleted QSOs are reflected by Full Sync, not a claim of a new changes/deletions feed.

## Verified POTA metadata interface

The official POTA public website asset `/assets/index-BYs_cqcC.js` was inspected read-only. Its public park store calls `https://api.pota.app/park/{reference}` without account cookies. One successful real response for US-2958 returned Montgomery Bell, State Park, Tennessee, latitude 36.0912 / longitude -87.2807. The adapter validates exact reference, field types/lengths and coordinate bounds, and copies only park identity/geometry fields. Global `firstHuntDate`, `firstActivationDate`, first hunter, and unique hunter totals are deliberately ignored as personal history.

The same site uses `/spot/hunted/{callsign}` for spotting/hunted-state decoration. The verified KF8EFV response contained five current spotting entries, not a lifetime QSO/park ledger. It is not used to fabricate history or official credit.

POTA's [Public API information](https://docs.pota.app/api/index.html) describes public consumption but remains under construction, so the observed park response is treated as a validated, fallible interface rather than an undocumented guarantee of a lifetime-history API. [QRZ's developer guide](https://www.qrz.com/docs/logbook/QRZLogbookAPI.html) documents existing authenticated FETCH/paging; the user's already-configured subscription/key are reused. [QRZ lossless ADIF documentation](https://www.qrz.com/docs/logbook30/lossless-adif) describes retention of extra ADIF fields.

## Metadata caching and fairness

- Names/regions/representative park points are saved under the POTA SD history metadata directory and reused for 30 days.
- The selected park can be enriched automatically. A low-priority one-shot background job also scans at most 32 directory entries per warm-up scheduler pass and fetches at most one missing/stale park, so list metadata fills gradually without requiring individual taps.
- Admission is globally throttled to at most one uncached request per 30 seconds, with five-minute failure backoff; all requests use the shared network gate and a 64 KiB internal-memory reserve. Responses are capped at 8 KiB with a ten-second request timeout. No catalogue-wide burst or extra per-row UI request occurs.
- Normal weather, regional PSK, POTA live-spots and Solar scheduling is unchanged. Metadata work is outside tap/draw callbacks and outside the warm-up task itself, so it does not shift the existing launch deadlines.
- Region totals stay unavailable until all represented rows have region metadata. Missing names/coordinates remain usable references/contact lists; they are never invented. Park points are not contact GPS positions.

## Stability details

QRZ worker creation is now claimed under its existing lock so foreground and background starts cannot create two concurrent sync workers. Creation is deferred below 64 KiB internal free RAM. No new credentials are written to SD or logs. UI status copies use nonblocking snapshots rather than calling the blocking callbook credential getter. SD work and HTTP work own their leases separately. POTA sidecar indexing uses an external 12 KiB task and returns via an atomic completion flag; it does not perform NVS commits.

## Verification and artifacts

- ASan/UBSan model tests: initial backfill marker, incremental union/idempotence, no-attribution preservation, failed-merge recovery, full replacement, operator/source separation, known empty QRZ source, and actual verified public park JSON.
- Existing 10,000-park / 100,000-relation capacity test passes with the updated model.
- Native LVGL renders/tests pass with the automatic-source control, actual archived ADIF and verified park metadata. The preview is explicitly labeled a host/archive test, not a live QRZ connection.
- Original regional PSK/POTA owner schedules and background launch timing tests pass; existing Solar/Parks/Logbook regressions pass.
- Full ESP-IDF build and cache-safe display ISR placement audit pass. Hardware results are appended after flash/backfill; these build checks alone are not long-run stability certification.

Artifacts: `build/pota-qrz-link/`; native previews: `build/pota-history/qrz-linked-preview.png` and `qrz-linked-contacts.png`. The manual-import first-pass image remains archived separately.

## Remaining source limits

If a QRZ QSO lacks a structured park reference, neither QRZ callsign/date data nor public POTA totals can establish that missing relation. Official credited award/endorsement/session lists still require a supported itemized source. This update does not scrape authenticated POTA pages, guess endpoints or treat QRZ contacts as official POTA credit. Metadata is populated gradually; a newly indexed list need not have all names/maps immediately.

## Initial on-panel result

The first automatic image (ELF 5c43e1c1763cc77c) fetched 8,037 QRZ contacts through the saved key. Existing logbook import reported 9 new / 8,028 duplicate / 0 rejected. The POTA sidecar committed 230 role-qualified park records and 257 park-QSO relations, full backfill marker set. These are indexed QRZ attributions, not a claim of 257 distinct POTA-credited QSOs. The worker reported 996 bytes unused external stack; its follow-up stack allocation is increased from 8 to 12 KiB, preserving the internal transport reserve. Restart/persistence observations are appended after that flash.

## 2026-11-19 activation records and coverage refinement

Activations now defaults to the public POTA profile's `recent_activity.activations`,
not QRZ's own-park sidecar. The verified KF8EFV response reports US-1537,
Seven Lakes State Park, 2026-10-17, 11 data QSOs. The native preview uses that
actual response and separately verified park coordinates. These rows are recent
provider records; a truncated recent list is marked partial. Mode totals do not
create individual QSO identities. The unique-activated-parks drilldown groups
only the supplied activation records. QRZ evidence remains selectable separately.

OPERATING RECORD retains Total Contacts and replaces Attempts/Coverage with
US PARKS and OUTSIDE US. Outside US excludes the POTA US programme. Contacted
numerators count distinct hunted references recovered from the QRZ sidecar;
unknown/legacy prefixes are not silently assigned to another programme. These
are partial QRZ-linked records, not the official POTA credit ledger (the public
profile's 363 hunted total supplies no country split).

The public site ParkList-BlHcVgmc.js uses `/programs/locations` and
`/program/parks/{prefix}` without account cookies for its catalogue. A verified
540,772-byte response contains 248 programmes and 99,693 provider-listed parks:
13,062 US and 86,631 outside US. The US park-list response contains exactly
13,062 rows. Nested entity/location counts must NOT be summed again. These are
POTA-listed totals; no claim that every listed park is currently accessible or
active is inferred. `/park/all` currently returns JSON null and is not used.

The panel fetches the programme catalogue through the existing network gate,
with 64 KiB internal admission, 1 MiB response ceiling and 20-second timeout.
Only validated compact programme totals/prefixes are saved in two CRC-checked SD
slots. Refresh is weekly on opening My POTA, failures back off 15 minutes, and
the previous good catalogue remains usable. Contacted counts are rescanned from
the existing validated sidecar, never from all QRZ contacts on a tap. Missing
source data displays `--`; it never becomes an invented zero or live status.

A durable pending marker now protects each finalized raw QRZ batch until POTA
indexing succeeds. The next QRZ cycle retries it before any raw download/backup
can overwrite it. The indexing SD wait is 15 seconds, outside the UI thread, to
cover observed ~3-second contact-history reads. Replay is idempotent. Corrupt
markers stop replacement rather than discarding an unknown batch. Real hardware
contention/power-loss recovery still needs observation; native model tests and
build checks do not establish long-run or power-loss reliability.

Checks/artifacts for this refinement: `build/pota-operating-record/`. Native
screenshots include an explicitly illustrative My POTA stress-value fixture and
an actual-provider activation record; neither is a physical panel photograph.

## 2026-11-22 award lists and count clarification

The 214 US + 16 outside-US split is the 230 hunted references recovered from
QRZ, not the full official credited set. The aggregate POTA total is preserved
independently. A new persistent caption shows the provider credited total and
QRZ identified count together, explicitly marking the geographic split as
incomplete. The two geographic tiles now say “Partial QRZ / listed parks.”
No missing park is assigned to a country by subtraction. Full official hunted
references are not supplied in the public profile; the site's full user list
uses authenticated user statistics. This firmware does not acquire browser
cookies or invent full-history access.

The verified current public `/profile/KF8EFV` response supplies 12 named awards
and exactly 45 endorsements, grouped by award. AWARDS and HONORS now use that
same worker-owned cached public-profile adapter. The native lists provide
search, six-row pagination, issued dates and selected award details, including
scrollable endorsements and last-endorsed dates. Honors omits groups with zero
endorsements and retains the overall endorsement count. Truncated lists are
marked incomplete; wrong-operator and malformed records are rejected. These
records are never inferred from local QSOs. Certificates are not supplied.

Verified latest profile hunter total is 369 (the user's earlier on-panel view
showed 363); the existing profile update schedule is unchanged. The new UI uses
the panel's actual scoped profile snapshot, never the development fixture total.

Actual native render artifacts and tests are in `build/pota-awards/`, including
`pota-awards.png` and `pota-endorsements.png`. ASan/UBSan checks cover actual award
names/counts/dates, honors grouping, search, operator isolation and malformed
dates. Native LVGL lifecycle/bounds checks, existing QRZ/cache recovery and feed
timing tests, display cache-safe placement audit and full firmware build passed.
Hardware appearance/touch confirmation remains separate from these host checks.

Follow-up hardware check: the user initially saw empty Awards/Honors lists.
A captured restart verified factory/selected factory at 0x20000, running ELF
859aa2a7cf88f09c (the intended award-list image). A subsequent public-profile
load completed, and the user confirmed Awards/Honors now appear to be working.
No code change or additional flash was made in this follow-up. The initial empty
state's cause is not established; the restart/confirmation is not proof of a
specific loading bug fix. Logs: `build/pota-awards/running-build-check.log` and
`empty-awards-diagnostic.log`. Do not pursue unsupported official hunted-history
access beyond the existing partial QRZ interpretation.


## 2026-11-24 current bottom-row replacement

The incomplete US/outside metrics are replaced by Hunter DX and Activator DX
from the optional POTA account connection. Their values remain unknown until an
authenticated response is received. The old programme catalogue is no longer
requested by My POTA. See `POTA_ACCOUNT_CONNECTION.md` for current scope, credential
handling, verified tests and real-account checks still pending. Public awards
and QRZ-linked park/QSO history remain separate and unchanged.
