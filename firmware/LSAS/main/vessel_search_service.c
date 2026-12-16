#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_http_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "vessel_search_service.h"
#include "network_gate.h"

#define SEARCH_RESPONSE_MAX (12U * 1024U)
typedef struct { char *url; } request_t;
typedef struct { char *data; size_t length; bool overflow; } response_t;
static SemaphoreHandle_t lock;
static vessel_search_result_t latest;
static bool running;

static esp_err_t http_event(esp_http_client_event_t *event)
{
    response_t *response = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = SEARCH_RESPONSE_MAX - response->length;
        if ((size_t)event->data_len > available) { response->overflow = true; return ESP_FAIL; }
        memcpy(response->data + response->length, event->data, event->data_len);
        response->length += event->data_len;
    }
    return ESP_OK;
}

static void parse_text(cJSON *object, const char *name, char *output, size_t size)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    if (cJSON_IsString(item)) strlcpy(output, item->valuestring, size);
}

static double parse_number(cJSON *object, const char *name)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsNumber(item) ? item->valuedouble : 0.0;
}

static void search_task(void *argument)
{
    request_t *request = argument;
    response_t response = {.data = malloc(SEARCH_RESPONSE_MAX + 1)};
    esp_err_t error = response.data ? ESP_OK : ESP_ERR_NO_MEM;
    esp_http_client_handle_t client = NULL;
    bool network_session = false;
    if (error == ESP_OK) {
        esp_http_client_config_t config = {.url = request->url, .event_handler = http_event,
            .user_data = &response, .timeout_ms = 10000};
        client = esp_http_client_init(&config);
        network_session = client && network_gate_acquire_named("VESSEL SEARCH", portMAX_DELAY);
        error = network_session ? esp_http_client_perform(client) :
                client ? ESP_ERR_TIMEOUT : ESP_ERR_NO_MEM;
        if (error == ESP_OK && esp_http_client_get_status_code(client) != 200) error = ESP_ERR_HTTP_BASE;
        if (response.overflow) error = ESP_ERR_INVALID_SIZE;
    }
    if (client) esp_http_client_cleanup(client);
    if (network_session) network_gate_release();
    vessel_search_result_t parsed = {.status = VESSEL_SEARCH_READY, .error = error};
    if (error == ESP_OK) {
        response.data[response.length] = 0;
        cJSON *root = cJSON_ParseWithLength(response.data, response.length);
        cJSON *results = root ? cJSON_GetObjectItemCaseSensitive(root, "results") : NULL;
        cJSON *item;
        cJSON_ArrayForEach(item, results) {
            if (parsed.count >= VESSEL_SEARCH_MAX_RESULTS || !cJSON_IsObject(item)) continue;
            maritime_vessel_t *v = &parsed.vessels[parsed.count++];
            v->mmsi = (uint32_t)parse_number(item, "mmsi");
            v->imo = (uint32_t)parse_number(item, "imo");
            v->ship_type = (uint8_t)parse_number(item, "ship_type");
            v->length_m = (uint16_t)parse_number(item, "length_m");
            v->beam_m = (uint16_t)parse_number(item, "beam_m");
            v->draft_m = (float)parse_number(item, "draft_m");
            v->latitude = parse_number(item, "latitude"); v->longitude = parse_number(item, "longitude");
            v->updated_at_utc = (int64_t)parse_number(item, "updated_at_utc");
            v->heading = 511; v->checkpoint_eta_minutes = -1;
            parse_text(item, "name", v->name, sizeof(v->name));
            parse_text(item, "call_sign", v->call_sign, sizeof(v->call_sign));
            parse_text(item, "region", v->region, sizeof(v->region));
            strlcpy(v->movement, "LAST KNOWN", sizeof(v->movement));
        }
        if (root) cJSON_Delete(root); else error = ESP_ERR_INVALID_RESPONSE;
    }
    free(response.data); free(request->url); free(request);
    xSemaphoreTake(lock, portMAX_DELAY);
    parsed.version = latest.version + 1; parsed.error = error;
    if (error != ESP_OK) parsed.status = VESSEL_SEARCH_ERROR;
    latest = parsed; running = false;
    xSemaphoreGive(lock); vTaskDelete(NULL);
}

esp_err_t vessel_search_service_init(void)
{
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    return lock ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t vessel_search_service_request(const char *url)
{
    if (!lock || !url || !url[0]) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (running) { xSemaphoreGive(lock); return ESP_ERR_INVALID_STATE; }
    running = true; latest.status = VESSEL_SEARCH_LOADING; latest.count = 0; latest.version++;
    xSemaphoreGive(lock);
    request_t *request = calloc(1, sizeof(*request));
    if (request) request->url = strdup(url);
    if (!request || !request->url || xTaskCreate(search_task, "vessel_search", 6144,
            request, 4, NULL) != pdPASS) {
        if (request) { free(request->url); free(request); }
        xSemaphoreTake(lock, portMAX_DELAY); running = false; latest.status = VESSEL_SEARCH_ERROR;
        latest.error = ESP_ERR_NO_MEM; xSemaphoreGive(lock); return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool vessel_search_service_copy_latest(vessel_search_result_t *result)
{
    if (!lock || !result) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest; xSemaphoreGive(lock); return true;
}
