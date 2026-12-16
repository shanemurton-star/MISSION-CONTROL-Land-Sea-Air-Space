#include "ham_contact.h"
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdio.h>
static bool same(const char *a,const char *b)
{ return a[0] && b[0] && !strcasecmp(a,b); }
static bool grid4(const char *a,const char *b)
{
    for(unsigned i=0;i<4;i++) if(!a[i] || !b[i] || toupper((unsigned char)a[i])!=toupper((unsigned char)b[i])) return false;
    return toupper((unsigned char)a[0])>='A' && toupper((unsigned char)a[0])<='R' &&
        toupper((unsigned char)a[1])>='A' && toupper((unsigned char)a[1])<='R' && isdigit((unsigned char)a[2]) && isdigit((unsigned char)a[3]);
}
bool ham_contact_query_equal(const ham_contact_query_t *a,const ham_contact_query_t *b)
{ return !strcmp(a->call,b->call) && !strcmp(a->country,b->country) && !strcmp(a->state,b->state) && !strcmp(a->grid,b->grid) && !strcmp(a->band,b->band) && !strcmp(a->mode,b->mode); }
bool ham_contact_history_key_equal(const ham_contact_query_t *a,uint32_t generation_a,
    const ham_contact_query_t *b,uint32_t generation_b)
{ return a && b && generation_a==generation_b && !strcasecmp(a->call,b->call); }
bool ham_contact_grid_valid(const char *grid)
{ return grid && grid4(grid,grid); }
int ham_contact_grid_status(const logbook_stats_t *stats,const char *grid)
{
    if(!stats || stats->schema_version!=LOGBOOK_STATS_SCHEMA || !ham_contact_grid_valid(grid)) return -1;
    for(unsigned i=0;i<stats->grid_count && i<LOGBOOK_GRID_BUCKETS;i++) if(grid4(grid,stats->grids[i].name)) return 1;
    return stats->unique_grids>stats->grid_count || stats->grid_count>LOGBOOK_GRID_BUCKETS?-1:0;
}
void ham_contact_collect(ham_contact_result_t *out,const logbook_qso_t *q)
{
    const ham_contact_query_t *r=&out->query;
    bool country=same(r->country,q->country);
    out->country_worked|=country;
    /* State is scoped to country; never compare arbitrary regional abbreviations. */
    out->state_worked|=country && same(r->state,q->state);
    out->grid_worked|=grid4(r->grid,q->grid);
    if(!same(r->call,q->call)) return;
    out->qsos++;
    unsigned place=0;
    while(place<out->recent_count && (out->recent[place].date>q->qso_date ||
        (out->recent[place].date==q->qso_date && out->recent[place].time>=q->time_on))) place++;
    if(place<HAM_CONTACT_RECENT_MAX) {
        unsigned count=out->recent_count<HAM_CONTACT_RECENT_MAX?out->recent_count+1:HAM_CONTACT_RECENT_MAX;
        for(unsigned i=count-1;i>place;i--) out->recent[i]=out->recent[i-1];
        ham_contact_qso_t *entry=&out->recent[place];memset(entry,0,sizeof(*entry));
        entry->date=q->qso_date;entry->time=q->time_on;
        snprintf(entry->band,sizeof(entry->band),"%s",q->band);
        snprintf(entry->mode,sizeof(entry->mode),"%s",q->submode[0]?q->submode:q->mode);
        snprintf(entry->rst_sent,sizeof(entry->rst_sent),"%s",q->rst_sent);
        snprintf(entry->rst_received,sizeof(entry->rst_received),"%s",q->rst_received);
        entry->confirmed=q->lotw_received=='Y' || q->eqsl_received=='Y';out->recent_count=count;
    }
    if(q->lotw_received=='Y' || q->eqsl_received=='Y') out->confirmed++;
    out->band_worked|=same(r->band,q->band);
    out->mode_worked|=same(r->mode,q->submode[0]?q->submode:q->mode);
    if(q->qso_date>out->latest_date || (q->qso_date==out->latest_date && q->time_on>out->latest_time)) {
        out->latest_date=q->qso_date;out->latest_time=q->time_on;
    }
}
