# System Health, APRS styling and Signal Reach exploration

Implemented 2026-11-26. Target: native LVGL, 1024 × 600, Waveshare ESP32-P4.
Built without flashing during implementation; subsequently flashed on explicit user request (see below). This work preserves the cache-safe display configuration and existing POTA/account work.

## System Health

`system_health_collect.c` owns a low-priority background sampler; it performs no provider requests and does not change service schedules. SD status and service locks are kept out of LVGL callbacks. A nonblocking snapshot copy feeds `system_health.c`, which owns native arcs, shared fonts/surfaces, scrollable source inventory and measured detail overlays. Collection begins on first opening System Health; the existing UI heartbeat independently maintains the recent delay history from boot.

- Internal pool: `MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT`.
- External pool: `MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT`.
- Each percentage uses matching free/total capability flags. These are allocatable heap pools, not physical board RAM capacities.
- SD is available only when mounted with valid free/capacity readings. Used is total minus free; unavailable is N/A, never full. Resource details include the SD error.
- Largest contiguous block is a current internal-pool reading. The allocator's sum of per-heap historical minima is explicitly identified in details, not treated as an instantaneous aggregate minimum or fragmentation percentage.
- Warning hysteresis is centralized in `resource_health.h`: below 12% free warns; above 16% recovers. Missing resources remain unavailable rather than a fabricated percentage.
- Uptime is monotonic. Maximum UI scheduling delay remains **since boot**, not touch latency.
- `ui_delay_history.h` maintains 60 bounded interval peaks at two-second cadence. Missing heartbeat intervals are gaps; a long stall never generates repeated fabricated samples. Partial history remains partial. The graph reports its real scale.
- Sources include Weather, Aircraft, Maritime AIS, Solar, POTA, Satellites, Signal Reach, APRS-IS, Logbook/history, Cluster spots and PSK spots. More than eight rows scroll in the two-column inventory.
- Adapters use actual snapshots/status/errors, not task-start flags. Quiet connected streams remain connected. AIS is labelled Limited/sample, with message receipt and actual latest vessel-position receipt distinguished in details. Satellite calculations and oldest loaded TLE retrieval time are distinct; retrieval age is not orbital-element epoch age. Wi-Fi association/RSSI does not assert Internet connectivity.
- Weather's public snapshot exposes fetch time, not observation time. This limitation is explicit; no observation timestamp is invented. Some summary APIs do not expose an error code, which is identified when appropriate. POTA's health row describes public spots, not the authenticated account session.

## APRS dark regional map

`aprs_map_style.c` is a separate, bounded worker. It holds a lease on the immutable raw tile generation, uses the existing libpng dependency with PSRAM allocators and strict 256 × 256 limits, and publishes RGB565 derivatives with the **same** generation and projection metadata. Roads, labels, vegetation and water receive different palette treatments (`aprs_map_palette.h`); this is not a whole-image tint.

- No new remote provider, network request or tile prefetch. Shared POTA PNG bytes remain unchanged.
- SD derivatives use `pota/aprs_v2_{zoom}_{x}_{y}.bin`. Style version, raw-content hash, output size and styled-content hash are validated. SD/cache failures do not prevent a usable decoded frame.
- Decoding never occurs in draw callbacks or on every refresh. Output is 128 KiB/tile, at most 12 tiles (1.5 MiB/frame), plus one approximately 128 KiB staging buffer and bounded libpng workspace. Publisher/visible/trail leases may share a frame; replacing a visible generation can briefly keep two styled frames (~3 MiB), in addition to existing raw tiles and decoder workspace. No scaled whole-map framebuffer is allocated.
- Worker admission preserves internal-memory reserves (72 KiB free and 12 KiB largest block before starting its 8 KiB stack). A waiting message explains deferred styling. Active network streams retain their existing scheduling/admission rules.
- Failed styling keeps the old usable frame; retry is bounded to 30 seconds. Leaving the page cancels pending tile work and drops publisher ownership. UI image caches are dropped before releasing visible/trail references.
- Main map and trail modal both use styled RGB565 tiles. Station symbols, colors, favorites, selected/stale distinctions, home position, geographic controls and trails retain their existing logic.

OSM policy was checked at [the official tile policy](https://operations.osmfoundation.org/policies/tiles/). The existing tile fetcher has an identifying MissionControl User-Agent and 30-day raw cache, exceeding the seven-day fallback minimum. Attribution remains visible in main/trail views. No offline-area download or bulk fetch was added. Preview tests reuse the existing local zoom-6 tile fixtures; they make no map requests.

## Signal Reach viewport

`reach_viewport.h` defines the equirectangular forward/inverse transform, original 575/287 endpoint convention, anchor zoom, bounded pan, clamp and reset. The image and report overlay share its center and scale. Native controls have 44-pixel minimum targets: minus, plus and World. Finger motion visibly updates the map while pressed; a three-pixel motion threshold prevents jitter. Wheel/rotary input can anchor zoom at the pointer where an input driver emits those events. Pinch is not implemented.

- Levels: 1×, 2×, 4×. World restores the original centered view. Horizontal and vertical exploration are clamped deliberately; longitude does not wrap/duplicate reports at the seam.
- Viewport survives data refresh and page navigation for the same station callsign. A changed station identity resets it. Reboot returns to World.
- Every valid loaded receiver is considered. Dots are redrawn as three physical pixels at every zoom, independent of SNR; the overlay itself is never scaled.
- Summary totals, band/region counts, receiver list semantics, reporting window, provider requests and refresh cadence are unchanged. Off-screen points are clipped, not removed from the data.
- Existing 512 × 256 asset remains the fallback and only basemap. At 4× its coastline is visibly soft, as the actual screenshots show; 8× would magnify this further without adding geography. Maximum is therefore 4×, with no large new embedded/SD asset. The sanitized host render benchmark is recorded in `reach-test.log`; it is not a panel timing claim.

## Verification and previews

Artifact directory: `build/health-map-refinement/`.

- `python3 test/host/run_health_map_checks.py`: ten offline ASan/UBSan regression groups covering viewport endpoints/inverse/anchor/clamps/reset, resource validity/hysteresis, delay-ring gaps/bounds, fixed-size dots, APRS marker changes, retained-map feedback, concurrent tile ownership, APRS store/parser/cache and overview semantics.
- Native LVGL tests: `system_health_test`, `signal_observatory_test`, `aprs_map_test`, `aprs_map_worker_test`, plus existing `aprs_detail_test` construction checks.
- System Health: native gauges, unavailable SD, resource/source details and repeated teardown.
- Signal Reach: 20 create/delete cycles, bounded objects, 512 reports, unchanged totals through zoom/pan, actual simulated pointer drag, World, controls, countdown/map redraw isolation, dense/empty/cached states. Projection model tests include 1,000 coordinates at each zoom. Image resampling retains the original endpoint/rounding convention; a fraction-pixel raster edge is subject to LVGL's normal sampling.
- APRS: actual production screen/trail constructors and decoder extracted into the native harness. Immutable source bytes, valid/malformed tile decoding, generation handoff, cache reuse, trail retention, failed retry, cancellation and teardown are tested. Expected malformed-PNG messages in logs belong to deliberate negative tests.
- Actual 1024 × 600 renders in `previews/`: `system-health.png`, unavailable storage, `aprs-regional.png`, trail modal, and Signal Reach World/2×/4×/panned/dense/cached/empty states. Data in screenshots is explicitly labelled fixture data, never live diagnostics.
- Full ESP-IDF firmware build with `MC_DISPLAY_DIRECT_TRIAL=ON`, `MC_POTA_CONNECTION_PROBE=OFF`; final code-placement audit and exact artifacts/hashes are recorded beside the build log.

## Visual review and remaining hardware checks

The Health composition follows the reference's four resource/network cards above a runtime panel and source inventory. Deliberate differences are the canonical application Balanced fonts, thin arcs/shared rounded borderless surfaces, truthful association terminology, measured values instead of the illustration, and a scrollable complete inventory instead of limiting the page to eight sources. Overlapping uptime/gauge/trend labels discovered in the first render were corrected. APRS keeps regional OSM roads and city labels rather than substituting the coarse world map. Signal Reach retains its approved dashboard layout around the new controls.

Implementation verification was host-only; the subsequent authorized flash is recorded below. Physical acceptance remains pending: physical touch/drag feel and render latency at all zooms; APRS cold/warm SD styling time and actual peak heap/stack readings; water/road/label readability at regional tile zooms beyond the available zoom-6 fixtures; navigation and trail lifetime under rapid requests on the device; source states during real service outages; and a display-flash/stability soak. Host timing and ASan checks cannot establish those hardware outcomes. No claims of physical touch, DMA/cache correctness or long-duration stability are made from screenshots/builds alone.

## Changed-file inventory

- New runtime/model/panel files: `main/system_health.{c,h}`, `main/system_health_collect.c`, `main/resource_health.h`, `main/ui_delay_history.h`, `main/reach_viewport.h`, `main/aprs_map_style.{c,h}`, `main/aprs_map_palette.h`.
- Integration: `main/main.c`, `main/CMakeLists.txt`, `main/signal_observatory.{c,h}`, `main/stability_diagnostics.{c,h}`, `main/aprs_service.{c,h}`, `main/satellite_service.{cpp,h}`. Existing authentication, provider request scheduling, POTA payloads and map-generation projection code are preserved.
- Host verification: `test/host/ham_ui/CMakeLists.txt`, `system_health_test.c`, `aprs_map_test.c`, `extract_aprs_map.py`, updated `signal_observatory_test.c`; `test/host/test_reach_viewport.c`, `test_health_models.c`, `test_aprs_map_style.c`, `run_health_map_checks.py`, and isolated `test/host/aprs_style_stubs/`.
- This report and generated artifacts under `build/health-map-refinement/`.

Additional rendered states include source/resource detail overlays, low memory/full SD/absent PSRAM, unconfigured/error sources with a partial trend, the unstyled APRS baseline, and a requested-map retry retaining the previous frame. The APRS palette was refined after direct before/after review to preserve blue water labels and muted arterial-road contrast separately from water fill.


## User-authorized flash

The archived application was written at factory application address `0x20000` on the ESP32-P4 programming adapter (`1A86:55D3`); esptool verified the written hash and reset the device. Application SHA-256: `6fbb51fc7a0151984993200a68bb02f13d32d109456f75f4e57d3248408f603b` (also recorded in `SHA256SUMS.txt`). No NVS, SD, partition table, bootloader or radio port was written. A passive post-flash capture checks continued startup/runtime activity. Its early application-description output may precede capture, so runtime ELF identification must not be claimed unless observed. Physical acceptance is pending the user's check.

The completed 70-second passive capture contains continued runtime through uptime 62 seconds, with no panic, assertion, watchdog or UI-stall marker. Maximum recorded UI scheduling delay was 292 ms (not measured touch latency). The early boot ELF-description lines were not captured. Normal service reconnection messages and an existing flash-blob save-error observation were recorded; this short capture does not establish all-source connectivity or a clean long-duration soak.
