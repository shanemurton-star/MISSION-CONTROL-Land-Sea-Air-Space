#pragma once
#include "radio_spots_service.h"
/* Build once at publication; RF overview never copies/rescans report arrays. */
void reach_summary_build(reach_summary_t *out,const signal_reach_snapshot_t *snapshot);
