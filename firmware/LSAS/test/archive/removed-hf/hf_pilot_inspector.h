#pragma once
#include "hf_pilot_check.h"
#include <string.h>

/* UI-only quantized samples. Never pass this state to a propagation query. */
typedef struct {
    int16_t tx[91],rx[91];
    unsigned elevation,tx_peak,rx_peak;
    bool ready;
} hf_pilot_inspector_t;
typedef enum { HF_INSPECT_MINUS,HF_INSPECT_PLUS,HF_INSPECT_TX_PEAK,HF_INSPECT_RX_PEAK } hf_inspect_action_t;
static inline bool hf_pilot_inspector_load(hf_pilot_inspector_t *view,
    const hf_pilot_samples_t *tx,const hf_pilot_samples_t *rx,bool current)
{
    if(!view) return false;
    view->ready=false;
    if(!current || !tx || !rx || tx->peak_elevation>90 || rx->peak_elevation>90) return false;
    for(unsigned e=0;e<=90;e++)
        if(tx->net_curve_cdb[e]<-12000 || tx->net_curve_cdb[e]>4000 ||
           rx->net_curve_cdb[e]<-12000 || rx->net_curve_cdb[e]>4000) return false;
    memcpy(view->tx,tx->net_curve_cdb,sizeof(view->tx));memcpy(view->rx,rx->net_curve_cdb,sizeof(view->rx));
    view->tx_peak=tx->peak_elevation;view->rx_peak=rx->peak_elevation;
    if(view->elevation>90) view->elevation=30;
    view->ready=true;return true;
}
static inline bool hf_pilot_inspector_action(hf_pilot_inspector_t *view,hf_inspect_action_t action)
{
    if(!view || !view->ready || view->elevation>90 || view->tx_peak>90 || view->rx_peak>90) return false;
    switch(action) {
    case HF_INSPECT_MINUS:view->elevation=view->elevation<5?0:view->elevation-5;break;
    case HF_INSPECT_PLUS:view->elevation=view->elevation>85?90:view->elevation+5;break;
    case HF_INSPECT_TX_PEAK:view->elevation=view->tx_peak;break;
    case HF_INSPECT_RX_PEAK:view->elevation=view->rx_peak;break;
    default:return false;
    }
    return true;
}
