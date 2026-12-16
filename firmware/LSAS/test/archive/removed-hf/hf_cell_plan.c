#include "hf_cell_plan.h"
#include "hf_pilot_check.h"
#include <math.h>

hf_cell_status_t hf_cell_validate(const hf_request_t *r)
{
    double frequency,tx,rx;
    if(!r || !voacap_settings_valid(&r->settings,true) ||
       r->year<2020 || r->year>2099 || r->month<1 || r->month>12 || r->hour>23 ||
       !hf_request_frequency(r->band,&frequency) || r->frequency_mhz!=frequency ||
       !isfinite(r->tx_power_dbkw) ||
       fabs(r->tx_power_dbkw-10*log10(r->settings.watts/1000.0))>1e-9 ||
       !hf_pilot_bearings(r,&tx,&rx)) return HF_CELL_INPUT;
    /* P533 ValidatePath rejects zero SSN. Preserve the saved zero, never clamp. */
    if(!hf_model_settings_valid(&r->environment) || !r->environment.configured || !r->environment.ssn)
        return HF_CELL_ENVIRONMENT;
    hf_mode_policy_t policy;
    if(!hf_mode_policy_prepare(r->settings.mode,&policy)) return HF_CELL_MODE;
    if(!hf_pilot_descriptor(r,false) || !hf_pilot_descriptor(r,true)) return HF_CELL_ANTENNA;
    return HF_CELL_READY;
}
const char *hf_cell_status_text(hf_cell_status_t status)
{
    switch(status) {
    case HF_CELL_READY:return "READY / Read-only saved cell check";
    case HF_CELL_ENVIRONMENT:return "Set explicit SSN 1-160 and noise / Saved zero is not changed";
    case HF_CELL_MODE:return "FT8/digital checks are not enabled.\nSelect SSB or CW in HF Settings.";
    case HF_CELL_ANTENNA:return "Requires 20m / 10m dipoles and explicit ground, rotation, loss";
    default:return "Check saved station, destination, UTC clock and cell inputs";
    }
}
bool hf_cell_inputs_equal(const hf_request_t *a,const hf_request_t *b)
{
    if(hf_cell_validate(a)!=HF_CELL_READY || hf_cell_validate(b)!=HF_CELL_READY) return false;
    const voacap_settings_t *x=&a->settings,*y=&b->settings;
    const hf_antenna_settings_t *p=&a->antenna_inputs,*q=&b->antenna_inputs;
    return !strcmp(x->destination,y->destination) && !strcmp(x->grid,y->grid) &&
        x->watts==y->watts && x->mode==y->mode && x->path==y->path &&
        x->tx_antenna==y->tx_antenna && x->rx_antenna==y->rx_antenna &&
        x->tx_height_m==y->tx_height_m && x->rx_height_m==y->rx_height_m &&
        a->year==b->year && a->month==b->month && a->hour==b->hour && a->band==b->band &&
        a->frequency_mhz==b->frequency_mhz && a->tx_power_dbkw==b->tx_power_dbkw &&
        a->station_grid_used==b->station_grid_used &&
        a->tx_latitude==b->tx_latitude && a->tx_longitude==b->tx_longitude &&
        a->rx_latitude==b->rx_latitude && a->rx_longitude==b->rx_longitude &&
        a->environment.ssn==b->environment.ssn && a->environment.noise==b->environment.noise &&
        p->tx_broadside==q->tx_broadside && p->rx_broadside==q->rx_broadside &&
        p->tx_ground==q->tx_ground && p->rx_ground==q->rx_ground &&
        p->tx_loss_tenths==q->tx_loss_tenths && p->rx_loss_tenths==q->rx_loss_tenths;
}
