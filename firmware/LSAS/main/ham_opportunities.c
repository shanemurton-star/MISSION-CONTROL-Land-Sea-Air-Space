#include "ham_opportunities.h"
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <ctype.h>
void ham_opportunities_update(ham_opportunities_t *inbox,const radio_spots_result_t *spots,
    const logbook_stats_t *stats,int64_t now,bool enabled)
{
    if(!inbox) return;
    if(!enabled || now<=0) { memset(inbox,0,sizeof(*inbox));return; }
    unsigned kept=0;
    for(unsigned i=0;i<inbox->count && i<HAM_OPPORTUNITY_MAX;i++) {
        ham_opportunity_t e=inbox->entries[i];
        if(e.reported_at<=0 || e.reported_at>now+60 || now-e.reported_at>HAM_OPPORTUNITY_TTL ||
            (stats && ham_contact_grid_status(stats,e.grid)!=0)) continue;
        inbox->entries[kept++]=e;
    }
    inbox->count=kept;
    /* Cache may display retained observations, but never creates an alert. */
    if(!spots || spots->status!=RADIO_SPOTS_CURRENT || !spots->snapshot.schema_version ||
        spots->snapshot.fetched_at_utc<=0 || spots->snapshot.fetched_at_utc>now+60 ||
        now-spots->snapshot.fetched_at_utc>HAM_OPPORTUNITY_TTL) return;
    for(unsigned i=0;i<spots->snapshot.spot_count && i<RADIO_SPOT_MAX;i++) {
        const radio_spot_t *s=&spots->snapshot.spots[i];
        if(!s->sender[0] || !s->band[0] || !s->mode[0] || s->reported_at_utc<=0 ||
            s->reported_at_utc>now+60 || now-s->reported_at_utc>HAM_OPPORTUNITY_TTL ||
            ham_contact_grid_status(stats,s->sender_grid)!=0) continue;
        ham_opportunity_t e={.reported_at=s->reported_at_utc};
        snprintf(e.call,sizeof(e.call),"%s",s->sender);snprintf(e.grid,sizeof(e.grid),"%.4s",s->sender_grid);
        for(unsigned g=0;g<4;g++) e.grid[g]=(char)toupper((unsigned char)e.grid[g]);
        snprintf(e.band,sizeof(e.band),"%s",s->band);snprintf(e.mode,sizeof(e.mode),"%s",s->mode);
        bool duplicate=false;
        for(unsigned j=0;j<inbox->count;j++) {
            ham_opportunity_t *old=&inbox->entries[j];
            if(!strcasecmp(old->call,e.call) && !strcmp(old->grid,e.grid) &&
                !strcasecmp(old->band,e.band) && !strcasecmp(old->mode,e.mode)) {
                /* Keep dismissal until expiry, even if heard again. */
                if(!old->dismissed && e.reported_at>old->reported_at) old->reported_at=e.reported_at;
                duplicate=true;break;
            }
        }
        if(duplicate) continue;
        if(inbox->count<HAM_OPPORTUNITY_MAX) inbox->entries[inbox->count++]=e;
        else {
            unsigned oldest=0;
            for(unsigned j=1;j<HAM_OPPORTUNITY_MAX;j++) if(inbox->entries[j].reported_at<inbox->entries[oldest].reported_at) oldest=j;
            if(e.reported_at>inbox->entries[oldest].reported_at) inbox->entries[oldest]=e;
        }
    }
}
unsigned ham_opportunities_visible(const ham_opportunities_t *inbox)
{
    unsigned count=0;
    if(inbox) for(unsigned i=0;i<inbox->count && i<HAM_OPPORTUNITY_MAX;i++) if(!inbox->entries[i].dismissed) count++;
    return count;
}
