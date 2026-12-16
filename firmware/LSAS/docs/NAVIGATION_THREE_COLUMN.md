# Three-column navigation refinement

Implemented 2026-11-27 for native LVGL at 1024 × 600. Built without flashing during implementation; subsequently flashed on explicit user request (see below).

Reference: `navigation-three-column-codex-handoff.md` and its approved `navigation-three-column-concept.png`. The complete handoff and image prompt were read and the concept inspected before changes. Existing routing, settings, service work and the previously accepted Health/APRS/Signal Reach changes are preserved.

## Layout and styling

`main/ui_navigation.c` now creates a 940-pixel-wide drawer, leaving an 84-pixel dimmed outside-dismiss area. Coordinates are screen-space offsets with no extra panel inset. The drawer and all descendants have scrolling/scrollbars disabled on the target, and the tests measure actual content/label bounds rather than merely hiding overflow.

The three columns start at x=24, 330 and 636. Rows are 284 pixels wide (four pixels wider than the approximate concept suggestion), with 22-pixel gaps, 46-pixel hit targets and 52-pixel pitch. Group headings share one axis; rows begin at y=144. All seven Main rows end before y=502. Settings and Screen Off have plain 48 × 48 targets at the bottom; Close has the same comfortable target size. There is no production watermark, gradient or duplicate footer row.

The first render used smaller shared type roles; direct comparison showed that the hierarchy was too weak. The final render uses the existing shared Hero role for the product title, Page role for group headings, and Section role for destination labels. Every label was measured to fit on one line without reducing its font. Text is vertically centered using its actual shared font line height.

Surfaces and colors come from `ui_theme`: navy drawer, borderless panel-color rows, selected navy/cyan, semantic active accent and the existing focus/pressed feedback. The installed icon family is reused, with a small native vector star badge on Fleet Watch. The actual selected route is supplied by the caller's stable `nav_id_t`; the illustration's Spotting state is not hardcoded.

The icon-only actions have static descriptive metadata. When `LV_USE_OBJ_NAME` is enabled they also receive native object names. Object naming is disabled in the current firmware; metadata is not a claim of a screen-reader integration.

## Exact route inventory

| Main | Radio Operations | Logs & Parks |
|---|---|---|
| Mission Control — NAV_HOME | RF Operations — NAV_RF | Parks on the Air — NAV_PARKS |
| Weather — NAV_WEATHER | Solar Conditions — NAV_SOLAR | My POTA — NAV_MY_POTA |
| Maritime — NAV_MARITIME | Band Activity — NAV_BANDS | Station Logbook — NAV_LOGBOOK |
| Aircraft — NAV_AIRCRAFT | Signal Reach — NAV_REACH | Contact Lookup — NAV_CONTACT |
| Fleet Watch — NAV_FLEET | Spotting — NAV_SPOTTING | Ham Alerts — NAV_GRID |
| Satellites — NAV_SATELLITES | APRS — NAV_APRS | |
| System Health — NAV_HEALTH | | |

Footer actions retain NAV_SETTINGS and NAV_SLEEP. All eighteen destinations plus both actions are present in every target drawer. Fleet Watch is unconditional; RF Operations appears exactly once. My POTA's separate entry inside POTA remains untouched. No HF Forecast or other new destination was introduced.

Existing nested/modal parent semantics remain with `navigation_current`; the renderer never infers a route from a row/column index or resets page selection on dismissal. The existing `settings_integration.inc` dispatch switch is unchanged.

## Lifecycle and callback safety

- Duplicate opens still return NULL and the main controller keeps its existing duplicate-drawer guard.
- Close/outside dismiss do not dispatch. Row/footer events cannot bubble into an accidental outside action; an outside handler also checks target identity.
- A selection snapshots its callback, clears the renderer's retained callback and closes the drawer before dispatch. Both renderer and main-controller deletion hooks safely clear their own references. External top-layer cleanup is handled too.
- Reentrant page callbacks can open another drawer without the old close path wiping it out. A single pointer release does not dispatch twice.
- Existing diagnostics notifications and `ui_heavy_refresh_allowed` gating remain unchanged. An idle drawer continues to block heavy underlying data/map installs, even after 30 seconds.
- A relevant pre-existing Screen Off issue was fixed: unified navigation calls `turn_off_display(NULL)` after deleting its drawer, but that function dereferenced its event. It now tolerates that unified route while preserving the legacy direct-button close path. The existing black-frame/backlight/wake sequence is unchanged.

A smaller-display fallback explicitly retains all groups in one vertical scroller, with fixed Close/footer actions. This was tested at 800 × 480. The rest of the application remains a 1024 × 600 design; this is not a claim of full application-wide responsive support.

## Native verification

Artifacts and actual screenshots: `build/navigation-three-column/`.

`navigation_test` compiles the actual `ui_navigation.c` and extracts the live menu entry points, main-controller deletion/refresh gates, Screen Off/wake functions and the real dispatch switch. Page/service callbacks are explicit host test doubles; no requests, serial access or data changes occur.

Verified with ASan/UBSan:

- Exactly one of each of the 18 destinations and two footer actions, exact order/grouping, all route targets and current-page IDs.
- All labels fit their native font bounds on one line; all widgets stay within 1024 × 600; no scroll extent or scrollbar is concealed. The visible Close and footer graphics are also checked in the actual partial-display framebuffer.
- Sixty full-row pointer selections across Main, Radio and Maritime entry points, including left-edge taps and Screen Off/wake on each pass. Real navigation dispatch is compared against an independently specified route table.
- Duplicate opens, outside taps vs blank in-drawer taps, Close, external deletion, repeated open/close, balanced diagnostics notifications and refresh gating with a long-open drawer.
- Rapid/reentrant selection, parent-ID preservation, transparent footer controls with pressed/focus feedback, and the explicit 800 × 480 fallback.

Existing `ham_ui_test` passed: settings categories, 23 editable fields/keyboard behavior, drafts/save callbacks, shared navigation, RF tiles and Fleet Watch. Existing `solar_parks_logbook_test` passed, including menu-open refresh admission, snapshot/generation and detail identity checks. The retired legacy drawer helper test was not substituted for the live unified controller.

Actual 1024 × 600 partial-display renders:

- `previews/navigation-main.png`: drawer over the production Mission Control constructor, Home selected.
- `previews/navigation-rf.png`: drawer over the production RF Operations constructor, RF selected.
- `previews/navigation-spotting.png`: Spotting highlight fixture for comparison with the concept; the underlying RF constructor is only a dimmed visual fixture.

All renders were opened and compared with the approved concept. Canonical Balanced fonts/icons are retained rather than copying the illustration's different typeface or inventing a new icon family. In particular, APRS uses the installed vehicle symbol, Contact Lookup the installed magnifier, and Screen Off the existing display symbol. These are deliberate shared-family differences. Concept shading is omitted as instructed; production has no decorative gradient or border. Physical panel touch, focus rendering, screen-off/wake and a stability soak remain untested on hardware for this build.

## Files and build

Runtime changes:

- `main/ui_navigation.c`: grouped layout, shared styling/icons, selected state, footer actions, guarded lifetime and explicit fallback.
- `main/ui_navigation.h`: lifecycle/layout contract; stable route identifiers unchanged.
- `main/main.c`: the focused null-event Screen Off fix only.

Verification changes:

- `test/host/ham_ui/navigation_test.c` and `extract_navigation_controller.py`.
- `test/host/ham_ui/CMakeLists.txt`: native navigation test target.
- `test/host/ham_ui/polish_ui_test.c`: finds icon-only navigation actions by their descriptive metadata instead of requiring obsolete visible footer text.
- This report.

Full firmware build uses the accepted `MC_DISPLAY_DIRECT_TRIAL=ON` and `MC_POTA_CONNECTION_PROBE=OFF` configuration. Build/audit logs, exact archived application/ELF, hashes and source verification manifest are saved beside the screenshots. Existing unused legacy-function warnings are retained; no unrelated cleanup was made. No flashing occurred during implementation; the subsequent user-authorized flash is recorded below. No network-provider change, credential/storage migration or new dependency.


## User-authorized flash

On 2026-11-27 the archived application was flashed at `0x20000` through the verified panel programming bridge (`1A86:55D3`). Esptool verified the written hash and reset the device. Application SHA-256: `3146c75c68c45cf8a67565b3b8117c91ec6869938c78fbc067abc3127684c5c6`. No NVS, SD, bootloader or partition-table writes were performed. Startup capture reached service initialization and the first displayed frame. Physical acceptance is pending the user’s menu/navigation/wake check.

Post-flash passive capture recorded service initialization, first frame, the five-second splash, and a drawer open/close interaction. At uptime 62 seconds the maximum recorded UI scheduling delay was 158 ms, with no logged panic, assertion, watchdog or UI stall. Early ELF-description lines were not captured. This short capture does not establish physical touch acceptance or long-duration stability.


## Menu text-weight refinement

Following physical acceptance of the layout, the user requested less bold menu text. The menu now uses medium 500-weight headings and regular 400-weight destinations instead of 600 throughout. The same Roboto 90%-width family, 48/32/22 px sizes, line metrics, placement, colors, icons, grouping and hit targets are retained. No application-wide font definition changed.

`main/navigation_fonts.{c,h,json}` provide static ASCII menu-only weight variants, generated with the existing rasterizer and bundled OFL Roboto source by `test/host/generate_navigation_fonts.py`. Only development-time Pillow was installed in a temporary folder; the firmware has no new dependency, font parser or network request. The static bitmap data adds 61,164 bytes plus descriptors. `ui_navigation.c` selects these three weight variants; the firmware and relevant native targets include the new font source. The current generator explicitly checks the selected Balanced/down-one profile to avoid silently drifting from shared typography.

Actual updated native Main/RF renders, unchanged-geometry/all-route/settings checks, full firmware build and final cache-safe audit passed. Artifacts are in `build/navigation-light-text/`; the preceding flashed version remains archived under `build/navigation-three-column/`. The text-weight refinement was subsequently flashed on explicit user request, as recorded below.


### Lighter-text flash

The user explicitly requested flashing the lighter-text build. The archived application (`523463e4167ef0a735ff77272ec081d24c8ddfe37b9c3faad463c282d85deefb`) was written at `0x20000`; esptool verified the written hash and reset the panel. NVS, SD, bootloader and partition table were not written. Startup reached service initialization, first frame and the five-second splash. Physical readability/touch acceptance is pending.

The completed 70-second lighter-build capture contains no panic, assertion, watchdog or UI-stall marker. It reached uptime 62 seconds with a maximum recorded UI scheduling delay of 538 ms; this is not a touch-latency measurement. Early boot ELF-description lines were not captured. Hardware readability acceptance and extended stability remain separate from this short startup check.
