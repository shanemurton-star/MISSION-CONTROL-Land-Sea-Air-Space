#include "reach_summary.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void){
 static signal_reach_snapshot_t snapshot={.schema_version=1,.fetched_at_utc=100,.receiver_count=3,.total_reports=7,.receiver_limit_reached=true,.callsign="K1ABC"};
 reach_summary_t summary;
 snapshot.spots[0].distance_miles=NAN;snapshot.spots[0].band_index=3;snapshot.spots[1].distance_miles=-1;snapshot.spots[1].band_index=3;snapshot.spots[2].distance_miles=200;snapshot.spots[2].band_index=10;
 reach_summary_build(&summary,&snapshot);assert(summary.has_snapshot&&summary.reports==7&&summary.receivers==3&&summary.bands[3]==2&&summary.bands[10]==1&&summary.limited&&summary.distance_valid&&summary.farthest_miles==200);
 snapshot.spots[2].distance_miles=INFINITY;reach_summary_build(&summary,&snapshot);assert(!summary.distance_valid);
 snapshot.receiver_count=0;reach_summary_build(&summary,&snapshot);assert(summary.has_snapshot&&!summary.distance_valid&&summary.receivers==0);
 strcpy(snapshot.callsign,"K2ABC");snapshot.fetched_at_utc=1;reach_summary_build(&summary,&snapshot);assert(!strcmp(summary.callsign,"K2ABC")&&summary.fetched_at_utc==1);
 snapshot.receiver_count=SIGNAL_REACH_MAX+1;reach_summary_build(&summary,&snapshot);assert(!summary.has_snapshot);
 snapshot.receiver_count=0;snapshot.callsign[0]=0;reach_summary_build(&summary,&snapshot);assert(!summary.has_snapshot&&!summary.callsign[0]);
 reach_summary_build(&summary,NULL);assert(!summary.has_snapshot);puts("Reach summary PASS: bounded current/cached publication model, empty/identity clearing, bands/cap and valid-only maximum distance; no history collector.");
}
