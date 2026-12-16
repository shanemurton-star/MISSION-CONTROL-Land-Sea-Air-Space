"""Package checked firmware/evidence only. Never accesses a device or an SD mount."""
from pathlib import Path
import hashlib,json,shutil,zipfile
r=Path(__file__).resolve().parents[2];b=r/'build/editorial-recovery'
ui=json.loads((b/'ui-results.json').read_text());assert len(ui)==21 and all(x['passed'] for x in ui)
assert 'Project build complete' in (b/'firmware-build.log').read_text()
verification=json.loads((b/'verification.json').read_text());assert verification['all_protected_pixels_identical']
dest=b/'firmware-ready';dest.mkdir(exist_ok=True);rows=[]
for f in ['MissionControl.bin','MissionControl.elf','bootloader/bootloader.bin','partition_table/partition-table.bin','ota_data_initial.bin','flash_args','flasher_args.json','config/sdkconfig.json']:
 p=r/'build'/f;q=dest/f;q.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(p,q);rows.append({'path':f,'bytes':q.stat().st_size,'sha256':hashlib.sha256(q.read_bytes()).hexdigest()})
size=(dest/'MissionControl.bin').stat().st_size;free=0x600000-size
manifest={'prepared':'2026-12-08','target':'ESP32-P4 Waveshare 1024x600','flashed':False,'app_partition_bytes':0x600000,'app_bytes':size,'free_app_bytes':free,'files':rows}
(dest/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
art=b/'sd/missioncontrol/art/editorial-v2';n=total=0
with zipfile.ZipFile(b/'sd-assets.zip','w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
 for p in sorted(art.iterdir()):
  if p.suffix in ['.mca','.json']:z.write(p,p.relative_to(b/'sd'));n+=1;total+=p.stat().st_size
 for p in sorted((b/'map-pack/sd').rglob('*')):
  if p.is_file():z.write(p,p.relative_to(b/'map-pack/sd'));n+=1;total+=p.stat().st_size
(b/'sd-package.json').write_text(json.dumps({'file_count':n,'uncompressed_bytes':total,'zip_bytes':(b/'sd-assets.zip').stat().st_size,'installs':['missioncontrol/art/editorial-v2','missioncontrol/maps/sharp-editorial-v1'],'storage_touched':False},indent=2)+'\n')
sha=next(x['sha256'] for x in rows if x['path']=='MissionControl.bin')
art_bytes=sum(x['bytes'] for x in json.loads((art/'manifest.json').read_text())['assets'])
installation=BUILD_INSTALL=json.loads((b/'asset-upgrade/sd-install-result.json').read_text()) if (b/'asset-upgrade/sd-install-result.json').exists() else None
storage_status=('SD assets installed and verified; original files unchanged. Safe ejection: '+str(installation['safely_ejected'])) if installation else 'SD installation pending; staged files only.'
report=f'''SIXTEEN-SCREEN EDITORIAL RECOVERY — IMPLEMENTATION AND REVIEW
December 8, 2026 — ESP32-P4, native 1024 x 600

STATUS
All sixteen page constructors and their relevant refresh/controller paths have
been implemented and the complete firmware target builds. This is a functional
native LVGL implementation, not a set of screenshot page backgrounds.
Known artwork fidelity limits remain below; this is not a claim that all sixteen
screens are pixel-identical to the generated reference pictures.
No panel was flashed. SD assets were updated only after explicit authorization;
no settings, credentials, saved watches or SD histories were erased.
Storage result: {storage_status}. Runtime remains entirely
on the panel. No Mac service, new feed, subscription or account was introduced.

EVIDENCE
Open gallery.html for sixteen named BEFORE / TARGET / AFTER comparisons. Each
page links its actual 1024 x 600 native PNG and comparison overlay. Header, body
and footer crops are in comparisons/. comparison-manifest.json maps every page
to the exact supplied target. before/ contains preserved prior native captures.
The gallery also includes keyboard/error/long-text states and the four protected
regression pages. native-after-contact-sheet.png shows all sixteen actual pages.
Images are real native LVGL renders from explicit test observations, not live
captures from the panel. Fixture data is never compiled as production records.
Reference canvases are 1584/1586-ish x 992, with varying aspect ratios; only the
reference is normalized to 1024 x 600 for comparison. Native output is unscaled.

IMPLEMENTED PAGES / BEHAVIOR RETAINED
1. System Health: resources at left, three real-value gauges, exact free/total
   values, Wi-Fi, uptime, largest block, scheduling trace and owner diagnostics;
   eleven independent source states/ages at right; resource detail callbacks.
   Scheduling delay is not relabeled CPU usage and startup is not healthy data.
2. Aircraft Profile & Status: corrected title, dominant selected identity,
   classified family art, airline/route, scrollable flight details and four bottom
   instruments. Operator, registration, position, range/bearing, squawk and age,
   favorite name editor, removal confirmation and Track behavior remain intact.
3. Vessel Profile & Status: large family art, identity, AIS particulars, actual
   destination/position, dimensions and four instruments. Unknown/stale values
   remain explicit. No berth, lock queue or verified-arrival inference is added.
4. Satellite Profile & Status: large ISS illustration for catalog 25544 only;
   generic spacecraft otherwise; radio reference and scrollable operator notes;
   centered pointing and local AOS/peak/LOS/duration. Weekday and peak elevation
   remain present, so pass values differ slightly from the abbreviated mockup.
   Above-horizon status does not imply that a transmitter is operating.
5. APRS Station: accurate regional geography, station symbol and retained trail;
   large identity, centered distance/bearing and motion, position, packet/path/
   weather fields and separate human-readable observation timestamps. Favorites,
   trail and station-focus actions remain. Zoom transforms tiles/symbols/trails
   together, without increasing the provider request rate or inventing RF data.
6. Fleet Watch: larger saved-aircraft rail, clear selected identity and historical
   position, search/name fields, locate/edit/remove, archive navigation and all
   favorite/profile/track/year controls. Five saved rows and four history rows
   are visible, with the rest scrollable. Existing approximate Location column
   is retained in addition to UTC/lat-lon/altitude/speed. The real thirty-minute
   background scheduler and rolling-year history are unchanged.
7. Spotting: borderless table/details, country estimate qualification, selected
   callsign, saved/notification status, source context and centered eleven-band
   strip. Search, modes/bands/sources/age, pause, pagination, star/watch editing,
   tabs, notifications, map and Contact Lookup/Logbook context remain functional.
   Footer continues using the existing workers' real retry/streaming schedules.
8. Parks on the Air: large received/in-range/on-map counts, preserved 596 x 368
   geographic model, five activation rows, mode colors/legend, map selection,
   zoom and My POTA. Quiet map recoloring preserves real local features.
9. My POTA: operator illustration, hunter/activator illustrations, centered
   unique-park counts and supporting metrics, Awards/Honors and operating record.
   All eleven metric identities/drilldowns remain. Official aggregate totals,
   available park history and local-logbook evidence remain separate. Actual
   operator name is retained, using a scrollable name area when necessary.
10. Station Logbook: five centered metrics, continent overview, band/mode bars,
    Search and scrollable recent contacts. All metric and region drilldowns,
    filters, UTC semantics, source/sync errors and confirmation distinctions stay.
    Aggregate continent geometry has no invented individual QSO dots.
11. Ham Alerts: three readable inbox rows plus scrolling, clear selected identity
    and observation context, unread/rules/storage state and source/dismiss/rules
    actions. Empty rows clear stale child labels; callbacks and timers clean up.
12. Settings: thirteen persistent categories and one editor. Saved/unsaved draft
    semantics, validation, masked credentials, save/discard and category routing
    are preserved. Keyboard reflows the editor; field, Save and status remain
    accessible. No hard-coded saved message replaces the actual result.
13. Waterway Detail: five centered traffic metrics, quiet real maps, zoom/Reset,
    nearby vessel rows, profile drilldowns and Traffic/Conditions/Notices for all
    five waterways. Source notice and Refresh no longer overlap metric headings.
    Nearby vessels never imply a lock queue; disconnected notices remain so.
14. Parks Hunted: official/listed/located counts, search/region/sort, five visible
    park rows, sixth row and remaining records by scroll/pagination, selected
    park map/details, all-parks map, help and refresh. Long names push subsequent
    details down in a scrollable pane. Official summaries do not create QSOs.
15. Contact History: callsign context, two clear counts, search/filters, six
    visible readable rows of a ten-record page and scrolling, exact UTC dates,
    true confirmation state, pagination and query-bound asynchronous results.
16. Navigation: exactly three columns, all eighteen routes, one Mission Control
    heading, consistent Fleet Watch and RF Operations placement, current route
    highlight and fixed Settings/Screen Off. Close/outside-dismiss, sleep/wake
    callback identities, small-display fallback and repeated teardown checked.

SHARED COMPONENTS / SOURCES
editorial_widgets.c/.h provide the shared borderless header, section text,
centered caption/value/unit/note metric, controls and width/height fitting.
Full-width Roboto is retained. Five compressed roles (28/24 headings, 44/60/72
numbers) supplement the approved foundation; their advances and coverage are
losslessly checked against separately generated uncompressed native renders.
Font source/license: test/host/fonts/roboto/Roboto.ttf and OFL.txt (SIL OFL 1.1).
The four approved page sources/font foundation are preserved.

Artwork preparation: test/host/prepare_recovery_art.py. Only bounded decorative
illustrations are extracted from the approved reference pictures (airliner,
cargo vessel, ISS and the three POTA illustrations). No text, UI page background,
map geometry or reference data dots are used as an implementation shortcut.
Other classified family artwork and the existing real world map are retained.
The original generic spacecraft SVG is main/assets/recovery/satellite_generic.svg.
Manifest records source, dimensions and SHA256; every binary has a bounded header
and CRC32. Geographic tiles preserve the pinned existing OpenStreetMap / Natural
Earth geometry and attribution. Regional presentation transform is reproducible
with MC_REGIONAL_EDITORIAL=1 and sharp_maps/build_maps.cjs option
--regional-palette editorial-recovery. World tiles remain byte-identical.
Changed/new implementation and support files are listed in changed-files.json.

VERIFICATION
- 21 native UI/controller suites PASS: ui-results.json / final-native-checks.log.
  Actual controller extraction checks avoid a mock implementation of refresh.
- Additional map zoom checks PASS: tiles and markers share the same transformed
  parent; APRS returns to its original scale after +/- without rebuilding nodes.
- 10 retained data/model suites PASS: models.log.
- 10 health/APRS/map ownership/cache/geometry groups PASS: health-map.log.
- 3 Fleet geography/background scheduler/year-store groups PASS: fleet-models.log.
- 100 five-client artwork lifecycle cycles, sixth-client bound, malformed magic,
  CRC, size, truncated input and path validation PASS: art-lifecycle.log.
- Lossless native font pixels PASS: font-roundtrip.log.
- All 861 map tiles validated: lengths/SHA, independent pixel probes, RGB565
  quantization and every shared gutter seam: map-pack/validation.json.
- Pack rejection/21 map-zoom frames/cache eviction/I-O/allocation faults PASS:
  map-pack-test.log. Async native map publication/retained storage/recovery and
  pending-close cycles PASS: map-runtime.log. APRS version-3 derivative cache,
  ownership/cancellation/retry/immutable inputs PASS: map-worker.log.
- Display ISR placement PASS: display-audit.log. This is a linked-code placement
  audit, not a hardware certification of cache-off callbacks or physical flashes.
- Weather, Mission Control, Signal Reach and Contact Lookup have pixel-identical
  fixture captures against the previous approved build: verification.json.
  Eight protected source/font/theme hashes also remain identical.
- All seven map bounds/projections/logical sizes are unchanged; all 228 world
  tile files are byte-identical to the prior pack. No provider cadence changed.

FIRMWARE / STORAGE / MEMORY
Complete ESP-IDF 6.1 target built: firmware-build.log.
App: {size:,} bytes ({size/1048576:.3f} MiB) in a 6,291,456-byte partition.
Free: {free:,} bytes ({free/1024:.1f} KiB, {free/6291456*100:.2f}%).
App SHA256: {sha}
Built images, ELF, flash arguments and hashes: firmware-ready/manifest.json.
Existing unused-helper warnings have not been presented as a warning-free build.

New artwork is not permanently embedded or all loaded at once. One low-priority
panel worker lazily reads validated immutable BGRA frames from SD; the GUI timer
only adopts ready frames. No GUI-thread file reads or PNG decode were added.
At most five clients; per-image hard limit 640 x 320 x 4 = 819,200 bytes; total
client frame bound 4,096,000 bytes. The shipped largest image is 557,940 decoded
bytes. Measured host five-image test peak: 2,236,440 bytes (2.13 MiB); decoded
frame accounting returned to zero after every lifecycle. Worker stack is 4 KiB.
Actual per-page live heap/PSRAM headroom and SD timing need hardware measurement.
LeakSanitizer is unsupported on this Mac; ASan/UBSan and explicit decoded-frame
accounting were used. This is not a claim of a completed physical leak/soak test.

sd-assets.zip contains {n} files, {total:,} uncompressed bytes
({total/1048576:.2f} MiB). The 44 artwork binaries total {art_bytes:,} bytes; the rest
is the validated 861-tile map pack and manifests. Merge only these two paths onto
the card when installation is authorized:
  missioncontrol/art/editorial-v2/
  missioncontrol/maps/sharp-editorial-v1/
Do not format or replace missioncontrol/ as a whole. Existing credentials,
logbooks, imported park records, caches and Fleet Watch archives stay intact.
Installation verification and safe-ejection status are in
asset-upgrade/sd-install-result.json when installed. Without an available art
file, the panel shows an unavailable illustration message instead of blocking touch.

REMAINING VISUAL DIFFERENCES / ITEMS NOT CLAIMED COMPLETE
1. RESOLVED: small aircraft artwork. Twenty-seven original high-resolution
   family masters were recovered, and three replacement aircraft illustrations
   were generated. All thirty formerly small variants are now packed from HD
   masters; the approved primary airliner remains unchanged. Every classified
   family has been opened and rendered with the real native dossier.
2. RESOLVED: simpler vessel-family drawings. Tanker, tug, passenger/ferry, sail
   and unspecified vessel now have detailed generated family artwork. Existing
   cargo/laker illustrations remain. None are identification photographs.
3. APRS/POTA maps retain actual OSM local linework and labels, not the mockup's
   generated schematic geography. Waterways use the correct pinned geometry.
   Logbook statistics cannot establish individual QSO positions, so its map is
   explicitly aggregate coverage. No decorative map points or paths were copied.
4. Actual records/statuses may require more text than the examples. Fleet Watch
   retains the requested Location column and precise historical timestamps;
   Settings retains real draft/status text; satellite radio notes scroll and
   local pass times retain weekdays/peak elevation. Counts, country estimates,
   marketing aircraft names, freshness and coverage are not invented to match art.
5. Native shared icon curves/end caps and font rasterization differ slightly
   from generated bitmap lettering/icons. Existing full-width Roboto and
   canonical shared icons are retained. The comparisons expose these differences;
   the report does not certify a pixel-perfect sixteen-screen match.

REMAINING HARDWARE CHECKS / NEXT STEPS
After separately authorized SD installation and flashing: verify cold page opens,
SD-read behavior under simultaneous network work, repeated image/dossier close,
long-session heap and PSRAM headroom, real keyboard/touch, source reconnects and
no whole-screen flash/reboot regressions. Host routing/data checks cannot establish
physical touch latency, panel color rendition or display stability.
Review the named native comparisons and the legacy-family artwork gaps before
accepting full visual fidelity. No flash or hardware acceptance is claimed here.
'''
(b/'implementation-report.txt').write_text(report)
print('Packaged firmware, SD assets and implementation report; no device accessed.')
