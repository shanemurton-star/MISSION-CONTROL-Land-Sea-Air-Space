# Aircraft and Satellite observatory refresh — November 8, 2026

Implemented from the aircraft-satellite-codex-handoff brief and both full-size
concept PNGs. Native LVGL widgets/draw descriptors, 1024×600; no concept image
is used as a background. No new provider, runtime service, library or timer.
**Built, not flashed. Hardware visual/touch/soak acceptance remains pending.**

## Composition and retained behavior

12 px outer inset, 60 px header, shared navy surfaces, one-pixel production
blue outlines and existing Montserrat/custom bold font assets. Menu and Wi-Fi
use 58×48 targets. Neither page has the Ham station footer.

Aircraft cards are 520/468 px with a 12 px gutter. The scope is 518×424,
center (259,212), radius178; labels/rings and target projection share this
geometry. Distance remains25NM, north-up, clamped at the horizon. Glyphs
retain class sizes, track rotation, saved-hex favorite rings and stable target
bindings. All24 targets and12 scrollable roster rows remain. Five52 px rows
are fully visible, with four-pixel gaps. ON RADAR still means snapshot count,
nearest still target0, and the provider/classification/favorites/routes/
search/dossier logic is retained. Native class silhouettes replace the three
rectangle aircraft glyphs, also reducing retained marker object count.

Satellite cards are472/516 px. The sky is470×404, center(235,202), radius168.
The current AZ/EL projection is shared with its rings;0°/30°/60°/90° mean
horizon/two-thirds/one-third/center. Solar-array glyphs are decorative beside
mint dots at the exact calculated positions. Bounded greedy label placement
can add thin leaders in crowded views; the dots never move. Eight rows remain,
five72 px rows visible with six-pixel gaps. Existing active-first/elevation/
future-AOS ordering, NEXT assignment and catalog-bound dossier behavior remain.
CURRENT is now labeled CURRENT, not LIVE; source state/cached timestamps and
calculated_at rendering guard are retained. Unavailable views clear plotted
positions and report unavailable, rather than leaving contradictory old dots.
The existing dossier retains its scrollable radio reference and checked date;
blue strokes/cyan headings now match the page. Independently valid AZ/EL remains
visible if range is unavailable. A disappearing catalog displays unavailable
instead of retaining stale pointing/pass text.

The existing three-spoke sweeps and durations are unchanged (4200/6200ms).
Marker and row pools are bounded; no orbit calculation/storage/network work is
added to LVGL touch callbacks. Other modules and Maritime panel-only runtime
were not changed. Cache-safe ISR configuration/linker fragment, two-buffer
trial and history worker fixes are retained.

## Native rendering and visual comparison

`test/host/ham_ui/aircraft_test.c` extracts the actual main.c aircraft/satellite
controllers using `extract_air_space.py`, injects deterministic provider fixtures,
and captures normal LVGL framebuffer flushes (not a separate HTML/SVG imitation).
Both PARTIAL and DIRECT targets run with ASan/UBSan. Previews explicitly label
fixture data. Actual screenshots and the two concepts were opened and visually
compared; refinements enlarged the nearest identifier and radar, improved
satellite glyph/name/pointing hierarchy and removed partial sixth-row slivers.

Final screenshots: `build/air-space-preview/direct/`
- aircraft-observatory-actual.png
- satellite-observatory-actual.png
- satellite-dossier-actual.png
- aircraft-capacity-actual.png
- satellite-capacity-actual.png

Remaining intentional departures:
- Existing shared fonts are used; their narrower bold card headings differ from
  the generated artwork. Main titles and nearest identity use the larger bold
  font. Long identities/names ellipsize or fit down; full identity stays in the
  existing dossier. No new font dependency or global font changes.
- Aircraft telemetry is two lines; satellite future fields and the header
  provenance are also split for readable type at1024×600. All data remains.
- Native class/solar-panel glyphs and flat fills are simpler than raster glows.
  The existing bounded three-spoke sweep remains, rather than adding animation
  layers for the illustrated soft sector.
- Actual data geometry overrides the artwork's illustrative marker placement.
  Twelve fixture aircraft are plotted, not just its five illustrative planes.
- Production omits the concept watermark; diagnostic fixture wording is only
  in the host previews. The Aircraft legend spans the footer.

PARTIAL/DIRECT views were inspected. Dossier pixels are identical; the four
scope/capacity PNG pairs differ in13–99 pixels of614400, confined to transformed
icon edges (not identical pixel hashes). No layout/text differences observed.
These are host software renders, not physical LCD captures; RGB565 hardware
quantization, panel raster acceleration, touch latency and long-running display
behavior still need on-panel checking after a separately authorized flash.

## Checks

Passed:
- Production controller native tests:0/24 aircraft,12 rows, all classes, ground,
  long/unknown identity, favorite ring/badge, stable binding after reorder and
  removal; invalid projection rejection,25NM clamp and cardinal directions.
- Satellite0/8 results, all below/above, multiple current passes, prediction-
  independent active visibility, missing range, long names, cached/failed state,
  current/future badges, cardinal/elevation projection and exact dot positions.
  Catalog identity survives reorder; absent catalog gives unavailable. Actual
  dossier radio notes scroll and Close works. Crowded labels remain separate.
- Both render modes: header callbacks/touch-target dimensions, screen bounds,
  scrolling, repeated refresh without object growth and12 navigation cycles.
- Existing pure aircraft binding, satellite pass order, overview and radio tests.
- Solar/POTA/Logbook PARTIAL/DIRECT, MY POTA/Band/Contact, Signal Reach, Mission/RF,
  shared style, Maritime native/live/direct, drawer and Contact History UI tests.
- Persistent history worker, contact storage, Wi-Fi TX/RX and frame-probe tests.
- Full ESP-IDF6.1 link/build. App0x48bea0 bytes;24% app partition free. Existing
  unused-function/variable warnings remain in unrelated main.c sections.
- Display ISR code-placement audit:11 required/54 reachable symbols. Indirect
  callback/data runtime checks are retained; no new hardware audit claimed.

API/favorites editing, live providers, route response timing, real satellite
radio content availability and physical interaction were not exercised against
hardware in this pass. Their service/dossier workflows were retained, not
reimplemented. No flash command or serial reset was issued.

Reproduce native UI checks:
```
env DEVELOPER_DIR=/Library/Developer/CommandLineTools cmake --build build/ham-ui-host --target aircraft_ui_test air_space_direct_test -j8
build/ham-ui-host/aircraft_ui_test build/air-space-preview
build/ham-ui-host/air_space_direct_test build/air-space-preview/direct
```

## Deployment — November 8, 2026

User subsequently authorized flashing. Wrote the archived application only at
0x20000 on the known ESP32-P4 panel port; esptool write/hash verification passed.
App SHA256:61ddaf1d816fbc03518905b7a8e8e2d3019235ae5bec5c87587f27db101a54cc.
Boot ELF:ba53abfea43a028a; cache-safe display enabled; splash5011ms.
A60-second serial capture contains one startup and no subsequent panic, assert,
watchdog or reported5-second UI stall. Aircraft received13/13 targets.
User confirmed both layouts, roster/dossier/Fleet Watch/pass-list interactions
look correct and remain responsive. This is short acceptance, not a long soak.
Existing passive save observer recorded2 blob attempts with1 error (second
586ms); cause is not identified by this counter. One profile image was rejected
as invalid-size. Neither observation is claimed fixed by this visual refresh.
Flash and serial logs are in this archive.
