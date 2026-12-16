# Asset and capture index — MC-0001

The nine native milestones below were copied once into durable continuity storage. They are synthetic host fixtures, not live reception or physical LCD photos. Original images are unchanged; exact hashes, source HEAD/dirty state, test/fixture, dimensions, timestamps and original local outputs are in [screenshot metadata](verification/MC-0001-screenshot-metadata.json). [Gallery](screenshots/index.html). Historical/reference hashes and provenance gaps: [asset metadata](verification/MC-0001-asset-metadata.json).

| Module | Type | Capture timestamp (UTC) | Method/source | Path |
| --- | --- | --- | --- | --- |
| Signal Reach | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:07.556621+00:00 | `signal_controller_test`; current untracked source manifest | [MC-0001-signal-reach-overview.png](screenshots/MC-0001-signal-reach-overview.png) |
| Signal Reach | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:07.777999+00:00 | `signal_controller_test`; current untracked source manifest | [MC-0001-signal-reach-no-data.png](screenshots/MC-0001-signal-reach-no-data.png) |
| Signal Reach | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:09.541921+00:00 | `signal_observatory_test`; current untracked source manifest | [MC-0001-signal-reach-zoom-pan.png](screenshots/MC-0001-signal-reach-zoom-pan.png) |
| APRS | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:14.960811+00:00 | `aprs_map_test`; current untracked source manifest | [MC-0001-aprs-overview.png](screenshots/MC-0001-aprs-overview.png) |
| APRS | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:16.100425+00:00 | `aprs_detail_test`; current untracked source manifest | [MC-0001-aprs-station-detail.png](screenshots/MC-0001-aprs-station-detail.png) |
| APRS | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:15.808798+00:00 | `aprs_map_test`; current untracked source manifest | [MC-0001-aprs-trail.png](screenshots/MC-0001-aprs-trail.png) |
| APRS | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:15.552647+00:00 | `aprs_map_test`; current untracked source manifest | [MC-0001-aprs-scrolled.png](screenshots/MC-0001-aprs-scrolled.png) |
| APRS | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:15.682504+00:00 | `aprs_map_test`; current untracked source manifest | [MC-0001-aprs-empty-error.png](screenshots/MC-0001-aprs-empty-error.png) |
| APRS | Native LVGL host fixture, 1024×600 | 2026-12-16T11:27:15.411791+00:00 | `aprs_map_test`; current untracked source manifest | [MC-0001-aprs-retry-retained.png](screenshots/MC-0001-aprs-retry-retained.png) |

## Design references, historical evidence and reusable assets

| Module / purpose | Type / date / source status | Location |
| --- | --- | --- |
| Signal Reach current design target | Supplied illustrative concept, recovered 2026-12-14; not native output, not live data | [Reference](mockups/signal-reach-refined.png) |
| APRS current overview target | Exact supplied illustrative regional-map reference, recovered 2026-12-14 | [Reference](mockups/aprs-user-reference.png) |
| Signal/APRS/RF specification | Verbatim original pre-MC handoff; original conversation title unknown | [Recovered request](handoffs/recovered/2026-12-14-reach-aprs-polish.md) |
| Prior Signal/APRS package/results | Existing December 15 package/logs/captures, source hashes verified; raw private device logs stay local and are not copied here | [Results](../../firmware/LSAS/build/reach-aprs-polish/RESULTS.md), [manifest](../../firmware/LSAS/build/reach-aprs-polish/firmware-ready/manifest.json), [existing comparisons](../../firmware/LSAS/build/reach-aprs-polish/gallery.html) |
| Historical Signal overview before correction | Native host fixture; December 14 file/artifact record, exact pre-correction source hash unavailable | [Before](../../firmware/LSAS/build/reach-aprs-polish/before/signal-reference-actual.png) |
| Historical APRS overview before correction | Native host fixture; December 14 artifact, old wide map; not the current source | [Before](../../firmware/LSAS/build/reach-aprs-polish/before/aprs.png) |
| Older Signal design notes | Historical November 7 implementation/ideas; 576×288/Trends/SNR-sized dots are superseded by current source | [Preserved notes](../../firmware/LSAS/docs/SIGNAL_OBSERVATORY.md) |
| Older APRS/Health/maps work | Historical November notes; style version/limits must be checked against current source | [Preserved notes](../../firmware/LSAS/docs/SYSTEM_HEALTH_MAP_REFINEMENTS.md) |
| Sharp world/Great Lakes/waterway maps | Existing SD pack and bounded-loader tooling; large tile binaries are not duplicated | [Source/retrieval notes](../../firmware/LSAS/docs/SHARP_SD_MAPS.md), [existing local pack](../../firmware/LSAS/build/editorial-recovery/map-pack/sd/missioncontrol/) |
| World fallback | Existing compiled-in geographic image; no modification | [Asset](../../firmware/LSAS/main/assets/world_map_editorial.png) |
| APRS map fixtures | Existing genuine OSM raw tiles used offline in fresh host tests; no new download | [Regional fixtures](../../firmware/LSAS/build/reach-aprs-polish/map-tiles/), [wide fixtures](../../firmware/LSAS/build/pota-preview-tiles/) |
| APRS derivative cache | Runtime-generated v4 RGB565; not source art or a live-data store | [Palette](../../firmware/LSAS/main/aprs_map_palette.h), [worker](../../firmware/LSAS/main/aprs_map_style.c) |
| Shared fonts/icons and editorial imagery | Existing full-width Roboto/OFL and native vectors/manifests; no new art | [Font license](../../firmware/LSAS/test/host/fonts/roboto/OFL.txt), [font metadata](../../firmware/LSAS/main/editorial_widget_fonts.json), [shared icons](../../firmware/LSAS/main/ui_icons.c), [editorial image registry](../../firmware/LSAS/main/assets/recovery/family-master-manifest.json) |
| Settings proposal | Generated concepts, December 15; design/preferences only, no implementation | [Existing gallery](../../firmware/LSAS/design/settings-compact-2026-12-15/gallery.html), [chosen behavior](../../firmware/LSAS/design/settings-compact-2026-12-15/CONCEPT.md) |

A build directory is local, generally ignored and not guaranteed in a clone. Durable screenshots/design targets are stored above; larger historical binaries/tiles remain linked in place. Their retrieval/generation instructions are linked, and absence must be reported rather than replaced by invented art. The continuity package identifies, but does not itself back up, untracked application code or private SD/NVS data.

## MC-0003 source tracking

Source masters, fonts/licenses and existing native fixture captures now belong to the local tracked LSAS baseline. Installed SD packs, user histories and generated build/release archives remain ignored and local; no new artwork or screenshots were created. [Tracking result](handoffs/MC-0003-result.md), [development guide](../../firmware/LSAS/docs/DEVELOPMENT.md).

## MC-0004 — future GitHub screenshot gallery

Six inspected unchanged native host-fixture screenshots are bundled with the [RF-first project overview](../../firmware/LSAS/docs/repository/README.md): RF Operations, Mission Control, Signal Reach, APRS, Contact Lookup and Weather. [Paths/hashes/provenance](../../firmware/LSAS/docs/repository/screenshot-provenance.json). These are not concepts, live observations or LCD photos; exact archived capture dates remain unknown where noted. Copies total 583,058 bytes; no new runtime assets. [Result](handoffs/MC-0004-result.md).

## MC-0005 — independent repository assets

Approved six native screenshots are now embedded by the [root README](../../README.md), with unchanged payload hashes/provenance. Shared Weather/Aircraft artwork includes 32 exact arrays extracted from original `firmware/src/ui/` into [standalone assets](../../firmware/LSAS/main/assets/dashboard/); only two include prefixes changed. Historical generated packs remain local, mapped in [archive paths](../migration/HISTORICAL_PATHS.json). No new graphics, live screenshots, data or blanket licenses. [Result](handoffs/MC-0005-result.md).
