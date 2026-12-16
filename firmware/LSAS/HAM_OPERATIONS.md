# Ham operating improvements

Requested October12: operating dashboard, contact/logbook intelligence,
opportunity highlighting and optional watchlist alerts, reception trends,
and practical APRS favorites/trails/centering. Implement incrementally with
device responsiveness checks; do not expand the HF model in this effort.

## First integration implemented (device verification pending)

- Ham Radio OPERATING tile links six cards: observed band activity, signal
  reach, solar outlook, current WSJT-X contact, grid opportunities and APRS.
  Existing HF page remains available from the Ham Radio drawer.
- Contact Lookup adds exact-call QSO count, latest local contact, LoTW/eQSL
  confirmation count, matching country-name/state/grid4 worked status and
  same-call band/mode history. QRZ upload is not counted as confirmation.
  QRZ/HamQTH state field is retained alongside existing profile/location.
  Country matches use supplied names, not inferred DXCC identity; no award
  completion claim. Unknown fields remain unknown.
- Independent priority1/6KiB PSRAM contact scan leaves the browser's results
  untouched. UI copies/results are nonblocking, SD acquisition50ms, scan
  checks5s budget every64records and yields; failures, checksum/read faults
  or stats-generation changes cannot report an unworked contact.
- Grid opportunities compare at most40 returned detail records to the local
  grid index. Four-character grids, duplicate suppression, max3displayed.
  Missing/truncated indexes are unknown, never new. Cached observations are
  labeled cached. Reception/spot evidence is not a promise of a usable QSO.
- Signal Reach TRENDS opens a chart and scrollable12-update table with
  receivers, reports, most-reported band and farthest distance. RAM only,
  this boot; distinct increasing snapshot timestamps, bounded rollover,
  per-callsign reset, cache replay/stale updates rejected. Overlapping windows
  are explicitly not new contacts. Plus sign preserves receiver cap semantics.
- Existing APRS FAV filter, favorite persistence, last-heard display, bounded
  station trails and map controls are reused, not duplicated.

## Verification

ASan/UBSan pure contact and reception-trend tests pass; existing logbook query
and APRS store regressions pass. Firmware build passes. Device behavior,
visual layout and new contact worker resource use need a test flash.

User verified the first integration readable/responsive after batch65 flash.
Trend clarification (October13, not yet flashed): one snapshot shows collecting
history, not a fabricated flat line. Two or more updates plot receiver and report
counts with explicit shared count range, UTC endpoints, oldest-to-newest order,
and a limit/overlap legend. Counts are returned observations, not estimated total
worldwide receivers. Modal remains a point-in-time view; footer says reopen for
latest updates. Bounded recording logic and cache replay rejection unchanged.
Trend ASan/UBSan regression and firmware build pass; visual check remains pending.

Follow-up before flash: Trends now has Refresh View, which copies the existing
nonblocking RAM snapshot, rebuilds the same modal, and never requests PSK data.
If the snapshot mutex is busy, an existing view is retained. Legend uses colored
dots. The Ham drawer links Operating Dashboard near the top and now scrolls so
every module remains reachable. Ham links activate on short click, not initial
press, to avoid navigating during scroll. Firmware build and trend regressions
pass; repeated refresh/Close and drawer-scroll behavior need device verification.

## Remaining requested work

- Callsign/entity watchlist with optional on-screen alerts, deduplication,
  expiration and clear observed/cached provenance. No audible alerts by default.
- Opportunity detail selection; reliable DXCC/state gaps where provider IDs
  exist, keeping worked vs confirmed independent.
- Regional reception trends and bounded SD persistence across reboots;
  avoid writing reception histories at packet rate.
- APRS favorite management/last-known presentation and further view polish,
  after regression checking the existing favorite/trail/map controls.
- Combined device navigation/touch/memory checks before further expansion.

No new RF transmission, autonomous QSO logging, credential namespace changes,
external message delivery, extra PSK polling or Mac dependency is introduced.

## Grid alert inbox, first stage (October13; not flashed)

Operating → Grid Opportunities / Alerts opens a scrollable inbox. Off by
default; checkbox saves one grid_alerts byte in existing radio_spots NVS.
Failed writes retain the old preference and show an error. No application
state blob migration or credentials change. Watching occurs only while
Operating is open; there are no global interruptions, sound or new worker.

At most eight RAM entries keyed by callsign/grid4/band/mode, using only the
existing40returned detail records. Only LIVE snapshots with report timestamps
at most15minutes old qualify; missing timestamps, invalid grids and incomplete
grid indexes do not create alerts. Newly worked grids remove entries. Cached
observations never create alerts; retained entries identify current feed status
and report age, not live transmission or guaranteed QSO availability.

Dismiss All keeps bounded tombstones until expiry so the same retained key
doesn't reappear on the next refresh. Capacity overflow keeps newer records;
suppression is bounded to retained entries, not an indefinite global history.
Entries expire15minutes after report time; checks every5seconds or logbook
generation change. Unknown/busy stats temporarily hide the inbox without losing
dismissals. Disabling clears RAM inbox; preference persists, alerts themselves
do not persist across reboot. No new PSK pulls, SD writes or logging of contacts.

ASan/UBSan tests cover opt-in, dedup/dismissal, transient missing stats, expiry,
cache rejection, missing/future times, worked/incomplete grids and bounded newest
retention. Device checkbox persistence, scrolling, Close, expiry/dismissal and
navigation performance need a test flash. Callsign watchlists/global overlays,
individual selection and confirmation-based award opportunities remain future.
