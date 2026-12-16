#pragma once
#include <stdint.h>
typedef struct {
    uint32_t accepted, errors, sampled, white_candidates;
    uint32_t last_white_ms, last_white_samples, last_white_buffer;
    uint32_t commits,commit_errors,commits_active,last_commit_ms,last_commit_duration_ms;
    uint32_t blob_saves,blob_errors,blob_active,last_blob_ms,last_blob_duration_ms;
} display_frame_probe_stats_t;
/* Diagnostic counters only; values can advance while a snapshot is copied. */
display_frame_probe_stats_t display_frame_probe_stats(void);
