#include "hf_mode_policy.h"
#include <math.h>

bool hf_snr_from_dbhz(double required_dbhz,double bandwidth_hz,double *required_db)
{
    if(!required_db || !isfinite(required_dbhz) || !isfinite(bandwidth_hz) ||
        bandwidth_hz<0.005 || bandwidth_hz>3e6) return false;
    double result=required_dbhz-10.0*log10(bandwidth_hz);
    if(!isfinite(result) || result < -30.0 || result > 200.0) return false;
    *required_db=result; return true;
}
bool hf_mode_policy_prepare(unsigned saved_mode,hf_mode_policy_t *policy)
{
    if(!policy || saved_mode>1) return false;
    /* Required spectral SNR: VOACAP Online manual, 16 July 2024 p.16.
     * Receiver bandwidths are explicit local planning assumptions, not
     * claims about a specific user's radio. Never use these for FT8/etc. */
    hf_mode_policy_t prepared={
        .bandwidth_hz=saved_mode==0 ? 3000.0 : 500.0,
        .required_snr_dbhz=saved_mode==0 ? 38.0 : 19.0
    };
    if(!hf_snr_from_dbhz(prepared.required_snr_dbhz,prepared.bandwidth_hz,
        &prepared.required_snr_db)) return false;
    *policy=prepared; return true;
}
