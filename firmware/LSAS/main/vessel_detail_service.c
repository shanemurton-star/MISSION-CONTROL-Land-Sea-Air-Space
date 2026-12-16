#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "vessel_detail_service.h"
#include "network_gate.h"

#define DETAIL_RESPONSE_MAX (16U * 1024U)

typedef struct { char *url; uint32_t mmsi; } request_t;
typedef struct { char *data; size_t length; bool overflow; } response_t;
static SemaphoreHandle_t lock;
static vessel_detail_result_t latest;
static bool running;
#define LOCAL_TRACK_VESSELS 24U
typedef struct {
    uint32_t mmsi;
    int64_t last_seen;
    size_t count;
    vessel_track_point_t points[VESSEL_DETAIL_MAX_TRACK];
} local_track_t;
static local_track_t *local_tracks;

static esp_err_t http_event(esp_http_client_event_t *event)
{
    response_t *response = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = DETAIL_RESPONSE_MAX - response->length;
        if ((size_t)event->data_len > available) { response->overflow = true; return ESP_FAIL; }
        memcpy(response->data + response->length, event->data, event->data_len);
        response->length += event->data_len;
    }
    return ESP_OK;
}

static void detail_task(void *argument)
{
    request_t *request = argument;
    response_t response = {.data = malloc(DETAIL_RESPONSE_MAX + 1)};
    esp_err_t error = response.data ? ESP_OK : ESP_ERR_NO_MEM;
    esp_http_client_handle_t client = NULL;
    bool network_session = false;
    if (error == ESP_OK) {
        esp_http_client_config_t config = {.url = request->url, .event_handler = http_event,
            .user_data = &response, .timeout_ms = 10000};
        client = esp_http_client_init(&config);
        network_session = client && network_gate_acquire_named("VESSEL DETAIL", portMAX_DELAY);
        if (network_session) {
            error = esp_http_client_perform(client);
        } else error = client ? ESP_ERR_TIMEOUT : ESP_ERR_NO_MEM;
        if (error == ESP_OK && esp_http_client_get_status_code(client) != 200) error = ESP_ERR_HTTP_BASE;
        if (error == ESP_OK && response.overflow) error = ESP_ERR_INVALID_SIZE;
    }
    /* Finish transport cleanup before allowing the next client's recovery gap.
     * JSON parsing does not require network ownership. */
    if (client) esp_http_client_cleanup(client);
    if (network_session) network_gate_release();
    vessel_detail_result_t parsed = {.status = VESSEL_DETAIL_READY, .mmsi = request->mmsi};
    if (error == ESP_OK) {
        response.data[response.length] = 0;
        cJSON *root = cJSON_ParseWithLength(response.data, response.length);
        const cJSON *vessel = root ? cJSON_GetObjectItemCaseSensitive(root, "vessel") : NULL;
        const cJSON *track = vessel ? cJSON_GetObjectItemCaseSensitive(vessel, "track") : NULL;
        const cJSON *point;
        int skip = cJSON_IsArray(track) ? cJSON_GetArraySize(track) - VESSEL_DETAIL_MAX_TRACK : 0;
        if (skip < 0) skip = 0;
        int point_index = 0;
        cJSON_ArrayForEach(point, track) {
            if (point_index++ < skip) continue;
            if (parsed.track_count >= VESSEL_DETAIL_MAX_TRACK || !cJSON_IsArray(point) ||
                cJSON_GetArraySize(point) < 3) continue;
            const cJSON *time = cJSON_GetArrayItem(point, 0);
            const cJSON *lat = cJSON_GetArrayItem(point, 1);
            const cJSON *lon = cJSON_GetArrayItem(point, 2);
            if (!cJSON_IsNumber(time) || !cJSON_IsNumber(lat) || !cJSON_IsNumber(lon)) continue;
            vessel_track_point_t *out = &parsed.track[parsed.track_count++];
            out->observed_at_utc = (int64_t)time->valuedouble;
            out->latitude = (float)lat->valuedouble;
            out->longitude = (float)lon->valuedouble;
        }
        const cJSON *timeline = vessel ? cJSON_GetObjectItemCaseSensitive(vessel, "passage_timeline") : NULL;
        cJSON_ArrayForEach(point, timeline) {
            if (parsed.passage_count >= 4 || !cJSON_IsObject(point)) continue;
            const cJSON *name = cJSON_GetObjectItemCaseSensitive(point, "name");
            const cJSON *distance = cJSON_GetObjectItemCaseSensitive(point, "distance_nm");
            const cJSON *eta = cJSON_GetObjectItemCaseSensitive(point, "eta_minutes");
            const cJSON *status = cJSON_GetObjectItemCaseSensitive(point, "status");
            if (!cJSON_IsString(name) || !cJSON_IsNumber(distance) || !cJSON_IsNumber(eta)) continue;
            vessel_passage_point_t *out = &parsed.passage[parsed.passage_count++];
            strlcpy(out->name, name->valuestring, sizeof(out->name));
            if (cJSON_IsString(status)) strlcpy(out->status, status->valuestring, sizeof(out->status));
            out->distance_nm = (float)distance->valuedouble;
            out->eta_minutes = (int16_t)eta->valueint;
        }
        const cJSON *passages = vessel ? cJSON_GetObjectItemCaseSensitive(vessel, "recent_passages") : NULL;
        cJSON_ArrayForEach(point, passages) {
            if (parsed.recent_passage_count >= 3 || !cJSON_IsObject(point)) continue;
            const cJSON *observed = cJSON_GetObjectItemCaseSensitive(point, "observed_at");
            const cJSON *checkpoint = cJSON_GetObjectItemCaseSensitive(point, "checkpoint");
            const cJSON *direction = cJSON_GetObjectItemCaseSensitive(point, "direction");
            if (!cJSON_IsNumber(observed) || !cJSON_IsString(checkpoint)) continue;
            vessel_passage_event_t *out = &parsed.recent_passages[parsed.recent_passage_count++];
            out->observed_at_utc = (int64_t)observed->valuedouble;
            strlcpy(out->checkpoint, checkpoint->valuestring, sizeof(out->checkpoint));
            if (cJSON_IsString(direction))
                strlcpy(out->direction, direction->valuestring, sizeof(out->direction));
        }
        const cJSON *camera = vessel ? cJSON_GetObjectItemCaseSensitive(vessel, "camera") : NULL;
        const cJSON *camera_name = camera ? cJSON_GetObjectItemCaseSensitive(camera, "name") : NULL;
        if (cJSON_IsString(camera_name)) {
            parsed.camera_available = true;
            strlcpy(parsed.camera_name, camera_name->valuestring, sizeof(parsed.camera_name));
        }
        if (!cJSON_IsObject(vessel)) error = ESP_ERR_INVALID_RESPONSE;
        if (root) cJSON_Delete(root);
    }
    free(response.data); free(request->url); free(request);
    xSemaphoreTake(lock, portMAX_DELAY);
    parsed.version = latest.version + 1; parsed.error = error;
    if (error != ESP_OK) parsed.status = VESSEL_DETAIL_ERROR;
    latest = parsed; running = false;
    xSemaphoreGive(lock);
    vTaskDelete(NULL);
}

esp_err_t vessel_detail_service_init(void)
{
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    local_tracks = heap_caps_calloc(LOCAL_TRACK_VESSELS, sizeof(*local_tracks),
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return lock && local_tracks ? ESP_OK : ESP_ERR_NO_MEM;
}

void vessel_detail_service_record_position(uint32_t mmsi, double latitude,
                                           double longitude, int64_t observed_at_utc)
{
    if (!lock || !local_tracks || !mmsi || observed_at_utc <= 0) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    size_t index = LOCAL_TRACK_VESSELS;
    for (size_t i = 0; i < LOCAL_TRACK_VESSELS; ++i) {
        if (local_tracks[i].mmsi == mmsi) { index = i; break; }
        if (index == LOCAL_TRACK_VESSELS && !local_tracks[i].mmsi) index = i;
    }
    if (index == LOCAL_TRACK_VESSELS) {
        index = 0;
        for (size_t i = 1; i < LOCAL_TRACK_VESSELS; ++i)
            if (local_tracks[i].last_seen < local_tracks[index].last_seen) index = i;
    }
    local_track_t *track = &local_tracks[index];
    if (track->mmsi != mmsi) { memset(track, 0, sizeof(*track)); track->mmsi = mmsi; }
    if (track->count) {
        vessel_track_point_t *last = &track->points[track->count - 1];
        if (observed_at_utc - last->observed_at_utc < 20 ||
            (fabs(latitude - last->latitude) < 0.00002 &&
             fabs(longitude - last->longitude) < 0.00002)) {
            track->last_seen = observed_at_utc;
            xSemaphoreGive(lock); return;
        }
    }
    if (track->count == VESSEL_DETAIL_MAX_TRACK) {
        memmove(track->points, track->points + 1,
                (VESSEL_DETAIL_MAX_TRACK - 1) * sizeof(track->points[0]));
        track->count--;
    }
    track->points[track->count++] = (vessel_track_point_t){
        .observed_at_utc = observed_at_utc, .latitude = (float)latitude,
        .longitude = (float)longitude};
    track->last_seen = observed_at_utc;
    xSemaphoreGive(lock);
}

esp_err_t vessel_detail_service_request_local(uint32_t mmsi)
{
    if (!lock || !local_tracks || !mmsi) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    vessel_detail_result_t result = {.status = VESSEL_DETAIL_READY, .mmsi = mmsi,
                                     .version = latest.version + 1};
    for (size_t i = 0; i < LOCAL_TRACK_VESSELS; ++i) if (local_tracks[i].mmsi == mmsi) {
        result.track_count = local_tracks[i].count;
        memcpy(result.track, local_tracks[i].points,
               result.track_count * sizeof(result.track[0]));
        break;
    }
    latest = result;
    xSemaphoreGive(lock);
    return ESP_OK;
}

esp_err_t vessel_detail_service_request(const char *url, uint32_t mmsi)
{
    if (!lock || !url || !url[0] || !mmsi) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (running) { xSemaphoreGive(lock); return ESP_ERR_INVALID_STATE; }
    running = true; latest.status = VESSEL_DETAIL_LOADING; latest.mmsi = mmsi;
    xSemaphoreGive(lock);
    request_t *request = calloc(1, sizeof(*request));
    if (request) { request->url = strdup(url); request->mmsi = mmsi; }
    if (!request || !request->url || xTaskCreate(detail_task, "vessel_detail", 6144,
            request, 4, NULL) != pdPASS) {
        if (request) { free(request->url); free(request); }
        xSemaphoreTake(lock, portMAX_DELAY); running = false; latest.status = VESSEL_DETAIL_ERROR;
        latest.error = ESP_ERR_NO_MEM; xSemaphoreGive(lock); return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool vessel_detail_service_copy_latest(vessel_detail_result_t *result)
{
    if (!lock || !result) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest; xSemaphoreGive(lock); return true;
}
