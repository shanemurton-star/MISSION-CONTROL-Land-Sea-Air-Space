#include "hf_request_bridge.h"
#include "Common.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
int main(void)
{
    voacap_settings_t s;voacap_settings_defaults(&s);strcpy(s.grid,"JO00aa");
    hf_request_t r;assert(hf_request_prepare(&s,"EN82fs",0,0,1790812800,3,12,&r)==HF_REQUEST_OK);
    hf_model_settings_defaults(&r.environment);r.environment.configured=1;r.environment.ssn=80;
    hf_antenna_settings_defaults(&r.antenna_inputs);r.antenna_inputs.configured=1;
    r.antenna_inputs.tx_ground=1;r.antenna_inputs.rx_ground=2;
    assert(hf_cell_validate(&r)==HF_CELL_READY && hf_cell_inputs_equal(&r,&r));
    struct PathData *path=calloc(1,sizeof(*path)),*previous=calloc(1,sizeof(*path));assert(path && previous);
    path->hf_ionosphere=(void *)0x1234;path->hf_workspace=(void *)0x5678;
    for(unsigned month=1;month<=12;month++) for(unsigned hour=0;hour<24;hour++)
        for(unsigned mode=0;mode<2;mode++) for(unsigned noise=0;noise<4;noise++) {
            r.month=month;r.hour=hour;r.settings.mode=mode;r.environment.noise=noise;
            assert(hf_request_bind_path(&r,path));
            assert(path->month==(int)month-1 && path->hour==(int)hour && path->year==2026);
            assert(path->SSN==80 && path->frequency==14.1 && path->txpower==-10);
            assert(path->BW==(mode?500:3000) && path->Modulation==ANALOG);
            assert(fabs(path->SNRr-((mode?19:38)-10*log10(mode?500:3000)))<1e-12);
            assert(path->noiseP.ManMadeNoise==noise && path->SNRXXp==90);
            assert(path->L_tx.lat==r.tx_latitude*D2R && path->L_rx.lng==r.rx_longitude*D2R);
            assert(path->hf_ionosphere==(void *)0x1234 && path->hf_workspace==(void *)0x5678);
            assert(!path->F0 && !path->T0 && !path->TW && !path->FW && !path->A && !path->SIRr);
        }
    hf_request_t copy=r;*previous=*path;
#define REJECT(change,reason) do { copy=r;change;assert(hf_cell_validate(&copy)==reason);assert(!hf_request_bind_path(&copy,path));assert(!memcmp(path,previous,sizeof(*path)));assert(!hf_cell_inputs_equal(&r,&copy)); } while(0)
    REJECT(copy.environment.ssn=0,HF_CELL_ENVIRONMENT);
    REJECT(copy.environment.configured=0,HF_CELL_ENVIRONMENT);
    REJECT(copy.environment.noise=4,HF_CELL_ENVIRONMENT);
    REJECT(copy.settings.mode=2,HF_CELL_MODE);
    REJECT(copy.antenna_inputs.configured=0,HF_CELL_ANTENNA);
    REJECT(copy.settings.tx_height_m=11,HF_CELL_ANTENNA);
    REJECT(copy.settings.rx_antenna=1,HF_CELL_ANTENNA);
    REJECT(copy.frequency_mhz=14.2,HF_CELL_INPUT);
    REJECT(copy.month=0,HF_CELL_INPUT);
    REJECT(copy.hour=24,HF_CELL_INPUT);
    REJECT(copy.tx_power_dbkw=NAN,HF_CELL_INPUT);
    REJECT(copy.tx_power_dbkw=0,HF_CELL_INPUT);
    REJECT(copy.rx_latitude=91,HF_CELL_INPUT);
    REJECT(copy.rx_latitude=copy.tx_latitude;copy.rx_longitude=copy.tx_longitude,HF_CELL_INPUT);
#define DIFFERENT(change) do { copy=r;change;assert(hf_cell_validate(&copy)==HF_CELL_READY && !hf_cell_inputs_equal(&r,&copy)); } while(0)
    DIFFERENT(copy.environment.ssn=81);DIFFERENT(copy.environment.noise=1);
    DIFFERENT(copy.settings.path=1);DIFFERENT(copy.settings.mode=0);
    DIFFERENT(copy.settings.watts=1000;copy.tx_power_dbkw=0);
    DIFFERENT(copy.antenna_inputs.tx_broadside=1);DIFFERENT(copy.antenna_inputs.rx_broadside=1);
    DIFFERENT(copy.antenna_inputs.tx_ground=2);DIFFERENT(copy.antenna_inputs.rx_ground=1);
    DIFFERENT(copy.antenna_inputs.tx_loss_tenths=1);DIFFERENT(copy.antenna_inputs.rx_loss_tenths=1);
    DIFFERENT(copy.tx_latitude+=.01);DIFFERENT(copy.tx_longitude+=.01);
    DIFFERENT(copy.rx_latitude+=.01);DIFFERENT(copy.rx_longitude+=.01);
    DIFFERENT(copy.year++);DIFFERENT(copy.month=1);DIFFERENT(copy.hour=0);
    DIFFERENT(copy.station_grid_used=false);DIFFERENT(strcpy(copy.settings.destination,"New label"));
    /* Distinct snapshots with identical semantic fields match. */
    copy=r;assert(hf_cell_inputs_equal(&r,&copy));
    assert(!hf_request_bind_path(NULL,path) && !hf_request_bind_path(&r,NULL));
    free(path);free(previous);puts("Saved cell plan: 2304 mappings, preserved owners, atomic rejection and semantic invalidation passed.");
}
