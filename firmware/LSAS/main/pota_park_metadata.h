#pragma once
#include "pota_history.h"
bool ph_metadata_get(const char *directory, const char *reference,
                     ph_park_t *park, int64_t *retrieved);
bool ph_metadata_store(const char *directory, const char *reference,
                       const char *json, int64_t now);
#ifdef ESP_PLATFORM
#include "esp_err.h"
/* Worker-only. Owns gate/SD leases independently; selected park only, cached 30
 * days. */
esp_err_t pota_metadata_refresh(const char *reference);
void pota_metadata_schedule(const char *station);
unsigned pota_metadata_revision(void);
#endif
