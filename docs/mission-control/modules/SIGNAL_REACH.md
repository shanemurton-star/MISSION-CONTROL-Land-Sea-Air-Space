# Signal Reach — current implementation recovery

Checkpoint: MC-0001, 2026-12-16. **Verified in current source and native host captures. Latest correction's physical UI acceptance is unknown.** Current source matches all relevant hashes in the previously flashed December package. [Verification](../verification/MC-0001-verification.md), [native overview](../screenshots/MC-0001-signal-reach-overview.png), [zoom/pan](../screenshots/MC-0001-signal-reach-zoom-pan.png), [no saved data](../screenshots/MC-0001-signal-reach-no-data.png).

## Source and behavior

- [main.c](../../../firmware/LSAS/main/main.c): `create_signal_reach_dashboard`, `refresh_signal_reach_dashboard`, `reach_country`, `reach_region`; service entry from RF Operations and shared navigation `NAV_REACH`.
- [signal_observatory.c/.h](../../../firmware/LSAS/main/signal_observatory.c): native presentation/controls, [reach_viewport.h](../../../firmware/LSAS/main/reach_viewport.h): transforms; [radio_spots_service.c/.h](../../../firmware/LSAS/main/radio_spots_service.c): PSK source, identity, publication, cache/scheduling; [reach_summary](../../../firmware/LSAS/main/reach_summary.c): independent RF summary.
- PSK Reporter sender-callsign query uses the configured station identity, `flowStartSeconds=-1800`, `rptlimit=300`, `rronly=1`, `noactive=1`. This is a bounded 30-minute report request, not proof of complete/global coverage. The HTTP response is capped at 256 KiB.
- Parser counts reports with usable receiver locators, deduplicates retained receivers by callsign (locator fallback only when callsign is absent), keeps latest report per receiver and has a **512-entry retained bound**. RECEIVERS and REPORTS therefore measure different things; they can naturally match when each receiver contributes one valid report. Band/regional totals describe retained observations, not invented global activity.
- Code-configured successful remote interval is 300 seconds, failure retry 90 seconds, HTTP 429 retry 900 seconds. These describe implementation scheduling, not a newly verified provider entitlement/policy. UI updates a real worker deadline; a saved snapshot still within its freshness window can be CURRENT without a new request.
- Versioned validated SD cache (`radio/reach_v1.bin` and compatibility read paths), current identity checks and publication rules preserve recent valid data on failure and reject older/foreign data. Station change resets summary/map state. Do not assume a missing current response means stored data should be discarded.

## Current screen

- ALL CAPS title, optically aligned callsign/provider/Wi-Fi; no leading provider lamp. Three centered metric groups: RECEIVERS / REPORTS / FARTHEST. Numeric distance and ordinary `mi` have separate real glyph fonts and a common baseline. NA, SA, EU, AS, AF, OC order remains.
- World reception map **634×336**; canonical equirectangular endpoint spans 575/287, one canvas transform for imagery, sharp-map viewport, scatter, pointer/inverse projection and clipping. Uniform World fit and minimal page-colored polar margins; correct geography is not distorted to match generated art.
- 1×/2×/4×, minus/plus/World, bounded drag-to-pan; saved viewport and station-change reset preserved. Ordinary map dots remain **three physical pixels** at each zoom, independent of SNR. Eleven existing band colors remain shared with strip/row data.
- Five complete receiver rows visible, **twelve fixed scrollable row slots** retained. Callsign, approximate country (`~`), distance, band/mode/SNR and sorted farthest data remain. No new receiver tap-to-highlight or band-isolation behavior is implied.
- Removed Reception map, Drag to explore, routine SD-detail and permanent country/scroll helper lines; actual map/source errors remain in the footer with genuine retry/refresh timing. Unknown, waiting, cached, empty and rate-limited states remain controller-driven. Trends and its route/dependency are absent from the current production UI; older proposals do not authorize restoring them.

## Historical “48 receivers” symptom

**No 48-entry cap was found in the inspected current service/model path.** `SIGNAL_REACH_MAX=512`; a current-production controller fixture displays 128 receivers and the native stress case exercises 512 observations. Those checks rule out a hard 48-entry presentation limit in these tested paths. They do **not** prove the live provider returns more than 48 for this user's conditions, identify the original older-panel cause, or establish complete coverage. The current request's `rptlimit=300` is a separate source constraint. No live PSK query or physical observation was made during this recovery; original cause/current live counts remain unknown.

## Evidence / limitations / next check

Fresh native overview, source/rate-limited/no-data and zoom/pan states are indexed in [ASSET_INDEX](../ASSET_INDEX.md). Controller tests preserve counts/scroll and avoid full snapshot recopy on clock-only redraws; stress checks include invalid coordinates, distance glyphs, long text, zoom/reset, 512 observations and twenty lifecycle cycles. Model tests cover original/new canvas projection and bounded drawing.

Host fixtures are not live RF reports or physical LCD acceptance. Live-provider limits, sustained SD/network load, physical touch and any actual count discrepancy still require an authorized panel review. Approximate countries are not authoritative DXCC resolution. Most recent [design request](../handoffs/recovered/2026-12-14-reach-aprs-polish.md) supersedes old November geometry/Trends notes; original histories remain unchanged.

## Observed unresolved defect — MC-0001

The fresh [no-data capture](../screenshots/MC-0001-signal-reach-no-data.png) shows “NO SAVED RECEPTION DATA” in the body while the footer says “PSK Reporter rate limited · Saved data retained.” Source corroboration: `signal_observatory_freshness()` unconditionally chooses the retained-data phrase for `RADIO_SPOTS_RATE_LIMITED`, without checking `has`. This is a verified status-copy contradiction in the tested production path, not evidence that a cache exists. Existing tests pass but do not assert this wording's conditional validity. No code change was authorized or made; a future scoped fix and regression check need owner approval.

The separate 512-point/pan stress screenshot manually supplies presentation fields after cycling freshness states; its footer is not a coherent live-service snapshot. Use it for geometry/dot/scroll evidence, not freshness correctness. The normal controller overview and no-data capture drive the production controller more coherently.
