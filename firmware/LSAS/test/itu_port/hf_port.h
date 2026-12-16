#pragma once
#include "P533.h"
#include "hf_noise_data.h"

/* Isolated feasibility bridge: arrays stay contiguous; pointer view has fixed storage.
 * No allocation/global state. Caller exclusively owns every referenced block. */
typedef struct {
    double *fakp_rows[6][16], **fakp_planes[6];
    double *fakabp_rows[6], *fam_rows[12];
    double *dud_rows[5][12], **dud_planes[5];
} hf_port_noise_view_t;

#define HF_PORT_DATA_ERROR 900
#define HF_PORT_INPUT_ERROR 901
bool hf_port_bind_noise(struct NoiseParams *noise, hf_noise_data_t *data, hf_port_noise_view_t *view);
/* Partial path output must not be published on failure. Caller assigns cache,
 * variability, antenna and exclusive workspace pointers before entry; noise
 * was bound explicitly. Workspace belongs off-stack (PSRAM on a future P4
 * worker); no allocation occurs during calculation and contents may be reused.
 * This is NOT a worker or a public firmware service interface. */
int hf_port_calculate(struct PathData *path);
