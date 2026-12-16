#pragma once
#include "ham_contact.h"
#include "radio_spots_service.h"
#define HAM_OPPORTUNITY_MAX 8U
#define HAM_OPPORTUNITY_TTL 900LL
typedef struct {
    char call[20],grid[5],band[8],mode[12];
    int64_t reported_at;
    bool dismissed;
} ham_opportunity_t;
typedef struct { unsigned count; ham_opportunity_t entries[HAM_OPPORTUNITY_MAX]; } ham_opportunities_t;
void ham_opportunities_update(ham_opportunities_t *inbox,const radio_spots_result_t *spots,
    const logbook_stats_t *stats,int64_t now,bool enabled);
unsigned ham_opportunities_visible(const ham_opportunities_t *inbox);
