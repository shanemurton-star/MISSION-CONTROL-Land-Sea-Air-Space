# Project context — MC-0005 standalone repository

## Identity and architecture

LAND SEA AIR SPACE / Mission Control is the user-facing project name. The independent repository directory is `LSAS`; the original `MissionControl` repository is preserved separately under MC-0005. Active firmware is [LSAS](../../firmware/LSAS/), whose CMake project name is `MissionControl`. The [root README](../../README.md) introduces this independent project. Legacy PlatformIO firmware remains in the original repository; [source provenance](../migration/SOURCE_ORIGIN.md) identifies it. The [starter architecture](../../firmware/LSAS/ARCHITECTURE.md) remains historical, not an authoritative current implementation record.

Verified current target: Waveshare ESP32-P4-WIFI6-Touch-LCD-7B BSP 3.0.1, native 1024×600 MIPI-DSI touchscreen, ESP32-C6 hosted Wi-Fi over SDIO. [Component manifest](../../firmware/LSAS/main/idf_component.yml), [configuration defaults](../../firmware/LSAS/sdkconfig.defaults) and the prior startup log corroborate the target. The prior physical log reports P4 revision v1.3, 32 MB flash and 256-Mbit/32-MB PSRAM; this recovery did not re-detect the physical device.

Current local build: ESP-IDF 6.1, LVGL 9.5.0, P4 target at configured 360 MHz, RGB565 panel. Production application/model/UI sources are principally C; native host CMake also enables C++/ASM for dependencies. Do not assume the old Arduino/ESP32-S3/PlatformIO instructions apply to this application. [Partition table](../../firmware/LSAS/partitions.csv): 6 MiB factory and two 6 MiB OTA app slots, 8 MiB content partition, ordinary NVS, separate POTA auth NVS and coredump partition. Older 4-MiB documentation is superseded for current build facts.

## Runtime boundaries

- [main.c](../../firmware/LSAS/main/main.c): navigation/construction/controller orchestration and staged service startup.
- Services own source access, parsing, validation, scheduling and stable snapshot publication. UI callbacks issue commands; presentation components read UI-owned snapshots. Slow HTTP/TLS, SD and decoder work stays in bounded background workers.
- Shared infrastructure: [network_gate](../../firmware/LSAS/main/network_gate.c), [sd_storage](../../firmware/LSAS/main/sd_storage.c), [sharp maps](../../firmware/LSAS/main/sharp_map.c), [snapshot policy](../../firmware/LSAS/main/snapshot_policy.h), [stability diagnostics](../../firmware/LSAS/main/stability_diagnostics.c).
- Services present in the application include Weather/NWS, Aircraft, Maritime/direct AISStream, Satellites/TLE calculations, Solar/NOAA, POTA/public and account views, PSK Signal Reach/Band Activity, Cluster spotting, receive-only APRS-IS, WSJT-X Contact Lookup and QRZ-linked local SD logbook. Availability/coverage differs by source; task creation or Wi-Fi association does not establish healthy/live coverage.
- Runtime remains on the panel. A Mac gateway/server is not part of current Maritime operation or this recovery. Older `backend/` artifacts remain historical and are not an instruction to start a service.
- Settings/user preferences use existing NVS/service stores; logbooks, histories, maps and imagery use existing SD helpers. Do not copy credentials or raw private device/packet logs into continuity records.

## Resource constraints

Preserve bounded PSRAM allocations, internal/DMA reserves, immutable map leases and small GUI work units. No unbounded station/report collections, repeated synchronous decode or SD/HTTP on the touch/render path. Current sharp-map implementation supports at most 640×400 viewport frames under a 2-MiB global frame budget and eight RGB565 tile buffers; see [existing sharp-map notes](../../firmware/LSAS/docs/SHARP_SD_MAPS.md) and source for current admission limits.

Current app: **5,668,640 / 6,291,456 bytes**, **622,816 bytes / 9.90% free**. [Current local verification](verification/MC-0005-local-checks.json) and [migration result](handoffs/MC-0005-result.md) pin the standalone build; [MC-0001 verification](verification/MC-0001-verification.md) pins the prior flashed identity. Existing cache-safe direct-display build options were preserved: `MC_DISPLAY_DIRECT_TRIAL=ON`, `MC_POTA_CONNECTION_PROBE=OFF`. Do not change SDK options, partitions, font compression or SD data to recover screenshots.

## Safe build/test/capture entry points

Use the existing installed ESP-IDF 6.1 environment. Do not run `set-target`, install dependencies or flash for a documentation task.

```sh
cd firmware/LSAS
./tools/build_firmware.sh
cmake -S test/host/ham_ui -B build/current-mc-host
cmake --build build/current-mc-host -j6 --target signal_controller_test signal_observatory_test aprs_map_test aprs_detail_test aprs_map_worker_test
```

The new host directory preserves prior builds. Full actual capture/test commands and required **existing** map fixture paths are in [verification](verification/MC-0001-verification.md). Outputs are native LVGL **host fixtures**, not live data or photographs of the LCD. Reuse an installed toolchain; if unavailable record the blocker instead of installing it without approval.

Existing [run_reach_aprs_polish.py](../../firmware/LSAS/test/host/run_reach_aprs_polish.py) and [run_health_map_checks.py](../../firmware/LSAS/test/host/run_health_map_checks.py) enumerate useful cases but have fixed historical output directories. Do not overwrite old evidence by rerunning those runners blindly; use their binaries/cases with a new MC-specific output directory. Existing [capture_panel.py](../../firmware/LSAS/test/host/capture_panel.py) records **serial text**, not a screen image, and opening a serial port can disturb a board. No new serial/device session or flash was performed in MC-0001.
