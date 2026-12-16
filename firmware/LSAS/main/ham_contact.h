#pragma once
#include "logbook_types.h"
typedef struct {
    char call[20],country[48],state[16],grid[9],band[10],mode[16];
} ham_contact_query_t;
typedef struct {
    uint32_t date,time;
    char band[10],mode[16],rst_sent[8],rst_received[8];
    bool confirmed;
} ham_contact_qso_t;
#define HAM_CONTACT_RECENT_MAX 5U
typedef struct {
    ham_contact_query_t query;
    bool busy,valid,failed;
    uint32_t generation,qsos,confirmed,latest_date,latest_time;
    bool country_worked,state_worked,grid_worked,band_worked,mode_worked;
    unsigned recent_count;
    ham_contact_qso_t recent[HAM_CONTACT_RECENT_MAX];
} ham_contact_result_t;
/* Pure exact-call aggregation. QRZ upload is not a confirmation. */
void ham_contact_collect(ham_contact_result_t *out,const logbook_qso_t *qso);
bool ham_contact_query_equal(const ham_contact_query_t *a,const ham_contact_query_t *b);
bool ham_contact_history_key_equal(const ham_contact_query_t *a,uint32_t generation_a,
    const ham_contact_query_t *b,uint32_t generation_b);
bool ham_contact_grid_valid(const char *grid);
/* -1 unknown/incomplete index, 0 not logged, 1 worked (four-character grid). */
int ham_contact_grid_status(const logbook_stats_t *stats,const char *grid);
