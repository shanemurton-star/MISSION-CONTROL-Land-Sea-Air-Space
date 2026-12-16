#include "hf_request_bridge.h"
#include "Common.h"
bool hf_request_bind_path(const hf_request_t *r,struct PathData *path)
{
    if(!path || hf_cell_validate(r)!=HF_CELL_READY) return false;
    hf_mode_policy_t policy;if(!hf_mode_policy_prepare(r->settings.mode,&policy)) return false;
    path->year=(int)r->year;path->month=(int)r->month-1;path->hour=(int)r->hour;
    path->SSN=r->environment.ssn;path->SorL=r->settings.path;
    /* CW uses analog SNR-only planning; not the digital dispersion model. */
    path->Modulation=ANALOG;path->BW=policy.bandwidth_hz;path->SNRr=policy.required_snr_db;
    path->SNRXXp=90;path->frequency=r->frequency_mhz;path->txpower=r->tx_power_dbkw;
    path->L_tx.lat=r->tx_latitude*D2R;path->L_tx.lng=r->tx_longitude*D2R;
    path->L_rx.lat=r->rx_latitude*D2R;path->L_rx.lng=r->rx_longitude*D2R;
    path->noiseP.ManMadeNoise=r->environment.noise;
    /* Analog reliability ignores digital window/dispersion fields. Explicit
     * valid zeros prevent accidental reuse of a prior digital fixture. */
    path->SIRr=path->F0=path->T0=path->A=path->TW=path->FW=0;
    path->hf_isotropic=0;path->hf_iso_tx=path->hf_iso_rx=0;
    return true;
}
