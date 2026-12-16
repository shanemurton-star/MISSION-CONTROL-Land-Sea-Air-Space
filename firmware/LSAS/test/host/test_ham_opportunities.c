#include "ham_opportunities.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    static logbook_stats_t stats={.schema_version=LOGBOOK_STATS_SCHEMA};
    radio_spots_result_t spots={.status=RADIO_SPOTS_CURRENT,.snapshot={.schema_version=1,.fetched_at_utc=1000,.spot_count=1}};
    radio_spot_t *s=&spots.snapshot.spots[0];strcpy(s->sender,"K1ABC");strcpy(s->sender_grid,"FN42ab");strcpy(s->band,"20m");strcpy(s->mode,"FT8");s->reported_at_utc=990;
    ham_opportunities_t inbox={0};ham_opportunities_update(&inbox,&spots,&stats,1000,false);assert(!inbox.count);
    ham_opportunities_update(&inbox,&spots,&stats,1000,true);assert(inbox.count==1 && ham_opportunities_visible(&inbox)==1);
    ham_opportunities_update(&inbox,&spots,&stats,1000,true);assert(inbox.count==1);
    inbox.entries[0].dismissed=true;s->reported_at_utc=1000;ham_opportunities_update(&inbox,&spots,&stats,1000,true);assert(inbox.count==1 && !ham_opportunities_visible(&inbox));
    ham_opportunities_update(&inbox,&spots,NULL,1000,true);assert(inbox.count==1 && inbox.entries[0].dismissed);
    ham_opportunities_update(&inbox,&spots,&stats,1901,true);assert(!inbox.count);
    spots.status=RADIO_SPOTS_CACHED;spots.snapshot.fetched_at_utc=s->reported_at_utc=1901;ham_opportunities_update(&inbox,&spots,&stats,1901,true);assert(!inbox.count);
    spots.status=RADIO_SPOTS_CURRENT;stats.unique_grids=300;ham_opportunities_update(&inbox,&spots,&stats,1901,true);assert(!inbox.count);
    stats.unique_grids=0;s->reported_at_utc=0;ham_opportunities_update(&inbox,&spots,&stats,1901,true);assert(!inbox.count);
    s->reported_at_utc=2000;ham_opportunities_update(&inbox,&spots,&stats,1901,true);assert(!inbox.count);
    s->reported_at_utc=1900;ham_opportunities_update(&inbox,&spots,&stats,1901,true);assert(inbox.count==1);
    stats.grid_count=stats.unique_grids=1;strcpy(stats.grids[0].name,"FN42");ham_opportunities_update(&inbox,&spots,&stats,1901,true);assert(!inbox.count);
    stats.grid_count=stats.unique_grids=0;spots.snapshot.spot_count=40;
    for(unsigned i=0;i<40;i++) { spots.snapshot.spots[i]=*s;snprintf(spots.snapshot.spots[i].sender,20,"K%uABC",i);spots.snapshot.spots[i].reported_at_utc=1860+i; }
    ham_opportunities_update(&inbox,&spots,&stats,1901,true);assert(inbox.count==8 && ham_opportunities_visible(&inbox)==8);
    for(unsigned i=0;i<8;i++) assert(inbox.entries[i].reported_at>=1892);
    ham_opportunities_update(&inbox,NULL,&stats,3000,true);assert(!inbox.count);
    puts("Opportunity alerts PASS: opt-in, dedup/dismissal, transient unknowns, expiry, cache rejection, missing/future times, worked/incomplete grids and bounded newest retention");
}
