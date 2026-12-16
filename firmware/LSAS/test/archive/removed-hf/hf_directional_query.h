#pragma once
#include "hf_directional_antenna.h"
#include <stdint.h>

/* Exact indexed stream owned exclusively by caller, verified immutable bytes
 * for the full query/circuit lifetime. This adapter grants no file lease. */
bool hf_directional_net_gain(const hf_directional_antenna_t *,FILE *,double frequency,
    double bearing,double elevation,uint16_t loss_tenths,double *net_gain);
typedef struct {
    const hf_directional_antenna_t *tx,*rx;
    FILE *tx_file,*rx_file;
    uint16_t tx_loss_tenths,rx_loss_tenths;
} hf_directional_pair_t;
/* Optional future isolated-engine callback; no fallback to another antenna. */
bool hf_directional_pair_gain(void *context,bool rx,double frequency,
    double bearing,double elevation,double *gain);
