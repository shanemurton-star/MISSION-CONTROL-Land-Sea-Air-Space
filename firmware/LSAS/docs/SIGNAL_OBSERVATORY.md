# Signal Observatory visual refresh — November 7, 2026

## Scope and plan

Reference inspected:
`/Users/smurton/Documents/Codex/2026-11-06/referenced-chatgpt-conversation-this-is-an/outputs/signal-reach-observatory-concept.png`.
The existing `create_signal_reach_dashboard`, refresh/render code, country/region
helpers, service snapshot and map clip/projection helper were inspected first.

1. Extract native LVGL presentation into a bounded, service-independent component.
2. Reconnect the existing controller handles and values, retaining its source,
   freshness, rate-limit/cache handling, reporting window and controls.
3. Render the production widgets at 1024×600, test layout/lifecycle/clip behavior,
   run regressions and build the ESP32-P4 firmware. Do not flash automatically.

## Implemented

`main/signal_observatory.c/.h` owns only widget construction and presentation.
`main/main.c` still owns service startup, snapshot copies, data availability,
timestamp refresh gating, source strings/colors, countdown, regional calculation,
receiver-limit indicator and farthest-receiver ordering.

- Navy background, thin shared blue frames and a mockup-inspired header.
- Menu, Wi-Fi/Settings, Trends and Station retain their existing destinations.
  Header touch targets are 48px high, with no new interaction or animation.
- Large 48px receiver value (including the existing `+` limit indicator), existing
  report total, eleven labeled histogram columns and NA/SA/EU/AS/AF/OC counts.
  Histogram height uses the same relative-to-peak relationship with a larger
  visual range. No band/region totals or RF calculations were redefined.
- A larger share of the layout goes to the existing geographic map. It remains
  exactly 576×288, using the same 512×256 asset, 288/256 image scale and zero
  pivot. The image and overlay share one origin. No reprojection was introduced.
- The previous clipped dot renderer moved into the presentation component. It
  retains `reach_dot_prepare`, SNR-sized circles, finite-coordinate rejection,
  current draw-clip culling and the 512-point service limit. It reads the same
  stable UI-owned snapshot; there is no second point collection or network read.
- Twelve fixed receiver rows remain scrollable. Callsign/rank, existing estimated
  country, band/mode, distance and SNR have separate bounded labels. Country
  information still comes from the existing indicative-prefix helper, not a new
  authoritative country lookup. Rows are not newly interactive in this pass.
- One palette contains the original eleven band colors and unknown fallback.
  Map dots, histogram, legend and row dots/band text all use that palette. The
  older Band Activity helper delegates to it without changing its colors.
- Legend and right-aligned next-refresh countdown share a compact footer.
  Existing empty/rate-limit/unavailable text remains controller-driven.

No service, refresh interval, mode mask, API request, cache format, source policy,
station setting or Maritime runtime was changed. Maritime remains panel-only.
The map is deliberately not warped to imitate the reference image's projection.
No fabricated home/path highlight or mockup values enter the firmware.

## Validation

Host target `signal_observatory_test` builds the same presentation source and
draw callback used on the panel. It loads the unchanged map PNG and supplies
explicit test fixtures, not a production API query. Preview fixtures are labeled
in the source line; their callsigns/counts do not represent current reception.

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools cmake --build build/ham-ui-host -j8
build/ham-ui-host/signal_observatory_test build/signal-observatory-preview.png build/signal-observatory-empty-preview.png build/signal-observatory-cached-preview.png
```

Checks passed with presentation/test code ASan/UBSan:

- 1024×600 visible bounds; twelve pooled rows, scrolling and four header callbacks.
- Image/overlay origin, original scale/projection and shared band colors.
- 512 points, invalid coordinates, `512+`, three-digit regions and large totals.
- Countdown invalidation does not invoke map drawing in the host partial renderer.
- Repeated histogram updates do not grow the object tree; fewer than 260 native
  objects, twenty creation/destruction cycles and cached/no-data states.
- Existing map clipping/projection and reception-trend tests.
- Ham styling, RF/Mission overview, Aircraft, Maritime live UI and standalone
  Maritime model regression tests.

Firmware build passes: app `0x487860` bytes, 25% of application partition free.
Only existing unused-code/Kconfig warnings remain. Build used the normal ESP-IDF
6.1 environment with approved escalation for its process-inspection requirement.
Archive: `build/signal-observatory-oMhczx/`, with binary, ELF, config and three
native previews. Firmware SHA256:
`2afca61aefbbd8bf464f8a8f25cfae9e0a506e7732a033d83777e4d82149cf5b`.

Flashed November 7 to the verified ESP32-P4 bridge port; esptool hash verified.
The 120-second startup capture in the archive shows one expected power-on
reset, a 5007 ms splash and no additional reset/panic/watchdog. A steady Signal
Reach render outlier of 1205 ms (UI delay 1185 ms) was recorded; this is not a
claim of perfect latency. At the 62-second sample: internal free 57143 bytes,
sampled minimum 53863, largest block 31744, RX rejections zero.
These are actual native LVGL renders, not photos or screenshots of
the physical panel. Physical touch, PNG decoding/heap peaks, driver-specific
redraw timing, long sessions and live/cached transitions still need hardware
verification. The host test is not a replacement for those checks.

## Follow-on effort (not implemented)

| Feature | Effort | Work and decisions |
| --- | --- | --- |
| Tap-to-highlight receiver | Medium; one focused implementation/test pass plus panel check | Bind pooled rows to stable receiver identity/grid rather than row index; retain selection across refresh/reordering; add a clipped marker halo/path and clear selection when absent. Start with comfortable row taps rather than tiny map-dot hit targets. |
| Band/mode filtering | Medium; likely two passes including UX and state tests | Add display-only masks first, separate from the service's current Live Spots mode mask. Decide whether summary/region totals show all received or filtered data and label that explicitly. Keep request cadence and reporting window unchanged. Reuse pooled rows and draw culling. |
| Compact trend sparkline | Small; one focused pass plus panel check | Use the existing bounded twelve-update `reach_trend_t`, no new fetches or polling. Show collecting history until two distinct samples exist, preserve timestamp gaps and label overlapping windows. A small native chart can reuse the existing Trends data. |

None of these additions should require new network services, a Mac gateway or
extra full-screen image buffers.
