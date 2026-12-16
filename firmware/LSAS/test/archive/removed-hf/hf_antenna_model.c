#include "hf_antenna_model.h"
#include <math.h>

hf_antenna_model_status_t hf_antenna_model_match(unsigned type,unsigned height,double frequency)
{
    if(type>2 || height<1 || height>100 || !isfinite(frequency) || frequency<1.6 || frequency>30)
        return HF_ANTENNA_INVALID;
    if(type!=0) return HF_ANTENNA_TYPE_PENDING;
    if(frequency!=14.1) return HF_ANTENNA_BAND_PENDING;
    if(height!=10) return HF_ANTENNA_HEIGHT_PENDING;
    return HF_ANTENNA_DIRECTIONAL_PILOT;
}

const char *hf_antenna_model_status_text(hf_antenna_model_status_t status)
{
    switch(status) {
    case HF_ANTENNA_INVALID:return "Invalid saved input";
    case HF_ANTENNA_TYPE_PENDING:return "Antenna type not modeled";
    case HF_ANTENNA_BAND_PENDING:return "Band not modeled";
    case HF_ANTENNA_HEIGHT_PENDING:return "Height not modeled";
    case HF_ANTENNA_DIRECTIONAL_PILOT:return "20m / 10m dipole pilot match";
    default:return "Unknown model status";
    }
}
