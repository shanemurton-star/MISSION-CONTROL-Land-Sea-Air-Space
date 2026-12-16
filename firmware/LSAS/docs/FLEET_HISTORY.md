# Favorite aircraft observation archive v1

## Scope and ownership

The store lives at `/missioncontrol/aircraft/history/<UPPERCASE-SIX-HEX>/` on the panel's existing SD filesystem. No Mac process, second mount, SQLite library, continuous favorite polling or offline backfill is involved. It records only received favorite positions while the panel is running: the existing 25 NM regional feed and explicit manual global lookups. A missing aircraft is “not currently observed”, not proof its transmitter is off.

NVS favorites/friendly names and the existing `tracks_v1.bin` remain unchanged. The regional serialized snapshot schema advances from 2 to 3 because explicit position/field-presence flags were added; incompatible old regional caches are ignored, not deleted or promoted to current observations. Saving a favorite seeds a valid current position when available, and existing history is found by normalized ICAO. Removing membership does not erase its directory.

## Framing

`observations-000.v1` through `observations-063.v1` are bounded journals of at most 65,536 fixed records each. Records are 152 bytes, little-endian fixed-width fields/IEEE floats, version 1. Compile-time size/offset assertions run on host and ESP32-P4. Version, byte size, magic and CRC reject incompatible records; this is not a portable SQL interchange format.

| Field | Meaning |
|---|---|
| magic/version/bytes/sequence | Framing and monotonically increasing per-aircraft index |
| hex/provider/registration/callsign/type | Bounded, terminated identity/source metadata |
| observed_utc / received_utc | Position observation time (estimated when derived from seen_pos), independent receipt UTC; 0 means unknown |
| latitude/longitude | Provider-present finite/in-range coordinates; 0,0 is allowed when explicitly present |
| altitude/speed/course/vertical_fpm | Reported values, interpreted only when the corresponding validity flag is set |
| position_age | Actual valid provider seen_pos age; absent age remains unknown |
| flags/source/crc | Presence, ground and estimated-time flags; regional/manual source; CRC32 over framed bytes |

The worker rejects position age outside 0–300 seconds, invalid coordinates, identity-only results, nonfavorite/cached input, and mismatched ICAO. Exact duplicate/stale observations are rejected. Same-source unchanged-position observations are sampled at 60 seconds; changed positions are kept. Provider metadata changes do not refresh position age.

## Flush and recovery

A 16-job queue copies observations outside the aircraft service mutex. Local queries go to the front; up to four consecutive same-aircraft records are written per batch. Each batch flushes/fsyncs touched journal segments before writing/fsyncing the older of two checksummed summary slots. The other slot remains available if a checkpoint is interrupted. A queue overflow increments a visible dropped count. Power loss may lose queued/unflushed records; FAT durability is card-dependent.

Opening stats bounded segment files, checks both summary slots and validates the tail, searching back at most 256 records. A short/torn tail is discarded at the next append without deleting valid preceding history. Middle corruption is reported rather than silently returning fabricated rows. A valid last-known summary can still be displayed when journal data is damaged. Six newest-first records are paged by direct offsets across segments; no complete journal is loaded into RAM.

## Space and errors

Default budget is 128 MiB of logical journal/summary bytes, configurable 4–512 MiB in Settings > Fleet History. FAT allocation overhead and unrelated card files are outside that logical budget and can fill the physical card sooner. Usage is inventoried and updated by actual file-byte deltas. Storage generation changes cause re-inventory. Full budget/media pauses writes, with an actionable status and a maximum once-per-minute retry. Saving configuration can resume immediately. No automatic purge or delete-history action is offered.

SD absence/busy/read/CRC/write/budget errors are independent from global lookup state and live traffic. Reads have page/revision/ICAO guards, so late results cannot overwrite a new selection. No UI callback owns a file handle. The shared SD lock serializes archive operations with logbook/cache writers; bounded write batches yield between jobs. A large initial directory inventory can still delay another SD reader; this and physical-card latency require hardware testing.

Host evidence covers large streamed histories, restart, paging, torn tails, corrupt CRC, strict identity, no-card paths, batching/summary sizing, deduplication and observation-time flags. Actual SD eject/ENOSPC/FAT power cuts and concurrent FreeRTOS logbook/network work remain hardware acceptance checks. A successful host fsync is not a physical durability guarantee.
