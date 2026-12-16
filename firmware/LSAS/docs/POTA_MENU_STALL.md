# POTA menu stall and app-wide white flashes — November 8, 2026

After initial acceptance of the three-page refresh, the user reported a frozen
POTA hamburger drawer. They clarified it recovered after about 30 seconds
without restarting. Bright/white whole-screen flashes also occur on any page.
The earlier classification of an unresolved intermittent freeze still applies;
this is not evidence of a crash or a POTA-only display problem.

Two short serial captures of the preceding firmware are retained in
`build/solar-parks-logbook-5dv6rkvq/`:

- `pota-menu-freeze.log`: 90 seconds, no further reset/panic/assert/watchdog;
  Contact render peak 1,069 ms, UI delay 1,047 ms. User retry of the menu worked.
- `pota-flash-followup.log`: 120 seconds, no further reset/panic/assert/watchdog;
  Ham render peak 1,474 ms, UI delay 1,467 ms; internal free 61,359 bytes,
  sampled minimum 59,739, largest block 31,744, RX rejects zero at 62 seconds.

Both captures begin with POWERON. Opening the diagnostic serial port may be
resetting this USB interface despite explicitly requesting DTR/RTS low; the
capture cannot establish continuity with the original freeze. No deliberate
reset command was issued by the capture helper. Avoid repeated serial opens.
Neither capture reproduced or identified the original 30-second block.

## Targeted mitigation

The old 400 ms input-idle guard allowed a pending map generation or other heavy
covered-page refresh to run while a navigation drawer remained open. Production
`ui_heavy_refresh_allowed` now denies those refreshes for the entire drawer
lifetime. POTA additionally defers status-label changes behind the translucent
drawer, avoiding those invalidations too. Its existing service continues
fetching/publishing; the latest snapshot/map is installed through the ordinary
timer path after dismissal. No data, cadence, leases, SD formats or projections
are changed.

Drawer ownership is cleared by its DELETE event, including async outside-tap
dismissal, navigation's top-layer cleanup, and screen-off cleanup. Repeated open
requests are ignored while it exists. Menu scroll/navigation/appearance remain
the same. The covered page resumes only after the normal touch-idle guard.

This removes established avoidable redraw contention. It does **not** establish
that a background map update caused the observed freeze, nor claim to fix white
flashes. Display-buffer mode, panel timings, brightness, drivers and managed
components are unchanged.

## Independent stall evidence

Existing diagnostics run on an LVGL timer and cannot report while LVGL itself
is blocked. An additional one-second timer uses the existing ESP timer task,
not a new worker. It reads only atomic 32-bit mirrors of heartbeat/page/drawer/
render state, never calls LVGL, takes its lock, reads task stacks or resets the
panel. A five-second heartbeat gap emits `ui_stall`, at most once per ten
seconds until `ui_stall_recovered`. Drawer open/delete events log page IDs.
Page IDs match `ui_page_t` in `main/ui_render_profile.h` (POTA=6).

This distinguishes a long refresh from a block outside a refresh. It does not
measure physical touch latency or detect visible white flashes optically.

## Checks

- Native ASan/UBSan tests compile actual drawer and refresh-admission functions
  extracted from `main.c`: all three current menus, 60 lifecycle cycles, scroll
  without selection, correct navigation, duplicate opens, held touch, normal
  idle guard, async dismissal and direct top-layer cleanup.
- Stall policy: threshold, throttled reports across a simulated 30-second stall,
  recovery, repeated stalls and millisecond wraparound.
- Actual POTA controller test: new map generation and snapshot published while
  a drawer rests for 35 timer ticks; source/snapshot/map remain unchanged, old
  leases survive, latest generation installs after dismissal. Existing Solar/
  POTA/Logbook native/controller suites pass.
- Full ESP-IDF 6.1 build passes; existing legacy warnings remain. App size
  `0x489e60`, 24% application partition free.

Archive: `build/pota-menu-stall-cdgbphi0/`.
SHA256: `29482d8e4f1d657aac472f75171b42bbf28b49da4bd4686aa2b1182c8723a763`.

Flashed and hash-verified to the known panel; ELF `7c221a5b2a875837`. The
120-second startup capture completed with one expected POWERON, 5,064 ms
splash, no additional reset/panic/assert/watchdog and no five-second UI stall
report. At 62 seconds: HOME render peak 1,290 ms, UI delay 1,245 ms, internal
free 79,863 bytes, sampled minimum 71,475, largest block 34,816, PSRAM free
28,622,136, RX rejections zero. Short redraw delays remain. No drawer events
were recorded during this capture; menu/white-flash physical assessment is
pending in the capture. User subsequently confirmed the 30-second POTA menu
check remained responsive, but whole-screen white flashes continue, including
while idle and on other pages. A quiet stall monitor does not establish the cause or absence of
visible white flashes.

Host tests cannot establish target display timing or long-session stability.
