#include "logbook_service.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "adif_service.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "logbook_stats.h"
#include "logbook_storage.h"
#include "logbook_query.h"
#include "contact_history_index.h"

static const char *TAG = "logbook_service";
static SemaphoreHandle_t lock;
static logbook_state_t state;
static logbook_stats_t *stats;
static logbook_search_result_t *search;
static bool running;
static bool search_running;
static ham_contact_result_t contact_result;
static bool contact_running;
static TaskHandle_t contact_worker_handle;
static contact_history_index_t contact_index; /* Worker-owned; bounded PSRAM entries. */
static contact_history_cache_t *contact_cache; /* Protected by lock. */

bool logbook_service_copy_contact(ham_contact_result_t *out)
{
    if(!out || !lock || xSemaphoreTake(lock,0)!=pdTRUE) return false;
    *out=contact_result;xSemaphoreGive(lock);return true;
}
static void contact_task(void *argument)
{
    ham_contact_result_t result={.query=*(ham_contact_query_t *)argument};
    xSemaphoreTake(lock,portMAX_DELAY);result.generation=stats?stats->generation:0;xSemaphoreGive(lock);
    logbook_iterator_t iterator;unsigned read=0;bool indexed=false,built=false;
    int64_t began=esp_timer_get_time();
    esp_err_t error=logbook_storage_begin_read_timed(&iterator,250);
    if(error==ESP_OK) {
        bool exact_only=!result.query.country[0]&&!result.query.state[0]&&!result.query.grid[0];
        indexed=exact_only&&contact_index.ready&&contact_index.generation==result.generation&&
            contact_index.records==iterator.record_count;
        if(!indexed && (contact_index.generation!=result.generation ||
                       contact_index.records!=iterator.record_count || !contact_index.ready)) {
            free(contact_index.entries);memset(&contact_index,0,sizeof(contact_index));
            if(iterator.record_count<=CONTACT_INDEX_MAX_RECORDS) {
                contact_index_entry_t *entries=iterator.record_count?
                    heap_caps_malloc(iterator.record_count*sizeof(*entries),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):NULL;
                if(entries || !iterator.record_count) {
                    contact_index_begin(&contact_index,entries,iterator.record_count,result.generation);built=true;
                }
            }
        }
        uint32_t first=0,end=iterator.record_count;
        if(indexed)contact_index_range(&contact_index,result.query.call,&first,&end);
        logbook_qso_t qso;
        for(uint32_t row=first;row<end;row++) {
            bool okay=indexed?logbook_storage_read_record(&iterator,contact_index.entries[row].record,&qso):
                logbook_storage_next(&iterator,&qso);
            if(!okay){iterator.failed=true;break;}
            ham_contact_collect(&result,&qso);
            if(built && !contact_index_add(&contact_index,qso.call,row))built=false;
            if(++read%64==0) {
                if(esp_timer_get_time()-began>30000000){iterator.failed=true;error=ESP_ERR_TIMEOUT;break;}
                vTaskDelay(1);
            }
        }
        result.failed=iterator.failed;result.valid=!iterator.failed;
        if(result.failed && error==ESP_OK)error=ESP_ERR_INVALID_RESPONSE;
        logbook_storage_end_read(&iterator);
        if(built && result.valid)contact_index_finish(&contact_index);
        else if(!contact_index.ready){free(contact_index.entries);memset(&contact_index,0,sizeof(contact_index));}
    } else result.failed=true;
    xSemaphoreTake(lock,portMAX_DELAY);
    if(stats && result.generation!=stats->generation) {result.valid=false;result.failed=true;error=ESP_ERR_INVALID_STATE;}
    contact_history_cache_put(contact_cache,&result);
    contact_result=result;contact_running=false;xSemaphoreGive(lock);
    ESP_LOGI(TAG,"Contact history %s: read=%u matches=%lu elapsed=%lldms valid=%d error=%s stack_free=%u",
        indexed?"INDEX":built?"BUILD":"SCAN",read,(unsigned long)result.qsos,
        (long long)((esp_timer_get_time()-began)/1000),result.valid,esp_err_to_name(error),
        (unsigned)uxTaskGetStackHighWaterMark(NULL));
}
/* Reserve one PSRAM stack before feed warm-up. A lookup thereafter needs no
 * task/TCB or request allocation and never competes with TLS for a new stack.
 * One active query owns the existing result/index; no overlapping SD scans. */
static void contact_worker(void *argument)
{
    (void)argument;
    for(;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        xSemaphoreTake(lock,portMAX_DELAY);
        bool pending=contact_running;
        ham_contact_query_t query=contact_result.query;
        xSemaphoreGive(lock);
        if(pending)contact_task(&query);
    }
}
/* Caller holds the service mutex (initialization is single-threaded). */
static bool ensure_contact_worker(void)
{
    if(contact_worker_handle)return true;
    return xTaskCreateWithCaps(contact_worker,"contact_history",6144,NULL,1,
        &contact_worker_handle,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
}
esp_err_t logbook_service_request_contact(const ham_contact_query_t *query)
{
    if(!query || !query->call[0] || !lock) return ESP_ERR_INVALID_ARG;
    ham_contact_query_t bounded=*query;
    bounded.call[19]=bounded.country[47]=bounded.state[15]=bounded.grid[8]=bounded.band[9]=bounded.mode[15]=0;
    query=&bounded;
    if(xSemaphoreTake(lock,0)!=pdTRUE)return ESP_ERR_INVALID_STATE;
    if(contact_running){xSemaphoreGive(lock);return ESP_ERR_INVALID_STATE;}
    if(contact_history_cache_get(contact_cache,query,stats?stats->generation:0,&contact_result)) {
        xSemaphoreGive(lock);return ESP_OK;
    }
    if(!ensure_contact_worker()){xSemaphoreGive(lock);return ESP_ERR_NO_MEM;}
    contact_running=true;memset(&contact_result,0,sizeof(contact_result));
    contact_result.busy=true;contact_result.query=*query;
    TaskHandle_t worker=contact_worker_handle;
    xSemaphoreGive(lock);
    xTaskNotifyGive(worker);
    return ESP_OK;
}

static void publish_state(logbook_status_t status, esp_err_t error, const char *message)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    state.status = status; state.last_error = error; state.revision++;
    strlcpy(state.message, message ? message : "", sizeof(state.message));
    xSemaphoreGive(lock);
}

static void service_task(void *argument)
{
    publish_state(LOGBOOK_LOADING, ESP_OK, "OPENING SD LOGBOOK");
    esp_err_t result = logbook_storage_init();
    if (result != ESP_OK) {
        publish_state(LOGBOOK_NO_SD, result, "SD CARD REQUIRED FOR LOGBOOK");
        running = false; vTaskDeleteWithCaps(NULL); return;
    }
    logbook_stats_t *working = heap_caps_calloc(1, sizeof(*working),
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!working) {
        publish_state(LOGBOOK_ERROR, ESP_ERR_NO_MEM, "LOGBOOK MEMORY UNAVAILABLE");
        running = false; vTaskDeleteWithCaps(NULL); return;
    }
    result = logbook_storage_load_stats(working);
    if (result != ESP_OK) result = logbook_stats_rebuild(working);
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Restored SD logbook: %lu contacts, generation %lu",
                 (unsigned long)working->total_qsos, (unsigned long)working->generation);
        xSemaphoreTake(lock, portMAX_DELAY); *stats = *working; xSemaphoreGive(lock);
    }
    if(argument) {
        publish_state(result==ESP_OK?LOGBOOK_READY:LOGBOOK_ERROR,result,
            result==ESP_OK?"LOCAL LOGBOOK READY":"LOCAL LOGBOOK UNAVAILABLE");
        free(working);running=false;vTaskDeleteWithCaps(NULL);return;
    }
    publish_state(LOGBOOK_IMPORTING, ESP_OK,
                  "CHECKING /MISSIONCONTROL/LOGBOOK/IMPORT/IMPORT.ADI");
    adif_import_result_t report = {0};
    esp_err_t import_result = adif_service_import_file("import.adi", &report);
    xSemaphoreTake(lock, portMAX_DELAY);
    state.import_checked = true;
    state.last_import_error = import_result;
    state.last_import_parsed = report.parsed;
    state.last_imported = report.imported;
    state.last_duplicates = report.duplicates;
    state.last_rejected = report.rejected;
    state.imported += report.imported;
    state.duplicates += report.duplicates;
    xSemaphoreGive(lock);
    if (import_result == ESP_OK && report.imported) {
        result = logbook_stats_rebuild(working);
        if (result == ESP_OK) {
            xSemaphoreTake(lock, portMAX_DELAY); *stats = *working; xSemaphoreGive(lock);
        }
    } else if (import_result != ESP_ERR_NOT_FOUND && import_result != ESP_OK) {
        ESP_LOGW(TAG, "ADIF import deferred: %s", esp_err_to_name(import_result));
    }
    if (result == ESP_OK) publish_state(LOGBOOK_READY, ESP_OK, "SD LOGBOOK ONLINE");
    else publish_state(LOGBOOK_ERROR, result, "LOGBOOK INDEX UNAVAILABLE");
    free(working);
    running = false; vTaskDeleteWithCaps(NULL);
}

esp_err_t logbook_service_init(void)
{
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    stats = heap_caps_calloc(1, sizeof(*stats), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    search = heap_caps_calloc(1, sizeof(*search), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!lock || !stats || !search) { if (lock) vSemaphoreDelete(lock); lock = NULL; free(stats); stats = NULL; free(search); search = NULL; return ESP_ERR_NO_MEM; }
    contact_cache=heap_caps_calloc(1,sizeof(*contact_cache),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    state.status = LOGBOOK_IDLE; strlcpy(state.message, "LOGBOOK STANDBY", sizeof(state.message));
    if(!ensure_contact_worker())ESP_LOGW(TAG,"Contact history worker unavailable; will retry on request");
    return ESP_OK;
}

esp_err_t logbook_service_start(void)
{
    esp_err_t result = logbook_service_init(); if (result != ESP_OK) return result;
    if (state.status == LOGBOOK_READY || running) return ESP_OK;
    running = xTaskCreateWithCaps(service_task, "logbook", 8192, NULL, 2, NULL,
                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    return running ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t logbook_service_start_history(void)
{
    esp_err_t result=logbook_service_init();if(result!=ESP_OK) return result;
    if(state.status==LOGBOOK_READY || running) return ESP_OK;
    running=xTaskCreateWithCaps(service_task,"logbook",8192,(void *)(uintptr_t)1,2,NULL,
        MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
    return running?ESP_OK:ESP_ERR_NO_MEM;
}

esp_err_t logbook_service_request_import(void)
{
    esp_err_t result = logbook_service_init();
    if (result != ESP_OK) return result;
    if (running) return ESP_ERR_INVALID_STATE;
    running = xTaskCreateWithCaps(service_task, "logbook", 8192, NULL, 2, NULL,
                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    return running ? ESP_OK : ESP_ERR_NO_MEM;
}

bool logbook_service_copy_state(logbook_state_t *output)
{
    if (!output || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *output = state; xSemaphoreGive(lock); return true;
}

bool logbook_service_copy_stats(logbook_stats_t *output)
{
    if (!output || !lock || !stats || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *output = *stats; xSemaphoreGive(lock); return true;
}

bool logbook_service_peek_stats(uint32_t *generation)
{
    if (!generation || !lock || !stats || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *generation = stats->generation; xSemaphoreGive(lock); return true;
}

static void search_task(void *argument)
{
    logbook_query_t query = *(logbook_query_t *)argument; free(argument);
    logbook_search_result_t *output = heap_caps_calloc(1, sizeof(*output), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!output) {
        xSemaphoreTake(lock, portMAX_DELAY); search->loading = false; search->failed = true;
        search->revision++; search_running = false; xSemaphoreGive(lock);
        vTaskDeleteWithCaps(NULL); return;
    }
    // Keep the bounded result on the heap: full detail records must not grow
    // the search worker's stack or the LVGL task stack.
    logbook_page_scan_t scan = {0};
    logbook_iterator_t iterator;
    if (logbook_storage_begin_read(&iterator) == ESP_OK) {
        logbook_qso_t qso;
        unsigned scanned = 0;
        while (logbook_storage_next(&iterator, &qso)) {
            if (++scanned % 128U == 0) vTaskDelay(1);
            logbook_query_collect(&query, output, &scan, &qso);
        }
        logbook_storage_end_read(&iterator);
    } else output->failed = true;
    logbook_query_finish(&query, output, &scan);
    output->loading = false;
    xSemaphoreTake(lock, portMAX_DELAY); output->revision = search->revision + 1; *search = *output; search_running = false; xSemaphoreGive(lock);
    free(output);
    vTaskDeleteWithCaps(NULL);
}

esp_err_t logbook_service_request_search(const char *callsign)
{
    if (!callsign || !callsign[0]) return ESP_ERR_INVALID_ARG;
    logbook_query_t query = {0}; strlcpy(query.callsign, callsign, sizeof(query.callsign));
    return logbook_service_request_query(&query);
}

esp_err_t logbook_service_request_query(const logbook_query_t *query)
{
    if (!query || !lock) return ESP_ERR_INVALID_ARG;
    logbook_query_t *copy = malloc(sizeof(*copy)); if (!copy) return ESP_ERR_NO_MEM;
    *copy = *query;
    copy->callsign[sizeof(copy->callsign) - 1] = 0;
    copy->band[sizeof(copy->band) - 1] = 0; copy->mode[sizeof(copy->mode) - 1] = 0;
    copy->country[sizeof(copy->country) - 1] = 0; copy->grid[sizeof(copy->grid) - 1] = 0;
    copy->continent[sizeof(copy->continent) - 1] = 0;
    for (char *c = copy->callsign; *c; ++c) *c = (char)toupper((unsigned char)*c);
    xSemaphoreTake(lock, portMAX_DELAY);
    if (search_running) { xSemaphoreGive(lock); free(copy); return ESP_ERR_INVALID_STATE; }
    search_running = true; search->loading = true; search->failed = false; search->revision++;
    search->request_id = query->request_id;
    xSemaphoreGive(lock);
    bool started = xTaskCreateWithCaps(search_task, "log_search", 6144, copy, 2, NULL,
                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    if (!started) {
        free(copy); xSemaphoreTake(lock, portMAX_DELAY); search_running = false;
        search->loading = false; search->failed = true; search->revision++; xSemaphoreGive(lock);
    }
    return started ? ESP_OK : ESP_ERR_NO_MEM;
}

bool logbook_service_copy_search(logbook_search_result_t *output)
{
    if (!output || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *output = *search; xSemaphoreGive(lock); return true;
}

esp_err_t logbook_service_add_qso(logbook_qso_t *qso, bool *duplicate)
{
    logbook_write_session_t session = {0}; esp_err_t result = logbook_storage_begin_write(&session);
    if (result == ESP_OK) result = logbook_storage_append(&session, qso, duplicate);
    if (result == ESP_OK) result = logbook_storage_finish_write(&session);
    else if (session.active) logbook_storage_abort_write(&session);
    if (result == ESP_OK && (!duplicate || !*duplicate)) {
        logbook_stats_t *working = heap_caps_calloc(1, sizeof(*working),
                                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!working) return ESP_ERR_NO_MEM;
        xSemaphoreTake(lock, portMAX_DELAY); working->generation = stats->generation; xSemaphoreGive(lock);
        result = logbook_stats_rebuild(working);
        if (result == ESP_OK) { xSemaphoreTake(lock, portMAX_DELAY); *stats = *working; state.revision++; xSemaphoreGive(lock); }
        free(working);
    }
    return result;
}

esp_err_t logbook_service_refresh_stats(void)
{
    if (!lock || !stats) return ESP_ERR_INVALID_STATE;
    logbook_stats_t *working = heap_caps_calloc(1, sizeof(*working),
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!working) return ESP_ERR_NO_MEM;
    xSemaphoreTake(lock, portMAX_DELAY); working->generation = stats->generation; xSemaphoreGive(lock);
    esp_err_t result = logbook_stats_rebuild(working);
    if (result == ESP_OK) {
        xSemaphoreTake(lock, portMAX_DELAY);
        *stats = *working;
        state.revision++;
        xSemaphoreGive(lock);
    }
    free(working);
    return result;
}

bool logbook_service_has_worked_callsign(const char *callsign)
{
    if (!callsign || !callsign[0]) return false;
    logbook_iterator_t iterator; if (logbook_storage_begin_read(&iterator) != ESP_OK) return false;
    logbook_qso_t qso; bool found = false;
    while (!found && logbook_storage_next(&iterator, &qso)) found = !strcasecmp(qso.call, callsign);
    logbook_storage_end_read(&iterator); return found;
}

typedef bool (*worked_match_fn)(const logbook_qso_t *qso, const void *context);

static bool logbook_service_any_match(worked_match_fn matches, const void *context)
{
    logbook_iterator_t iterator;
    if (!matches || logbook_storage_begin_read(&iterator) != ESP_OK) return false;
    logbook_qso_t qso;
    bool found = false;
    while (!found && logbook_storage_next(&iterator, &qso)) found = matches(&qso, context);
    logbook_storage_end_read(&iterator);
    return found;
}

static bool matches_dxcc(const logbook_qso_t *qso, const void *context)
{
    return qso->dxcc > 0 && qso->dxcc == *(const int16_t *)context;
}

bool logbook_service_has_worked_dxcc(int16_t dxcc)
{
    return dxcc > 0 && logbook_service_any_match(matches_dxcc, &dxcc);
}

typedef struct {
    const char *callsign;
    const char *value;
} worked_call_value_t;

static bool matches_band(const logbook_qso_t *qso, const void *context)
{
    const worked_call_value_t *query = context;
    return !strcasecmp(qso->call, query->callsign) && !strcasecmp(qso->band, query->value);
}

bool logbook_service_has_worked_band(const char *callsign, const char *band)
{
    if (!callsign || !callsign[0] || !band || !band[0]) return false;
    const worked_call_value_t query = {.callsign = callsign, .value = band};
    return logbook_service_any_match(matches_band, &query);
}

static bool matches_mode(const logbook_qso_t *qso, const void *context)
{
    const worked_call_value_t *query = context;
    const char *mode = qso->submode[0] ? qso->submode : qso->mode;
    return !strcasecmp(qso->call, query->callsign) && !strcasecmp(mode, query->value);
}

bool logbook_service_has_worked_mode(const char *callsign, const char *mode)
{
    if (!callsign || !callsign[0] || !mode || !mode[0]) return false;
    const worked_call_value_t query = {.callsign = callsign, .value = mode};
    return logbook_service_any_match(matches_mode, &query);
}

static bool matches_grid(const logbook_qso_t *qso, const void *context)
{
    return qso->grid[0] && !strcasecmp(qso->grid, context);
}

bool logbook_service_has_worked_grid(const char *grid)
{
    return grid && grid[0] && logbook_service_any_match(matches_grid, grid);
}
