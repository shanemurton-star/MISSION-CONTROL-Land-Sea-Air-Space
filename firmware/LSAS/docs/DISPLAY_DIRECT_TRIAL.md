# Two-buffer direct presentation trial — November 8, 2026

The user observed idle whole-screen white flashes on Mission Overview and
Contact Lookup while the frame probe recorded no post-startup near-white
submitted frame. The history-worker change is now showing live QSO results,
but does not address these flashes. This supports a controlled presentation
path trial, not a proven diagnosis of a driver or hardware fault.

## Single presentation change

An opt-in CMake switch `MC_DISPLAY_DIRECT_TRIAL=ON` selects the installed SDK's
`ESP_LV_ADAPTER_TEAR_AVOID_MODE_DOUBLE_DIRECT` instead of the existing
TRIPLE_PARTIAL mode. OFF retains the old mode. The boot log names the selected
mode. Current build cache explicitly enables the trial; default is OFF.

The installed adapter's direct mode draws into existing panel buffers and
waits for buffer-switch completion; it bypasses the three-buffer partial-copy/
repair path. LVGL retains dirty-region drawing/synchronization. BSP still
allocates its existing three RGB565 buffers; the mode uses two. It no longer
needs the separate32-line internal partial draw buffer. Expected freed
internal memory is a hypothesis to verify from boot checkpoints, not a claim
about actual target results before flashing.

No panel timing, refresh-rate setting, brightness, hardware driver source,
managed dependency, pixel format, screen layout, feed/data/storage or touch
configuration changes. Persistent history worker, drawer guard and read-only
display/stall probes retained. Direct drawing into PSRAM changes rendering
cost; responsiveness must be tested physically, especially maps/photos.

## Checks and rollback

Full IDF6.1 linked build passes, app0x48a520/24% application partition free.
Native ASan/UBSan Solar/POTA/Logbook controller/lifecycle suite also runs using
two full native LVGL DIRECT buffers. All nine captured images match the
accepted partial-render images byte-for-byte. History UI and drawer regressions
pass. These host tests do not exercise physical MIPI/VSYNC or RGB565 PSRAM
bandwidth and cannot establish a flash fix.

Trial archive: `build/display-direct-trial-g0ejzsc5/`.
SHA256: `d03c9353068d2c7101360dd16d12ae9c224d52f0bbe692c96a8bfa815a3df034`.

Rollback image retaining the history fix and probes:
`build/history-worker-lifetime-tpfr368_/MissionControl.bin`, SHA256
`d8d56f4e754aac5b344fb3212d15d5486a67b011cc17ed76d656a2637079b6fb`.
To rebuild baseline explicitly use `idf.py -DMC_DISPLAY_DIRECT_TRIAL=OFF build`.
Do not assume a plain build disables the cached ON option.

Flashed/hash verified; ELF `ce14c09903f79847`, splash5,044ms. Full180-second
capture completed without further reset/panic/assert/watchdog/5s-stall or logged
DPI underrun. First-frame internal free219,611 versus154,187 in prior mode
(about64KiB more). At122s internal free131,859, sampled minimum88,267,
largest47,104, PSRAM free27,421,156. One RX ownership rejection was recovered.
369/369 submissions sampled, errors0, candidates1 (hidden startup only).

User confirmed touch at least as responsive, but observed a flash on Maritime
and says flashes also occur without radio transmission. This trial is **not**
a white-flash fix. Retained provisionally for its memory benefit while the
subsequent cache-safe interrupt change is tested. No claim of longer stability.
