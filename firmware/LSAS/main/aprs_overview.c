#include "aprs_overview.h"
#include <string.h>

bool aprs_overview_collect(const aprs_result_t *source,aprs_overview_t *out)
{
    if(!source||!out)return false;
    *out=(aprs_overview_t){.status=source->status,.connected=source->connected,
        .tracked=source->snapshot.tracked_total,.mobile=source->snapshot.mobile_count};
    int64_t newest=0;
    for(unsigned i=0;i<source->snapshot.station_count&&i<APRS_SNAPSHOT_MAX;i++) {
        const aprs_observation_t *s=&source->snapshot.stations[i].observation;
        if(s->heard_at_utc>newest){newest=s->heard_at_utc;memcpy(out->last_call,s->callsign,sizeof(out->last_call)-1);out->last_call[sizeof(out->last_call)-1]=0;}
    }
    return true;
}
