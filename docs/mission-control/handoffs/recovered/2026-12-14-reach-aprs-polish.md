# Signal Reach refresh, APRS reference fidelity and RF notification clipping
December 14, 2026. Target: Waveshare ESP32-P4 7-inch, native 1024×600.
Status: new Signal Reach visual proposal for user review; supplied APRS mockup remains the APRS reference. No firmware has been edited or flashed in this design pass.

## Scope and reference authority
Address these three pages only. Keep all other approved screens and working infrastructure stable.
- signal-reach-refined.png: new Signal Reach visual target. Once accepted it supersedes older Signal Reach mockups for layout and visible copy.
- aprs-user-reference.png: exact copy of the APRS.png supplied by the user, not a regenerated approximation. Match its layout, hierarchy, map/list treatment, type-specific symbols, tabs and controls. Apply the established ALL CAPS screen-title convention.
- signal-reach-panel-photo.jpeg: user's current-panel evidence, documenting the problems; not a design target.
- HANDOFF.md controls source semantics, native geometry, correctness, unknown/error states and preserved functionality when artist sample data differs.

Use the current shared editorial palette/typography: continuous matte charcoal #101B23, ivory #EDF1F0, gray #A8B5BC, seafoam #74C3AE, gold #D9B578, subtle rules #34454F and restrained functional control fills #263D48. Full-width Roboto, no condensed text or horizontally stretched fonts. No new lighter card grid or nested boxes.

The images contain illustrative counts, callsigns, positions, roads, timestamps, provider states and plotted dots. Bind production models and accurate geography. Never hard-code artist values, reproduce fake dots or claim live reception from a mockup. The supplied APRS drawing is a style/layout target, not a source of road geometry or station classification.

## 1. SIGNAL REACH — required corrections

### Header
- Keep SIGNAL REACH in ALL CAPS.
- Raise the callsign relative to the photographed implementation so its visible glyphs are vertically centered with the page title. Center by real rendered line metrics/optical bounds, not arbitrary y offsets.
- Lower the PSK Reporter status relative to the photograph so title, callsign, source label and Wi-Fi share the same visual midline.
- Remove the leading circular dot before PSK Reporter entirely. Retain meaningful source state in text/color; do not remove provider validity, freshness or errors.
- Maintain a stable safe gap between the status and Wi-Fi. Test longer states such as Connecting, Rate limited, Cached and Unavailable. Do not let source text overlap the icon or callsign.
- Use one shared header separator.

### Summary metrics
- Captions are exactly RECEIVERS, REPORTS and FARTHEST. Remove “/ 30 MIN” from REPORTS only; keep the actual report window and “Last 30 minutes” under Farthest receivers.
- Give all three coherent number/caption groups matching vertical centers and balanced top/bottom whitespace. Center each horizontally in its own region.
- Fix the unsupported/strange symbols after the farthest-distance number. The current code formats “mi” into the metric value, so inspect the numeric font's actual glyph coverage. Render the numeric value and ordinary “mi” in separate appropriate font roles, aligned on a common baseline. Center their combined width as one value group.
- No “×”, replacement squares, icon-font substitutes, unintended escapes or extra unit glyphs. The zoom multiplier is separate and must never leak into distance.
- Test 0, three/four/five digits, comma formatting, longest supported distance, unavailable values and actual configured unit behavior if present. Keep stable geometry without shrinking unrelated metrics.
- Keep the six regional metrics aligned; preserve their real semantics and counts.

### Map and reclaimed space
Remove these visible strings completely:
- “Reception map”
- “Drag to explore” and its separator
- Normal renderer diagnostics such as “SD DETAIL 1x” from the map content
- Any replacement instruction occupying the reclaimed space

Expand the map to use the available left pane. Keep the zoom controls as a compact overlay along its upper-right edge: minus, current scale, plus, World. Preserve their actual zoom limits, disabled states, reset behavior and map dragging. Do not replace the functional map with the generated picture.

Preserve map projection/aspect, accurate coastlines, geographic spot placement, small readable band-colored dots and clipping. Fit the entire world at World/reset without distortion or important coastlines being cropped merely to fill a rectangle. Minimal letterboxing is preferable to geographic stretching. Avoid enlarging a low-resolution bitmap past usable clarity.

Use one shared viewport geometry for rendered map, overlay, spot projection, pan/zoom anchor, fallback image, clipping and pointer handling. Current source hard-codes 576×288 and centers 287.5/143.5 in several places. Enlarging only the image container will misalign markers and zoom: audit and update all dependent transforms together. Preserve saved viewport and station-change reset behavior.

Removing routine renderer text must not hide real map/SD/network failures. Route actionable errors to the existing footer/status mechanism with priority over normal age text; preserve next refresh where space permits. Full details can remain in diagnostics. No permanent technical helper line in the map.

### Receiver list
- Keep “Farthest receivers” and “Last 30 minutes”.
- Remove the complete permanent “Countries ~ prefix · scroll for more” explanatory line and any “More receivers available (scroll)” replacement.
- Extend the actual scrollable list into the reclaimed area. Target five complete readable rows at normal text length, then natural vertical scrolling with a subtle auto scrollbar.
- Keep all currently available rows reachable. Do not reduce the backing list to five records. Current SIGNAL_OBSERVATORY_ROWS is 12; preserve bounds and actual ordering/data scope.
- Preserve callsign, distance, band, mode, SNR and location/country context when available. Align distances consistently and use the same units/font handling as elsewhere.
- Removing the explanatory line does not make a callsign-prefix country authoritative. Preserve per-row approximation/unknown semantics where needed, or place the explanation in an existing appropriate detail/help path. Do not add an always-visible replacement hint. Do not copy the mockup's sample country for a real callsign without underlying evidence.

### Band strip and footer
Keep all eleven existing bands, actual counts, working interactions and shared band-to-color mapping. Center labels, numbers and bars within equal cells. Do not change per-band colors to imitate an illustrative dot.

Keep footer freshness, actual errors and actual next-refresh timing. Do not reintroduce “max 512 retained”; retain internal resource bounds. Correct normal word/unit spacing even if the image generator has joined sample words.

### Native layout starting geometry
Use the actual 1024×600 canvas and shared font metrics. These are starting constraints, not permission to stretch a finished bitmap:
- Outer horizontal margin approximately 20 px.
- Header y0–52.
- Summary y52–138. Metric regions about x20–212,212–402,402–612; regions occupy the remaining right span.
- Main area y144–480. Map about x20–654; divider x664; receiver area x674–1004.
- List heading/subtitle remain above a scroll area that extends close to the main area's lower edge.
- Band strip approximately y490–562; footer near y570.
- Main numbers about 44–48 px, captions 14–16 px, readable list identity/distance about 18–20 px. Use proper letter/number roles and optical alignment.

Generated reference dimensions may differ from native aspect. Implement the intended layout at native size; do not crop content, distort fonts or paste the reference as a background.

## 2. APRS OPERATIONS — implement the supplied reference faithfully
The attached APRS.png is the requested target for the APRS dashboard. The current source still constructs a legacy layout directly in create_aprs_dashboard() with older page-specific font/control choices. Inspect the current build and compare it directly with aprs-user-reference.png before editing.

Reproduce:
- Shared header with hamburger, APRS OPERATIONS title, actual APRS-IS state and Wi-Fi; no centered title/source stack from the older page.
- Left Regional activity area with All / Mobile / Fixed / WX / Digi / Favorites tabs and clear selected underline.
- Dominant regional map below the tabs, accurate geographic content, compact minus/Home/plus controls, subtle north-up and required attribution.
- Crisp, recognizable type-specific station symbols: mobile car, fixed/home, weather, digi/infrastructure with correct source classifications. Coordinate icons, list icons, selection and colors. Preserve favorite indication without using favorite state to falsely classify station type.
- Right Stations nearby area, readable tracked/packet totals and actual type breakdown, clean station rows with identity/type and distance/heard age, separators and natural scrolling.
- Bottom type legend and APRS-IS receive-only / last-packet context from real state.

Preserve all functioning filters, favorites, station drilldowns, map pan/zoom/Home, selected-station focus, trails, packet statistics, source status, retries and offline/cache states. Use the current parser/service/store; no duplicate data path or new server dependency.

Preserve source scope:
- Packet count versus station count must be correctly labeled, with filter/window scope explicit where necessary.
- Existing infrastructure_count may include more than digipeaters. Do not relabel it as an exact “Digi” count unless it is actually computed from that class; unknown/igate/object types remain truthful.
- APRS-IS observations are not proof of local RF reception. Distinguish received packet time from actual position age.
- Keep required map attribution and use supported geographic assets/tiles with bounded caching.
- Avoid blurry bitmap enlargement, GUI-thread loading and stale-map generation/marker mismatches. Keep known map performance and lifecycle protections.

Match the reference's visual quality and density while retaining established ALL CAPS page titles and actual runtime data. The target contains example towns, roads and stations; do not trace these as real geographic data.

## 3. RF OPERATIONS — notification bell/count clipping
The user reports the bell and notification number appear cut off at the right edge. No current RF photo was supplied, so diagnose with actual native output and source/asset inspection before declaring a cause.

Treat bell, badge and hit target as one layout group anchored safely before the Wi-Fi region. Inspect:
- Parent clipping, content bounds, padding and scrollbars.
- Native image dimensions, alpha bounds and cropped stroke pixels in the bell asset itself.
- Badge width, text bounds and centering for changing counts.
- Adjacent Wi-Fi/title content and the complete group's screen-edge inset.

Keep the plain bell styling rather than introducing an unnecessary large button background. Maintain a generous touch target and the existing alerts action. Badge remains visually attached to the bell without cutting its stroke, numeral or “+”. Use count-aware geometry or a stable capped representation such as 99+ where already appropriate; do not simply shrink the number.

Test 0,1,9,10,99 and 100+ plus the maximum supported state. Verify no clipping at either edge and no overlap with Wi-Fi. Use a shared reusable header alert group if practical without visually changing unrelated approved screens.

## Source inspection notes
- main/signal_observatory.c: call label y15; separate source lamp; explicit Reception map / drag/renderer-status / country-prefix helper; fixed viewport and receiver list geometry. Removing only text will leave wasted space.
- main/signal_observatory.h: existing 12 receiver row slots.
- main/main.c: Signal Reach refresh formats distance with “mi” into the metric value; audit unknown/reset paths as well as normal updates.
- main/rf_editorial.c and main/rf_editorial_art.h: plain bell artwork and separately positioned badge; inspect both source image and parent bounds before choosing a fix.
- main/main.c create_aprs_dashboard(), aprs_view_state.*, aprs_types.h, aprs_service.*, aprs_map_style.* and existing map worker: preserve real behaviors and classification.

These observations are source/layout evidence, not a hardware diagnosis or proof that the current panel is running any particular binary.

## Implementation, verification and delivery
Inspect and make a short plan, then implement the three-page scope. Preserve unrelated work, feeds, settings, saved state and prior approved designs. Use shared primitives for baselines, metrics/units and alert groups, without broad unrelated restyling.

Build firmware and run appropriate focused checks. Capture genuine native 1024×600 before/target/after comparisons for Signal Reach and APRS, and RF header crops for several badge counts. Visually inspect the results and fix visible mismatches; passing a build is not visual acceptance.

Exercise long callsigns, all source states, unavailable distance, five-digit values, no receivers, long receiver identities, scrolling through all rows, zoom/pan/reset, accurate spot alignment, band strip, map errors, APRS filters/favorites/drilldowns, station types and heard/position ages. Verify normal renderer diagnostics do not occupy map space while actionable failures remain visible.

Report partition headroom and relevant memory/loading effects. Distinguish host preview checks from actual-panel verification. Do not claim panel appearance or clipping fixed based solely on a host test. Prepare the build and report any hardware check still needed.

Do not flash until explicitly authorized in the implementation chat. Do not silently replace the references with an alternate design or call this complete while known mismatches remain.
