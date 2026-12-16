# Location settings, Settings navigation and My POTA graphics

## Completed changes

- Settings Save uses a transient 16 KiB internal-RAM worker stack instead of the 8 KiB PSRAM stack. ZIP/TLS and NVS work are outside LVGL. Allocation failure retains the draft, duplicate submission remains guarded, and completion logs the unused stack without credentials.
- ZIP lookup uses the existing shared network gate, including its AIS-yield behavior, with a bounded 30-second wait and internal-memory reserve before TLS. HTTPS/HTTP fallback and the same public ZIP provider are preserved. Parsed coordinates must be finite and in the weather service's supported range.
- Weather completion refreshes the visible dashboard/forecast heading and units if the user left Settings before Save finished. Weather snapshots carry their latitude/longitude. A ZIP change invalidates a snapshot for a different location, wakes the worker, and increments a request revision. Results from earlier locations cannot publish or overwrite the cache. Partial forecasts inherit data only for the same coordinates. A service failure after changing locations cannot relabel the old city's weather as current/cached weather for the new city.
- Weather's cache schema is now 2; old coordinate-less cache blobs cannot establish location identity, so they are ignored until a fresh fetch writes a bound cache. Other service caches, logbook/history and preferences are unchanged. An invalid previously saved coordinate logs a startup error rather than causing a fatal startup check.
- Settings' hamburger is now a full-size clickable button that hides/detaches the keyboard and opens the existing shared navigation. Drafts remain intact, with Close unchanged.
- My POTA now uses three original SVG-authored illustrations for the operator/parks, hunter map/search and portable activator station. They are rendered once to small transparent PNG assets for the existing LVGL decoder. The former procedural line art is removed. No data, metric callback or refresh behavior changes.

## Verification

`python3 test/host/run_weather_location.py` extracts and runs the actual weather task, location setter, cache loader and ZIP gate wrapper with deterministic IO under ASan/UBSan. It verifies stale in-flight results are discarded, only the new coordinates reach the cache, same-location weather is retained, old unbound caches are rejected, ZIP validation/gate ownership is correct, and failures preserve only eligible cached data.

All 15 coordinated native LVGL suites passed. The actual Settings builder is exercised with pointer taps, keyboard input, Save and the new menu button; the test verifies the keyboard closes and the draft revision is retained. My POTA screenshots use fixture observations. Artwork source and rendering tool: `main/assets/my_pota_*.svg`, `test/host/render_my_pota_art.cjs`.

Actual previews: `build/settings-pota/previews/settings-menu-button.png` and `build/settings-pota/previews/my-pota-preview.png`. Firmware/build/display-audit logs and source/artifact manifest are retained under `build/settings-pota/`.

No crash backtrace for the user's earlier ZIP failures was captured: the previous capture showed background Fleet Watch requests but no panic. The stack/transport changes address concrete unsafe paths; the exact ZIP save, persistence after reboot, actual NWS station update and physical menu/graphics still require a panel check after flashing. Simulated IO tests do not establish provider availability or reproduce every hardware crash.

## Exact user case and release

The ZIP provider returned 48327 → Waterford, MI at 42.6438, -83.4076. The actual response is retained in `build/settings-pota/zip-48327.json`. This verifies provider data on the Mac, not the panel TLS/save path.

Final binary: 5,873,984 bytes, SHA256 `9e736a5b2a9e19127606e1874fbc2b9f3cab94598ecddc04853d12026d1564bf`. Full firmware build succeeded, 7% of the 6 MiB app partition remains free, and the final cache-safe ISR placement audit passed. Existing unused-code warnings in main.c remain. Native UI tests passed for all 15 coordinated suites; the menu pointer test retains the draft and hides the keyboard.

The host test now also compiles the actual ZIP parser against the retained 48327 provider fixture using the project's cJSON dependency. It confirms Waterford, MI (42.6438, -83.4076), the HTTPS-to-HTTP fallback, rejection of malformed/non-finite coordinates, and refusal to start HTTP below the internal-memory reserve. These tests use deterministic HTTP input; panel networking/persistence remains a separate check.

## Verified on the panel

The final flash hash was verified. Startup reports ELF prefix `148d727e1`; there is one POWERON in the 180-second capture. The panel resolved ZIP 48327 to Waterford, MI at 92.858 seconds, completed the settings job with `ESP_OK` and 12,608 unused stack bytes, then fetched NWS weather again at 102.821 seconds. The user confirmed Save/Weather, the Settings hamburger and My POTA graphics all work correctly. No panic/assertion/watchdog/brownout appeared in that capture. A future cold-boot preference persistence check remains separate from this successful runtime save.

## POTA activation-attempt semantics

The user's public KF8EFV profile was checked directly at https://api.pota.app/stats/user/KF8EFV. It reports activator `{activations:1, parks:1, qsos:11}` and attempts `{activations:1, parks:1, qsos:11}`. That attempts total includes this successful activation; our old Pending/incomplete caption and detail explanation were incorrect. They are replaced with Includes successful activations and an explanation that the count includes successful attempts, without reclassifying logs, changing the source value, or inferring pending/failed counts. POTA's official rules specify 10 QSOs within one UTC day for a successful activation: https://docs.pota.app/docs/rules.html#activations--attempts.

Caption-only follow-up binary: 5,874,016 bytes, SHA256 `966b996c9e059ece2848b88a9e6a8905b4efa7ba54c7996fc248f2801456f856`. The full firmware and native My POTA UI checks passed; an actual preview confirms the new caption fits without truncation. Fixture attempt totals were made consistent with successful activation totals. Source profile values remain unchanged.

The caption-only follow-up was hash-verified and booted. The observed ELF prefix `857174874` matches the archived image descriptor. The 40-second capture contains one POWERON and no panic/assertion/watchdog/brownout. Startup reached the home screen after the existing 20-second provider-readiness timeout. One cache-save error counter was reported during startup; this capture alone does not identify its source or establish a caption-related failure. The full Location/menu/artwork paths had already passed the user's hardware check before this wording-only change.
