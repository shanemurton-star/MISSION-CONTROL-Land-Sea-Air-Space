# Cache-safe DSI/DMA interrupts — November 8, 2026

App-wide idle white flashes persisted in TRIPLE_PARTIAL and DOUBLE_DIRECT,
without new near-white submitted-frame candidates or radio TX dependency.
Direct mode remains responsive and frees about64KiB internal memory; that did
not fix the flashes. Current history worker/index/cache fix is retained.

## Specific configuration gap

The installed ESP-IDF6.1 build had LCD_DSI_ISR_CACHE_SAFE disabled, despite
normal NVS saves. Its DPI DMA completion ISR restarts the next frame's DMA
transfer; deferring this interrupt during a cache-disabled flash operation can
interrupt presentation without changing the submitted image. This is a
specific plausible mechanism, not a captured proof of each reported flash.

Primary source: [Espressif LCD Kconfig](https://github.com/espressif/esp-idf/blob/master/components/esp_lcd/Kconfig),
also inspected in the installed SDK. This option enables the display ISR while
cache is disabled and selects DW_GDMA_ISR_IRAM_SAFE. SDK's DPI callback
registration validates callback IRAM and context internal-RAM addresses.

Enable CONFIG_LCD_DSI_ISR_CACHE_SAFE=y in sdkconfig and defaults. Selected
DW_GDMA_ISR_IRAM_SAFE and DW_GDMA_OBJ_DRAM_SAFE are also verified. No panel
timing, brightness, LP-mode, frame rate, data/model/storage format, driver
source or managed dependency changes.

## Callback audit before flash

Enabling the option alone was not sufficient: linked disassembly exposed four
out-of-line adapter helpers still in flash, reached from its IRAM callbacks.
Project-local `main/display_cache_safe.lf` places these in IRAM/DRAM through the
standard noflash linker scheme, without modifying SDK/dependency source:

- bridge_mode_uses_buf_switch_release
- bridge_mode_needs_submit_gated_frame_complete
- display_bridge_v9_signal_dummy_draw_event
- display_bridge_v9_get_notify_task

The context getter was already in IRAM. DWARF context size is2,504bytes, below
the4,096-byte internal-first allocation threshold; startup has ample internal
space. SDK's runtime registration still checks that context is actually
internal, rather than assuming the size preference guarantees placement.
Double-wait semaphore explicitly uses internal memory. Selected DMA safety
options allocate DMA objects/descriptors in internal RAM.

`test/host/audit_display_cache_safe.py` checks the final ELF and generated SDK
configuration:11 required symbols and54 reachable symbols pass placement,
including the generic DMA ISR. It reports two indirect DMA callback sites
requiring the separate runtime/manual check.
This is not a formal proof for arbitrary modes/invalid handles. Explicit
context exclusions, inspected in installed SDK source:

- App supports only DOUBLE_DIRECT/TRIPLE_PARTIAL. Generic NONE-only LVGL
  flush-ready path excluded; DPI on_vsync is not registered here.
- ISR gives an internal binary semaphore, never a mutex; the generic queue's
  mutex priority-disinherit path is unreachable.
- DW-GDMA normal arguments are live BLOCK_TRANSFER_LIST handles successfully
  created before interrupt registration. Error logging for null/incompatible
  handles is excluded. No generic logger exemption is used (log version1).

Initial audit failures caught the helpers and generic branch issues before
any cache-safe image was flashed. Re-audit these assumptions on upgrades.

## Passive save timing

The existing read-only frame probe additionally wraps nvs_set_blob and
nvs_commit, forwarding arguments/return/lifetimes exactly. Blob operations can
write before commit, so both are observed. No new flash writes are generated.
Only atomic counts/durations/errors are recorded, then reported by the existing
one-second timer. No keys, values, credentials or handles are logged. Durations
are API timing, not exact cache-off intervals or a log of every flash operation.

ASan/UBSan tests verify forwarding, error propagation, active-count cleanup,
durations and unchanged data; existing10,000 display submission checks and
history worker/UI checks pass. Full IDF6.1 build passes, app0x48ad80/24% free.
Direct native rendering and layout remain unchanged from the accepted images.

Archive: `build/display-cache-safe-o7xrj05d/`.
SHA256: `d6dddb3a4657c79d5c4cdf1356cc0d2ffe2e524450855825b4de7da58016467f`.
Known responsive rollback: `build/display-direct-trial-g0ejzsc5/MissionControl.bin`
(d03c9353...), which does not include cache-safe interrupts and still flashed.

Capture helper now clears termios HUPCL after opening to avoid dropping modem
lines on close; py_compile passed. Serial opening may still reset this USB
adapter and is not claimed safe for inspecting an already-frozen session.

Flash/startup and normal-save/visible-flash physical checks pending.
