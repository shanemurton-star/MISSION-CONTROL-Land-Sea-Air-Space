# Coordinated Ham Observatory refresh — November 7, 2026

Scope: MY POTA, Band Activity and Contact Lookup. Read the user's handoff and
inspected all three referenced concept images before implementation. Adapted
the composition to 1024×600 with native LVGL widgets; no functional screen is
a flattened mockup image. No new dependencies, backend, requests or workers.

## Implementation

`main/ham_observatory.c/.h` is presentation-only. `main/main.c` continues to own
service startup, current snapshot identity, calculations, persistence, gating,
source/status messages and callbacks. Constructors return existing widget
handles to those controllers. Headers use 48-pixel controls; major frames are
the shared one-pixel Ham blue on navy. Decorative POTA line art is native draw
commands, with no image buffers. No additional production framebuffers.

MY POTA has an operator card, Hunter/Activator cards and Operating Record.
All eleven metric identities remain accessible, including unique hunted and
activated parks. Only individual metric hit areas are clickable; their parents
and labels do not bubble duplicate metric events. Public-record/hourly notes
and the activator-submitted-log explanation remain. Awards/honors explanations
retain the private-certificate-name limitation. The original profile matching,
loading/cached/offline handling, totals and density calculations remain. A
missing-callsign screen retains Live Parks, shared settings and station setup.
The existing gated profile-version refresh still recreates this small screen;
routine status ticks do not rebuild it. This was not a service refactor.

Band Activity retains eleven bands and all eight persisted multi-select modes.
Selected buttons have both a fill and checkmark. Counts, normalized bars and
mode-conditioned farthest senders still use `radio_band_activity_select` and
the complete activity aggregates, not the 40-detail sample. Kilometres and the
existing conversion are unchanged. The large matching total repeats the
existing total; the footer retains complete-feed versus cached-detail-sample
provenance. No speculative query-grid label or new settings flow was added.

Contact Lookup has a coherent Current Contact card, borderless contained photo,
separate flag/country/location and four-field radio strip. A separate history
card retains all five pooled rows and exact-call Full Contact History action.
Callsigns shrink to fit long portable suffixes; long names can occupy two lines
and country/location labels have fixed bounds. The existing callsign/image
revision checks, image lock-miss retention, PSRAM copy/cache ownership, lookup
failure diagnostics, listener state, local activity precedence, and independent
logbook query/generation checks remain. Photo fitting now uses actual media
area geometry (294×272), retaining aspect ratio and maximum 3× upscaling.
No profile photo or QSO data is decoded/allocated by the presentation module.
No extra lookup is initiated by its 500 ms refresh.

Signal Reach, its canonical palette and existing map are unchanged. Maritime
remains panel-only; no Maritime files, transports or gateway settings changed.

## Native previews

Final archive: `build/ham-observatory-5bvwy84c/final/`.

- `my-pota-preview.png`, `my-pota-missing-preview.png`,
  `my-pota-unconfigured-preview.png`
- `band-activity-preview.png`, `band-activity-empty-preview.png`
- `contact-lookup-preview.png`, `contact-lookup-missing-preview.png`
- `contact-image-containment-preview.png`

These are actual native LVGL partial-display renders captured from the host
display flush callback. The data is explicitly marked PREVIEW FIXTURE and is
not current user data. Contact's primary preview demonstrates the legitimate
missing-photo fallback; the additional containment test uses the existing map
PNG as a clearly identified test image, never a production profile/fallback.
Production keeps only the existing returned callbook image/fallback.

The generic LVGL snapshot path intermittently omitted early header children in
this host harness. Capturing normal partial-display output instead resolves
the preview discrepancy; repeated menu/Wi-Fi pixel checks pass. No SDK or LVGL
dependency was patched, and this is not claimed as a hardware-driver fix.

## Validation

Reproduce:

```
env DEVELOPER_DIR=/Library/Developer/CommandLineTools cmake --build build/ham-ui-host -j8
build/ham-ui-host/ham_observatory_test build
```

ASan/UBSan on new presentation/test code. LVGL uses the existing host build.

- Three layouts within 1024×600, under 230 native objects per screen. Intentional
  offscreen history rows are inside the vertical scroll viewport.
- Eleven POTA callback identities, no nested bubbling; 20 navigation lifecycles.
- 184 header/navigation/history callbacks, each once and at least 44 pixels high.
- The test extracts and compiles the actual `radio_mode_changed` function from
  main.c. Multiselection, the save-callback path and last-mode protection pass.
  This substitutes the NVS service in the host; physical NVS persistence is not
  claimed from this test alone.
- Canonical band palette, normalized fixture bars, zero/missing values, long
  labels, unknown/unavailable history and five-row history scrolling.
- Normal partial-display menu/Wi-Fi pixels across repeated refresh/navigation.
- Repeated source/activity/status updates do not grow the object tree.
- Real PNG decoding into the borderless media area; landscape, portrait,
  square, extreme aspect ratio and small-image scale-containment checks.
- Existing `test_radio_band_activity.c`, `test_ham_contact.c` and
  `test_wsjtx_contact_state.c` pass with ASan/UBSan, including full aggregates,
  selected-mode farthest senders, exact calls, unknown states, confirmation
  semantics, TX/monitor retention and true contact invalidation.
- Existing Ham styling, RF/Mission overview, Aircraft, Signal Observatory,
  Maritime UI/live and standalone model regressions pass. RF/Mission render
  hashes remain identical to the previous baseline.

Compared controllers against the pre-change `build/ham-refresh-before/main.c`:
POTA source refresh/detail callback, mode callback, history query/pending/open,
country badge, photo fallback and cache cleanup are unchanged. Contact refresh
differs only in callsign font fitting. Photo rendering differs only in scale
calculation using actual widget dimensions and a one-time layout synchronization
for an image arriving before the first frame. No service/model files changed.

Full linked ESP-IDF 6.1 build passed, application `0x4884c0` bytes, 24% free in
the application partition. Unused legacy page/Kconfig warnings remain, plus the
now-unused `signal_band_color` main.c wrapper retained after moving presentation
to the canonical palette in the native component. There are no build errors.
Sandbox process inspection blocked the first build configuration; the approved
normal build outside the sandbox succeeded. No SDK upgrade or patch was used.

Firmware SHA256:
`1bbeae52d66a1f2aad6155ab75b880e7cd9b40e0f9e5fddd490430a4202a5cf6`.

Final firmware flashed to verified ESP32-P4 rev1.3, MAC e8:f6:0a:e4:27:3b, on
`/dev/cu.usbmodem5B910080691`; esptool hash verified and reset normally. The
attached IC-7300MK2 ports were not used. Startup capture is running in
`final/serial-check.log`, ELF e508fbb001923252. The expected power-on reset and
5012 ms splash reached the home screen. At 62 seconds there had been no extra
reset/panic/watchdog. Internal free71907 bytes, sampled minimum53755, largest
internal block31744, PSRAM free28163344 and RX rejections0. However, the capture
records a1408 ms Ham overview render/UI delay1391 ms, Band Activity steady peak
1095 ms, and57 recoverable allocation attempts (last4096 bytes,8-bit caps).
These have not been isolated to a cause; no claim of perfect latency or zero
allocation pressure is made. The full90-second capture completed with no extra
reset, panic, assertion, brownout or watchdog.

Native host rendering and a short startup capture do not establish physical
touch latency, real-provider photo arrival/A-to-B late responses, cross-provider
updates, target PNG heap peaks or long-session stability. Those remain panel
checks, with the existing guards and tested data-state code kept. The user
confirmed all three final pages look right and remain responsive, including
MY POTA metric details, Band Activity multi-select modes and Contact Lookup's
photo/history layout. Long sessions and forced late-provider scenarios remain
outside this short check.
