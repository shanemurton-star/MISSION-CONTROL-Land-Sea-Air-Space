# Panel-only Maritime — 2026-11-07

This supersedes the earlier Mac-gateway deployment plan. Maritime's runtime is
now designed to be entirely on the ESP32-P4 panel, using its Wi-Fi connection.
The Mac gateway started during development has been stopped. Neither installation
launcher starts it, and the firmware does not fetch from a local Mac address.
The backend source/history remain intact for reference; they are not required
by the standalone Maritime experience.

## Implemented

- The service always starts direct mode. The legacy gateway URL is ignored;
  sdkconfig, sdkconfig.defaults and the Kconfig default no longer specify a Mac
  endpoint. Changing an old region setting cannot enable global traffic or
  discard the NOAA observations.
- The existing saved on-panel AISStream key is used for a TLS WebSocket
  subscription to the five Great Lakes. No key is embedded in source or copied
  from the Mac environment file. Existing on-panel Settings > AIS Provider
  accepts and stores a key, then restarts. The demo is still a separate option.
- When no key is saved, the dashboard says AIS KEY REQUIRED / SETTINGS. NOAA
  readings remain independently usable without an AIS key. An unset clock is
  reported and direct TLS requests wait for the existing clock synchronization.
- AIS has a bounded 24 KiB receive buffer and 40-contact model. Both transport
  chunks and fragmented text/binary WebSocket messages are assembled, with
  invalid offsets and overflow rejected. Control frames can interleave fragments.
- Only valid in-region position reports refresh position receipt age. Static
  vessel messages update identity/details without making old positions fresh.
  Speed/heading unavailable values are not displayed as valid measurements.
  The contact pool is bounded and correctly refills its final slot after pruning.
- The panel directly requests NOAA CO-OPS water levels at stations 9076070,
  9063012 and 8311030 over HTTPS, on a ten-minute poll cycle. JSON bodies are
  capped at 4 KiB per request. UTC observation timestamps are parsed independently
  of local timezone; stale, malformed, missing and non-finite readings are rejected.
- AIS and NOAA share the existing network gate with other providers. AIS yields
  its TLS connection for pending finite HTTPS requests, then reconnects. It
  publishes the actual disconnected state during these pauses. Connection state
  flags are atomic. NOAA results are published independently of AIS reception.
- Current NOAA levels have source station, observation age, units and IGLD85 datum.
  Readings are preliminary point-station observations, not lake-wide levels or
  navigational clearances. No NOAA wind or wave values are invented.
- New standalone cache records use a separate NVS key, so incompatible older raw
  cache layouts are not read. Cache serialization uses a stable copy outside the
  live receive buffer. Existing provider credentials are preserved.

## Validation completed

Host tests pass with address/undefined-behavior sanitizers for the new model and
UI: bounded contact replacement/refill, stale/static/invalid reports, missing
key with independent NOAA readings, NOAA UTC and expiry checks, WebSocket chunks,
fragments and overflow, UI reuse and screen destruction. The Maritime demo,
Ham styling, RF/Mission overview and aircraft regression tests also pass.

The changed main.c, maritime_service.c, maritime_live.c and
maritime_direct_model.c compile individually using the existing ESP32-P4 compiler
commands. This verifies target C compilation, not final linking or memory layout.

The normal full ESP-IDF build was attempted again on November 7 and failed before
application compilation: its dependency manager's process inspection is denied
by this chat's execution permissions (`PermissionError` from `sysctl`). The SDK
and managed dependencies were not patched or downgraded to work around it.

**There is no verified standalone firmware image and nothing new was flashed.**
The phase 1 firmware .bin in outputs is still the simulated build. Do not use
that file expecting standalone live data.

### November 7 deployment update

The earlier build blocker above was resolved by running the normal ESP-IDF build
with approved execution outside the sandbox; no SDK/dependency workaround was
needed. The complete standalone firmware linked successfully (0x487350 bytes,
25% application partition free). Direct-model, live-UI, demo lifecycle and Ham
styling host checks passed before flashing.

On explicit user request, this image was flashed through the known panel bridge
`/dev/cu.usbmodem5B910080691`, with written hashes verified and reset completed.
Archive: `build/maritime-standalone-flash-ogx1Q3/` (binary, ELF, config, startup log).
Firmware SHA256:
`deca00766ed30f43b55153a74900f1401f652f677f0532d812a62af1418f4994`.
This supersedes the prior no-standalone-image statement for this archived build;
the older phase 1 outputs image is still a demo, not this deployment.
Initial startup reports standalone mode and a saved AIS key. Live-provider and
physical touch verification are separate checks, not implied by flash success.

## Deployment and hardware checks still required

The standalone build-and-flash launcher is installation-only: it builds with the
normal ESP-IDF environment and flashes only after a successful build. It does
not run a Mac data service. It targets only the known panel bridge port and does
not select connected radios. Both launchers were syntax-checked, not executed
from this chat. The old Live Maritime launcher now redirects to this standalone
launcher and can no longer start the Mac gateway.

After installation, the panel should need only Wi-Fi, clock synchronization and
its AIS key. Confirm live AIS reception, direct NOAA readings, reconnection,
network-gate fairness, peak/internal heap, stack margins, touch responsiveness
and repeated navigation on the actual P4 hardware before calling it verified.

AISStream's current documentation permits uncompressed connections with bandwidth
limitations. The installed embedded WebSocket client does not negotiate deflate;
this implementation does not advertise compression it cannot decode. Direct
embedded reception and practical coverage therefore need hardware testing. The
screen always labels its bounded sample and ages; a connected socket alone does
not prove complete or fresh coverage.

Seaway AIS coverage, confirmed lock operation/queues/waits, wave/wind feeds and
verified port occupancy remain unconnected. Existing simulated values remain
confined to the explicit demo. No public redistribution rights are inferred from
having a working provider key.

Official references checked during implementation:
- [AISStream API documentation](https://aisstream.io/documentation)
- [NOAA CO-OPS observations API](https://api.tidesandcurrents.noaa.gov/api/prod/)
