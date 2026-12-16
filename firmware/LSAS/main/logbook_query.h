#pragma once
#include "logbook_types.h"

/* Bounded keyset collector: RAM use does not depend on page depth. */
typedef struct {
    uint32_t eligible;
    uint32_t excluded;
} logbook_page_scan_t;

void logbook_query_collect(const logbook_query_t *query, logbook_search_result_t *result,
                           logbook_page_scan_t *scan, const logbook_qso_t *qso);
void logbook_query_finish(const logbook_query_t *query, logbook_search_result_t *result,
                          const logbook_page_scan_t *scan);
