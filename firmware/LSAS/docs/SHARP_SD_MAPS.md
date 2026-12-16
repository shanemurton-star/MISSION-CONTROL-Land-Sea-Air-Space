# Sharp SD maps

Implemented November 28, 2026. The user subsequently authorized an application-only flash with “continue thru flash.” No SD formatting, user-data replacement, provider changes or Mac runtime service is involved.

## Consumers and geometry

One shared asynchronous loader serves Signal Reach, Great Lakes overview, all five waterway detail screens, Spotting’s world view, and My POTA’s park-history world/Great Lakes locator. The shared `world_map_asset()` descriptor remains 512 × 256. Satellite sky plots do not use it and are unchanged.

Signal Reach uses equirectangular endpoint registration: its canonical spans are 575 and 287 pixels. Regional maps use their original full pixel-area Web Mercator bounds, with 564 × 264 logical pixels for Great Lakes and 584 × 360 for waterways. The waterway registry now identifies its full-extent sharp map explicitly, separately from optional curated-focus fallback bounds. Native lock art, labels, vessel selection, reporting window, refresh behavior, counts and three-physical-pixel Signal Reach dots remain in their existing screen-space paths.

Current interaction remains 1×/2×/4×. Level selection picks the smallest available raster at least as dense as the screen transform, allowing a one-percent scale tolerance. The pack’s 8× world/Great Lakes levels are validated but do not add a new UI zoom. Spotting and POTA history retain their own existing coordinate contracts.

## Bounded loading and lifetime

- Eight shared 258 × 258 RGB565 tile buffers: **1,065,024 bytes** of PSRAM maximum. There is no per-page tile cache, whole-world framebuffer or bulk prefetch.
- Three registered map views maximum. A fourth uses its built-in fallback.
- Composed viewport frames are at most 640 × 400. The **2,097,152-byte global frame budget includes headers and in-flight/retained frames**. Allocation failure keeps the prior view/fallback; it never spills imagery into internal/DMA memory.
- Manifest/catalog/pixel allocations use PSRAM on firmware. The compact catalog occupies roughly 33 KiB; the manifest is limited to 400,000 bytes, nesting to 12, and tile entries to 1,024. The temporary cJSON tree also uses the application’s existing PSRAM allocator and is freed immediately after validation.
- One low-priority 8,192-byte-stack worker performs file I/O, SHA verification and composition. Its creation requires at least 96 KiB internal free heap and a 16 KiB largest internal block. It yields every eight rows. No SD read or PNG decode is added to a touch/draw callback.
- View changes coalesce for 100 ms. Canceled/closed views discard work safely. A shared eight-slot LRU can recycle tiles because LVGL draws immutable, separately leased viewport frames rather than pointers into that LRU.
- UI polling installs completed frames and invalidates the installed LVGL image/header cache entries before releasing the previous frame. Deletion unregisters the view, stops its timer and releases its GUI lease. The worker holds a separate client/frame reference while finishing or canceling.
- During a changed viewport, the old frame is transformed using its captured geographic affine transform over the matching built-in fallback. Newly exposed areas use that fallback. Markers continue using the current viewport. A completed frame is installed atomically; zoom/pan/selection are not reset by a resolution change.
- Completed SD detail suppresses the redundant enlarged fallback draw. Idle raw tiles/catalog are released after 30 seconds. Mounted/generation checks run every five seconds while views are active; failed jobs retry after five seconds. These are offline map checks, not network/provider refreshes.

`sharp_map_metrics()` exposes current/peak frame allocation, last cache allocation, tile reads/hits/failures, longest file read and last frame duration. Firmware logs these at most once per ten seconds while jobs complete, together with internal free heap and the task’s stack watermark. Hardware values are not inferred from host values.

## Validation and pixel format

The parser checks the exact v1 schema, all seven canonical ids, projection, coordinate convention, full bounds, logical size, allowed levels, dimensions, grid counts, unique map/level/tile entries, valid partial core sizes, exact byte counts, lowercase 64-digit hashes and canonical relative file names. Unknown versions, unsafe paths, duplicate object keys, excessive nesting, overflow-shaped inputs and unexpected sizes are rejected. Tile paths are derived from the validated registry, never copied unchecked into an SD path.

Each file is exactly 133,128 bytes with no image header: top-to-bottom, little-endian RGB565, stored dimensions 258 × 258, stride 516. One-pixel gutters supply bilinear neighbors but never add geographic area. Partial cores are clipped to the declared raster size. The worker composes output on one continuous fractional sampling grid, so adjacent source tiles cannot accumulate separate placement rounding. World pixel centers and regional pixel areas have separate sample formulas. The frame descriptor is explicitly `LV_COLOR_FORMAT_RGB565`, with `width * 2` stride, without display-side pre-swapping.

A single storage-lock acquisition covers one bounded file operation, using the root and generation returned by `sd_storage`; checksumming/composition happen after release. Missing/card-removed/busy storage, invalid manifests, missing/short/oversized/corrupt tiles and allocation failures retain safely owned imagery and show a built-in/retained/loading detail state. Real contacts and provider statuses are not discarded or relabeled as live.

## Installation state and path

Prepared, verified install payload:

`build/sharp-maps/pack/sd/missioncontrol/maps/sharp-v1/`

It contains the manifest plus 861 raw tiles: 114,623,208 pixel bytes, plus the 276,626-byte manifest. The firmware resolves this as:

`<root returned by sd_storage>/maps/sharp-v1/manifest.json`

The current storage service’s root ends in `missioncontrol`; the directory on an ordinarily mounted card is therefore `missioncontrol/maps/sharp-v1/`. Do not add another `missioncontrol` beneath the returned root. Do not merge with or replace a different existing sharp-v1 pack without checking it first. No formatting or account/logbook/cache deletion is needed.

The physical SD card was not mounted during the initial firmware flash, so that flash alone used the built-in fallback. **The user subsequently inserted the card and the pack was copied and verified on November 28, 2026**, as recorded below. It becomes available when the card is returned to the panel. No asset-copy endpoint was added to the firmware.

## Reproduction without mutable downloads

Reusable generator: `test/host/sharp_maps/build_maps.cjs`.

```sh
node test/host/sharp_maps/build_maps.cjs \
  --input build/sharp-maps/pack \
  --repo . \
  --output /tmp/new-sharp-pack \
  --sharp-module /absolute/path/to/node_modules/sharp
```

The input directory supplies the three pinned Natural Earth GeoJSON files under `sources/`; the repository supplies the original regional SVG/JSON masters. `source-lock.json` pins every input hash. Source changes fail before output creation; an existing output directory is refused. There are no downloads. The generator preserves provenance, renders fresh vector detail, writes gutters/cores/checksums and independently checks every tile against decoded PNGs and neighboring overlaps.

The regenerated manifest is identical to the supplied manifest, including **all 861 tile SHA-256 hashes**. The six regional SVG masters also match the originals in the supplied package. Evidence: `build/sharp-maps/reproduction.json`, `generator.log`, and `reproduced/validation.json`.

Natural Earth is [public domain](https://www.naturalearthdata.com/about/terms-of-use/). Existing OSM attribution and [ODbL information](https://www.openstreetmap.org/copyright) remain visible for waterway sources. Higher raster detail does not establish navigational accuracy, current notices, lock status, queue or wait time.

APRS and live POTA street tiles retain their separate actual provider z/x/y pipeline, style/version/coordinate generations, immutable leases, identifying User-Agent, attribution and existing cache behavior. No world crop substitutes for roads; no public-OSM bulk download/offline street pack was added. See the [OSM tile policy](https://operations.osmfoundation.org/policies/tiles/).

## Checks and actual renders

Artifacts and native 1024 × 600 screenshots are under `build/sharp-maps/`. All displayed observations in host screenshots are explicit deterministic test fixtures, not current personal/live reports.

Passed:

- Manifest/SHA tests, all 21 map/zoom compositor frames, LRU churn beyond eight tiles, allocation/read/checksum failure paths.
- **24,108 independent PNG-reference probes** across fractional placements, core seams and partial edges.
- Nine real asynchronous disk-loader fixtures: absent manifest, wrong version/projection/bounds, unsafe path, missing tile, short tile, extra tile and checksum mismatch. Fixtures are newly created artifact directories; the supplied pack is untouched.
- Actual installed native LVGL software decoder: RGB565 red/green/blue primaries, little-endian bytes and explicit 516-byte stride.
- Async frame publication, retained/recovered storage and allocation failures, storage-generation change, rapid pan/zoom, three simultaneous view slots and repeated close-during-pending-load teardown under ASan/UBSan.
- Signal Reach: all existing zooms, dense North America/Europe, World reset, anchored zoom, drag, unchanged reports/counts, native three-pixel dots, 512-report fixture and 20 lifecycle cycles.
- Great Lakes: 1×/2×/4×, pan/reset, overlapping vessel picker and profile; all five waterways at initial focused views, regional views and all 1×/2×/4× levels, selection, reset, Conditions/Notices and teardown.
- Spotting and POTA history: built-in and opt-in SD renders, existing filters/selection/map/UTF-8/empty states and teardown.
- Existing APRS native map/trail and worker cache/lease-generation/cancellation checks. Deliberately truncated PNG fixtures produce expected libpng warnings and recover.
- Full ESP-IDF firmware build with accepted display trial configuration, and final display ISR placement audit: 11 required and 54 reachable symbols pass. Indirect callback/data placement remains a runtime/manual qualification.

Host stress measurements: viewport-frame peak **1,868,064 bytes**, eight-tile cache **1,065,024 bytes**; longest host disk read **2 ms** in that run. Host 4×/512-report native refresh average was **0.665 ms** after suppressing redundant fallback overdraw, compared with **38.557 ms** in the earlier version of this host test that rendered both layers. These figures are desktop test measurements, not ESP32 timing or guarantees.

The archived application and ELF, hashes and full build log are in the same artifact directory. Application size is 6,144,240 bytes; 147,216 bytes remain in the 6 MiB slot. Existing unused legacy-function warnings are retained.

Actual renders were inspected against the supplied sharpness preview, including North America/Europe, Great Lakes and the waterway views. The new status/legend overlap found in the first waterway render was removed. The coastlines retain the supplied restrained colors and approximately one-output-pixel treatment; this work does not introduce street-level world data or a visual redesign.

Remaining physical checks: install pack, verify on-panel detail/registration at every zoom, pan/zoom under active aircraft/AIS/APRS loads, SD read latency and PSRAM/internal-heap/stack peaks, real card removal/reinsertion, and sustained touch/white-flash behavior. Host tests do not establish these results. Physical SD file-copy verification is recorded below; on-panel rendering from those assets has not yet been claimed.

## Authorized firmware flash

After the implementation-only handoff, the user explicitly requested “continue thru flash.” The checked, archived application was written only at `0x20000` through the panel bridge `1A86:55D3`. Esptool verified the written hash and hard-reset the device. No NVS, partition table, bootloader or SD files were written.

Application SHA-256: `76d68461def9e7361bd3ad615e3a50a1848a9ec3fb33cbef2fb9c789899c4d39`.

The earlier known-good lighter-menu image remains archived separately. The initial automatic approval rejection had cited the superseded no-flash handoff; rechecking the image, target and later explicit user authorization resolved that rejection. The actual flash completed successfully, recorded in `build/sharp-maps/flash.log`.

Passive startup capture reached service initialization, the first displayed frame and completion of the splash (20.154 seconds visible while waiting for the existing provider timeout; the five-second minimum remains configured). No panic, assertion, watchdog, brownout or UI-stall match was recorded in the capture. This is a short startup check, not physical touch, SD-detail or long-duration acceptance. The subsequent SD installation is recorded below; physical runtime checks remain pending.

## SD installation completed

On November 28, 2026 the user inserted the ESP32 SD card into the Mac and authorized the asset copy. The new pack was installed under `/Volumes/ESP32/missioncontrol/maps/sharp-v1/`: all 861 tile lengths/SHA-256 values and the manifest were read back and verified. No existing sharp-v1 pack was replaced, no formatting occurred, and existing application data was not written. The first conservative metadata check noticed macOS creating a new `._maps` AppleDouble sidecar; finalization explicitly distinguished that new OS metadata from saved application data. The verified installation receipt is `build/sharp-maps/sd-install.json`.

The card was safely ejected after verification. Return it to the powered-off panel and boot normally; no additional firmware flash is needed. Confirm Signal Reach shows `SD DETAIL` and compare 2×/4× detail. Physical rendering, performance under load and removal/reinsertion behavior remain user/hardware checks.
