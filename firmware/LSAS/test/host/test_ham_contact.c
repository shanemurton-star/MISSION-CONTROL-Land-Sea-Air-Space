#include "ham_contact.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    ham_contact_result_t r={.query={.call="K1ABC",.country="United States",.state="MA",.grid="FN42ab",.band="20m",.mode="FT8"}};
    logbook_qso_t q={.qso_date=20261012,.time_on=123000,.qrz_upload='Y'};
    strcpy(q.call,"K1ABCD");strcpy(q.country,"United States");strcpy(q.state,"MA");strcpy(q.grid,"FN42xy");strcpy(q.band,"20m");strcpy(q.mode,"MFSK");strcpy(q.submode,"FT8");
    ham_contact_collect(&r,&q);assert(!r.qsos && !r.confirmed && r.grid_worked && r.country_worked && r.state_worked && !r.band_worked && !r.mode_worked);
    strcpy(q.call,"k1abc");ham_contact_collect(&r,&q);assert(r.qsos==1 && !r.confirmed && r.band_worked && r.mode_worked && r.latest_time==123000);
    q.lotw_received=q.eqsl_received='Y';q.time_on=120000;ham_contact_collect(&r,&q);assert(r.qsos==2 && r.confirmed==1 && r.latest_time==123000);
    q.qso_date=20261013;q.time_on=100000;ham_contact_collect(&r,&q);assert(r.latest_date==20261013 && r.latest_time==100000);
    ham_contact_result_t unknown={0};ham_contact_collect(&unknown,&q);assert(!unknown.qsos && !unknown.country_worked && !unknown.state_worked && !unknown.grid_worked);
    strcpy(unknown.query.country,"Canada");strcpy(unknown.query.state,"MA");ham_contact_collect(&unknown,&q);assert(!unknown.state_worked);
    strcpy(unknown.query.grid,"FNxx");strcpy(q.grid,"FNxx");ham_contact_collect(&unknown,&q);assert(!unknown.grid_worked);
    assert(ham_contact_query_equal(&r.query,&r.query));ham_contact_query_t changed=r.query;strcpy(changed.grid,"FN43ab");assert(!ham_contact_query_equal(&r.query,&changed));
    strcpy(changed.band,"40m");strcpy(changed.mode,"SSB");strcpy(changed.country,"Canada");
    assert(ham_contact_history_key_equal(&r.query,4,&changed,4));
    assert(!ham_contact_history_key_equal(&r.query,4,&changed,5));
    strcpy(changed.call,"K2ABC");assert(!ham_contact_history_key_equal(&r.query,4,&changed,4));
    assert(!ham_contact_history_key_equal(NULL,4,&changed,4));
    static logbook_stats_t stats={.schema_version=LOGBOOK_STATS_SCHEMA,.unique_grids=1,.grid_count=1};strcpy(stats.grids[0].name,"FN42");
    assert(ham_contact_grid_status(&stats,"fn42ab")==1 && ham_contact_grid_status(&stats,"FN43ab")==0);
    stats.unique_grids=300;assert(ham_contact_grid_status(&stats,"FN43ab")==-1);
    assert(ham_contact_grid_status(NULL,"FN42")==-1 && ham_contact_grid_status(&stats,"FNxx")==-1);
    assert(ham_contact_grid_valid("fn42ab") && !ham_contact_grid_valid("FNxx") && !ham_contact_grid_valid("") && !ham_contact_grid_valid(NULL));
    ham_contact_result_t recent={.query={.call="K1ABC"}};
    strcpy(q.call,"K1ABC");strcpy(q.rst_sent,"-12");strcpy(q.rst_received,"-08");
    for(unsigned i=0;i<12;i++) { q.qso_date=20261001+i;q.time_on=120000;ham_contact_collect(&recent,&q); }
    assert(recent.qsos==12 && recent.recent_count==HAM_CONTACT_RECENT_MAX);
    for(unsigned i=0;i<HAM_CONTACT_RECENT_MAX;i++) assert(recent.recent[i].date==20261012-i);
    assert(!strcmp(recent.recent[0].mode,"FT8") && !strcmp(recent.recent[0].rst_sent,"-12") && recent.recent[0].confirmed);
    q.qso_date=20261012;q.time_on=130000;ham_contact_collect(&recent,&q);assert(recent.recent[0].time==130000 && recent.recent[1].time==120000);
    strcpy(q.call,"K1ABCD");q.qso_date=20261020;ham_contact_collect(&recent,&q);assert(recent.qsos==13 && recent.recent[0].date==20261012);
    puts("Contact intelligence PASS: exact calls, grid4, state/country scope, submodes, confirmation semantics, dates, unknowns and query identity");
}
