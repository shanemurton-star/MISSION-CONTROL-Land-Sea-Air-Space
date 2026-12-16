# Typography unification — next session

## User direction

The smaller Balanced profile was accepted as readable and responsive. The next focus is consistent typography throughout the app. The attached aircraft screenshot is a typography reference: compact, purposeful headings; prominent callsigns; calm rows; secondary labels that recede. Preserve the current firmware tonight. No UI implementation, build or flash is part of this planning pass.

Reference saved locally: `docs/references/typography-air-traffic.png`. The screenshot is not evidence of an exact font family; do not assert an identification from pixels alone. Its colors, portrait composition, map provider and geographic display are not new implementation instructions.

## Recommended direction

Keep the accepted **Balanced Roboto at 90% width** as the starting family. Make it uniform before trying another wholesale family change. Use weight, size, alignment and whitespace to create hierarchy. Retain the narrower but readable body proportions; avoid making every label bold, condensed and uppercase.

The screenshot's headline and callsigns have a stronger condensed character than the body. Capture that hierarchy within one family first: semibold titles, semibold identifiers, medium/regular body, quiet metadata. Reserve stronger weight for identifiers and exceptional values rather than thickening an entire page. Use uppercase for short headings/table labels and mixed case for descriptive text, names and explanations.

An optional single-family comparison is **Barlow Semi Condensed**, which could supply the slightly softer instrument character of the reference. This is a design candidate, not a claimed screenshot identification or a selected replacement. Do not introduce a different font for each module, or mix decorative headings with unrelated body families. Compare the complete family on real native screens before choosing.

Official sources reviewed:
- Roboto metadata and native width/weight axes: https://github.com/google/fonts/blob/main/ofl/roboto/METADATA.pb
- Barlow Semi Condensed family/weights: https://github.com/google/fonts/blob/main/ofl/barlowsemicondensed/METADATA.pb

## Proposed role system

These are trial starting points, not instructions to force every current widget into a new size. Keep the accepted size floor and physical-screen readability.

| Role | Starting size | Weight / treatment |
|---|---:|---|
| Page title | 32 | 600, short uppercase, stable alignment |
| Section title | 22 | 600; less prominent than page title |
| Callsign / registration / vessel identity in a row | 20–22 | 600, consistent emphasis across modules |
| Body / settings / table rows | 18 | 400–500, mixed case, readable line spacing |
| Dense table rows | 16 | 500 only when the density requires it |
| Table headings / metadata / units | 14 | 500 where needed for contrast; never below 14 |
| Instrument values | 40 | 600, centered within a defined value zone |
| Overview hero values | 48 | 600, used selectively rather than for every count |
| Clock / station identity | 24 | 500–600; stable-width numbers |

All roles should share one source of truth for family, width, weight, size, line metrics and fallback policy. Uniformity means each role behaves consistently; it does not mean prose, chart labels and a hero count have the same font size.

Use tabular digit advances for changing clocks, frequencies, distances and counts, with decimal/right alignment in comparison columns. Keep units consistent and visually secondary, without relying on smaller-than-readable text. Degree, minus, punctuation and accented Latin glyphs must come from the same family where available. Verify the actual glyph advances rather than assuming a font name guarantees stable numeric columns.

Do not copy the screenshot's tiny aircraft labels at its displayed scale. The target is a 1024×600 seven-inch touchscreen; preserve readable labels and comfortable touch areas. Font work must not move geographic/radar coordinates or alter map projection.

## What the code audit found

The new shared family and three legacy `ham_*` compatibility descriptors are already centralized. However, there are still direct built-in Montserrat references in older renderers and fit fallbacks. They explain why the app is not yet fully uniform.

A source-reference inventory is saved at `build/typography-next-pass/font-reference-inventory.json`: 642 address references across the inspected view/helper code, including 200 for Montserrat 14, 182 for 16 and 76 for 20. These are **source references, not visible-widget counts**. They include unreachable legacy code, symbol glyphs, fallback candidates and helpers that already remap some fonts. Do not mechanically replace all of them.

Priority files/paths:
- `main/ui_theme.h/.c`: expand explicit semantic table, identifier and unit roles; eliminate raw-font fallbacks from role-based fitting.
- `main/air_space_style.h`, `main/instrument_style.h`: convert text/fit helpers to role-aware APIs, preserving icon drawing and geometry.
- `main/ham_observatory.c`, `main/signal_observatory.c`: finish remaining row, caption, legend, clock and fitting consistency.
- `main/weather_observatory.c`, `main/observatory_dossiers.c`: consistent numeric/unit treatment and profile identities.
- `main/aircraft_panel.c`, `main/satellite_panel.c`, `main/maritime_live.c`: roster/status/metric hierarchy; map/radar labels use explicit dense roles.
- `main/main.c`: migrate supported page constructors, operational dialogs and list/detail/search views; distinguish unreachable legacy code.
- `main/settings_shell.c`, `main/fleet_watch.c`, `main/ui_navigation.c`: use the same roles for form labels, list identities, values, state labels, empty/error messages and controls.

A key trap: a long callsign or name currently may fit by switching back to raw Montserrat, so the family changes as the content changes. Replace fit candidate lists with the same-family size ladder and explicit wrap/ellipsis rules. Another trap is replacing FontAwesome/LV_SYMBOL widgets with a text-only font; preserve symbol rendering or use the existing native icons.

## Proposed work sequence

1. Formalize the central role/config table and the same-family fit ladder. Preserve the chosen smaller scale and 14 px floor. Add separate icon handling; no expensive per-refresh tree restyling.
2. Build a native Aircraft sample closest to the screenshot's hierarchy, plus Contact Lookup and Settings as body/identity/form checks. Keep existing colors, controls, bounds and real model bindings.
3. Review full-resolution native captures and a physical panel sample for readability, without changing data density just to fill space.
4. Migrate all supported pages through shared helpers: both overviews; Weather/forecast; Aircraft/profile/Fleet Watch; Satellites/profile; all Ham Radio dashboards, logs/search/details and APRS; Maritime/drilldowns; Settings/navigation/dialogs/keyboard contexts.
5. Add a font-source guard with a deliberate allowlist for symbols, genuine international fallbacks and diagnostics. New application text should select a semantic role, not a one-off family/size.
6. Render representative normal, long-name, large/negative-value, missing/error/cached and scrolling states. Run the existing native suites, glyph tests, full firmware link and relevant cache-safe audit, then hardware readability/touch checks.

## Acceptance criteria

- Same-role text looks consistent across every module, including details, Settings and menus.
- Titles and identifiers have emphasis without the whole screen feeling heavy.
- Numeric rows scan vertically; clocks/counts do not jitter in width; units remain legible.
- No family changes when a value becomes longer or is fitted down.
- No content, geometry, controls, provider behavior or refresh timing changes are hidden in the typography migration.
- No tiny text copied from the screenshot, missing glyph rectangles, clipped accent/degree/minus glyphs or reduced touch targets.
- Actual native LVGL captures are checked at 1024×600, followed by physical seven-inch readability. A successful compile alone is insufficient.
- The currently accepted smaller Balanced release remains available as the rollback baseline.

## Tonight's result

Reference inspected and preserved, direct-font inventory written, candidates checked against official family metadata, and this migration plan saved. **The on-panel firmware and production typography configuration are unchanged by this planning pass.** No background work or future automation is implied after the turn ends.
