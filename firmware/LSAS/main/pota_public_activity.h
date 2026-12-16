#pragma once
#include "pota_history.h"
/* Public profile is a bounded recent-activity source, not a full lifetime
 * export. */
bool ph_public_activity_parse(const char *directory, const ph_query_t *q,
                              const char *json, ph_view_t *v);
#ifdef ESP_PLATFORM
void pota_public_activity_load(const ph_query_t *q, bool refresh, ph_view_t *v);
#endif
