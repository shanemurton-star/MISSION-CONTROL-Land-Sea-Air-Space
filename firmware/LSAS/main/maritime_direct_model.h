#pragma once
#include "maritime_service.h"
/* Pure bounded parsing, shared by the embedded transport and host tests. */
bool maritime_direct_ingest(maritime_snapshot_t *snapshot, const char *json,
                            size_t length, int64_t received_at);
bool maritime_noaa_parse(const char *json, size_t length, int64_t now,
                          maritime_waterway_t *water);
#define MARITIME_AIS_FRAME_LIMIT (24U * 1024U)
typedef struct {
    char *bytes;
    size_t used, frame_received, frame_length;
    bool active, final_frame;
} maritime_ais_frames_t;
/* Returns 1 for a complete JSON message, 0 while waiting, -1 for invalid data.
 * bytes must have FRAME_LIMIT + 1 capacity. No allocations occur here. */
int maritime_ais_frames_append(maritime_ais_frames_t *state, unsigned opcode,
    size_t offset, size_t payload_length, const char *bytes, size_t length, bool final);

/* Upgrade the old 3-gauge snapshot in an already full-sized buffer. */
bool maritime_snapshot_upgrade(maritime_snapshot_t *snapshot,size_t stored_size);
