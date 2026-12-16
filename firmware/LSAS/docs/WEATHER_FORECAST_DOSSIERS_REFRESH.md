# Weather, forecast and dossier refresh — November 9, 2026

Implemented the four-screen handoff from November8. Opened all four referenced
PNGs before implementation, including the approved Satellite Dossier v2. Native
LVGL at1024×600; no whole-screen mockup images, new provider or runtime dependency.
**Built and linked; not flashed. Physical visual/touch/soak checks are pending.**

## Layout and implementation

`weather_observatory.c/.h` constructs Weather and Next12Hours. Existing main.c
controllers still own source snapshots, calculations, eligibility and navigation.
`observatory_dossiers.c/.h` provides the two modal views; existing main.c owns
selected-target copies, route lookup, favorites, pass/catalog identity and refresh.
The shared `air_space_style.h` and global theme/font assets are unchanged.

Weather:12px outer inset,1000×60header;40px astronomy strip at y70; three numeric
cards at y122,h186,widths344/304/328; one forecast card at y320,h184;60px clock
footer at y516. Temperature/wind/humidity/AQI arcs and every refresh/cleanup
reference were removed. Temperature retains its existing severity palette;
AQI value/category retains every existing threshold and unavailable handling.
Today/Tomorrow high/low presence flags, condition/icon mapping, environmental
values, Fahrenheit/Celsius conversion and existing astronomy/timezone calculations
remain. No new feels-like value or weather model. The source lamp/message are
right anchored beside Wi-Fi; cached date/time can wrap. Unavailable source data
does not claim verified NO ACTIVE ALERTS. Forecast and alert actions are distinct,
with event bubbling disabled on the alert label. The existing alert modal is
wider, with bounded title/metadata and its full scrolling description/instructions.

Next12Hours: header retains menu, Wi-Fi/settings and close-to-Weather.1000×444
chart card at y76;92px label gutter and896px plot/data region. A single array of
column centers drives every time, icon, point/temperature, probability and wind
value. Actual0..12hours remain in source order; no invented hours. Straight native
segments, modest translucent fill and native points use the actual min/max;
equal temperatures/one point are handled. A bounded12-point render allocation is
freed on LV_EVENT_DELETE. Source snapshots are still taken when opening the page.
Wind strings remain literal, including ranges/units. If necessary, multiline wind
rows borrow only the needed height from the chart instead of clipping or parsing
a scalar. Cached captions retain the real timestamp on a clean separate line.

Aircraft Dossier:960×540 centered modal with a dim scrim; header favorite/Track/
Close48px actions;442/476px detail/profile cards; four222×96instrument tiles.
Current snapshot, optional metadata, five-decimal position, motion precedence,
squawk, seen age and units are retained. COURSE consistently names track_degrees.
Existing31-family artwork is reused and fitted using its visible alpha bounds,
rather than transparent image padding. Metadata can scroll for extreme strings.
Route fields are separated visually and late responses are explicitly checked
against the selected callsign before display. Unknown/pending/failure states
remain explicit. Favorite/alias/capacity/remove callbacks are retained. Close
clears pointers and deletes the owned scrim. Track still relies on synchronous
prepare_screen cleanup, retaining the previous async double-delete fix.

Satellite Dossier v2:960×540 modal, one thin outer frame, borderless410/508px navy
sections, no internal divider rules or nested cards. Status and pointing are
unboxed. AZ/EL/range and local AOS/peak/LOS/duration are separate values. KM is
smaller beside the range so all three main values remain prominent. Current
geometry remains independently available without a valid range/future prediction.
Selected NORAD identity survives reorder and missing records become unavailable.
Radio text uses the existing profile/source/notes verbatim, with heading/value
hierarchy and an explicitly visible scrollbar. All eight profiles, unknown/retired
fallbacks, checked date2026-10-12, Doppler caveat, no-control disclosure and glossary
remain. Above horizon is not represented as radio operation; NOT MONITORED remains
visible. Orbit age is still calculated_at_utc, clamped at zero for negative ages.

Provider requests, cadence, settings, credentials, persistence formats and
orbital calculations were not modified. No navigation is added to radio values.
Aircraft/Satellite overviews, Ham pages, Maritime panel-only runtime and recent
cache-safe display/history-worker upgrades are preserved.

## Actual rendering and remaining differences

Host tests extract actual main.c controllers using `extract_weather_dossiers.py`,
with deterministic service fixtures. Actual LVGL framebuffer flushes are captured
in PARTIAL and DIRECT modes, not an HTML/SVG approximation. Previews have a native
host-only illustrative-data annotation; production has neither that annotation
nor sample fallback data. Both modes run ASan/UBSan.

Actual renders were opened and compared to the four full-size concepts. Refinements
included larger visible aircraft art, bold instrument readouts, separated range
units, long-alert wrapping, cached-time wrapping and visible radio scrollbars.
Final direct renders are under `build/weather-dossiers-preview/direct/`:
- weather-actual.png
- forecast-actual.png
- aircraft-dossier-actual.png
- satellite-dossier-actual.png
Additional missing/Celsius/long-wind/one-hour/alert/long-metadata/scrolled-radio
renders document edge states.

Intentional visual departures from generated art:
- Existing shared fonts and native flat surfaces are retained; some headings and
  weather/chart numerals are narrower/lighter than the raster concepts. Clocks
  are20px to protect forecast/alert readability; no new typeface dependency.
- Existing condition icons and family PNGs differ from the concepts' stylized
  illustrations. Airframe selection remains a family illustration, not an exact
  aircraft photo/model. Native wind decoration is lightweight, static drawing.
- Forecast retains the actual wind text in14px multiline cells, rather than the
  mockup's large invented scalar. Its curve is straight segments with a modest
  fill, not a smooth/glowing effect. PRECiP CHANCE is used instead of RAIN CHANCE.
- Header menu/settings/close remain available. Long source/metadata fields wrap,
  fit down or ellipsize within fixed bounds; unusually long aircraft metadata
  scrolls. Full satellite reference/notes may require scrolling earlier than in
  the concept. No internal section borders/dividers were introduced in v2.
- Illustrative numbers, locations, dates, moon phase, routes and pass times in the
  concepts are not copied into production. Host fixtures also exercise actual
  astronomy and local-time formatting, so those values differ from the artwork.

PARTIAL/DIRECT captures have no observed layout/text differences. Rasterized
scaled-image/arc/line edges are not guaranteed pixel identical; the comparison
JSON records small pixel differences. These are host software-rendered captures,
not LCD photographs. Hardware RGB565/PPA rendering, physical touch timing and
long-running display behavior remain unverified because no flash was requested.

## Validation

Passed:
- WeatherF/C, finite/missing metrics, CALM/unknown gust, all AQI boundaries and
  unavailable AQI, absent high/low, cached/error status, clocks/astronomy,
  heavy-refresh gating and100 unchanged refreshes without object growth.
- Multiple/long alerts, full scroll contents, separate alert/forecast actions,
  close-to-Weather and menu/settings callbacks. No stale arc references remain.
- Forecast0/1/12hours, shared column centers, equal/negative values, F/C,
 0/100probability, midnight crossing, snow, literal long ranges and23-character
  worst-case wind text fitting, cached/unavailable source and repeated lifecycle.
- All31 artwork families; missing metadata, ground/emergency/climb/descent/level;
  long metadata scrolling; route pending/error/wrong-identity; actual alias save/
  remove/capacity/close callbacks; Track transition without queued double delete.
- All8 satellite profiles plus unknown reference. Every stored radio line and
  note remains present. Above/below/unavailable, missing range, failed future
  prediction, reordered catalog, radio scrolling and close/reopen cleanup.
  Native style assertions confirm borderless internal v2 sections.
- Aircraft retained binding/pass ordering/overview/radio pure host regressions;
  both Aircraft/Satellite overview native modes; Solar/POTA/Logbook both modes;
  MY POTA/Band/Contact, Signal Reach, Mission/RF, shared style, Maritime native/
  live/direct, drawer, history UI/worker, storage, Wi-Fi TX/RX and display probe.
- ESP-IDF6.1 full linked firmware build: app0x48cac0 bytes,24% partition free.
  Existing unrelated unused-function/variable warnings remain in main.c.
- Display ISR placement audit:11 required/54 reachable symbols. Cache-safe
  configuration and existing indirect callback/runtime checks are retained.

The host service fixtures do not establish live provider/network behavior or
physical hardware acceptance. No serial connection, flash or panel reset was
performed for this task. No new correctness claim is made about current ARISS
radio availability or external source freshness.

Firmware SHA256:
`fa8908212e8145a010ccd5d8e92a63a55cc7e5ecc7751ae3bb814917d329df30`

Reproduce:
```
env DEVELOPER_DIR=/Library/Developer/CommandLineTools cmake -S test/host/ham_ui -B build/ham-ui-host
env DEVELOPER_DIR=/Library/Developer/CommandLineTools cmake --build build/ham-ui-host --target weather_dossiers_test weather_dossiers_direct_test -j8
build/ham-ui-host/weather_dossiers_test build/weather-dossiers-preview
build/ham-ui-host/weather_dossiers_direct_test build/weather-dossiers-preview/direct
```
`art_bounds_generator` regenerates the visible bounds from existing family PNGs.

## Deployment — November 9, 2026

User authorized flashing after reviewing the implementation. The archived
application was written at0x20000 on the known ESP32-P4 panel port; esptool
hash verification passed, followed by reset. Firmware SHA256:
fa8908212e8145a010ccd5d8e92a63a55cc7e5ecc7751ae3bb814917d329df30.
Boot ELF3f539271f49a0c16; display cache-safe enabled; splash5036ms.
A60-second capture shows one startup and no additional reboot, panic, assert,
watchdog or reported5-second UI stall. The frame probe's single near-white
candidate was during hidden startup at937ms. This is not physical visual proof.
The existing passive observer again recorded2 blob saves/1 error; the second
call took383ms. Cause is not identified by that counter and remains unresolved.
User visual/touch acceptance is pending. Flash and startup logs are archived.
