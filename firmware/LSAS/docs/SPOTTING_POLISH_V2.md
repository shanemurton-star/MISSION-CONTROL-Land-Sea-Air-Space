# Spotting GUI polish v2 — implementation and verification

Prepared November 16, 2026. Target: native LVGL, ESP32-P4, 1024 × 600. **Built and subsequently flashed with user authorization.** The implementation pass did not restart/reconfigure the panel; the authorized flash and post-flash results are recorded below.

## Reference and scope

Read the full `spotting-polish-v2-codex-handoff.md` and inspected `spotting-polish-v2-concept.png` before editing. This is the first implementation of that specific v2 brief in this chat; the earlier work followed the original Spotting handoff and then the country-column request. Existing providers, settings, watches, persistence, alert routing, filtering, map geometry, search and other modules are preserved.

## Implemented

- Canonical installed `LV_SYMBOL_BARS` / `LV_SYMBOL_WIFI`, Montserrat 28, original 58 × 52 header geometry and colors. Shared `ui_header_symbol` helper; transparent normal surfaces, pressed feedback and keyboard-focus outline. Wi-Fi coloring uses the existing passive connection state, without adding Wi-Fi RPC calls. Settings/menu callbacks remain functional.
- Unboxed bell with a 58 × 54 invisible touch surface, true shared-inbox unread count, hidden badge at zero and capped `99+` badge. Corrected the badge's clipping boundary during visual review. No ALERTS wording or rectangular header pill.
- `+ WATCH` remains beside Search. Row stars retain add/edit behavior and actual saved versus enabled rule semantics. Removed the main right-panel watch button in selected and unselected states; no references to the deleted widget remain. Compact read-only Not saved / Saved–Alerts on / Saved–Alerts paused status replaces it. The existing expanded-report Watch action remains available.
- Neutral no-selection prompt and disabled Contact Lookup/Logbook; guard callbacks also reject an empty selection. Selected immutable report context continues to work. The released watch-button space shows real reporter, event time/precision, available SNR/WPM, location provenance and comment. Expanded detail retains longer fields.
- Retained Country* column and explicit offline-estimate explanation. It is not verified station location, DXCC award evidence or a map coordinate.
- Centered all control captions vertically using content-height labels and shared-font fitting. Gave Contact Lookup enough width to stay on one line. Strengthened callsign/frequency hierarchy and added a read-only page fraction between comfortable pagination buttons.
- Centered all eleven band captions and counts on the same 72px content bounds as their bars. Original band colors, zero indicators, proportional values and touch filtering are retained.
- Two-part narrow footer: stable-priority user-save error, source failure/rate-limit/stale warning, then history/coverage notice on the left; real source operation state/timing on the right. Tapping opens all source states/plans and the history/rules state. Longer details and the layout/build identity are accessible there.

## Timing ownership and semantics

`feed_timing_t` is metadata only. The existing background-service task publishes its own next PSK/POTA launch deadlines. The provider workers publish waiting-for-network / refreshing / completed progress and their existing last error under their existing locks. The Spotting worker copies those lightweight snapshots, retaining the last successful copy across a busy provider lock. The UI takes only the existing Spotting snapshot; it does not lock providers, perform IO, reschedule work or infer timing from spot age.

The actual scheduler still stages POTA at 120 seconds and regional PSK at 150 seconds; its subsequent launch cadence remains 900 / 600 seconds. Existing manual/page-triggered starts remain unchanged. A virtual-clock test executes the actual scheduler function and verifies those launches. No new polling worker, account, request, reconnect rate or network-gate ownership was added. The local one-second PSK adapter scan is deliberately not exposed as a remote refresh. Signal Reach's separate PSK schedule is not mislabeled as Band Activity's source schedule.

Cluster timing is copied from the actual socket worker's `next_connect`, connection/authentication and admission state. Streaming means an authenticated connected socket, not fresh reports or global coverage. Retry/start countdowns use the existing monotonic plan. Wi-Fi, network-admission and resource waits remain explicit. POTA/PSK's future background launch is called a refresh; it is not fabricated as a provider Retry-After policy. Source errors do not create a new retry policy in this presentation pass. Past deadlines say Due; unknown plans say Not scheduled. UTC changes and page opens do not reset countdowns. Normal repaint cadence remains about once per second with reused widgets and no disk/network side effects.

A verified-empty POTA observation retains its existing Spotting empty state; the legacy nearest-parks snapshot's NOT_FOUND value is not presented as a failure for that same valid empty observation. Other errors remain visible.

## Actual renders and comparison

These are actual native LVGL screenshots from the same production page code and shared font source, with deterministic, visibly labeled host fixtures—not live status claims:

- `build/spotting-v2/previews/v2-selected.png`
- `build/spotting-v2/previews/v2-unselected.png`
- `build/spotting-v2/previews/v2-error-retry.png`
- `build/spotting-v2/previews/v2-source-details.png`
- `build/spotting-v2/previews/v2-save-failed.png`
- `build/spotting-v2/previews/v2-wifi-offline.png`
- `build/spotting-v2/previews/v2-many-alerts.png`
- Also Watchlist, known/unknown Map, keyboard, filters and Country explanation renders.

Compared the selected/unselected/error screens directly with the approved concept and refined: visible header boxes, badge clipping, caption baseline alignment, band content axes, call/value hierarchy, pagination, context-button wrapping and read-only right-panel status. Preserved deliberate requirements that differ from illustrative art: sixth Country column; project's narrower shared Balanced type family; correct proportional/zero bars and existing band palette; genuine source/status footer rather than the artwork watermark. Decorative gradients are omitted as allowed by the handoff. Long calls fit down within the shared typography hierarchy; long table countries ellipsize while full available country text is shown in the selected panel. At 1024 × 600 the footer is a narrow full-width 32px touch region, while major controls remain 40px or larger.

## Verification

Passed:

- Native ASan/UBSan Spotting interaction suite: +WATCH with no selection; star add/edit without duplicate rules; saved-but-paused state; empty-selection context guards; keyboard/filter/tab/map/pause/pagination; actual pointer events; 0/1/150 unread badge states; bell/menu/Wi-Fi callbacks; each of eleven band center axes and zero bar; control-caption vertical centers; source/error/retry/save/Wi-Fi scenarios; five repeated create/navigate/open-details/delete cycles.
- Pure footer ASan/UBSan: action failure priority and recovery, multiple source errors, rate limiting, empty versus stale, missing SD, disconnected Wi-Fi, streaming, retry/refresh deadlines, admission/resource waits, overdue and unknown schedules, clock independence and uptime beyond 32-bit milliseconds.
- Actual provider timing APIs and actual background scheduler under a virtual clock, including nonblocking failed-copy behavior, existing request cadence and progress ownership.
- Existing Spotting configuration save, socket/deadline, network fairness, recorded POTA, NVS/SD migration/persistence and shared-alert worker regressions.
- Existing native Settings/category/keyboard/Save/Fleet and shared Ham Alerts inbox/navigation suites.
- Full ESP-IDF 6.1 firmware build; application 0x5ab9f0 bytes (5% free in smallest 6MiB app slot).
- Display ISR placement audit: 11 required symbols / 54 reachable symbols. This is a static code-placement check, not certification of indirect callbacks or physical display behavior.

## Changed files

Production: `main/spotting_panel.c`, `main/spotting_footer.{h,c}`, `main/feed_timing.h`, `main/spotting_service.{h,c}`, `main/pota_service.{h,c}`, `main/radio_spots_service.{h,c}`, `main/ui_icons.{h,c}`, `main/main.c`, `main/stability_diagnostics.c`, `main/CMakeLists.txt`.

Checks: `test/host/test_spotting_footer.c`, `test/host/test_feed_timing.py`, `test/host/ham_ui/spotting_ui_test.c`, `test/host/ham_ui/CMakeLists.txt`.

Existing feature files, saved data and unrelated work were retained. The additional diagnostics only report app identity/slot; they do not change boot selection.

## Why the previously flashed panel might differ / hardware limits

The previous app-only write targeted factory address 0x20000. The partition table also contains ota_0 and ota_1. The flash hash proves bytes at the written address; it does not prove the bootloader selected that image. **We have not established the currently running slot, so this remains a possibility, not a diagnosed cause.** There is one Spotting page builder in current code, and the host renderer uses the current production source and shared font source.

This build adds running/selected boot-partition labels/addresses alongside the existing ELF identity in startup diagnostics, a Spotting `ui_layout=polish-v2-country` log on page entry, and a layout/slot/short-ELF identifier in Source Status. At the next authorized flash, capture and compare the booted ELF/slot with the exact artifact and confirm the visible layout. Do not repeat a factory-only write and assume that establishes running-image fidelity. No boot metadata, NVS, SD or panel firmware was changed during this pass.

Physical layout/touch, real footer progression under all simultaneous services, reconnect/long-run behavior and actual display fidelity remain pending hardware testing. Existing provider caps, missing coordinates/modes and incomplete global coverage remain. No invented live state or data source was added.

Artifacts and logs: `build/spotting-v2/`; manifest identifies source and binary hashes. Built app SHA-256: `41595c0fb48070fa8ce1e2d917bfe250962f7f0306d5a9ff02c95ca57304bab6`.

## Authorized flash / panel confirmation — November 16, 2026

The user requested the flash, then confirmed **New layout visible and responsive**. App SHA-256 `41595c0fb48070fa8ce1e2d917bfe250962f7f0306d5a9ff02c95ca57304bab6` was written at factory address 0x20000 and verified by esptool. A read-only check of both OTA-selection sectors found them erased; factory was selected. **An alternate OTA slot did not explain the earlier mismatch.** Startup then confirmed running=factory, selected=factory, ELF `a2f12db1829ff8bb`, matching the packaged ELF. Opening Spotting logged `ui_layout=polish-v2-country native=1024x600` twice. No NVS/SD erase or boot-selection change was performed.

The single five-minute capture contains one expected POWERON, no panic/assertion/extra reboot, zero display-submit errors, and the three restored watches. It ingested 63 POTA + 40 regional PSK reports (103 retained; no ingest queue drops). The user confirmed new layout and responsive selection/Watchlist/Map. These are limited physical checks, not a long-soak certification. Telemetry recorded a 569ms maximum UI-delay sample and two best-effort allocation failures under combined startup load, including an unavailable Signal Reach cache restore. One startup white-candidate probe was recorded; that is not proof of a physical white flash.

**Remaining source issue:** cluster attempts reported DNS failure (connect_reason=4), so no direct cluster session or reports were captured in this run. The official operator page still publishes dx.ea7jxh.eu:7600. An independent development-only check resolved it to 83.60.90.7 and received `login: `; the endpoint was reachable from the Mac at that check. This does not prove panel DNS works. Asked the user to confirm the panel's exact saved host/port before altering anything. No further firmware change or restart was made for this check. Existing supplemental feeds continued delivering reports. Logs are in build/spotting-v2/startup.log and flash.log.

Follow-up: the user confirmed and corrected the wrong saved host. A tested diagnostic follow-up was flashed and verified; the panel authenticated and accepted incremental Cluster reports during a five-minute capture without another reboot. See docs/SPOTTING_SOURCE_DIAGNOSTICS.md and build/spotting-source-diagnostics/ for the current image and evidence.
