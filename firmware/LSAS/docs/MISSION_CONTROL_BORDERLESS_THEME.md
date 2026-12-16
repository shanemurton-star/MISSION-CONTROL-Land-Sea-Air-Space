# Mission Control borderless theme

November 9, 2026. Implemented and fully linked for ESP32-P4. **Not flashed.**

## Home and shared implementation

The home page is now **MISSION CONTROL**, including the navigation label. It is a native LVGL composition: three 325/326×232 cards and two 494×175 cards, five existing whole-card actions, independent local/UTC clocks and dates, saved callsign/grid, menu and settings. All 20 existing summary fields remain. RF Operations retains its existing 2×4 layout.

The approved reference was opened before implementation and compared against native rendered pixels. Review produced these refinements: larger dedicated heading/hero fonts, condensed card titles, same-line clock labels, corrected aircraft orientation, monochrome outline icons, a larger independent station-footer font and pin, bounded support captions, and darker blue card fills. The mockup's vessel count is not substituted for the snapshot count.

`main/ui_theme.h` is the one source of truth for app blue, structural border width/color, page/panel/inner/control/selected/pressed surfaces, radius and text colors. Production defaults are **0 px** and **#00BFFF**. `instrument_style.h` retains aliases only. `ui_theme.c` implements semantic panel, control, photo/inner surface, informational graphic and decorative separator helpers, plus class-based form/keyboard/dropdown defaults. Legacy constructors explicitly opt in using creation-time adapters; there is no shape/background guessing or per-refresh whole-page style rebuild.

Panel padding compensates for border thickness. Asymmetric legacy insets are retained. Pressed/checked/focused/disabled frame widths are consistent; ordinary controls use fills and a blue focus outline. Changing canonical width to 2 and blue to #2377DD was compiled and tested without editing page code. Production remains 0/#00BFFF. Borderless photos, transparent wrappers, flags and genuine chart/map/icon strokes do not acquire panel frames.

## Functionality and baseline preservation

No service/data/network/storage/display baseline source changed (41 checked files). Maritime remains panel-only. No provider starts were added to the home view; heavy summary reads keep their five-second gate and clocks their one-second updates. Tests exercise F/C, overview mph/kmh, real alert semantics, AIS moving threshold and provenance, aircraft reported/listed counts and finite nearest registration/callsign/hex fallback, highest active satellite/next UTC date, solar outlook, absent/cached/error data, long IDs and midnight date differences.

Existing display direct-buffer/cache-safe configuration and splash timing were retained. This task does not establish a new hardware stability baseline or claim a fix for flashes.

## Appearance coverage

All structural constructors in the reachable UI families were source-audited and routed through shared semantic helpers. The positive legacy border-call audit classifies 32 calls; retained literal strokes are explicit informational exceptions. Source-audited coverage is broader than screenshot coverage.

| Family | Native screenshots/checks in this pass | Additional reachable views covered by helper/source audit, not individually rendered |
|---|---|---|
| Mission Control / RF Operations | All cards, menu/settings actions, footer/clocks; waiting/error/cached/long values; repeated lifecycle | Physical touch and live backend status transitions |
| Weather | Current/missing metrics, alerts, forecast; Celsius, cached, long winds, 0/1/12 hourly points | Every possible warning text/locale |
| Aircraft | Radar/roster, capacity, dossier, long identity/route data, families, favorite action callbacks | Track history, Fleet Watch search/editor/delete dialog not individually rendered |
| Satellites | Sky plot, current/future ordering, capacity, dossier, radio scroll | Every catalog dossier's long text |
| Solar / Band Activity | Solar live/missing/disturbed, explanations, band table and checked multi-select modes | All combinations of saved settings |
| MY POTA / live parks | Profile normal/missing/unconfigured, metric identities; actual regional tile ownership/projection, park rows/dossier | Every award/endorsement detail listing |
| Station Logbook | Dashboard empty/large counts, continent/band/mode data, metric/search callbacks; contact-history controller | Full search/drilldown list, QSO editor/card and QRZ credential/sync screens not individually rendered |
| Signal Reach | Histogram/map/legend palettes, empty/cache, pooled farthest rows and scroll, countdown isolation | Trends chart/list and opportunity inbox source-audited, not individually captured |
| APRS | Production dashboard loading/no-map view, selected filters, home marker, bounded object pools | Populated live regional tile/marker projection, station/trail dossiers and APRS-specific settings not individually captured |
| HF Forecast | Production input matrix; optional day-chart branch with host worker samples, empty state, repeated refresh | All pilot/antenna/engine diagnostic screens not individually rendered |
| HF settings / forms | Actual scrollable settings, station fields/keyboard, open dropdown and selected rows | Antenna assumptions form; all other individual provider forms |
| Navigation / configuration | Actual Mission, Ham and Maritime drawers, scroll/admission/close/lifecycle; configuration center, station identity | Wi-Fi scan/password/connection, location, system health, firmware/storage/AIS/contact settings, startup/onboarding and dormant sports selection screens not individually rendered |
| Maritime | Live overview with fixture data; existing simulated command/child-modal test, 30 lifecycle cycles | Passage/event/locks/favorites/search, vessel/route/track, camera, marine-radio views source-audited, not individually captured |

The additional views in the last column compile in the full firmware; this is **not** a claim that they have all been visually verified. Ordinary structural panels and nested rows use the theme even on these views. Legacy transparent scroll wrappers intentionally remain borderless. Actual map rendering in the APRS fixture is unavailable because its tile/network services are stubbed; the normal constructor's loading view is shown, not fabricated geography.

Informational exceptions retained: radar/elevation/range circles, geographic home/park/AIS/APRS/favorite markers, speed/heading bezels, flag graphics, chart axes/grid/series/cursors, radio-class and band palettes, and warning/status encodings. The camera's redundant separator is suppressed while preserving its layout.

## Validation

- Full native host CMake build passed.
- 18 native UI/controller regression executables passed at production 0 px. ASan/UBSan enabled on controller/layout harnesses where configured.
- Nine native UI/theme executables passed with canonical width **2 px** and blue **#2377DD**. Includes actual home, explicit legacy adapters, native Air/Space box, Ham/Signal/Maritime, controls, photos, meaningful strokes, form states, drawers and insets.
- Theme semantic source audit passed (32 positive legacy stroke calls classified).
- Ten existing unchanged-service/support regression binaries also passed; these are ancillary reused binaries, not a substitute for the rebuilt UI regressions.
- Full ESP-IDF 6.1 firmware link passed: `MissionControl.bin` **0x4b8e20** bytes at the last build before final packaging; 21% of the smallest app partition remains free. Consult release manifest/log for final authoritative size/hash.
- Display ISR placement audit passed: 11 required symbols, 54 reachable. Indirect callback/data residency remains a runtime/manual check, as before.
- No hardware flash, touch-latency measurement, long-run heap measurement or physical brightness/flash validation was performed.

The native HF harness covers both the currently compiled input-matrix branch and the optional station-probe/day-chart branch with explicit host fixtures. Production CMake flags, including `MC_HF_STATION_PROBE=OFF`, were preserved.

## Visual comparison and remaining differences

Raw screenshots are genuine native LVGL 1024×600 framebuffer captures. They use test/provider fixtures rather than pretending to be live panel captures. Contact sheets only downscale/combine those images; they do not repaint the UI.

The main layout, spacing, card proportions, large mint metrics, amber values, footer balance and blue/navy hierarchy follow the approved reference. Native Montserrat glyphs and outline-icon paths are close but not identical to the image-generated letter/icon contours. The firmware uses flat navy surfaces rather than the mockup's baked-in lighting/texture; it does not embed the reference as a background. No hard LVGL capability limitation is asserted for that texture difference. Comparison is provided explicitly rather than claiming pixel identity. Long captions/values may use smaller bounded fonts to retain complete data.

See `build/borderless-preview/mission-control-comparison.png`, raw `mission-control-actual.png`, five coverage contact sheets and the release's copied previews. Source harnesses and `test/host/run_borderless_ui.py` reproduce checks/captures; `render_borderless_gallery.py` produces contact sheets using the bundled Pillow runtime. Model execution/network and actual display timing are outside the host fixture checks.

## Deployment — November 9, 2026

User authorized flashing. The archived application b1672eeb9c77daa17394a502a12baf04a3ec5a5503dec430f73331f464bd4d7d was written at 0x20000; esptool hash verification passed and the panel reset. Startup ELF prefix 0555df313; cache-safe display enabled; splash visible for 5007 ms. Startup capture shows one boot and no subsequent reboot, panic, assertion, watchdog or reported UI stall. NWS weather updated, aircraft returned 20 targets and direct AISStream connected. The existing passive blob observer again recorded two saves/one error (592 ms second call); its cause remains unresolved. Physical layout/touch/flash acceptance is pending. Flash and serial logs are in the release directory.

Batch101 physical acceptance: user confirmed Mission Control and RF Operations look right, with menus, Weather, Aircraft and Ham Radio responsive. This confirms the observed visual/touch check, not a long-duration stability test.
