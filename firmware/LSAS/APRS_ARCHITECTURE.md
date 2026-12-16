# APRS receive-only architecture proposal

## Recommendation

APRS should be another MissionControl data service, not a second application inside the
firmware. The APRS-IS connection, packet parser, station store, map projection, and LVGL
page should remain separate. The UI reads immutable snapshots and sends settings or filter
commands back to the service, matching the existing Weather, Aircraft, POTA, Satellite,
and WSJT-X pattern.

The first release should be receive-only and log in to APRS-IS with `pass -1`. Port 14580
supports a server-side `r/latitude/longitude/radius-km` filter, so the device only receives
regional traffic. Lines beginning with `#` are connection/status comments; packet lines are
bounded to the APRS-IS 512-byte maximum before parsing.

## Runtime design

```text
APRS-IS TCP source ----\
                       > APRS observation queue -> station aggregator -> immutable snapshot
Future RF/TNC source --/                                      |
                                                             UI/map
```

### Source boundary

Every decoded observation carries a source bitmask:

- `APRS_SOURCE_IS`
- `APRS_SOURCE_RF_DIRECT`
- `APRS_SOURCE_BOTH`

The station aggregator merges observations by callsign/SSID or object/item identity. A
station can therefore transition from APRS-IS-only to BOTH later without changing the UI,
parser, or station model. RF transmit, APRS messaging, and gating remain explicitly out of
scope for phase one.

### APRS-IS connection

- Default server: `rotate.aprs2.net`
- Default port: `14580`
- Receive-only login: `user CALL pass -1 vers MissionControl 1.0 filter r/LAT/LON/KM`
- Persistent, low-bandwidth TCP task with bounded 512-byte line buffer
- Ignore comment/heartbeat lines beginning with `#`, while retaining the latest server
  response for connection diagnostics
- Exponential reconnect with jitter, from 5 seconds to 5 minutes
- Reconnect immediately after Wi-Fi address changes or settings changes
- Never hold the existing `network_gate` for the lifetime of the stream. That gate protects
  short, memory-heavy HTTP/TLS transfers; holding it would starve Weather, Aircraft, Solar,
  POTA, and Maritime. APRS should register its state with system health and use a single
  filtered raw TCP socket alongside the serialized HTTP jobs.

### Packet parser

The parser is a pure C module with no networking, storage, or LVGL calls. Initial support:

- TNC2 header, source, destination, path, and q-construct
- Uncompressed and compressed positions
- Positionless status packets
- Objects and items
- APRS weather fields when present
- Course/speed, altitude, timestamp, comment/status
- Digipeater and IGate classification from symbols, path, and packet role
- Raw packet retention, truncated to the APRS-IS line limit

Mic-E should be isolated behind its own decoder and can land in a small follow-up if it
threatens the first testable slice. Unknown packet types remain visible as raw observations
instead of being discarded.

### Station store

- Fixed-capacity PSRAM table; recommended initial maximum: 160 identities
- Default expiration: 120 minutes, configurable
- Evict expired entries first, then the least recently heard entry
- Latest position, previous position time, source mask, type, motion, weather, path, raw
  packet, packet count, and last-heard time per identity
- Calculate distance and bearing from the existing MissionControl latitude/longitude
- Publish a compact, revisioned snapshot containing summary counts and the nearest/most
  recent stations needed by the UI
- Optionally checkpoint the most recent station snapshot to microSD no more than every five
  minutes, so the page can open with clearly dated cached content after reboot

## UI for the 1024 x 600 panel

The supplied concept is excellent direction, but it contains more simultaneous information
than this panel can comfortably show. The MissionControl version should use:

- A compact top instrument row: connection, packets, tracked, mobile, fixed, and weather
- A large regional OpenStreetMap panel using the existing tile cache and projection style
- APRS symbols colored by type, with motion heading where available
- A scrollable station list beside the map: callsign, type, distance, speed, and age
- Tap a symbol or row to open an APRS Station Dossier overlay containing the full details,
  path, source badge, raw packet, and a center-on-map action
- Filter chips for All, Mobile, Fixed, Weather, Digi/IGate, plus a range selector
- Shared upper-right Wi-Fi/settings control and existing live/cached timestamp conventions

Messages may be counted and displayed when observed, but sending or replying is not part of
receive-only phase one.

## Proposed new files

- `main/aprs_types.h` — observations, station state, snapshot, source mask, and enums
- `main/aprs_parser.h`, `main/aprs_parser.c` — bounded TNC2/APRS decoding
- `main/aprs_store.h`, `main/aprs_store.c` — aggregation, expiry, distance/bearing, snapshots
- `main/aprs_source.h` — source interface used by APRS-IS now and RF/TNC later
- `main/aprs_is_service.h`, `main/aprs_is_service.c` — TCP login, filter, reconnect, input lines
- `main/aprs_service.h`, `main/aprs_service.c` — public facade, configuration, cache, snapshots
- `main/aprs_symbols.h`, `main/aprs_symbols.c` — APRS symbol-to-MissionControl icon mapping
- `main/regional_map_service.h`, `main/regional_map_service.c` — reusable OSM tile cache and
  Web Mercator projection extracted from the proven POTA implementation
- `test/test_aprs_parser.c` — table-driven parser tests using representative packets
- `test/test_aprs_store.c` — merge, BOTH-source, expiry, and eviction tests

## Existing files to modify

- `main/CMakeLists.txt` — register the APRS and shared map sources
- `main/main.c` — Ham dashboard tile, APRS page/dossier, navigation, refresh timer, settings,
  background startup, and System Health status
- `main/pota_service.c`, `main/pota_service.h` — delegate map tiles/projection to the new
  regional map service without changing the POTA UI contract
- `main/app_state.h`, `main/app_state.c` only if APRS settings are placed in global app state;
  the preferred first implementation stores APRS-specific settings in an `aprs` NVS
  namespace and reuses the existing Ham callsign/grid plus global location

## Dependencies

No new third-party runtime library is recommended for phase one.

- ESP-IDF/lwIP already provides the TCP socket
- LVGL and the existing image decoder already render the UI and OSM tiles
- Existing NVS and microSD helpers cover configuration and cache persistence
- A small purpose-built parser is easier to bound and test than importing a desktop APRS
  library with a larger heap, licensing, or portability footprint

## Decisions to confirm before implementation

1. **APRS login identity:** reuse the Ham Station callsign exactly, or default to a separate
   APRS-IS identity such as `CALL-MC` while allowing it to be edited. A separate identity
   avoids collision with another APRS client using the same base call.
2. **Default radius:** 160 km (about 100 miles) is recommended for the regional panel.
3. **Station retention:** 120 minutes and 160 stations are recommended conservative defaults.
4. **Map refactor:** extract the working POTA OpenStreetMap code first, with a regression build,
   then use the shared service for APRS.
5. **Mic-E timing:** either include it in the first parser milestone or ship uncompressed,
   compressed, object/item, and weather support first, then add Mic-E as milestone 1B.

## Incremental implementation order

1. Pure parser + host tests, with no UI or live socket
2. Station store + source-aware merge/expiry tests
3. APRS-IS client and System Health counters, still no APRS page
4. Shared regional map extraction with unchanged POTA behavior
5. APRS dashboard, station list, filters, and dossier
6. Settings, SD cache, boot staging, and a multi-hour transport soak test

This sequence keeps each change testable and specifically protects the touch/network stability
work already completed on the panel.
