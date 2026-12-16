# Soo Locks pilot and dashboard icon refinement

Plan: (1) obtain actual local river/island/lock geography, (2) rebuild the Soo
composition against the approved mockup while retaining the regional AIS sample,
(3) prepare a coherent original SVG set for Mission Control and RF Operations,
(4) render native 1024×600 previews, verify behavior and build without flashing.

The official OSM map API rejected a single broad bounding box at its 50,000-node
limit. Twelve smaller bounded requests succeeded. Two complete St. Marys River
multipolygons were then downloaded to avoid inventing boundaries from incomplete
relations. Source XML and hashes are retained; the generated map includes verified
Poe and MacArthur Lock footprints, shorelines/islands and restrained major roads.
It is not an operational or navigational chart. Data is © OpenStreetMap
contributors, ODbL 1.0, https://www.openstreetmap.org/copyright .

The pilot uses a 1168×720 prepared map (2× its native view). Offline SVG preparation
is reproducible; native LVGL places actual AIS reports in the same Web Mercator
bounds. No Mac runtime or map request occurs on the panel. The pilot is embedded
so it can work immediately without copying files to SD; the broader SD map-pack
path is retained for later waterways. No fabricated lock status, waits or queues.

All dashboard artwork is original editable SVG, prepared into embedded PNG assets
for predictable LVGL rendering. Existing metrics, tile positions, navigation,
touch targets and the accepted typography remain unchanged. Small shared menu,
Wi-Fi and Settings icons retain their native treatment.

## Render review and validation

Actual native captures were compared directly with the approved mockup. Refined
clipped metric captions, unsupported arrow glyphs, north-indicator alignment,
city/legend spacing and vessel-row spacing so four rows fit without scrolling.
The comparison keeps the real river/island geometry rather than copying the
mockup’s illustrative map. The accepted smaller Balanced typography and flat
borderless navy surfaces remain. Five honest regional counts are preserved
(including moored/unknown) rather than dropping information to match the three
illustrative counters. The default map focuses on the locks; regional counts
include contacts outside that viewport. They do not claim to be a lock queue.

All 15 native UI/controller regression suites pass, including actual Settings
keyboard input, both dashboards, retained Maritime interactions and all five
waterway screens. Soo checks include zoom/reset, overlap chooser, profile/Close,
Conditions/Notices, Refresh, and selecting a vessel at the real Poe Lock centroid.
Source/hash/projection checks pass: 14 source extracts, 116 closed river/island
rings and <=1 native pixel registration between map and AIS at lock centroids.
The final ESP-IDF build and display ISR code-placement audit pass. No physical
touch/soak/SD testing is claimed; the static ISR audit does not prove runtime
indirect targets or display-flash behavior. **Not flashed.**

The embedded map is 123,207 compressed bytes, 3,363,840 decoded bytes. The global
6 MiB image cache remains unchanged; profile/screen transitions still need
physical responsiveness/memory verification. No SD copying is needed for this
pilot. The other four waterways retain their current geography/layout pending
approval of the Soo pilot.

Final app: 5,186,896 bytes, 18% of the 6 MiB partition remains free. SHA-256 `7beda53f5db32be72326d99b1c335190a9dd470d2d715d36bbdd9b3e7f53fc27`.

[Soo Locks — actual 1024×600](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/soo-pilot/previews/maritime.png-soo-pilot.png)

[Soo 2× — actual 1024×600](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/soo-pilot/previews/maritime.png-soo-2x.png)

[Mission Control — actual 1024×600](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/soo-pilot/previews/mission-control-actual.png)

[RF Operations — actual 1024×600](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/soo-pilot/previews/rf-operations.png)

[Direct reference comparison](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/soo-pilot/soo-reference-comparison.jpg) · [Build manifest](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/soo-pilot/manifest.json)

## Authorized flash

User requested flash after preview review. The first write lost the USB device at roughly 82%; it reappeared with the same serial identity. A complete retry at 230400 baud succeeded, esptool hash verified and hard reset. The 40-second startup capture has one POWERON, expected ELF prefix `b8c91c085`, cache-safe display, 5007 ms splash and Wi-Fi connected. No panic, assertion, watchdog or brownout was logged. One startup white-candidate probe event was recorded; this does not establish a physical display flash. Physical map/icon/touch acceptance is pending.
