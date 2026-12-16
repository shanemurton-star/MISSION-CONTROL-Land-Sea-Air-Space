#pragma once
#include "hf_asset_verifier.h"
#include "hf_directional_antenna.h"

/* Initialize to zero. Caller exclusively owns immutable buffer/descriptor
 * throughout open/query/close. Hash/index/query consume SAME retained bytes.
 * This object owns the memory stream, not the caller's buffer. No SD lease,
 * preset selection, worker admission or forecast publication is implied. */
typedef struct {
    hf_asset_verifier_t verifier;
    hf_directional_antenna_t antenna;
    FILE *stream;
} hf_directional_snapshot_t;
typedef enum { HF_SNAPSHOT_OK,HF_SNAPSHOT_INVALID,HF_SNAPSHOT_CORRUPT,
    HF_SNAPSHOT_FORMAT,HF_SNAPSHOT_INTERRUPTED } hf_snapshot_status_t;
hf_snapshot_status_t hf_directional_snapshot_open(hf_directional_snapshot_t *,
    void *buffer,size_t bytes,const hf_asset_descriptor_t *,unsigned rotation,
    bool (*checkpoint)(void *),void *context);
void hf_directional_snapshot_close(hf_directional_snapshot_t *);
