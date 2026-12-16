#pragma once
#include "aircraft_history_store.h"
#include "aircraft_service.h"
typedef enum {
  AH_SOURCE_REGIONAL = 1,
  AH_SOURCE_LOOKUP = 2,
  AH_SOURCE_SCHEDULED = 3
} aircraft_history_source_t;
typedef struct {
  bool enabled, paused;
  uint16_t budget_mib;
  uint64_t used;
  uint32_t dropped;
  esp_err_t error;
  char message[96];
} aircraft_history_status_t;
typedef struct {
  char hex[8];
  uint32_t page, total, revision;
  bool loading, year_archive;
  ah_error_t error;
  ah_record_t last, rows[AH_PAGE_SIZE];
  size_t count;
} aircraft_history_result_t;
esp_err_t aircraft_history_init(void);
void aircraft_history_offer(const aircraft_target_t *target, int64_t receipt,
                            const char *provider,
                            aircraft_history_source_t source, bool favorite,
                            bool current);
esp_err_t aircraft_history_request(const char *hex, uint32_t page);
esp_err_t aircraft_history_request_year(const char *hex, uint32_t page);
esp_err_t aircraft_history_maintenance(void);
bool aircraft_history_copy(aircraft_history_result_t *result);
bool aircraft_history_status(aircraft_history_status_t *status);
esp_err_t aircraft_history_configure(bool enabled, unsigned budget_mib);

bool aircraft_history_make_record(ah_record_t *record,
                                  const aircraft_target_t *target,
                                  int64_t receipt, const char *provider,
                                  aircraft_history_source_t source,
                                  bool favorite, bool current);
