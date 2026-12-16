#include "aprs_overview.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static aprs_result_t source;
int main(void)
{
    aprs_overview_t out;
    assert(!aprs_overview_collect(NULL,&out));assert(!aprs_overview_collect(&source,NULL));
    assert(aprs_overview_collect(&source,&out));assert(!out.last_call[0]&&!out.tracked&&!out.connected);
    source.connected=true;source.status=APRS_CURRENT;source.snapshot.tracked_total=110;source.snapshot.mobile_count=27;source.snapshot.station_count=3;
    const char *calls[]={"N1OLD","N2NEW","N3MID"};const int64_t heard[]={10,30,20};
    for(unsigned i=0;i<3;i++){strcpy(source.snapshot.stations[i].observation.callsign,calls[i]);source.snapshot.stations[i].observation.heard_at_utc=heard[i];}
    assert(aprs_overview_collect(&source,&out));assert(out.connected&&out.status==APRS_CURRENT&&out.tracked==110&&out.mobile==27&&!strcmp(out.last_call,"N2NEW"));
    source.connected=false;source.status=APRS_CACHED;
    assert(aprs_overview_collect(&source,&out));assert(!out.connected&&out.status==APRS_CACHED&&!strcmp(out.last_call,"N2NEW"));
    source.snapshot.station_count=255;memset(source.snapshot.stations[63].observation.callsign,'X',APRS_CALLSIGN_LENGTH);source.snapshot.stations[63].observation.heard_at_utc=40;
    assert(aprs_overview_collect(&source,&out));assert(strlen(out.last_call)==APRS_CALLSIGN_LENGTH-1);
    puts("APRS overview PASS: empty/live/saved, newest-by-time, returned-vs-total counts, bounds and termination");
}
