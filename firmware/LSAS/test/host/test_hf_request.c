#include "hf_request.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    voacap_settings_t settings; voacap_settings_defaults(&settings);
    strcpy(settings.grid, "JO00aa"); strcpy(settings.destination, "Test destination");
    settings.mode=2; settings.path=1; settings.tx_antenna=2; settings.rx_antenna=1;
    hf_request_t request;
    /* UTC 2026-10-01 00:00:00; timezone must not affect the model month. */
    time_t date=1790812800;
    assert(hf_request_prepare(&settings,"EN82fs",NAN,NAN,date,3,23,&request)==HF_REQUEST_OK);
    assert(request.station_grid_used && request.year==2026 && request.month==10 && request.hour==23);
    assert(fabs(request.tx_latitude-42.7708333333333)<1e-10);
    assert(fabs(request.tx_longitude+83.5416666666667)<1e-10);
    assert(fabs(request.rx_latitude-50.0208333333333)<1e-10);
    assert(fabs(request.rx_longitude-0.0416666666667)<1e-10);
    assert(request.frequency_mhz==14.1 && request.tx_power_dbkw==-10);
    assert(!memcmp(&request.settings,&settings,sizeof(settings)));
    const double frequencies[]={3.6,7.1,10.12,14.1,18.1,21.1,24.93,28.1};
    for(unsigned band=0;band<8;band++) {
        double frequency=-1;
        assert(hf_request_frequency(band,&frequency) && frequency==frequencies[band]);
    }
    double unchanged_frequency=99;
    assert(!hf_request_frequency(8,&unchanged_frequency) && unchanged_frequency==99);
    assert(!hf_request_frequency(0,NULL));
    for(unsigned band=0;band<8;band++) for(unsigned hour=0;hour<24;hour++) {
        assert(hf_request_prepare(&settings,"EN82",0,0,date,band,hour,&request)==HF_REQUEST_OK);
        assert(request.tx_latitude==42.5 && request.tx_longitude==-83);
        assert(request.band==band && request.hour==hour);
        assert(request.frequency_mhz==frequencies[band]);
    }
    assert(hf_request_prepare(&settings,"en82FS",0,0,date,0,0,&request)==HF_REQUEST_OK);
    assert(fabs(request.tx_latitude-42.7708333333333)<1e-10);
    assert(hf_request_prepare(&settings,"AA00aa",0,0,date,0,0,&request)==HF_REQUEST_OK);
    assert(request.tx_latitude< -89 && request.tx_longitude< -179);
    assert(hf_request_prepare(&settings,"RR99xx",0,0,date,0,0,&request)==HF_REQUEST_OK);
    assert(request.tx_latitude<90 && request.tx_latitude>89 && request.tx_longitude<180);
    settings.watts=1000;
    assert(hf_request_prepare(&settings,"",42.79,-83.63,date,0,0,&request)==HF_REQUEST_OK);
    assert(!request.station_grid_used && request.tx_power_dbkw==0 && request.tx_latitude==42.79);
    settings.watts=1;
    assert(hf_request_prepare(&settings,NULL,42.79,-83.63,date,0,0,&request)==HF_REQUEST_OK);
    assert(request.tx_power_dbkw==-30);
    hf_request_t previous=request;
#define FAIL(call, status) do { assert((call)==(status)); assert(!memcmp(&request,&previous,sizeof(request))); } while(0)
    FAIL(hf_request_prepare(&settings,"BAD",42.79,-83.63,date,0,0,&request),HF_REQUEST_STATION);
    FAIL(hf_request_prepare(&settings,"EN82zzz",0,0,date,0,0,&request),HF_REQUEST_STATION);
    FAIL(hf_request_prepare(&settings,"",NAN,0,date,0,0,&request),HF_REQUEST_STATION);
    FAIL(hf_request_prepare(&settings,"",91,0,date,0,0,&request),HF_REQUEST_STATION);
    FAIL(hf_request_prepare(&settings,"",0,181,date,0,0,&request),HF_REQUEST_STATION);
    FAIL(hf_request_prepare(&settings,"EN82",0,0,0,0,0,&request),HF_REQUEST_CLOCK);
    FAIL(hf_request_prepare(&settings,"EN82",0,0,date,8,0,&request),HF_REQUEST_CELL);
    FAIL(hf_request_prepare(&settings,"EN82",0,0,date,0,24,&request),HF_REQUEST_CELL);
    FAIL(hf_request_prepare(&settings,"JO00aa",0,0,date,0,0,&request),HF_REQUEST_SAME_LOCATION);
    settings.mode=6;
    FAIL(hf_request_prepare(&settings,"EN82",0,0,date,0,0,&request),HF_REQUEST_SETTINGS);
    settings.mode=0; settings.watts=0;
    FAIL(hf_request_prepare(&settings,"EN82",0,0,date,0,0,&request),HF_REQUEST_SETTINGS);
    settings.watts=1501;
    FAIL(hf_request_prepare(&settings,"EN82",0,0,date,0,0,&request),HF_REQUEST_SETTINGS);
    settings.watts=100;
    settings.grid[0]=0;
    FAIL(hf_request_prepare(&settings,"EN82",0,0,date,0,0,&request),HF_REQUEST_SETTINGS);
    memset(settings.grid,'A',sizeof(settings.grid));
    FAIL(hf_request_prepare(&settings,"EN82",0,0,date,0,0,&request),HF_REQUEST_SETTINGS);
    assert(hf_request_prepare(NULL,"EN82",0,0,date,0,0,&request)==HF_REQUEST_SETTINGS);
    assert(hf_request_prepare(&settings,"EN82",0,0,date,0,0,NULL)==HF_REQUEST_SETTINGS);
    hf_model_settings_t environment; hf_model_settings_defaults(&environment);
    assert(hf_model_settings_valid(&environment) && !environment.configured);
    previous=request;
    assert(!hf_request_set_environment(&request,&environment));
    assert(!memcmp(&request,&previous,sizeof(request)));
    uint16_t ssn=99;
    const char *bad_ssn[]={"", "161", "-1", "+1", "1.0", "0000", " 80", "80 "};
    for(unsigned i=0;i<sizeof(bad_ssn)/sizeof(bad_ssn[0]);i++) {
        assert(!hf_model_ssn_parse(bad_ssn[i],&ssn) && ssn==99);
    }
    assert(!hf_model_ssn_parse(NULL,&ssn));
    assert(hf_model_ssn_parse("0",&ssn) && ssn==0);
    assert(hf_model_ssn_parse("160",&ssn) && ssn==160);
    environment.ssn=ssn; environment.configured=1;
    for(unsigned noise=0;noise<4;noise++) {
        environment.noise=noise;
        assert(hf_request_set_environment(&request,&environment));
        assert(request.environment.ssn==160 && request.environment.noise==noise);
    }
    previous=request;
    environment.noise=4;
    assert(!hf_request_set_environment(&request,&environment));
    assert(!memcmp(&request,&previous,sizeof(request)));
    environment.noise=1; environment.version=2;
    assert(!hf_model_settings_valid(&environment));
    environment.version=1; environment.configured=2;
    assert(!hf_model_settings_valid(&environment));
    environment.configured=1; environment.ssn=161;
    assert(!hf_model_settings_valid(&environment));
    assert(!hf_request_set_environment(NULL,&environment));
    assert(!hf_request_set_environment(&request,NULL));
    hf_antenna_settings_t antenna;hf_antenna_settings_defaults(&antenna);
    previous=request;assert(!hf_request_set_antenna_inputs(&request,&antenna));
    assert(!memcmp(&request,&previous,sizeof(request)));
    antenna.configured=1;antenna.tx_ground=1;antenna.rx_ground=2;
    antenna.tx_broadside=90;antenna.rx_broadside=270;antenna.tx_loss_tenths=15;
    assert(hf_request_set_antenna_inputs(&request,&antenna));
    assert(!memcmp(&request.antenna_inputs,&antenna,sizeof(antenna)));
    previous=request;antenna.rx_broadside=360;
    assert(!hf_request_set_antenna_inputs(&request,&antenna));
    assert(!memcmp(&request,&previous,sizeof(request)));
    assert(!hf_request_set_antenna_inputs(NULL,&antenna));
    assert(!hf_request_set_antenna_inputs(&request,NULL));
    puts("HF request: 192 cells, UTC/grids/power, explicit environment/antenna inputs and atomic failure passed.");
}
