#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "aircraft_service.h"
#include "aircraft_history.h"
#include "aircraft_watch_model.h"
#include "esp_timer.h"
#include "snapshot_policy.h"
#include "network_gate.h"
#include "sd_storage.h"

#define AIRCRAFT_SCHEMA 3U
#define AIRCRAFT_RADIUS_NM 25.0
#define AIRCRAFT_RESPONSE_LIMIT (160U * 1024U)
#define AIRCRAFT_REFRESH_SECONDS 60U
#define AIRCRAFT_RETRY_SECONDS 60U
#define EARTH_RADIUS_NM 3440.065
#define AIRCRAFT_TRACK_MAGIC 0x4154524BU
#define AIRCRAFT_TRACK_SCHEMA 1U
#define AIRCRAFT_TRACK_SAVE_SECONDS (5U * 60U)
#define AIRCRAFT_PREFS_SCHEMA 1U
#define AIRCRAFT_ROUTE_RESPONSE_LIMIT (16U * 1024U)
#define AIRCRAFT_CACHE_FILE "aircraft/traffic_v1.bin"
#define AIRCRAFT_MIN_INTERNAL_FREE (48U * 1024U)
#define AIRCRAFT_MIN_INTERNAL_BLOCK (8U * 1024U)

static const char *TAG = "aircraft_service";
static SemaphoreHandle_t lock;
/* Aircraft records are bulky and never participate in DMA. Keep them out of
 * scarce internal RAM so ESP-Hosted can retain its SDIO receive buffers. */
static aircraft_result_t *latest;
static aircraft_route_result_t *latest_route;
static aircraft_lookup_result_t *latest_lookup;
static bool running;
static bool route_task_running;
static bool lookup_task_running;
static bool fleet_watch_running;
static aircraft_fleet_watch_status_t watch_status;
static char pending_route_callsign[12];
static char pending_lookup_query[20];
static double center_latitude;
static double center_longitude;

typedef struct {
    char hex[9];
    uint8_t count;
    aircraft_track_point_t points[AIRCRAFT_TRACK_POINTS];
} aircraft_track_t;

static aircraft_track_t *tracks;
static time_t last_track_save;

typedef struct {
    uint32_t schema;
    char favorite_hex[AIRCRAFT_FAVORITES_MAX][9];
    uint8_t proximity_radius_nm;
} aircraft_preferences_v1_t;

typedef struct {
    char hex[9];
    char registration[16];
    char type[12];
    char operator_name[44];
} aircraft_favorite_v2_t;

typedef struct {
    uint32_t schema;
    aircraft_favorite_v2_t favorites[AIRCRAFT_FAVORITES_MAX];
    uint8_t proximity_radius_nm;
} aircraft_preferences_v2_t;

typedef struct {
    uint32_t schema;
    aircraft_favorite_t favorites[AIRCRAFT_FAVORITES_MAX];
    uint8_t proximity_radius_nm;
} aircraft_preferences_t;

static aircraft_preferences_t preferences;

static void load_preferences(void)
{
    memset(&preferences, 0, sizeof(preferences));
    preferences.schema = 3U;
    preferences.proximity_radius_nm = 10;
    nvs_handle_t handle;
    if (nvs_open("aircraft", NVS_READONLY, &handle) != ESP_OK) return;
    size_t size = sizeof(preferences);
    aircraft_preferences_t saved = {0};
    if (nvs_get_blob(handle, "prefs_v3", &saved, &size) == ESP_OK &&
        size == sizeof(saved) && saved.schema == 3U) {
        preferences = saved;
    } else {
        aircraft_preferences_v2_t version2 = {0};
        size = sizeof(version2);
        if (nvs_get_blob(handle, "prefs_v2", &version2, &size) == ESP_OK &&
            size == sizeof(version2) && version2.schema == 2U) {
            preferences.proximity_radius_nm = version2.proximity_radius_nm;
            for (size_t i = 0; i < AIRCRAFT_FAVORITES_MAX; ++i) {
                strlcpy(preferences.favorites[i].hex, version2.favorites[i].hex,
                        sizeof(preferences.favorites[i].hex));
                strlcpy(preferences.favorites[i].registration, version2.favorites[i].registration,
                        sizeof(preferences.favorites[i].registration));
                strlcpy(preferences.favorites[i].type, version2.favorites[i].type,
                        sizeof(preferences.favorites[i].type));
                strlcpy(preferences.favorites[i].operator_name, version2.favorites[i].operator_name,
                        sizeof(preferences.favorites[i].operator_name));
            }
        } else {
            aircraft_preferences_v1_t legacy = {0};
            size = sizeof(legacy);
            if (nvs_get_blob(handle, "prefs_v1", &legacy, &size) == ESP_OK &&
                size == sizeof(legacy) && legacy.schema == AIRCRAFT_PREFS_SCHEMA) {
                preferences.proximity_radius_nm = legacy.proximity_radius_nm;
                for (size_t i = 0; i < AIRCRAFT_FAVORITES_MAX; ++i)
                    strlcpy(preferences.favorites[i].hex, legacy.favorite_hex[i],
                            sizeof(preferences.favorites[i].hex));
            }
        }
    }
    nvs_close(handle);
}

static esp_err_t save_preferences(void)
{
    nvs_handle_t handle;
    esp_err_t result = nvs_open("aircraft", NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    result = nvs_set_blob(handle, "prefs_v3", &preferences, sizeof(preferences));
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    return result;
}

typedef struct {
    uint32_t magic;
    uint32_t schema;
    aircraft_track_t tracks[AIRCRAFT_MAX_TARGETS];
} aircraft_track_store_t;

static void load_tracks(void)
{
    aircraft_track_store_t *store = heap_caps_malloc(sizeof(*store),
                                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!store) return;
    if (sd_storage_read_blob("tracks_v1.bin", store, sizeof(*store)) == ESP_OK &&
        store->magic == AIRCRAFT_TRACK_MAGIC && store->schema == AIRCRAFT_TRACK_SCHEMA) {
        memcpy(tracks, store->tracks, sizeof(store->tracks));
        ESP_LOGI(TAG, "Restored aircraft track history from SD card");
    }
    free(store);
}

static void save_tracks_if_due(time_t now)
{
    if (last_track_save && now - last_track_save < AIRCRAFT_TRACK_SAVE_SECONDS) return;
    aircraft_track_store_t *store = heap_caps_calloc(1, sizeof(*store),
                                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!store) return;
    store->magic = AIRCRAFT_TRACK_MAGIC;
    store->schema = AIRCRAFT_TRACK_SCHEMA;
    xSemaphoreTake(lock, portMAX_DELAY);
    memcpy(store->tracks, tracks, sizeof(store->tracks));
    xSemaphoreGive(lock);
    esp_err_t result = sd_storage_write_blob("tracks_v1.bin", store, sizeof(*store));
    if (result == ESP_OK) {
        last_track_save = now;
        ESP_LOGI(TAG, "Aircraft track history checkpointed to SD card");
    }
    free(store);
}

static void record_tracks(const aircraft_snapshot_t *snapshot)
{
    if (!tracks || !snapshot) return;
    for (size_t i = 0; i < snapshot->target_count; ++i) {
        const aircraft_target_t *target = &snapshot->targets[i];
        if (!target->hex[0]||!target->position_valid||!target->position_age_valid||!isfinite(target->seen_seconds)||target->seen_seconds<0||target->seen_seconds>300) continue;
        int64_t observed=snapshot->fetched_at_utc-(int64_t)ceilf(target->seen_seconds);
        aircraft_track_t *track = NULL;
        aircraft_track_t *empty = NULL;
        for (size_t j = 0; j < AIRCRAFT_MAX_TARGETS; ++j) {
            if (!tracks[j].hex[0] && !empty) empty = &tracks[j];
            if (strcmp(tracks[j].hex, target->hex) == 0) { track = &tracks[j]; break; }
        }
        if (!track) {
            track = empty ? empty : &tracks[i % AIRCRAFT_MAX_TARGETS];
            memset(track, 0, sizeof(*track));
            strlcpy(track->hex, target->hex, sizeof(track->hex));
        }
        if(track->count&&observed<=track->points[track->count-1].timestamp_utc)continue;
        if (track->count == AIRCRAFT_TRACK_POINTS) {
            memmove(&track->points[0], &track->points[1],
                    sizeof(track->points[0]) * (AIRCRAFT_TRACK_POINTS - 1));
            track->count--;
        }
        aircraft_track_point_t *point = &track->points[track->count++];
        point->latitude = target->latitude;
        point->longitude = target->longitude;
        point->altitude_feet = target->altitude_valid?target->altitude_feet:NAN;
        point->speed_knots = target->speed_valid?target->ground_speed_knots:NAN;
        point->timestamp_utc = observed;
    }
}

typedef struct { char *data; size_t length; size_t capacity; bool overflow; uint32_t retry_after; } response_buffer_t;

static esp_err_t http_event(esp_http_client_event_t *event)
{
    response_buffer_t *buffer = event->user_data;
    if(event->event_id==HTTP_EVENT_ON_HEADER&&event->header_key&&event->header_value&&!strcasecmp(event->header_key,"Retry-After")){char*end;unsigned long seconds=strtoul(event->header_value,&end,10);buffer->retry_after=(*end||seconds>604800)?86400:(uint32_t)seconds;}
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = buffer->capacity - buffer->length;
        if ((size_t)event->data_len > available) { buffer->overflow = true; return ESP_FAIL; }
        memcpy(buffer->data + buffer->length, event->data, event->data_len);
        buffer->length += event->data_len;
    }
    return ESP_OK;
}

static void copy_text(char *destination, size_t size, const cJSON *object, const char *name)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, name);
    destination[0] = '\0';
    if (!cJSON_IsString(value) || !value->valuestring) return;
    const char *source = value->valuestring;
    while (isspace((unsigned char)*source)) source++;
    strlcpy(destination, source, size);
    size_t length = strlen(destination);
    while (length && isspace((unsigned char)destination[length - 1])) destination[--length] = '\0';
}

static float json_number(const cJSON *object, const char *name)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsNumber(value) ? (float)value->valuedouble : 0.0f;
}

static void calculate_position(aircraft_target_t *target)
{
    const double degrees = M_PI / 180.0;
    double lat1 = center_latitude * degrees, lat2 = target->latitude * degrees;
    double dlat = (target->latitude - center_latitude) * degrees;
    double dlon = (target->longitude - center_longitude) * degrees;
    double a = sin(dlat / 2) * sin(dlat / 2) + cos(lat1) * cos(lat2) * sin(dlon / 2) * sin(dlon / 2);
    target->distance_nm = (float)(EARTH_RADIUS_NM * 2 * atan2(sqrt(a), sqrt(1 - a)));
    double y = sin(dlon) * cos(lat2);
    double x = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dlon);
    target->bearing_degrees = (float)fmod(atan2(y, x) / degrees + 360.0, 360.0);
}

static int compare_distance(const void *left, const void *right)
{
    float difference = ((const aircraft_target_t *)left)->distance_nm -
                       ((const aircraft_target_t *)right)->distance_nm;
    return difference < 0 ? -1 : difference > 0 ? 1 : 0;
}

static aw_api_budget_t api_budget;
static bool api_budget_loaded;
static int64_t api_retry_ms;
static esp_err_t reserve_api_call(const char *provider) {
    int64_t now=time(NULL);
    if(esp_timer_get_time()/1000<api_retry_ms)return ESP_ERR_TIMEOUT;
    /* One small atomic SD record survives reboot. No NVS writes or UI work. */
    if(!api_budget_loaded){aw_api_budget_t saved={0};esp_err_t e=sd_storage_read_blob_wait("aircraft/api-budget-v1.bin",&saved,sizeof(saved),20);
      if(e==ESP_OK){if(saved.bucket>now/86400||saved.total>500||saved.regional>500||saved.manual>500||saved.regional+saved.manual>saved.total)return ESP_ERR_INVALID_STATE;
        if(saved.bucket==now/86400){saved.total+=api_budget.total;saved.regional+=api_budget.regional;saved.manual+=api_budget.manual;api_budget=saved;}
        api_budget_loaded=true;
      }else if(e==ESP_ERR_NOT_FOUND)api_budget_loaded=true;
      else {sd_storage_status_t sd={0};if(sd_storage_status(&sd)==ESP_OK&&sd.mounted)return e;}
    }
    char favorites[AIRCRAFT_FAVORITES_MAX][9];unsigned count=aircraft_service_copy_favorites(favorites,AIRCRAFT_FAVORITES_MAX);
    unsigned kind=strstr(provider,"WATCH")?AW_API_WATCH:strstr(provider,"LOOKUP")?AW_API_MANUAL:AW_API_REGIONAL;
    if(!aw_api_take(&api_budget,now,kind,count)){ESP_LOGW(TAG,"ADSB.lol allowance reserved/exhausted; retained data unchanged");return ESP_ERR_TIMEOUT;}
    if(api_budget_loaded){esp_err_t e=sd_storage_write_blob_wait("aircraft/api-budget-v1.bin",&api_budget,sizeof(api_budget),20);if(e!=ESP_OK)return e;}
    return ESP_OK;
}

static esp_err_t fetch_source(const char *url, const char *provider, aircraft_snapshot_t *snapshot)
{
    bool limited=strstr(url,"https://api.adsb.lol/")!=NULL;
    if(limited){esp_err_t budget=reserve_api_call(provider);if(budget!=ESP_OK)return budget;}
    response_buffer_t buffer = {
        .data = heap_caps_malloc(AIRCRAFT_RESPONSE_LIMIT + 1,
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        .capacity = AIRCRAFT_RESPONSE_LIMIT,
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = url, .event_handler = http_event, .user_data = &buffer,
        .timeout_ms = 12000, .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client) {
        esp_http_client_set_header(client, "Accept", "application/json");
        esp_http_client_set_header(client, "User-Agent", "MissionControl-ESP32/2.0");
    }
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if(limited&&code==429){uint32_t delay=buffer.retry_after?buffer.retry_after:86400;api_retry_ms=esp_timer_get_time()/1000+(int64_t)delay*1000;ESP_LOGW(TAG,"ADSB.lol rate limited; retry after %lu s",(unsigned long)delay);}
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    cJSON *document = NULL;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0';
        document = cJSON_ParseWithLength(buffer.data, buffer.length);
        if (!document) result = ESP_ERR_INVALID_RESPONSE;
    }
    if (client) esp_http_client_cleanup(client);
    free(buffer.data);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "%s failed: %s (HTTP %d)", provider, esp_err_to_name(result), code);
        return result;
    }

    double source_delay=0;
    if(!strcmp(provider,"ADSB.LOL WATCH")){const cJSON *server=cJSON_GetObjectItemCaseSensitive(document,"now");source_delay=cJSON_IsNumber(server)?aw_provider_delay(time(NULL),server->valuedouble):-1;if(source_delay<0){cJSON_Delete(document);return ESP_ERR_INVALID_RESPONSE;}}
    const cJSON *array = cJSON_GetObjectItemCaseSensitive(document, "ac");
    if (!cJSON_IsArray(array)) { cJSON_Delete(document); return ESP_ERR_INVALID_RESPONSE; }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->schema_version = AIRCRAFT_SCHEMA;
    snapshot->center_latitude = center_latitude;
    snapshot->center_longitude = center_longitude;
    snapshot->reported_count = (uint16_t)cJSON_GetArraySize(array);
    strlcpy(snapshot->provider, provider, sizeof(snapshot->provider));
    const cJSON *item;
    cJSON_ArrayForEach(item, array) {
        if (snapshot->target_count >= AIRCRAFT_MAX_TARGETS) break;
        const cJSON *lat = cJSON_GetObjectItemCaseSensitive(item, "lat");
        const cJSON *lon = cJSON_GetObjectItemCaseSensitive(item, "lon");
        if (!cJSON_IsNumber(lat) || !cJSON_IsNumber(lon)||!isfinite(lat->valuedouble)||!isfinite(lon->valuedouble)||fabs(lat->valuedouble)>90||fabs(lon->valuedouble)>180) continue;
        aircraft_target_t *target = &snapshot->targets[snapshot->target_count++];
        target->latitude = lat->valuedouble; target->longitude = lon->valuedouble;
        target->position_valid=isfinite(target->latitude)&&isfinite(target->longitude)&&fabs(target->latitude)<=90&&fabs(target->longitude)<=180;
        target->course_valid=cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(item,"track"));
        target->vertical_rate_valid=cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(item,"baro_rate"));
        target->speed_valid=cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(item,"gs"));
        target->position_age_valid=cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(item,"seen_pos"));
        copy_text(target->hex, sizeof(target->hex), item, "hex");
        copy_text(target->callsign, sizeof(target->callsign), item, "flight");
        copy_text(target->registration, sizeof(target->registration), item, "r");
        copy_text(target->type, sizeof(target->type), item, "t");
        copy_text(target->category, sizeof(target->category), item, "category");
        copy_text(target->description, sizeof(target->description), item, "desc");
        copy_text(target->operator_name, sizeof(target->operator_name), item, "ownOp");
        copy_text(target->emergency, sizeof(target->emergency), item, "emergency");
        copy_text(target->squawk, sizeof(target->squawk), item, "squawk");
        target->ground_speed_knots = json_number(item, "gs");
        target->track_degrees = json_number(item, "track");
        target->seen_seconds = json_number(item, "seen_pos")+source_delay;
        target->vertical_rate_fpm = (int32_t)json_number(item, "baro_rate");
        target->database_flags = (uint32_t)json_number(item, "dbFlags");
        const cJSON *altitude = cJSON_GetObjectItemCaseSensitive(item, "alt_baro");
        if (cJSON_IsString(altitude) && strcmp(altitude->valuestring, "ground") == 0) target->on_ground = true;
        else if (cJSON_IsNumber(altitude)) {target->altitude_feet = (float)altitude->valuedouble;target->altitude_valid=true;}
        calculate_position(target);
    }
    qsort(snapshot->targets, snapshot->target_count, sizeof(snapshot->targets[0]), compare_distance);
    snapshot->fetched_at_utc = time(NULL);
    cJSON_Delete(document);
    return ESP_OK;
}

static void normalize_callsign(char output[12], const char *input)
{
    size_t length = 0;
    if (!input) input = "";
    for (; *input && length < 11; ++input) {
        unsigned char character = (unsigned char)*input;
        if (isalnum(character)) output[length++] = (char)toupper(character);
    }
    output[length] = '\0';
}

static esp_err_t fetch_route(const char *callsign, aircraft_route_result_t *route)
{
    char url[128];
    snprintf(url, sizeof(url), "https://api.adsbdb.com/v0/callsign/%s", callsign);
    response_buffer_t buffer = {
        .data = heap_caps_malloc(AIRCRAFT_ROUTE_RESPONSE_LIMIT + 1,
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        .capacity = AIRCRAFT_ROUTE_RESPONSE_LIMIT,
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = url, .event_handler = http_event, .user_data = &buffer,
        .timeout_ms = 10000, .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client) {
        esp_http_client_set_header(client, "Accept", "application/json");
        esp_http_client_set_header(client, "User-Agent", "MissionControl-ESP32/2.0");
    }
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code == 404) result = ESP_ERR_NOT_FOUND;
    else if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;

    cJSON *document = NULL;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0';
        document = cJSON_ParseWithLength(buffer.data, buffer.length);
        if (!document) result = ESP_ERR_INVALID_RESPONSE;
    }
    if (client) esp_http_client_cleanup(client);
    free(buffer.data);
    if (result != ESP_OK) return result;

    const cJSON *response = cJSON_GetObjectItemCaseSensitive(document, "response");
    const cJSON *flight_route = cJSON_GetObjectItemCaseSensitive(response, "flightroute");
    const cJSON *airline = cJSON_GetObjectItemCaseSensitive(flight_route, "airline");
    const cJSON *origin = cJSON_GetObjectItemCaseSensitive(flight_route, "origin");
    const cJSON *destination = cJSON_GetObjectItemCaseSensitive(flight_route, "destination");
    if (!cJSON_IsObject(flight_route) || !cJSON_IsObject(origin) || !cJSON_IsObject(destination)) {
        cJSON_Delete(document);
        return ESP_ERR_NOT_FOUND;
    }
    copy_text(route->airline, sizeof(route->airline), airline, "name");
    copy_text(route->origin_code, sizeof(route->origin_code), origin, "iata_code");
    if (!route->origin_code[0]) copy_text(route->origin_code, sizeof(route->origin_code), origin, "icao_code");
    copy_text(route->origin_city, sizeof(route->origin_city), origin, "municipality");
    copy_text(route->destination_code, sizeof(route->destination_code), destination, "iata_code");
    if (!route->destination_code[0]) copy_text(route->destination_code, sizeof(route->destination_code), destination, "icao_code");
    copy_text(route->destination_city, sizeof(route->destination_city), destination, "municipality");
    cJSON_Delete(document);
    return route->origin_code[0] && route->destination_code[0] ? ESP_OK : ESP_ERR_NOT_FOUND;
}

static void route_task(void *argument)
{
    (void)argument;
    while (true) {
        char requested[12];
        xSemaphoreTake(lock, portMAX_DELAY);
        strlcpy(requested, pending_route_callsign, sizeof(requested));
        pending_route_callsign[0] = '\0';
        if (!requested[0]) route_task_running = false;
        xSemaphoreGive(lock);
        if (!requested[0]) break;

        aircraft_route_result_t result = {.status = AIRCRAFT_ROUTE_LOADING};
        strlcpy(result.callsign, requested, sizeof(result.callsign));
        esp_err_t error = ESP_ERR_TIMEOUT;
        if (network_gate_acquire_named("AIR ROUTE", portMAX_DELAY)) {
            error = fetch_route(requested, &result);
            network_gate_release();
        }
        if (error == ESP_OK) {
            result.status = AIRCRAFT_ROUTE_CURRENT;
            ESP_LOGI(TAG, "Route resolved for %s: %s to %s", requested,
                     result.origin_code, result.destination_code);
        } else {
            result.status = AIRCRAFT_ROUTE_ERROR;
            strlcpy(result.message, error == ESP_ERR_NOT_FOUND ? "ROUTE NOT PUBLISHED" :
                    "ROUTE LOOKUP UNAVAILABLE", sizeof(result.message));
            ESP_LOGW(TAG, "Route lookup for %s failed: %s", requested, esp_err_to_name(error));
        }
        xSemaphoreTake(lock, portMAX_DELAY);
        if (strcmp(latest_route->callsign, requested) == 0) *latest_route = result;
        bool again = pending_route_callsign[0] != '\0';
        if (!again) route_task_running = false;
        xSemaphoreGive(lock);
        if (!again) break;
    }
    vTaskDeleteWithCaps(NULL);
}

static void normalize_lookup(char output[20], const char *input)
{
    size_t length = 0;
    if (!input) input = "";
    for (; *input && length < 19; ++input) {
        unsigned char character = (unsigned char)*input;
        if (isalnum(character) || character == '-') output[length++] = (char)toupper(character);
    }
    output[length] = '\0';
}

static esp_err_t fetch_aircraft_identity(const char *query, aircraft_target_t *target)
{
    char url[160];
    snprintf(url, sizeof(url), "https://api.adsbdb.com/v0/aircraft/%s", query);
    response_buffer_t buffer = {
        .data = heap_caps_malloc(AIRCRAFT_ROUTE_RESPONSE_LIMIT + 1,
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        .capacity = AIRCRAFT_ROUTE_RESPONSE_LIMIT,
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = url, .event_handler = http_event, .user_data = &buffer,
        .timeout_ms = 10000, .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client) {
        esp_http_client_set_header(client, "Accept", "application/json");
        esp_http_client_set_header(client, "User-Agent", "MissionControl-ESP32/2.0");
    }
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code == 404) result = ESP_ERR_NOT_FOUND;
    else if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    cJSON *document = NULL;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0';
        document = cJSON_ParseWithLength(buffer.data, buffer.length);
        if (!document) result = ESP_ERR_INVALID_RESPONSE;
    }
    if (client) esp_http_client_cleanup(client);
    free(buffer.data);
    if (result != ESP_OK) return result;
    const cJSON *response = cJSON_GetObjectItemCaseSensitive(document, "response");
    const cJSON *aircraft = cJSON_GetObjectItemCaseSensitive(response, "aircraft");
    if (!cJSON_IsObject(aircraft)) { cJSON_Delete(document); return ESP_ERR_NOT_FOUND; }
    memset(target, 0, sizeof(*target));
    copy_text(target->hex, sizeof(target->hex), aircraft, "mode_s");
    copy_text(target->registration, sizeof(target->registration), aircraft, "registration");
    copy_text(target->type, sizeof(target->type), aircraft, "icao_type");
    copy_text(target->description, sizeof(target->description), aircraft, "type");
    copy_text(target->operator_name, sizeof(target->operator_name), aircraft, "registered_owner");
    cJSON_Delete(document);
    return target->hex[0] ? ESP_OK : ESP_ERR_NOT_FOUND;
}

static void merge_aircraft_identity(aircraft_target_t *live, const aircraft_target_t *identity)
{
    if (!live->hex[0]) strlcpy(live->hex, identity->hex, sizeof(live->hex));
    if (!live->registration[0])
        strlcpy(live->registration, identity->registration, sizeof(live->registration));
    if (!live->type[0]) strlcpy(live->type, identity->type, sizeof(live->type));
    if (!live->description[0])
        strlcpy(live->description, identity->description, sizeof(live->description));
    if (!live->operator_name[0])
        strlcpy(live->operator_name, identity->operator_name, sizeof(live->operator_name));
}

static void lookup_task(void *argument)
{
    (void)argument;
    aircraft_snapshot_t *snapshot = heap_caps_calloc(1, sizeof(*snapshot),
                                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    while (true) {
        char query[20];
        xSemaphoreTake(lock, portMAX_DELAY);
        strlcpy(query, pending_lookup_query, sizeof(query));
        pending_lookup_query[0] = '\0';
        if (!query[0]) lookup_task_running = false;
        xSemaphoreGive(lock);
        if (!query[0]) break;

        aircraft_lookup_result_t result = {.status = AIRCRAFT_LOOKUP_LOADING};
        strlcpy(result.query, query, sizeof(result.query));
        esp_err_t identity_error = ESP_ERR_TIMEOUT, live_error = ESP_ERR_TIMEOUT;
        aircraft_target_t identity = {0};
        if (snapshot && network_gate_acquire_named("AIR LOOKUP", pdMS_TO_TICKS(30000))) {
            identity_error = fetch_aircraft_identity(query, &identity);
            char url[180];
            char normalized[8];
            if (identity.hex[0])
                snprintf(url, sizeof(url), "https://api.adsb.lol/v2/icao/%s", identity.hex);
            else if(ah_normalize(query,normalized))
                snprintf(url,sizeof(url),"https://api.adsb.lol/v2/icao/%s",normalized);
            else
                snprintf(url, sizeof(url), "https://api.adsb.lol/v2/registration/%s", query);
            memset(snapshot, 0, sizeof(*snapshot));
            live_error = fetch_source(url, "ADSB.LOL LOOKUP", snapshot);
            network_gate_release();
        }
        int match=-1;
        if(live_error==ESP_OK&&snapshot)for(unsigned i=0;i<snapshot->target_count;i++){aircraft_target_t *t=&snapshot->targets[i];if(t->position_valid&&((identity.hex[0]&&!strcasecmp(identity.hex,t->hex))||(!identity.hex[0]&&(!strcasecmp(query,t->hex)||!strcasecmp(query,t->registration))))){match=(int)i;break;}}
        if (match>=0) {
            result.target = snapshot->targets[match];
            if (identity_error == ESP_OK) merge_aircraft_identity(&result.target, &identity);
            result.live_position = true;
            result.status = AIRCRAFT_LOOKUP_CURRENT;
            strlcpy(result.message, "LIVE POSITION AVAILABLE", sizeof(result.message));
        } else if (identity_error == ESP_OK) {
            result.target = identity;
            result.status = AIRCRAFT_LOOKUP_CURRENT;
            strlcpy(result.message, "IDENTIFIED / NOT CURRENTLY OBSERVED",
                    sizeof(result.message));
        } else if (identity_error == ESP_ERR_NOT_FOUND &&
                   (live_error == ESP_ERR_NOT_FOUND || live_error == ESP_OK)) {
            result.status = AIRCRAFT_LOOKUP_NOT_FOUND;
            strlcpy(result.message, "AIRCRAFT NOT FOUND", sizeof(result.message));
        } else {
            result.status = AIRCRAFT_LOOKUP_ERROR;
            strlcpy(result.message, "LOOKUP SERVICE UNAVAILABLE", sizeof(result.message));
        }
        result.fetched_at_utc = time(NULL);
        if(result.live_position)aircraft_history_offer(&result.target,result.fetched_at_utc,"ADSB.LOL LOOKUP",AH_SOURCE_LOOKUP,aircraft_service_is_favorite(result.target.hex),true);
        xSemaphoreTake(lock, portMAX_DELAY);
        if (!strcmp(latest_lookup->query, query)) *latest_lookup = result;
        bool again = pending_lookup_query[0] != '\0';
        if (!again) lookup_task_running = false;
        xSemaphoreGive(lock);
        if (!again) break;
    }
    free(snapshot);
    vTaskDeleteWithCaps(NULL);
}

static void publish(aircraft_status_t status, esp_err_t error, const aircraft_snapshot_t *snapshot)
{
    if (!lock || !latest) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (snapshot && status == AIRCRAFT_CACHED &&
        !snapshot_cache_should_restore(latest->snapshot.schema_version != 0,
            latest->snapshot.fetched_at_utc, snapshot->fetched_at_utc)) {
        /* A failed refresh may consult persistent storage, but it must never
         * replace a newer in-memory picture with an older cached snapshot. */
        snapshot = NULL;
    }
    latest->status = status; latest->last_error = error;
    if (snapshot) {
        latest->snapshot = *snapshot;
        latest->snapshot_revision++;
        if (status == AIRCRAFT_CURRENT) record_tracks(snapshot);
    }
    xSemaphoreGive(lock);
    if(snapshot&&status==AIRCRAFT_CURRENT)for(unsigned i=0;i<snapshot->target_count&&i<AIRCRAFT_MAX_TARGETS;i++)aircraft_history_offer(&snapshot->targets[i],snapshot->fetched_at_utc,snapshot->provider,AH_SOURCE_REGIONAL,aircraft_service_is_favorite(snapshot->targets[i].hex),true);
}

static void cache_save(const aircraft_snapshot_t *snapshot)
{
    esp_err_t result = sd_storage_write_blob(AIRCRAFT_CACHE_FILE, snapshot, sizeof(*snapshot));
    if (result != ESP_OK)
        ESP_LOGW(TAG, "Aircraft cache save failed: %s", esp_err_to_name(result));
}

static bool cache_load(aircraft_snapshot_t *snapshot)
{
    return sd_storage_read_blob(AIRCRAFT_CACHE_FILE, snapshot, sizeof(*snapshot)) == ESP_OK &&
           snapshot->schema_version == AIRCRAFT_SCHEMA;
}

static void watch_message(const char *text,int64_t next){xSemaphoreTake(lock,portMAX_DELAY);strlcpy(watch_status.message,text,sizeof(watch_status.message));watch_status.next_check_utc=next;xSemaphoreGive(lock);}
static void fleet_watch_task(void *unused){
 (void)unused;aw_schedule_t schedule;aw_init(&schedule,esp_timer_get_time()/1000);int64_t maintained_day=0;
 for(;;){
  uint64_t now_ms=esp_timer_get_time()/1000;int64_t now=time(NULL);aircraft_history_status_t history={0};sd_storage_status_t card={0};
  char favorites[AW_MAX][9]={0};unsigned count=aircraft_service_copy_favorites(favorites,AW_MAX);aw_sync(&schedule,favorites,count,now_ms);
  if(now<=1704067200){watch_message("Waiting for clock",0);goto later;}
  if(!aircraft_history_status(&history)||!history.enabled){watch_message("Watch paused / saving disabled",0);goto later;}
  if(sd_storage_status(&card)!=ESP_OK||!card.mounted){watch_message("Watch paused / SD unavailable",0);goto later;}
  if(maintained_day!=now/86400&&aircraft_history_maintenance()==ESP_OK)maintained_day=now/86400;
  if(history.paused&&history.error==ESP_ERR_NO_MEM){watch_message("Watch paused / archive budget full",0);goto later;}
  if(!count){watch_message("No saved aircraft",0);goto later;}
  uint64_t next=aw_next(&schedule);if(!next){watch_message("No valid aircraft identities",0);goto later;}watch_message("Background watch / every 30 min",next?now+(next>now_ms?(next-now_ms)/1000:0):0);
  int due=aw_due(&schedule,now_ms);if(due<0)goto later;
  // Register as a waiter so a long-lived AIS stream yields its shared slot.
  if(network_gate_waiting()||!network_gate_acquire_named("FLEET WATCH",pdMS_TO_TICKS(30000)))goto later;
  size_t internal=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),block=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  if(internal<AIRCRAFT_MIN_INTERNAL_FREE||block<AIRCRAFT_MIN_INTERNAL_BLOCK){network_gate_release();watch_message("Watch waiting / memory reserve",0);goto later;}
  aircraft_snapshot_t *snapshot=heap_caps_calloc(1,sizeof(*snapshot),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!snapshot){network_gate_release();goto later;}
  char hex[8];memcpy(hex,schedule.entries[due].hex,8);char url[128];snprintf(url,sizeof(url),"https://api.adsb.lol/v2/icao/%s",hex);
  esp_err_t error=fetch_source(url,"ADSB.LOL WATCH",snapshot);network_gate_release();bool observed=false;
  // Check identity and receipt age explicitly. No cached/manual lookup result
  // is changed, and a missing transmission never becomes a fabricated fix.
  if(error==ESP_OK&&aircraft_service_is_favorite(hex))for(unsigned i=0;i<snapshot->target_count;i++){
   aircraft_target_t *t=&snapshot->targets[i];if(strcasecmp(t->hex,hex)||!t->position_valid||!t->position_age_valid||!isfinite(t->seen_seconds)||t->seen_seconds<0||t->seen_seconds>300)continue;
   aircraft_history_offer(t,snapshot->fetched_at_utc,"ADSB.LOL WATCH",AH_SOURCE_SCHEDULED,true,true);
   xSemaphoreTake(lock,portMAX_DELAY);record_tracks(snapshot);xSemaphoreGive(lock);observed=true;break;
  }
  free(snapshot);now=time(NULL);aw_complete(&schedule,due,esp_timer_get_time()/1000);
  xSemaphoreTake(lock,portMAX_DELAY);watch_status.last_check_utc=now;watch_status.checks++;watch_status.positions+=observed;strlcpy(watch_status.last_hex,hex,sizeof(watch_status.last_hex));strlcpy(watch_status.message,error!=ESP_OK?"Feed unavailable / retry next interval":observed?"Fresh position queued for SD":"Not observed / last fix retained",sizeof(watch_status.message));xSemaphoreGive(lock);
  ESP_LOGI(TAG,"Fleet Watch %s: %s",hex,error!=ESP_OK?"feed unavailable":observed?"fresh position queued":"no fresh position");
 later:vTaskDelay(pdMS_TO_TICKS(15000));
 }
}
bool aircraft_service_fleet_watch_status(aircraft_fleet_watch_status_t *out){if(!out||!lock||xSemaphoreTake(lock,0)!=pdTRUE)return false;*out=watch_status;xSemaphoreGive(lock);return true;}
static void aircraft_task(void *argument)
{
    (void)argument;
    /* Hosted Wi-Fi has a small internal SDIO receive pool. Stagger this
     * request behind weather and solar instead of starting every TLS client
     * in the same scheduler tick. */
    vTaskDelay(pdMS_TO_TICKS(18000));
    aircraft_snapshot_t *snapshot = heap_caps_calloc(1, sizeof(*snapshot),
                                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    aircraft_snapshot_t *alternate = heap_caps_calloc(1, sizeof(*alternate),
                                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!snapshot || !alternate) {
        free(snapshot); free(alternate);
        publish(AIRCRAFT_ERROR, ESP_ERR_NO_MEM, NULL);
        running = false;
        vTaskDeleteWithCaps(NULL);
    }
    while (true) {
        publish(AIRCRAFT_LOADING, ESP_OK, NULL);
        char primary[180], fallback[180];
        snprintf(primary, sizeof(primary), "https://api.adsb.lol/v2/point/%.5f/%.5f/25", center_latitude, center_longitude);
        snprintf(fallback, sizeof(fallback), "https://opendata.adsb.fi/api/v3/lat/%.5f/lon/%.5f/dist/25", center_latitude, center_longitude);
        if (!network_gate_acquire_named("AIRCRAFT", portMAX_DELAY)) continue;
        size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        size_t internal_block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (internal_free < AIRCRAFT_MIN_INTERNAL_FREE ||
            internal_block < AIRCRAFT_MIN_INTERNAL_BLOCK) {
            /* ESP-TLS/LwIP require a small amount of genuinely internal RAM
             * even when their large buffers live in PSRAM.  A failed LwIP
             * per-thread semaphore allocation is not recoverable on this IDF
             * version, so defer the refresh instead of risking a reboot. */
            ESP_LOGW(TAG, "Aircraft refresh deferred: internal free=%u, largest=%u",
                     (unsigned)internal_free, (unsigned)internal_block);
            network_gate_release();
            publish(AIRCRAFT_CACHED, ESP_ERR_NO_MEM, NULL);
            vTaskDelay(pdMS_TO_TICKS(30000));
            continue;
        }
        ESP_LOGI(TAG, "Aircraft TLS budget: internal free=%u, largest=%u",
                 (unsigned)internal_free, (unsigned)internal_block);
        esp_err_t result = fetch_source(primary, "ADSB.LOL", snapshot);
        if (result != ESP_OK || snapshot->target_count == 0) {
            esp_err_t fallback_result = fetch_source(fallback, "ADSB.FI", alternate);
            if (fallback_result == ESP_OK) { *snapshot = *alternate; result = ESP_OK; }
        }
        network_gate_release();
        if (result == ESP_OK) {
            cache_save(snapshot); publish(AIRCRAFT_CURRENT, ESP_OK, snapshot);
            save_tracks_if_due(snapshot->fetched_at_utc);
            ESP_LOGI(TAG, "%u/%u aircraft tracked via %s", snapshot->target_count, snapshot->reported_count, snapshot->provider);
        } else {
            if (cache_load(alternate)) publish(AIRCRAFT_CACHED, result, alternate);
            else publish(AIRCRAFT_ERROR, result, NULL);
        }
        ESP_LOGI(TAG, "Aircraft task stack reserve: %u bytes",
                 (unsigned)(uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t)));
        vTaskDelay(pdMS_TO_TICKS((result == ESP_OK ? AIRCRAFT_REFRESH_SECONDS : AIRCRAFT_RETRY_SECONDS) * 1000U));
    }
}

esp_err_t aircraft_service_init(void)
{
    aircraft_history_init();
    if (lock && latest && latest_route && latest_lookup) return ESP_OK;
    latest = heap_caps_calloc(1, sizeof(*latest), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!latest) return ESP_ERR_NO_MEM;
    latest_route = heap_caps_calloc(1, sizeof(*latest_route),
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!latest_route) { free(latest); latest = NULL; return ESP_ERR_NO_MEM; }
    latest_lookup = heap_caps_calloc(1, sizeof(*latest_lookup),
                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!latest_lookup) {
        free(latest_route); latest_route = NULL; free(latest); latest = NULL;
        return ESP_ERR_NO_MEM;
    }
    tracks = heap_caps_calloc(AIRCRAFT_MAX_TARGETS, sizeof(*tracks),
                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!tracks) {
        free(latest_lookup); latest_lookup = NULL; free(latest_route); latest_route = NULL;
        free(latest); latest = NULL; return ESP_ERR_NO_MEM;
    }
    lock = xSemaphoreCreateMutex();
    if (!lock) {
        free(tracks); tracks = NULL; free(latest_lookup); latest_lookup = NULL;
        free(latest_route); latest_route = NULL; free(latest); latest = NULL;
        return ESP_ERR_NO_MEM;
    }
    latest->status = AIRCRAFT_IDLE;
    /* Traffic snapshots are far too large and frequently updated for NVS.
     * Remove the legacy blob now that this cache lives on the SD card. */
    nvs_handle_t legacy;
    if (nvs_open("aircraft", NVS_READWRITE, &legacy) == ESP_OK) {
        if (nvs_erase_key(legacy, "traffic_v1") == ESP_OK) nvs_commit(legacy);
        nvs_close(legacy);
    }
    load_preferences();
    load_tracks();
    aircraft_snapshot_t *cached = heap_caps_calloc(1, sizeof(*cached),
                                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (cached && cache_load(cached)) publish(AIRCRAFT_CACHED, ESP_OK, cached);
    free(cached);
    return ESP_OK;
}

esp_err_t aircraft_service_start(double latitude, double longitude)
{
    esp_err_t init_result = aircraft_service_init();
    if (init_result != ESP_OK) return init_result;
    center_latitude = latitude; center_longitude = longitude;
    if(!fleet_watch_running)fleet_watch_running=xTaskCreateWithCaps(fleet_watch_task,"fleet_watch",8192,NULL,2,NULL,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
    if (running) return ESP_OK;
    running = xTaskCreateWithCaps(aircraft_task, "aircraft", 8192, NULL, 3, NULL,
                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    return running ? ESP_OK : ESP_ERR_NO_MEM;
}

bool aircraft_service_copy_latest(aircraft_result_t *result)
{
    if (!result || !lock || !latest) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = *latest;
    xSemaphoreGive(lock);
    return true;
}

bool aircraft_service_peek(aircraft_status_t *status, int64_t *fetched_at_utc,
                           uint32_t *snapshot_revision)
{
    if (!lock || !latest) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    if (status) *status = latest->status;
    if (fetched_at_utc) *fetched_at_utc = latest->snapshot.fetched_at_utc;
    if (snapshot_revision) *snapshot_revision = latest->snapshot_revision;
    xSemaphoreGive(lock);
    return true;
}

size_t aircraft_service_copy_track(const char *hex, aircraft_track_point_t *points,
                                   size_t capacity)
{
    if (!hex || !hex[0] || !points || !capacity || !lock || !tracks) return 0;
    size_t copied = 0;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return 0;
    for (size_t i = 0; i < AIRCRAFT_MAX_TARGETS; ++i) {
        if (strcmp(tracks[i].hex, hex) != 0) continue;
        copied = tracks[i].count < capacity ? tracks[i].count : capacity;
        memcpy(points, &tracks[i].points[tracks[i].count - copied],
               copied * sizeof(*points));
        break;
    }
    xSemaphoreGive(lock);
    return copied;
}

bool aircraft_service_is_favorite(const char *hex)
{
    if (!hex || !hex[0] || !lock) return false;
    bool favorite = false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    for (size_t i = 0; i < AIRCRAFT_FAVORITES_MAX; ++i)
        if (strcasecmp(preferences.favorites[i].hex, hex) == 0) { favorite = true; break; }
    xSemaphoreGive(lock);
    return favorite;
}

esp_err_t aircraft_service_set_favorite(const char *hex, bool favorite)
{
    if (!hex || !hex[0] || !lock) return ESP_ERR_INVALID_ARG;
    esp_err_t result = ESP_OK;
    xSemaphoreTake(lock, portMAX_DELAY);
    size_t existing = AIRCRAFT_FAVORITES_MAX, empty = AIRCRAFT_FAVORITES_MAX;
    for (size_t i = 0; i < AIRCRAFT_FAVORITES_MAX; ++i) {
        if (strcasecmp(preferences.favorites[i].hex, hex) == 0) existing = i;
        if (!preferences.favorites[i].hex[0] && empty == AIRCRAFT_FAVORITES_MAX) empty = i;
    }
    if (favorite && existing == AIRCRAFT_FAVORITES_MAX) {
        if (empty == AIRCRAFT_FAVORITES_MAX) result = ESP_ERR_NO_MEM;
        else strlcpy(preferences.favorites[empty].hex, hex,
                     sizeof(preferences.favorites[empty].hex));
    } else if (!favorite && existing < AIRCRAFT_FAVORITES_MAX) {
        memset(&preferences.favorites[existing], 0, sizeof(preferences.favorites[existing]));
    }
    xSemaphoreGive(lock);
    return result == ESP_OK ? save_preferences() : result;
}

size_t aircraft_service_copy_favorites(char favorites[][9], size_t capacity)
{
    if (!favorites || !capacity || !lock) return 0;
    size_t count = 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    for (size_t i = 0; i < AIRCRAFT_FAVORITES_MAX && count < capacity; ++i) {
        if (!preferences.favorites[i].hex[0]) continue;
        strlcpy(favorites[count++], preferences.favorites[i].hex, 9);
    }
    xSemaphoreGive(lock);
    return count;
}

esp_err_t aircraft_service_set_favorite_target(const aircraft_target_t *target, bool favorite)
{
    if (!target || !target->hex[0] || !lock) return ESP_ERR_INVALID_ARG;
    esp_err_t result = ESP_OK;
    xSemaphoreTake(lock, portMAX_DELAY);
    size_t existing = AIRCRAFT_FAVORITES_MAX, empty = AIRCRAFT_FAVORITES_MAX;
    for (size_t i = 0; i < AIRCRAFT_FAVORITES_MAX; ++i) {
        if (!strcasecmp(preferences.favorites[i].hex, target->hex)) existing = i;
        if (!preferences.favorites[i].hex[0] && empty == AIRCRAFT_FAVORITES_MAX) empty = i;
    }
    size_t slot = existing;
    if (favorite && slot == AIRCRAFT_FAVORITES_MAX) slot = empty;
    if (favorite && slot == AIRCRAFT_FAVORITES_MAX) result = ESP_ERR_NO_MEM;
    else if (favorite) {
        aircraft_favorite_t *record = &preferences.favorites[slot];
        strlcpy(record->hex, target->hex, sizeof(record->hex));
        if (target->registration[0])
            strlcpy(record->registration, target->registration, sizeof(record->registration));
        if (target->type[0]) strlcpy(record->type, target->type, sizeof(record->type));
        if (target->operator_name[0])
            strlcpy(record->operator_name, target->operator_name, sizeof(record->operator_name));
    } else if (existing < AIRCRAFT_FAVORITES_MAX) {
        memset(&preferences.favorites[existing], 0, sizeof(preferences.favorites[existing]));
    }
    xSemaphoreGive(lock);
    if(result==ESP_OK)result=save_preferences();
    if(result==ESP_OK&&favorite){aircraft_lookup_result_t query;if(aircraft_service_copy_lookup(&query)&&query.live_position&&!strcasecmp(query.target.hex,target->hex)&&time(NULL)-query.fetched_at_utc<=60)aircraft_history_offer(&query.target,query.fetched_at_utc,"ADSB.LOL LOOKUP",AH_SOURCE_LOOKUP,true,true);
      aircraft_result_t *live=heap_caps_malloc(sizeof(*live),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(live){if(aircraft_service_copy_latest(live)&&live->status==AIRCRAFT_CURRENT&&time(NULL)-live->snapshot.fetched_at_utc<=60)for(unsigned i=0;i<live->snapshot.target_count;i++)if(!strcasecmp(live->snapshot.targets[i].hex,target->hex))aircraft_history_offer(&live->snapshot.targets[i],live->snapshot.fetched_at_utc,live->snapshot.provider,AH_SOURCE_REGIONAL,true,true);free(live);}}
    return result;
}

esp_err_t aircraft_service_set_favorite_label(const char *hex, const char *friendly_name)
{
    if (!hex || !hex[0] || !lock) return ESP_ERR_INVALID_ARG;
    char clean[28] = {0};
    size_t length = 0;
    if (!friendly_name) friendly_name = "";
    while (*friendly_name && isspace((unsigned char)*friendly_name)) friendly_name++;
    for (; *friendly_name && length < sizeof(clean) - 1; ++friendly_name) {
        unsigned char character = (unsigned char)*friendly_name;
        if (character >= 32 && character < 127) clean[length++] = (char)character;
    }
    while (length && isspace((unsigned char)clean[length - 1])) clean[--length] = '\0';
    bool found = false;
    xSemaphoreTake(lock, portMAX_DELAY);
    for (size_t i = 0; i < AIRCRAFT_FAVORITES_MAX; ++i) {
        if (strcasecmp(preferences.favorites[i].hex, hex) != 0) continue;
        strlcpy(preferences.favorites[i].friendly_name, clean,
                sizeof(preferences.favorites[i].friendly_name));
        found = true;
        break;
    }
    xSemaphoreGive(lock);
    return found ? save_preferences() : ESP_ERR_NOT_FOUND;
}

size_t aircraft_service_copy_favorite_records(aircraft_favorite_t *favorites, size_t capacity)
{
    if (!favorites || !capacity || !lock) return 0;
    size_t count = 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    for (size_t i = 0; i < AIRCRAFT_FAVORITES_MAX && count < capacity; ++i) {
        if (!preferences.favorites[i].hex[0]) continue;
        favorites[count++] = preferences.favorites[i];
    }
    xSemaphoreGive(lock);
    return count;
}

esp_err_t aircraft_service_request_route(const char *callsign)
{
    if (!lock || !latest_route) return ESP_ERR_INVALID_STATE;
    char normalized[12];
    normalize_callsign(normalized, callsign);
    if (!normalized[0]) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (strcmp(latest_route->callsign, normalized) == 0 &&
        (latest_route->status == AIRCRAFT_ROUTE_LOADING ||
         latest_route->status == AIRCRAFT_ROUTE_CURRENT)) {
        xSemaphoreGive(lock);
        return ESP_OK;
    }
    memset(latest_route, 0, sizeof(*latest_route));
    latest_route->status = AIRCRAFT_ROUTE_LOADING;
    strlcpy(latest_route->callsign, normalized, sizeof(latest_route->callsign));
    strlcpy(pending_route_callsign, normalized, sizeof(pending_route_callsign));
    bool create = !route_task_running;
    if (create) route_task_running = true;
    xSemaphoreGive(lock);
    if (create && xTaskCreateWithCaps(route_task, "air_route", 7168, NULL, 3, NULL,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        xSemaphoreTake(lock, portMAX_DELAY);
        route_task_running = false;
        latest_route->status = AIRCRAFT_ROUTE_ERROR;
        strlcpy(latest_route->message, "ROUTE LOOKUP UNAVAILABLE", sizeof(latest_route->message));
        xSemaphoreGive(lock);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool aircraft_service_copy_route(aircraft_route_result_t *result)
{
    if (!result || !lock || !latest_route) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = *latest_route;
    xSemaphoreGive(lock);
    return true;
}

esp_err_t aircraft_service_request_lookup(const char *registration_or_hex)
{
    esp_err_t init_result = aircraft_service_init();
    if (init_result != ESP_OK) return init_result;
    char normalized[20]; normalize_lookup(normalized, registration_or_hex);
    if (!normalized[0]) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    memset(latest_lookup, 0, sizeof(*latest_lookup));
    latest_lookup->status = AIRCRAFT_LOOKUP_LOADING;
    strlcpy(latest_lookup->query, normalized, sizeof(latest_lookup->query));
    strlcpy(pending_lookup_query, normalized, sizeof(pending_lookup_query));
    bool create = !lookup_task_running;
    if (create) lookup_task_running = true;
    xSemaphoreGive(lock);
    if (create && xTaskCreateWithCaps(lookup_task, "air_lookup", 8192, NULL, 3, NULL,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        xSemaphoreTake(lock, portMAX_DELAY);
        lookup_task_running = false;
        latest_lookup->status = AIRCRAFT_LOOKUP_ERROR;
        strlcpy(latest_lookup->message, "COULD NOT START LOOKUP", sizeof(latest_lookup->message));
        xSemaphoreGive(lock);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool aircraft_service_copy_lookup(aircraft_lookup_result_t *result)
{
    if (!result || !lock || !latest_lookup) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = *latest_lookup;
    xSemaphoreGive(lock);
    return true;
}
