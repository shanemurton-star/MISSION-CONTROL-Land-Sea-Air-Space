#include "hf_pilot_check.h"
#include "hf_antenna_model.h"
#include "hf_directional_query.h"
#include <math.h>

static const hf_asset_descriptor_t pilots[]={
    {"dipole-20m-10m-soil.t13",219058U,{0x10,0x24,0x01,0x12,0xb8,0x16,0x47,0x24,0xd4,0x0f,0xed,0x4a,0xf1,0x89,0x62,0xa2,0x5a,0x57,0x4e,0x73,0xcc,0x64,0x5b,0x3e,0xf4,0x3d,0xfd,0xb4,0x6b,0x67,0x02,0x92}},
    {"dipole-20m-10m-pec.t13",215157U,{0xd4,0xf5,0x51,0xef,0xb5,0xa4,0xb8,0x34,0xc1,0xd7,0x9d,0x3f,0x49,0x8b,0x52,0x4e,0x1f,0x97,0x26,0xf5,0x34,0xe4,0x8d,0x36,0xd1,0x49,0xb5,0x83,0x34,0x72,0x14,0xf6}}
};
const hf_asset_descriptor_t *hf_pilot_descriptor(const hf_request_t *r,bool rx)
{
    if(!r || r->band!=3 || !hf_antenna_settings_valid(&r->antenna_inputs) || !r->antenna_inputs.configured ||
       r->settings.path>1 || hf_antenna_model_match(rx?r->settings.rx_antenna:r->settings.tx_antenna,
          rx?r->settings.rx_height_m:r->settings.tx_height_m,r->frequency_mhz)!=HF_ANTENNA_DIRECTIONAL_PILOT)
        return NULL;
    unsigned ground=rx?r->antenna_inputs.rx_ground:r->antenna_inputs.tx_ground;
    return &pilots[ground-1];
}
static bool bearing(double lat,double lon,double other_lat,double other_lon,double *out)
{
    if(!isfinite(lat) || !isfinite(lon) || !isfinite(other_lat) || !isfinite(other_lon) ||
       fabs(lat)>90 || fabs(other_lat)>90 || fabs(lon)>180 || fabs(other_lon)>180) return false;
    const double rad=3.14159265358979323846/180;
    double a=lat*rad,b=other_lat*rad,d=(other_lon-lon)*rad;
    double y=sin(d)*cos(b),x=cos(a)*sin(b)-sin(a)*cos(b)*cos(d);
    if(hypot(x,y)<1e-12) return false; /* coincident/antipodal direction undefined */
    *out=fmod(atan2(y,x)/rad+360,360);return true;
}
bool hf_pilot_bearings(const hf_request_t *r,double *tx,double *rx)
{
    double a,b;
    if(!r || !tx || !rx || r->settings.path>1 ||
       !bearing(r->tx_latitude,r->tx_longitude,r->rx_latitude,r->rx_longitude,&a) ||
       !bearing(r->rx_latitude,r->rx_longitude,r->tx_latitude,r->tx_longitude,&b)) return false;
    if(r->settings.path) { a=fmod(a+180,360);b=fmod(b+180,360); }
    *tx=a;*rx=b;return true;
}
bool hf_pilot_inputs_match(const hf_request_t *a,const hf_request_t *b)
{
    double tx,rx;
    if(!hf_pilot_descriptor(a,false) || !hf_pilot_descriptor(a,true) ||
       !hf_pilot_descriptor(b,false) || !hf_pilot_descriptor(b,true) ||
       !hf_pilot_bearings(a,&tx,&rx) || !hf_pilot_bearings(b,&tx,&rx)) return false;
    return a->tx_latitude==b->tx_latitude && a->tx_longitude==b->tx_longitude &&
        a->rx_latitude==b->rx_latitude && a->rx_longitude==b->rx_longitude &&
        a->settings.path==b->settings.path &&
        a->antenna_inputs.tx_broadside==b->antenna_inputs.tx_broadside &&
        a->antenna_inputs.rx_broadside==b->antenna_inputs.rx_broadside &&
        a->antenna_inputs.tx_ground==b->antenna_inputs.tx_ground &&
        a->antenna_inputs.rx_ground==b->antenna_inputs.rx_ground &&
        a->antenna_inputs.tx_loss_tenths==b->antenna_inputs.tx_loss_tenths &&
        a->antenna_inputs.rx_loss_tenths==b->antenna_inputs.rx_loss_tenths;
}
hf_pilot_status_t hf_pilot_check(hf_pilot_workspace_t *w,void *buffer,size_t bytes,
    const hf_request_t *r,bool rx,hf_pilot_samples_t *out,bool (*checkpoint)(void *),void *context)
{
    const hf_asset_descriptor_t *asset=hf_pilot_descriptor(r,rx);double tx_bearing,rx_bearing;
    if(!w || !buffer || !out || !asset || bytes!=asset->bytes || !hf_pilot_bearings(r,&tx_bearing,&rx_bearing))
        return HF_PILOT_INVALID;
    FILE *file=fmemopen(buffer,bytes,"rb");if(!file) return HF_PILOT_FORMAT;
    hf_pilot_status_t status=HF_PILOT_FORMAT;
    hf_asset_verifier_init(&w->verifier);
    if(!hf_asset_verifier_begin_descriptor(&w->verifier,asset)) goto finished;
    while(w->verifier.status==HF_ASSET_READING) {
        if(checkpoint && !checkpoint(context)) { status=HF_PILOT_INTERRUPTED;goto finished; }
        hf_asset_verifier_step(&w->verifier,file);
    }
    if(w->verifier.status!=HF_ASSET_VERIFIED) { status=HF_PILOT_CORRUPT;goto finished; }
    unsigned rotation=rx?r->antenna_inputs.rx_broadside:r->antenna_inputs.tx_broadside;
    if(!hf_directional_antenna_begin(&w->antenna,file,rotation)) goto finished;
    for(unsigned a=0;a<360;a++) {
        if(checkpoint && !checkpoint(context)) { status=HF_PILOT_INTERRUPTED;goto finished; }
        if(!hf_directional_antenna_step(&w->antenna,file)) goto finished;
    }
    hf_pilot_samples_t result={.bearing=rx?rx_bearing:tx_bearing};
    const double elevations[]={10,30,60};
    uint16_t loss=rx?r->antenna_inputs.rx_loss_tenths:r->antenna_inputs.tx_loss_tenths;
    for(unsigned i=0;i<3;i++) {
        if(checkpoint && !checkpoint(context)) { status=HF_PILOT_INTERRUPTED;goto finished; }
        if(!hf_directional_antenna_gain(&w->antenna,file,r->frequency_mhz,result.bearing,elevations[i],&result.gross[i])) goto finished;
        if(!hf_directional_net_gain(&w->antenna,file,r->frequency_mhz,result.bearing,elevations[i],loss,&result.net[i])) goto finished;
    }
    result.peak_net=-INFINITY;
    for(unsigned e=0;e<=90;e++) {
        if(checkpoint && !checkpoint(context)) { status=HF_PILOT_INTERRUPTED;goto finished; }
        double net;
        if(!hf_directional_net_gain(&w->antenna,file,r->frequency_mhz,result.bearing,e,loss,&net)) goto finished;
        if(net>result.peak_net) { result.peak_net=net;result.peak_elevation=e; }
        result.net_curve_cdb[e]=(int16_t)lround(fmax(-120,fmin(40,net))*100);
    }
    *out=result;status=HF_PILOT_PASSED;
finished:
    hf_asset_verifier_cancel(&w->verifier);fclose(file);return status;
}
