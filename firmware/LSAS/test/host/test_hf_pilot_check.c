#include "hf_pilot_check.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "hf_azimuth_preview.inc"
#include "hf_directional_query.h"

static unsigned steps,stop_at;
static bool checkpoint(void *unused)
{ (void)unused;return ++steps<stop_at; }
int main(int argc,char **argv)
{
    assert(argc==2);
    hf_request_t r={.band=3,.frequency_mhz=14.1,.tx_latitude=0,.tx_longitude=0,.rx_latitude=0,.rx_longitude=10};
    r.settings.tx_height_m=r.settings.rx_height_m=10;
    hf_antenna_settings_defaults(&r.antenna_inputs);r.antenna_inputs.configured=1;
    r.antenna_inputs.tx_ground=1;r.antenna_inputs.rx_ground=2;
    r.antenna_inputs.tx_broadside=90;r.antenna_inputs.rx_broadside=270;
    r.antenna_inputs.tx_loss_tenths=15;r.antenna_inputs.rx_loss_tenths=23;
    double tx=-1,rx=-1;
    assert(hf_pilot_bearings(&r,&tx,&rx) && tx==90 && rx==270);
    r.settings.path=1;assert(hf_pilot_bearings(&r,&tx,&rx) && tx==270 && rx==90);r.settings.path=0;
    hf_request_t invalid=r;invalid.rx_longitude=0;
    assert(!hf_pilot_bearings(&invalid,&tx,&rx) && tx==270 && rx==90);
    invalid.rx_longitude=180;assert(!hf_pilot_bearings(&invalid,&tx,&rx));
    invalid=r;invalid.tx_latitude=NAN;assert(!hf_pilot_bearings(&invalid,&tx,&rx));
    assert(!hf_pilot_bearings(NULL,&tx,&rx));
    invalid=r;invalid.frequency_mhz=14.10001;assert(!hf_pilot_descriptor(&invalid,false));
    invalid=r;invalid.band=4;assert(!hf_pilot_descriptor(&invalid,false));
    invalid=r;invalid.settings.tx_height_m=11;assert(!hf_pilot_descriptor(&invalid,false));
    invalid=r;invalid.settings.rx_antenna=1;assert(!hf_pilot_descriptor(&invalid,true));
    invalid=r;invalid.antenna_inputs.configured=0;assert(!hf_pilot_descriptor(&invalid,false));
    invalid=r;invalid.antenna_inputs.rx_ground=0;assert(!hf_pilot_descriptor(&invalid,false));
    assert(hf_pilot_inputs_match(&r,&r));
    invalid=r;invalid.hour=23;invalid.settings.mode=2;invalid.settings.watts=500;
    assert(hf_pilot_inputs_match(&r,&invalid));
#define STALE(field,value) do { invalid=r;invalid.field=value;assert(!hf_pilot_inputs_match(&r,&invalid)); } while(0)
    STALE(tx_latitude,1);STALE(tx_longitude,1);STALE(rx_latitude,1);STALE(rx_longitude,11);
    STALE(settings.path,1);STALE(antenna_inputs.tx_broadside,91);STALE(antenna_inputs.rx_broadside,271);
    STALE(antenna_inputs.tx_ground,2);STALE(antenna_inputs.rx_ground,1);
    STALE(antenna_inputs.tx_loss_tenths,16);STALE(antenna_inputs.rx_loss_tenths,24);
    STALE(settings.tx_height_m,11);STALE(settings.rx_antenna,1);STALE(band,4);
#undef STALE
    hf_pilot_workspace_t *w=calloc(1,sizeof(*w));assert(w);
    unsigned comparisons=0;
    for(unsigned side=0;side<2;side++) {
        const hf_asset_descriptor_t *asset=hf_pilot_descriptor(&r,side!=0);assert(asset);
        char path[1024];snprintf(path,sizeof(path),"%s/%s",argv[1],asset->name);
        FILE *source=fopen(path,"rb");assert(source);
        char *buffer=malloc(asset->bytes);assert(buffer);
        assert(fread(buffer,1,asset->bytes,source)==asset->bytes);fclose(source);
        hf_pilot_samples_t out={0},before=out;
        assert(hf_pilot_check(w,buffer,asset->bytes,&r,side!=0,&out,NULL,NULL)==HF_PILOT_PASSED);
        assert(out.bearing==(side?270:90));
        FILE *sweep=fmemopen(buffer,asset->bytes,"rb");assert(sweep);
        double peak=-INFINITY;unsigned peak_e=0;
        for(unsigned e=0;e<=90;e++) {
            double gross,net,queried;
            assert(hf_directional_antenna_gain(&w->antenna,sweep,14.1,out.bearing,e,&gross));
            net=gross-(side?2.3:1.5);
            assert(out.net_curve_cdb[e]==(int16_t)lround(fmax(-120,fmin(40,net))*100));
            assert(hf_directional_net_gain(&w->antenna,sweep,14.1,out.bearing,e,side?23:15,&queried) && queried==net);
            if(net>peak) { peak=net;peak_e=e; }comparisons++;
        }
        assert(out.peak_net==peak && out.peak_elevation==peak_e);
        hf_directional_pair_t pair={.tx=&w->antenna,.rx=&w->antenna,.tx_file=sweep,.rx_file=sweep,.tx_loss_tenths=15,.rx_loss_tenths=23};
        double value=-999;
        assert(hf_directional_pair_gain(&pair,side!=0,14.1,out.bearing,10,&value) && value==out.net[0]);
        assert(!hf_directional_net_gain(&w->antenna,sweep,14.10001,out.bearing,10,15,&value) && value==out.net[0]);
        assert(!hf_directional_net_gain(&w->antenna,sweep,14.1,out.bearing,10,201,&value) && value==out.net[0]);
        assert(!hf_directional_pair_gain(NULL,false,14.1,0,10,&value) && value==out.net[0]);
        pair.tx_file=NULL;assert(!hf_directional_pair_gain(&pair,false,14.1,0,10,&value) && value==out.net[0]);
        fclose(sweep);
        const double elevations[]={10,30,60};
        for(unsigned i=0;i<3;i++) {
            FILE *memory=fmemopen(buffer,asset->bytes,"rb");assert(memory);
            double reference;
            assert(hf_directional_antenna_gain(&w->antenna,memory,14.1,out.bearing,elevations[i],&reference));
            fclose(memory);
            assert(fabs(out.gross[i]-reference)<1e-12);
            assert(fabs(out.gross[i]-(side?hf_azimuth_pec[i][0]:hf_azimuth_soil[i][0])/100.0)<1e-12);
            assert(fabs(out.net[i]-(reference-(side?2.3:1.5)))<1e-12);comparisons++;
        }
        before=out;
        hf_request_t rotated=r;
        if(side) rotated.antenna_inputs.rx_broadside=0;else rotated.antenna_inputs.tx_broadside=0;
        if(side) rotated.antenna_inputs.rx_loss_tenths=200;else rotated.antenna_inputs.tx_loss_tenths=0;
        assert(hf_pilot_check(w,buffer,asset->bytes,&rotated,side!=0,&out,NULL,NULL)==HF_PILOT_PASSED);
        for(unsigned i=0;i<3;i++) {
            unsigned index=side?270:90;
            assert(fabs(out.gross[i]-(side?hf_azimuth_pec[i][index]:hf_azimuth_soil[i][index])/100.0)<1e-12);
            assert(fabs(out.net[i]-(out.gross[i]-(side?20:0)))<1e-12);comparisons++;
        }
        out=before;
        for(unsigned stop=1;stop<=500;stop+=37) {
            steps=0;stop_at=stop;
            assert(hf_pilot_check(w,buffer,asset->bytes,&r,side!=0,&out,checkpoint,NULL)==HF_PILOT_INTERRUPTED);
            assert(!memcmp(&out,&before,sizeof(out)));
        }
        buffer[0]^=1;
        assert(hf_pilot_check(w,buffer,asset->bytes,&r,side!=0,&out,NULL,NULL)==HF_PILOT_CORRUPT);
        assert(!memcmp(&out,&before,sizeof(out)));buffer[0]^=1;
        assert(hf_pilot_check(w,buffer,asset->bytes-1,&r,side!=0,&out,NULL,NULL)==HF_PILOT_INVALID);
        assert(!memcmp(&out,&before,sizeof(out)));
        assert(hf_pilot_check(w,buffer,asset->bytes,&r,side!=0,&out,NULL,NULL)==HF_PILOT_PASSED);
        free(buffer);
    }
    free(w);
    printf("Pilot snapshot: both pinned ground assets, %u gains/losses, bearings, hash/size rejection, cancellation and restart passed.\n",comparisons);
}
