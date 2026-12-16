#pragma once
#include "pota_dx.h"
void pota_dx_request(const pd_query_t *query, bool refresh);
bool pota_dx_copy(pd_view_t *view);

bool pota_dx_retry_due(const pd_view_t *view);

void pota_dx_parks_request(const ph_query_t *, bool refresh);
bool pota_dx_parks_copy(ph_view_t *);
