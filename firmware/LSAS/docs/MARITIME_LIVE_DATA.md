> Superseded on 2026-11-07 by MARITIME_STANDALONE.md. The Mac gateway has been stopped. Maritime now uses direct panel connections; the gateway deployment instructions below are historical.

# Great Lakes live-data integration — 2026-11-06

The default Maritime screen now uses real service snapshots. Simulated Demo is
an explicit, separate Maritime menu entry. No live failure substitutes fixtures.

## Connected and verified

The existing local gateway credential was already configured. It was reused
without printing, copying or embedding the key. The gateway was started and its
AISStream connection and incoming messages verified. HTTP access was verified
both on localhost and at this Mac's current LAN address, 192.168.1.107:8089.
All three existing NOAA CO-OPS station requests returned water-level readings
with observation timestamps. These checks establish that the feed works on the
Mac; they do not establish panel deployment or complete AIS coverage.

The firmware Maritime URL and defaults now point to that address. Configured HTTP
gateway mode takes precedence over an older saved direct-provider credential.
The saved key is not erased. Other modules and their endpoints are unchanged.

## What the dashboard displays

- A bounded sample of up to 40 recent AIS contacts: position, vessel-reported
  identity/destination, speed, heading and navigation status. Receipt age is
  explicit; it is not misrepresented as the provider's original observation time.
- Moving, anchored and moored counts within the displayed sample. Slow speed is
  not interpreted as a lock queue, waiting vessel or occupied berth.
- Regional lake contact lists; connecting waters use approximate regional
  grouping. This is not a point-in-shoreline classification or a navigation chart.
- Derived approach-box counts for Soo Locks, Welland, Detroit and St. Clair.
  St. Lawrence AIS coverage remains explicitly unconnected; the existing lake
  subscription does not cover the complete Seaway corridor.
- Three nearby NOAA station levels, in metres IGLD85, with source station and
  observation age. Recent CO-OPS levels are labeled preliminary. These are not
  lake-wide averages or navigational clearances.

Port occupancy, confirmed port calls, lock operating status, lock queues, waiting
times, transit ETAs, wind and waves remain unavailable. No demo operational
values appear on the live screen. Destination reports do not prove arrival.

## Freshness and lifecycle

The gateway adds a separate `position_received_at_utc` field to the existing v1
feed. Only valid position reports with finite valid coordinates update it.
Static vessel messages cannot refresh position age. Expired gateway entries
are pruned when a snapshot is read, including during a stopped stream.
`level_observed_at_utc` carries the NOAA observation timestamp. Existing v1
consumers remain compatible; missing new timestamps are treated as unavailable.

The UI uses the existing one-second Maritime refresh, updating its pooled native
LVGL objects at most every five seconds. Positions older than five minutes are
muted, and those older than 30 minutes are excluded. A current HTTP result,
connected provider, recent snapshot and recent position receipt are required for
the receiving indicator. A connected socket alone is insufficient. Unset clock,
cached feed, offline source, invalid AIS sentinel values and stale gauges have
explicit behavior. An offline snapshot never becomes a simulated display.

NOAA readings require a current HTTP response and observations no older than
20 minutes. Their freshness is independent of AIS socket state. The new struct
fields change binary NVS cache size; old cache blobs are rejected by the existing
size check and replaced following a successful fetch. The network JSON schema
remains v1 with additive optional fields; this is a staged integration, not the
complete proposed v2 dashboard contract.

The screen owns its objects and modal views. No new timer, worker or streaming
client runs in the view. Its bounded snapshot avoids large stack allocations.
Lake roster buttons resolve MMSI when pressed so an intervening refresh cannot
silently select a different vessel from a reused slot.

## Validation

- Three Python gateway tests pass: static/invalid messages do not refresh
  positions; static-only contacts have no position receipt; reads prune stale
  entries even if stream traffic stops. Tests do not access production history.
- `maritime_live_test` passes under address/undefined-behavior sanitizers: contact
  expiry, static-only exclusion, cache/offline behavior, unset clock, AIS sentinel
  values, NOAA observation freshness, unavailable Seaway AIS, bounded object
  reuse and 20 screen teardown cycles.
- Existing Maritime demo, Ham styling, RF/Mission overview and aircraft host
  regression tests all pass.
- Changed main.c, maritime_service.c and maritime_live.c individually compile
  with the existing ESP32-P4 compiler commands. This checks target C compilation,
  not final linking or partition size.
- Full ESP-IDF build is NOT verified. The component manager's process inspection
  is denied in this chat. Its documented disabled-manager mode could not resolve
  managed-component names; no managed SDK sources were patched or downgraded.
  A temporary extra-component search override was not retained in project source.
- No live firmware image was produced or flashed. The earlier phase 1 .bin in
  outputs remains the simulated build and must not be mistaken for live firmware.

## Activate on the panel

Run the provided `Build-and-flash-Live-Maritime.command` in Terminal. It uses the
normal installed ESP-IDF dependency manager, builds first, and flashes only after
a successful build. It targets the known panel serial bridge only; radio ports
are never selected. It starts the existing gateway if its health endpoint is
unavailable. This launcher was syntax-checked, not executed from this chat.

After startup, open Maritime > Command Center / AIS. Allow the existing service
warmup and incoming report delay. Keep the Mac gateway running and the panel on
the same LAN. The current address is DHCP-assigned; reserve it on the router or
update CONFIG_MARITIME_FEED_URL if it changes. The gateway is not installed as an
automatically started system service. Confirm display/touch, packet delivery,
heap and redraw duration on hardware before calling this release validated.

## Remaining feed work

Add station-based wave/wind observations with independent observation age,
expand the Seaway subscription and clipping bounds deliberately, and evaluate
separate official lock/Seaway operational feeds. Port events need geofences and
explicit inferred/confirmed labeling. Coverage and provider retention/display
rights still require review before public redistribution or a broader deployment.
The existing API credential and successful messages do not establish those rights.

Official references checked:
- [AISStream API](https://aisstream.io/documentation): server-side credential use,
  geographic subscriptions, stream delivery limitations and reconnect behavior.
- [NOAA CO-OPS API](https://api.tidesandcurrents.noaa.gov/api/prod/): station
  observations, UTC requests, vertical datum and preliminary water-level products.
