# Balanced typography — one step smaller

User-selected profile: Roboto at its native 90% width, with semibold headings/values, medium body text and regular captions. The shared scale is reduced one step; the smallest labels retain a 14 px floor. Controls, panel bounds, icons, data and navigation remain unchanged.

| Semantic role | Previous | Selected |
|---|---:|---:|
| Page title | 36 | 32 |
| Section title | 24 | 22 |
| Hero value | 56 | 48 |
| Instrument value | 44 | 40 |
| Body/value | 20 | 18 |
| Clock/footer identity | 28 | 24 |
| Caption/status | 16 | 14 |
| Dense label | 14 | 14 |

`main/typography_profile.json` is the default family/size selector. To increase the size while retaining Balanced, change `size_step` to `normal`, run `test/host/generate_mission_home.py` with the bundled Pillow runtime, build and flash. The generator supports explicit `--profile`, `--size-step` and `--output` for isolated native comparisons. No font download or font interpreter runs on the panel.

All nine shared font definitions live in `mission_home_fonts.c`. Legacy `ham_title_font`, `ham_header_font` and `ham_clock_font` now refer to the same bitmap/cmap storage through compatibility descriptors; 41 older heading references therefore follow the chosen family. The old standalone raster file is preserved under `test/archive/pre-balanced-typography/ham_fonts.c` and removed from active target/host builds. The older artwork generator no longer emits app fonts. Existing icon glyphs and direct chart/table fonts are deliberately retained, so this is not a forced substitution of every font reference.

Mission Control's instrument values now use the shared centered value zone. Supporting labels use the shared body role. Fonts shrink within the existing areas, leaving space rather than packing in extra data or reducing touch targets. The extra five transparent value-zone objects are reused, not created on updates.

Validation: all 15 native UI suites and 8 border-width variants passed, plus 12 font-role/compatibility checks covering ASCII, degree, accented Latin, plus/minus, dash and ellipsis. Glyphs stay within line bounds; the three compatibility names share backing raster data. Native Mission Control, RF Operations, Settings, Aircraft, Solar, Logbook and other covered pages were rendered and inspected. Full ESP32-P4 firmware link passed; 22% of the app partition remains free. Cache-safe display ISR code placement and canonical theme/removal source guards passed.

The release, screenshots, hashes, build logs and hardware flash evidence are under `build/balanced-small-20261109`. The prior accepted firmware and font source are retained under `build/next-polish-20261109` and this release's `before/` directory. Hardware appearance/readability acceptance is separate from host render success.
