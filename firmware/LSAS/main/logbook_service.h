#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "logbook_types.h"
#include "ham_contact.h"
/* Independent async exact-call history. Bounded PSRAM ordinal index and recent
 * result cache; never consumes browser state or changes the SD file format. */
esp_err_t logbook_service_request_contact(const ham_contact_query_t *query);
bool logbook_service_copy_contact(ham_contact_result_t *result);

typedef enum {
    LOGBOOK_IDLE, LOGBOOK_LOADING, LOGBOOK_READY,
    LOGBOOK_IMPORTING, LOGBOOK_NO_SD, LOGBOOK_ERROR,
} logbook_status_t;

typedef struct {
    logbook_status_t status;
    esp_err_t last_error;
    esp_err_t last_import_error;
    uint32_t revision;
    uint32_t imported;
    uint32_t duplicates;
    uint32_t last_import_parsed;
    uint32_t last_imported;
    uint32_t last_duplicates;
    uint32_t last_rejected;
    bool import_checked;
    char message[80];
} logbook_state_t;

esp_err_t logbook_service_init(void);
esp_err_t logbook_service_start(void);
/* Load local history without triggering ADIF import or QRZ sync. */
esp_err_t logbook_service_start_history(void);
esp_err_t logbook_service_request_import(void);
bool logbook_service_copy_state(logbook_state_t *state);
bool logbook_service_copy_stats(logbook_stats_t *stats);
bool logbook_service_peek_stats(uint32_t *generation);
esp_err_t logbook_service_request_search(const char *callsign);
esp_err_t logbook_service_request_query(const logbook_query_t *query);
bool logbook_service_copy_search(logbook_search_result_t *result);
esp_err_t logbook_service_add_qso(logbook_qso_t *qso, bool *duplicate);
esp_err_t logbook_service_refresh_stats(void);
bool logbook_service_has_worked_callsign(const char *callsign);
bool logbook_service_has_worked_dxcc(int16_t dxcc);
bool logbook_service_has_worked_band(const char *callsign, const char *band);
bool logbook_service_has_worked_mode(const char *callsign, const char *mode);
bool logbook_service_has_worked_grid(const char *grid);
