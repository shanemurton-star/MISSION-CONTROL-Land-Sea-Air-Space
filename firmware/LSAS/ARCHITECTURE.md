# SportsTracker firmware architecture

SportsTracker is an embedded client, not the source of truth for sports data. The
device renders a cached, user-specific feed delivered by a backend thats normalizes
licensed providers. Provider API keys must never ship in firmware.

## Runtime boundaries

- **Platform:** Waveshare BSP, display, touch, ESP-Hosted Wi-Fi and storage.
- **Connectivity:** Wi-Fi lifecycle, time synchronization, TLS and retry policy.
- **State:** schema-versioned user preferences in NVS. Future schema changes require
  explicit migrations; corrupt or unknown state falls back safely to setup.
- **Services:** OTA, device registration, feed synchronization and telemetry. Service
  code must not manipulate LVGL objects directly.
- **Domain:** leagues, teams, games, stories and the state machine that decides whether
  the home dashboard or live-game experience is active.
- **UI:** LVGL views driven by immutable domain snapshots. UI callbacks send commands
  to services rather than blocking on network operations.

`main.c` currently contains the prototype UI and Wi-Fi workflow. New work should move
one boundary at a time into its own component; do not add feed/provider logic there.

## Stable team identity

The device sends favorites as versioned, fixed-width league bitsets in the
`X-SportsTracker-Favorites` request header. Each bit position is a stable catalog team
ID within that league. Existing entries must never be reordered or reused; renamed or
relocated teams retain their ID, and new teams are appended. A future catalog endpoint
will carry display names, branding and provider mappings without changing saved IDs.

## Boot lifecycle

1. Initialize NVS and load/migrate durable preferences.
2. Start display and touch, then show a locally available screen immediately.
3. Start connectivity and restore the saved Wi-Fi connection.
4. Start feed synchronization after IP and trusted time are available.
5. If the running image is pending OTA verification, keep it pending for a health
   window. Confirm only after core startup remains healthy; a reset before confirmation
   causes bootloader rollback.

The product must always remain usable offline with last-known content and a visible
freshness indicator.

## Flash layout and OTA

- 32 MB flash is divided into NVS, OTA metadata, PHY data, a 4 MB factory image,
  two 4 MB OTA slots, 8 MB content storage, and a crash-dump partition.
- An update downloads over HTTPS into the inactive OTA slot. ESP-IDF validates the
  image before selecting it for the next boot.
- The new image has a 30-second health window before it is marked valid. A failed boot
  rolls back to the prior image.
- Production releases need a signed manifest containing product/hardware compatibility,
  semantic version, minimum allowed version, image size and SHA-256 digest. The device
  must reject incompatible or older releases.
- Rollouts must support channels and percentages (internal, beta, stable), server-side
  pause, and failure-rate monitoring.

## Delivery milestones

1. **Foundation:** durable settings, A/B layout, rollback, OTA transport and clear
   component contracts.
2. **Product shell:** settings entry point, editable teams/network, automatic boot to
   dashboard, offline/cache states, clock and accessibility.
3. **Data plane:** authenticated device API, normalized schedules/scores/news, cache,
   WebSocket or bounded polling, provider rate-limit handling.
4. **Operations:** signed builds, release manifests, staged OTA, crash reports, fleet
   health, factory reset and support diagnostics.
5. **Qualification:** unit/integration tests, power-loss OTA tests, network fault tests,
   soak tests, thermal/power testing, production provisioning and regulatory review.

## Non-negotiable engineering rules

- No provider credentials or long-lived shared secrets in firmware.
- No network calls on the LVGL thread.
- Every network response is bounded, authenticated, validated and safe to discard.
- Writes are atomic or recoverable after power loss.
- Logs never contain Wi-Fi passwords, tokens or personally identifying data.
- Watchdogs, backoff with jitter, memory bounds and observable error states are required.
- Secure-boot and flash-encryption eFuses are enabled only by the controlled production
  provisioning process; they are intentionally not burned during development.
