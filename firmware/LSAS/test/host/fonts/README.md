# Offline typography trial sources

Google Fonts Roboto and Roboto Condensed variable TTFs are stored with their SIL OFL 1.1 licenses and hash-pinned provenance. The generator rasterizes selected widths/weights into native LVGL font data; no TTF reader or download is used by firmware. These files are host/build inputs only. The user-selected production family is Balanced Roboto at 90% width and one step smaller, configured in main/typography_profile.json. Only the generated selected family is compiled.
