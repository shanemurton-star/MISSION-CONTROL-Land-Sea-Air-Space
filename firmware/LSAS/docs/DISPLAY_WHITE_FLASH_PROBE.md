# App-wide white-flash diagnostics — November 8, 2026

User confirmed the Batch94 POTA menu is responsive, but bright/white whole-
screen flashes persist on any page, including while untouched. Do not attribute
them to menu presses, claim Batch94 fixed them, or infer a reboot from a flash.

Inspection of the installed IDF DPI driver shows memory underruns already emit
an error from its interrupt handler. Previous short captures did not contain
that error; this does not exclude an underrun outside those captures. None
preserved a reported visible flash with a precise timestamp. No timing,
brightness, framebuffer-mode, cache, interrupt or managed-driver change is made
in this diagnostic pass.

## Probe

`main/display_frame_probe.c/.h` adds project-local link wrappers around two
public LCD APIs, with no SDK/dependency source edits:

- `esp_lcd_new_panel_dpi`: forwards unchanged. For the existing 1024x600 RGB565
  three-buffer panel only, uses the public framebuffer getter to learn its
  exact addresses. Those addresses are immutable once published atomically.
  If creation/lookup fails or configuration differs, sampling stays unarmed;
  original API errors/behavior remain unchanged.
- `esp_lcd_panel_draw_bitmap`: forwards the same panel, rectangle, pointer and
  return value exactly once. For a complete frame from one of those confirmed
  buffers, samples an 8x8 grid (64 RGB565 pixels) before submission. It never
  reads arbitrary partial/unowned data, allocates, copies/frees a frame,
  modifies pixels, changes ownership, switches buffers, logs or waits.

An accepted submission with at least60 of64 near-white samples is a candidate,
not an optical measurement or proof that every pixel is white. Read samples
use existing CPU coherency; the probe never flushes/invalidates caches. A white
image can theoretically be legitimate, and a brief unsampled corruption or a
change after submission can escape this test.

Only fixed counters/context are recorded atomically. Existing minute reports
include accepted/sampled/error/candidate totals. The existing independent
one-second stall timer reports new white candidates even when LVGL is blocked;
it does not access LVGL or frame memory. No new timer, task or framebuffer.

Interpretation: nonzero sampled totals establish the probe is active. A
visible flash coincident with a white candidate points toward frame contents
before the driver call. A flash with no candidate shifts investigation toward
buffer handoff/scanout/panel behavior, but does not prove a hardware fault.
No automatic reset/recovery or buffer-mode trial is performed.

## Validation

ASan/UBSan test of the actual wrapper covers creation/format/count/size/lookup
guards, exact argument/return forwarding, dark/white/blue frames, submit errors,
no writes to sampled buffers, partial/null/wrong-panel/one-byte unowned inputs
without out-of-bounds reads, and10,000 additional submissions. Drawer and Wi-Fi
TX/RX regression tests pass. Full ESP-IDF6.1 build passes. Linked disassembly
of `display_lcd_blit_full` confirms its call to the draw wrapper. No UI layout
or service/model/storage files change.

Reproduce host check:

```
clang -std=c11 -Wall -Wextra -fsanitize=address,undefined \
  -Itest/host/display_frame -Itest/host -Imain \
  test/host/test_display_frame_probe.c main/display_frame_probe.c \
  -o build/test-display-frame-probe
build/test-display-frame-probe
```

Archive: `build/display-flash-probe-f06fet2p/`.
SHA256: `446c84879677d21f5bf2dfc9cbc53490d411c4e954284cea5ee21c7d0ef46369`.
Flashed/hash verified; ELF `43fa7f3c79102fd1`. Five-minute capture completed
with one expected POWERON, 5,007 ms splash, no further reset/panic/assert/
watchdog, no five-second UI stall or logged DPI underrun. Probe active:
237/237 full submissions sampled at 242 seconds, zero submit errors. One
near-white candidate occurred at ESP timer uptime901ms, before the first splash
frame/backlight; count remained1 throughout normal operation. User reported
Mission Overview flashed during this capture, while it remained on HOME. No
new sampled near-white frame was recorded. This shifts investigation toward
handoff/scanout or unsampled/coherency issues, not proof of a panel hardware
fault. The visible flashes remain unresolved.

Peak render1,062ms/UI delay1,034ms; at242s internal free61,323, sampled minimum
56,331, largest31,744, PSRAM free29,061,628, RX rejects0. Source logs archived.
