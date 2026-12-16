# Shared typography trials

This document records the earlier native font-family comparison. The user subsequently selected Balanced with a one-step smaller scale; see BALANCED_TYPOGRAPHY.md for the implemented profile and release evidence.

## Central configuration

`test/host/generate_mission_home.py` now offers three profiles, using the same nine shared LVGL font symbols. The existing `current` profile reproduces the accepted font definitions exactly, excluding the generated comment. A single `MC_MISSION_FONT_SOURCE` host CMake option selects a generated family without changing widget code or compiling two families together.

| Profile | Typeface | Headings / values / captions | Native MISSION CONTROL width at 36 px |
|---|---|---|---|
| current | Existing Montserrat Bold | Existing 700 weight and existing per-role widths | 363 px |
| balanced | Roboto at its native 90% width axis | 600 / 500 / 400 | 305 px (16% narrower) |
| condensed | Roboto Condensed | 600 / 500 / 400 | 280 px (23% narrower) |

Balanced is the recommended starting point: narrower and less heavy, without a strongly condensed appearance. Font sizes, original line metrics, panels, data, controls and navigation stay fixed. Width-axis shaping is baked into 4-bpp LVGL glyphs offline; there is no runtime font loading, network requirement or variable-font engine on the ESP32-P4.

Most recently updated titles, instruments, Settings and navigation use these shared roles. Some older labels and the legacy `ham_*` fonts still use direct Montserrat references; these trials deliberately show that boundary. A chosen app-wide rollout should migrate those semantic references too, while retaining icon glyphs and dense-table readability. This is not yet a complete replacement of every font in the application.

## Render and validation

- Current, balanced and condensed Mission Control/RF/Settings native suites passed.
- Condensed Solar/POTA/Logbook native suite passed.
- All nine shared font roles passed ASCII glyph/height checks; both alternatives additionally passed degree, accented Latin, plus/minus, dash, ellipsis and minus glyph checks without fallback substitution.
- All production `main/` files match the accepted release source hashes. No new firmware build or flash was performed for these preview-only trials.

Actual rendered captures and comparisons live under `build/font-comparison`, `build/font-trial-balanced/previews`, and `build/font-trial-condensed/previews`. At 50% comparison scale, small labels are reduced; inspect the full-resolution native sources when judging readability.

## Reproduce

Use the bundled Python/Pillow runtime:

```
python test/host/generate_mission_home.py --profile balanced --output build/font-trial-balanced/fonts.c
cmake -S test/host/ham_ui -B build/font-trial-balanced-host -DMC_MISSION_FONT_SOURCE=/absolute/project/build/font-trial-balanced/fonts.c
cmake --build build/font-trial-balanced-host --target mission_home_test ham_ui_test font_roles_test
```

Run the generated binaries with a preview directory, and `font_roles_test extended` for the alternative family. Run `render_font_comparison.py` after rendering all three profiles. Source provenance and SIL OFL licenses are bundled under `test/host/fonts/`; generated family manifests include hashes and role definitions. No system-proprietary font is embedded in the panel trial fonts.

## Selected follow-up

The default profile now comes from `main/typography_profile.json`: Balanced / down-one. Add `--size-step normal` to the earlier trial commands to recreate their original sizes. Legacy Ham font names now share the generated bitmap/cmap storage, and the unused `ham_fonts.c` is archived. Original comparison images and release binaries are retained.
