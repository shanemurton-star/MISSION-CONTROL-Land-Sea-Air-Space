#include "satellite_pass_view.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    satellite_snapshot_t snapshot = {0}; uint8_t order[SATELLITE_COUNT];
    const uint32_t now = 1000;
    snapshot.satellites[0] = (satellite_record_t){.valid=true, .aos_utc=1300};
    snapshot.satellites[1] = (satellite_record_t){.valid=true, .aos_utc=1100};
    snapshot.satellites[5] = (satellite_record_t){.valid=true, .above_horizon=true,
        .elevation=17, .azimuth=210, .aos_utc=900, .los_utc=1400};
    strcpy(snapshot.satellites[5].name, "AO-7");
    assert(satellite_pass_order(&snapshot, now, order)==3);
    assert(order[0]==5 && order[1]==1 && order[2]==0);
    /* A predictor may return the following orbit while the current one is up. */
    snapshot.satellites[5].aos_utc=5000;
    assert(satellite_pass_order(&snapshot,now,order)==3 && order[0]==5);
    snapshot.satellites[5].valid=false;
    assert(satellite_pass_order(&snapshot,now,order)==3 && order[0]==5);
    /* Even a pass below the upcoming 5-degree peak threshold is visible now. */
    snapshot.satellites[5].elevation=0;
    assert(satellite_pass_in_progress(&snapshot.satellites[5]));
    snapshot.satellites[2]=(satellite_record_t){.above_horizon=true, .elevation=40, .azimuth=90};
    snapshot.satellites[3]=snapshot.satellites[2];
    assert(satellite_pass_order(&snapshot,now,order)==5);
    assert(order[0]==2 && order[1]==3 && order[2]==5);
    snapshot.satellites[5].above_horizon=false;
    snapshot.satellites[0].aos_utc=900;
    assert(satellite_pass_order(&snapshot,now,order)==3 && order[2]==1);
    snapshot.satellites[2].elevation=NAN;
    snapshot.satellites[3].azimuth=NAN;
    assert(satellite_pass_order(&snapshot,now,order)==1 && order[0]==1);
    snapshot.satellites[1].aos_utc=now;
    assert(satellite_pass_order(&snapshot,now,order)==0);
    assert(!satellite_pass_in_progress(NULL));
    assert(satellite_pass_order(NULL,now,order)==0 && satellite_pass_order(&snapshot,now,NULL)==0);
    /* Full roster remains bounded; tie order is deterministic. */
    for(unsigned i=0;i<SATELLITE_COUNT;i++) snapshot.satellites[i]=(satellite_record_t){.valid=true,.aos_utc=2000};
    assert(satellite_pass_order(&snapshot,now,order)==SATELLITE_COUNT);
    for(unsigned i=0;i<SATELLITE_COUNT;i++) assert(order[i]==i);
    puts("Satellite pass view: active AO-7 first, prediction-independent visibility, horizon transition, finite positions, ordering and bounds passed.");
}
