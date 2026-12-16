#include "satellite_pass_view.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void)
{
    satellite_overview_t out=satellite_overview_collect(NULL,100);
    assert(out.overhead==0&&out.active_index==-1&&out.next_index==-1);
    satellite_snapshot_t s={0};
    s.satellites[0]=(satellite_record_t){.above_horizon=true,.elevation=12,.azimuth=80,.valid=false};
    s.satellites[1]=(satellite_record_t){.above_horizon=true,.elevation=35,.azimuth=180,.valid=false};
    s.satellites[2]=(satellite_record_t){.valid=true,.aos_utc=150};
    s.satellites[3]=(satellite_record_t){.valid=true,.aos_utc=120};
    s.satellites[4]=(satellite_record_t){.valid=true,.aos_utc=99};
    s.satellites[5]=(satellite_record_t){.above_horizon=true,.elevation=NAN,.azimuth=30};
    out=satellite_overview_collect(&s,100);
    assert(out.overhead==2&&out.active_index==1&&out.next_index==3);
    out=satellite_overview_collect(&s,200);
    assert(out.overhead==2&&out.next_index==-1);
    puts("Satellite overview PASS: active without prediction, highest elevation, nearest future, stale/invalid exclusion");
}
