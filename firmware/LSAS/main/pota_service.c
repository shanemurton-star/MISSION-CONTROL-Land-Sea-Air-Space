#include "pota_service.h"
#include "spotting_service.h"
#include "map_tile_owner.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "snapshot_policy.h"
#include <strings.h>
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "network_gate.h"
#include "nvs.h"
#include "sd_storage.h"

#define POTA_SCHEMA 1U
#define POTA_RESPONSE_LIMIT (384U * 1024U)
#define POTA_REFRESH_SECONDS (15U * 60U)
#define POTA_RETRY_SECONDS 90U
#define POTA_CACHE_FILE "pota/spots_v1.bin"
#define POTA_PROFILE_SCHEMA 1U
#define POTA_PROFILE_RESPONSE_LIMIT (8U * 1024U)
#define POTA_PROFILE_REFRESH_SECONDS (60U * 60U)
#define POTA_PROFILE_CACHE_FILE "pota/profile_v1.bin"
#define POTA_MAP_TILE_LIMIT (160U * 1024U)
#define POTA_MAP_CACHE_SECONDS (30LL * 24LL * 60LL * 60LL)
#define POTA_MAP_CACHE_MAGIC 0x504F5441U
#define POTA_MAP_CACHE_VERSION 1U

static const char *TAG = "pota_service";
static const char *URL = "https://api.pota.app/spot/activator";
static SemaphoreHandle_t lock;
static pota_result_t latest;
static bool running;
static feed_timing_t feed_schedule;
static feed_action_t feed_progress;
static void feed_phase(feed_action_t);
static pota_profile_result_t profile_latest;
static bool profile_running;
static int64_t profile_next_attempt_ms;
static char profile_requested_callsign[20];
static bool map_running;
static uint32_t map_generation_counter;
static pota_map_result_t map_latest;
_Static_assert(POTA_MAP_MAX_TILES <= MAP_TILE_OWNER_CAPACITY, "Map owner capacity");
static map_tile_owner_t *map_owner;
static uint16_t map_server_x[POTA_MAP_MAX_TILES];
static uint16_t map_server_y[POTA_MAP_MAX_TILES];
static double map_left_world_pixel;
static double map_top_world_pixel;
static double map_center_world_x;
static double map_requested_latitude;
static double map_requested_longitude;
static double home_latitude = 42.7900;
static double home_longitude = -83.6300;

typedef struct { char *data; size_t length; size_t capacity; bool overflow; } response_buffer_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t zoom;
    uint8_t reserved;
    uint16_t tile_x;
    uint16_t tile_y;
    int64_t fetched_at_utc;
    uint32_t data_size;
} pota_map_cache_header_t;

typedef struct {
    uint8_t *allocation;
    uint8_t *data;
    size_t length;
    size_t capacity;
    bool overflow;
} tile_buffer_t;

static esp_err_t http_event(esp_http_client_event_t *event)
{
    response_buffer_t *buffer = event->user_data;
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) return ESP_OK;
    size_t available = buffer->capacity - buffer->length;
    if ((size_t)event->data_len > available) { buffer->overflow = true; return ESP_FAIL; }
    memcpy(buffer->data + buffer->length, event->data, event->data_len);
    buffer->length += event->data_len;
    return ESP_OK;
}

static esp_err_t tile_http_event(esp_http_client_event_t *event)
{
    tile_buffer_t *buffer = event->user_data;
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) return ESP_OK;
    size_t available = buffer->capacity - buffer->length;
    if ((size_t)event->data_len > available) { buffer->overflow = true; return ESP_FAIL; }
    memcpy(buffer->data + buffer->length, event->data, event->data_len);
    buffer->length += event->data_len;
    return ESP_OK;
}

static double longitude_to_world_pixel(double longitude, uint8_t zoom)
{
    const double scale = (double)(POTA_MAP_TILE_SIZE << zoom);
    return (longitude + 180.0) / 360.0 * scale;
}

static double latitude_to_world_pixel(double latitude, uint8_t zoom)
{
    if (latitude > 85.05112878) latitude = 85.05112878;
    if (latitude < -85.05112878) latitude = -85.05112878;
    const double value = latitude * (M_PI / 180.0);
    const double scale = (double)(POTA_MAP_TILE_SIZE << zoom);
    return (1.0 - asinh(tan(value)) / M_PI) * 0.5 * scale;
}

static void map_cache_name(char *name, size_t size, uint16_t tile_x, uint16_t tile_y)
{
    snprintf(name, size, "pota/map_z%u_%u_%u.bin", map_latest.zoom, tile_x, tile_y);
}

static void free_map_tiles(void)
{
    map_tile_owner_release(map_owner);
    map_owner = NULL;
    for (size_t i = 0; i < POTA_MAP_MAX_TILES; ++i) {
        map_latest.tiles[i].data = NULL;
        map_latest.tiles[i].size = 0;
    }
}

static bool publish_map_tile(size_t index, void *allocation, const uint8_t *data, size_t size)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    bool adopted = map_tile_owner_adopt(map_owner, index, allocation);
    if (adopted) {
        map_latest.tiles[index].data = data;
        map_latest.tiles[index].size = size;
    }
    xSemaphoreGive(lock);
    return adopted;
}

static bool load_cached_map_tile(size_t index)
{
    char name[48]; map_cache_name(name, sizeof(name), map_server_x[index], map_server_y[index]);
    size_t file_size = 0;
    if (sd_storage_blob_size(name, &file_size) != ESP_OK ||
        file_size <= sizeof(pota_map_cache_header_t) ||
        file_size > sizeof(pota_map_cache_header_t) + POTA_MAP_TILE_LIMIT) return false;
    uint8_t *allocation = heap_caps_malloc(file_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!allocation || sd_storage_read_blob(name, allocation, file_size) != ESP_OK) {
        free(allocation); return false;
    }
    const pota_map_cache_header_t *header = (const pota_map_cache_header_t *)allocation;
    time_t now = time(NULL);
    bool valid = header->magic == POTA_MAP_CACHE_MAGIC &&
        header->version == POTA_MAP_CACHE_VERSION && header->zoom == map_latest.zoom &&
        header->tile_x == map_server_x[index] && header->tile_y == map_server_y[index] &&
        header->data_size == file_size - sizeof(*header) &&
        header->fetched_at_utc > 0 && now >= header->fetched_at_utc &&
        (int64_t)now - header->fetched_at_utc <= POTA_MAP_CACHE_SECONDS;
    if (!valid) { free(allocation); return false; }
    if (!publish_map_tile(index, allocation, allocation + sizeof(*header), header->data_size)) {
        free(allocation);
        return false;
    }
    return true;
}

static esp_err_t download_map_tile(size_t index)
{
    size_t allocation_size = sizeof(pota_map_cache_header_t) + POTA_MAP_TILE_LIMIT;
    uint8_t *allocation = heap_caps_malloc(allocation_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!allocation) return ESP_ERR_NO_MEM;
    tile_buffer_t buffer = {
        .allocation = allocation,
        .data = allocation + sizeof(pota_map_cache_header_t),
        .capacity = POTA_MAP_TILE_LIMIT,
    };
    char url[128];
    snprintf(url, sizeof(url), "https://tile.openstreetmap.org/%u/%u/%u.png",
             map_latest.zoom, map_server_x[index], map_server_y[index]);
    esp_http_client_config_t config = {
        .url = url, .event_handler = tile_http_event, .user_data = &buffer,
        .timeout_ms = 15000, .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "MissionControl-ESP32/2.1 (+https://github.com/shanemurton-star/MissionControl)"
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && (buffer.overflow || !buffer.length)) result = ESP_ERR_INVALID_SIZE;
    if (client) esp_http_client_cleanup(client);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Map tile %u/%u/%u failed: %s (HTTP %d)", map_latest.zoom,
                 map_server_x[index], map_server_y[index], esp_err_to_name(result), code);
        free(allocation); return result;
    }
    pota_map_cache_header_t *header = (pota_map_cache_header_t *)allocation;
    *header = (pota_map_cache_header_t) {
        .magic = POTA_MAP_CACHE_MAGIC, .version = POTA_MAP_CACHE_VERSION,
        .zoom = map_latest.zoom, .tile_x = map_server_x[index], .tile_y = map_server_y[index],
        .fetched_at_utc = time(NULL), .data_size = buffer.length,
    };
    char name[48]; map_cache_name(name, sizeof(name), map_server_x[index], map_server_y[index]);
    esp_err_t cache_result = sd_storage_write_blob(name, allocation, sizeof(*header) + buffer.length);
    if (cache_result != ESP_OK)
        ESP_LOGW(TAG, "Could not cache map tile on SD: %s", esp_err_to_name(cache_result));
    if (!publish_map_tile(index, allocation, buffer.data, buffer.length)) {
        free(allocation);
        return ESP_ERR_INVALID_STATE;
    }
    return ESP_OK;
}

static double radians(double degrees) { return degrees * (M_PI / 180.0); }

static float distance_miles(double latitude, double longitude)
{
    double dlat = radians(latitude - home_latitude);
    double dlon = radians(longitude - home_longitude);
    double a = sin(dlat / 2) * sin(dlat / 2) + cos(radians(home_latitude)) *
               cos(radians(latitude)) * sin(dlon / 2) * sin(dlon / 2);
    return (float)(3958.7613 * 2.0 * atan2(sqrt(a), sqrt(1.0 - a)));
}

static float bearing_degrees(double latitude, double longitude)
{
    double lat1 = radians(home_latitude), lat2 = radians(latitude);
    double dlon = radians(longitude - home_longitude);
    double value = atan2(sin(dlon) * cos(lat2),
                         cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dlon));
    double degrees = value * 180.0 / M_PI;
    return (float)(degrees < 0.0 ? degrees + 360.0 : degrees);
}

static void copy_json_text(const cJSON *object, const char *key, char *target, size_t size)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    if (cJSON_IsString(value) && value->valuestring) strlcpy(target, value->valuestring, size);
    else if (cJSON_IsNumber(value)) snprintf(target, size, "%.0f", value->valuedouble);
}

static double json_number(const cJSON *object, const char *key)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    if (cJSON_IsNumber(value)) return value->valuedouble;
    if (cJSON_IsString(value) && value->valuestring) return strtod(value->valuestring, NULL);
    return 0.0;
}

static uint32_t json_unsigned(const cJSON *object, const char *key)
{
    double value = json_number(object, key);
    return value > 0.0 ? (uint32_t)value : 0U;
}

static void insert_nearest(pota_snapshot_t *snapshot, const pota_spot_t *spot)
{
    size_t index = snapshot->spot_count;
    if (index < POTA_MAX_SPOTS) snapshot->spot_count++;
    else {
        index = POTA_MAX_SPOTS - 1;
        if (spot->distance_miles >= snapshot->spots[index].distance_miles) return;
    }
    while (index > 0 && spot->distance_miles < snapshot->spots[index - 1].distance_miles) {
        snapshot->spots[index] = snapshot->spots[index - 1];
        index--;
    }
    snapshot->spots[index] = *spot;
}

/* Spotting must not turn absent/malformed coordinates into a Gulf-of-Guinea
 * station. The older POTA nearest-park model remains unchanged. */
static float spotting_coordinate(const cJSON *object, const char *key, double limit)
{
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(object,key);
    double number=NAN;
    if(cJSON_IsNumber(v))number=v->valuedouble;
    else if(cJSON_IsString(v)&&v->valuestring&&v->valuestring[0]){
        char *end;number=strtod(v->valuestring,&end);
        if(*end)number=NAN;
    }
    return isfinite(number)&&fabs(number)<=limit?(float)number:NAN;
}
static uint64_t spotting_provider_id(const cJSON *object)
{
    double n=json_number(object,"spotId");
    return isfinite(n)&&n>0&&n<=9007199254740991.0?(uint64_t)n:0;
}
/* Parse one object at a time. The public feed can contain hundreds of spots;
 * retaining a full cJSON tree would briefly consume the internal heap needed
 * by ESP-Hosted Wi-Fi and touch. */
static esp_err_t parse_feed(char *data, size_t length, pota_snapshot_t *snapshot)
{
    size_t start = 0;
    bool quoted = false, escaped = false;
    unsigned depth = 0, spotting_count = 0;
    for (size_t i = 0; i < length; ++i) {
        char ch = data[i];
        if (quoted) {
            if (escaped) escaped = false;
            else if (ch == '\\') escaped = true;
            else if (ch == '"') quoted = false;
            continue;
        }
        if (ch == '"') { quoted = true; continue; }
        if (ch == '{') { if (depth++ == 0) start = i; continue; }
        if (ch != '}' || depth == 0 || --depth != 0) continue;
        char saved = data[i + 1]; data[i + 1] = '\0';
        cJSON *object = cJSON_Parse(data + start);
        data[i + 1] = saved;
        if (!object) continue;
        pota_spot_t spot = {0};
        copy_json_text(object, "activator", spot.activator, sizeof(spot.activator));
        copy_json_text(object, "reference", spot.reference, sizeof(spot.reference));
        copy_json_text(object, "name", spot.park_name, sizeof(spot.park_name));
        copy_json_text(object, "locationDesc", spot.location, sizeof(spot.location));
        copy_json_text(object, "frequency", spot.frequency, sizeof(spot.frequency));
        copy_json_text(object, "mode", spot.mode, sizeof(spot.mode));
        spot.latitude = (float)json_number(object, "latitude");
        spot.longitude = (float)json_number(object, "longitude");
        const cJSON *comments = cJSON_GetObjectItemCaseSensitive(object, "comments");
        bool qrt = cJSON_IsString(comments) && comments->valuestring &&
                   (strstr(comments->valuestring, "QRT") || strstr(comments->valuestring, "qrt"));
        if (!qrt && spot.activator[0] && spot.reference[0]) {
            const cJSON *when=cJSON_GetObjectItemCaseSensitive(object,"spotTime"), *spotter=cJSON_GetObjectItemCaseSensitive(object,"spotter");
            spotting_count++;
            spotting_service_pota(spot.activator,cJSON_IsString(spotter)?spotter->valuestring:"",spot.frequency,spot.mode,spot.reference,cJSON_IsString(comments)?comments->valuestring:"",cJSON_IsString(when)?when->valuestring:"",spotting_provider_id(object),spotting_coordinate(object,"latitude",90),spotting_coordinate(object,"longitude",180));
        }
        if (!qrt && spot.activator[0] && spot.reference[0] &&
            fabsf(spot.latitude) > 0.01f && fabsf(spot.longitude) > 0.01f) {
            spot.distance_miles = distance_miles(spot.latitude, spot.longitude);
            spot.bearing_degrees = bearing_degrees(spot.latitude, spot.longitude);
            snapshot->total_active++;
            insert_nearest(snapshot, &spot);
        }
        cJSON_Delete(object);
    }
    size_t first=0, last=length;
    while (first<last && isspace((unsigned char)data[first])) first++;
    while (last>first && isspace((unsigned char)data[last-1])) last--;
    bool empty=false;
    if (last>first+1 && data[first]=='[' && data[last-1]==']') {
        empty=true;
        for (size_t i=first+1;i<last-1;i++) if (!isspace((unsigned char)data[i])) { empty=false; break; }
    }
    if (spotting_count || empty) spotting_service_pota_batch(spotting_count,empty);
    return snapshot->total_active ? ESP_OK : ESP_ERR_NOT_FOUND;
}

static void publish(pota_status_t status, esp_err_t error, const pota_snapshot_t *snapshot)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (snapshot && status == POTA_CACHED &&
        !snapshot_cache_should_restore(latest.snapshot.schema_version != 0,
            latest.snapshot.fetched_at_utc, snapshot->fetched_at_utc)) {
        snapshot = NULL;
        if (error == ESP_OK) { xSemaphoreGive(lock); return; }
    }
    latest.status = status; latest.last_error = error;
    if (snapshot) {
        latest.snapshot = *snapshot;
        ++latest.snapshot_revision;
    }
    xSemaphoreGive(lock);
}

static void cache_save(const pota_snapshot_t *snapshot)
{
    if (sd_storage_write_blob(POTA_CACHE_FILE, snapshot, sizeof(*snapshot)) == ESP_OK) return;
    nvs_handle_t handle;
    if (nvs_open("pota", NVS_READWRITE, &handle) != ESP_OK) return;
    if (nvs_set_blob(handle, "spots_v1", snapshot, sizeof(*snapshot)) == ESP_OK) nvs_commit(handle);
    nvs_close(handle);
}

static bool cache_load(pota_snapshot_t *snapshot)
{
    if (sd_storage_read_blob(POTA_CACHE_FILE, snapshot, sizeof(*snapshot)) == ESP_OK)
        return snapshot->schema_version == POTA_SCHEMA;
    nvs_handle_t handle;
    if (nvs_open("pota", NVS_READONLY, &handle) != ESP_OK) return false;
    size_t size = sizeof(*snapshot);
    esp_err_t result = nvs_get_blob(handle, "spots_v1", snapshot, &size);
    nvs_close(handle);
    return result == ESP_OK && size == sizeof(*snapshot) && snapshot->schema_version == POTA_SCHEMA;
}

static esp_err_t fetch_snapshot(pota_snapshot_t *snapshot)
{
    response_buffer_t buffer = {
        .data = heap_caps_malloc(POTA_RESPONSE_LIMIT + 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        .capacity = POTA_RESPONSE_LIMIT,
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = URL, .event_handler = http_event, .user_data = &buffer,
        .timeout_ms = 15000, .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "MissionControl-ESP32/2.0"
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0'; buffer.data[buffer.length + 1] = '\0';
        memset(snapshot, 0, sizeof(*snapshot)); snapshot->schema_version = POTA_SCHEMA;
        result = parse_feed(buffer.data, buffer.length, snapshot);
        snapshot->fetched_at_utc = time(NULL);
    }
    if (client) esp_http_client_cleanup(client);
    free(buffer.data);
    if (result != ESP_OK) ESP_LOGW(TAG, "POTA feed failed: %s (HTTP %d)", esp_err_to_name(result), code);
    return result;
}

static void publish_profile(pota_status_t status, esp_err_t error,
                            const pota_profile_snapshot_t *snapshot)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (snapshot && status == POTA_CACHED &&
        !strcasecmp(profile_latest.snapshot.callsign, snapshot->callsign) &&
        !snapshot_cache_should_restore(profile_latest.snapshot.schema_version != 0,
            profile_latest.snapshot.fetched_at_utc, snapshot->fetched_at_utc)) {
        snapshot = NULL;
        if (error == ESP_OK) { xSemaphoreGive(lock); return; }
    }
    profile_latest.status = status;
    profile_latest.last_error = error;
    if (snapshot) profile_latest.snapshot = *snapshot;
    xSemaphoreGive(lock);
}

static void profile_cache_save(const pota_profile_snapshot_t *snapshot)
{
    if (sd_storage_write_blob(POTA_PROFILE_CACHE_FILE, snapshot, sizeof(*snapshot)) == ESP_OK) return;
    nvs_handle_t handle;
    if (nvs_open("pota", NVS_READWRITE, &handle) != ESP_OK) return;
    if (nvs_set_blob(handle, "profile_v1", snapshot, sizeof(*snapshot)) == ESP_OK) nvs_commit(handle);
    nvs_close(handle);
}

static bool profile_cache_load(const char *callsign, pota_profile_snapshot_t *snapshot)
{
    bool loaded = sd_storage_read_blob(POTA_PROFILE_CACHE_FILE, snapshot, sizeof(*snapshot)) == ESP_OK;
    if (!loaded) {
        nvs_handle_t handle;
        if (nvs_open("pota", NVS_READONLY, &handle) != ESP_OK) return false;
        size_t size = sizeof(*snapshot);
        loaded = nvs_get_blob(handle, "profile_v1", snapshot, &size) == ESP_OK &&
                 size == sizeof(*snapshot);
        nvs_close(handle);
    }
    return loaded && snapshot->schema_version == POTA_PROFILE_SCHEMA &&
           strcasecmp(snapshot->callsign, callsign) == 0;
}

static esp_err_t fetch_profile(const char *callsign, pota_profile_snapshot_t *snapshot)
{
    response_buffer_t buffer = {
        .data = heap_caps_malloc(POTA_PROFILE_RESPONSE_LIMIT + 1,
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        .capacity = POTA_PROFILE_RESPONSE_LIMIT,
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    char url[128];
    snprintf(url, sizeof(url), "https://api.pota.app/stats/user/%s", callsign);
    esp_http_client_config_t config = {
        .url = url, .event_handler = http_event, .user_data = &buffer,
        .timeout_ms = 15000, .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "MissionControl-ESP32/2.1"
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code != 200) result = code == 404 ? ESP_ERR_NOT_FOUND : ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && (buffer.overflow || !buffer.length)) result = ESP_ERR_INVALID_SIZE;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0';
        cJSON *root = cJSON_Parse(buffer.data);
        if (!root) result = ESP_ERR_INVALID_RESPONSE;
        else {
            memset(snapshot, 0, sizeof(*snapshot));
            snapshot->schema_version = POTA_PROFILE_SCHEMA;
            snapshot->fetched_at_utc = time(NULL);
            copy_json_text(root, "callsign", snapshot->callsign, sizeof(snapshot->callsign));
            copy_json_text(root, "name", snapshot->name, sizeof(snapshot->name));
            copy_json_text(root, "qth", snapshot->qth, sizeof(snapshot->qth));
            if (!snapshot->callsign[0]) strlcpy(snapshot->callsign, callsign,
                                                sizeof(snapshot->callsign));
            const cJSON *hunter = cJSON_GetObjectItemCaseSensitive(root, "hunter");
            const cJSON *activator = cJSON_GetObjectItemCaseSensitive(root, "activator");
            const cJSON *attempts = cJSON_GetObjectItemCaseSensitive(root, "attempts");
            if (cJSON_IsObject(hunter)) {
                snapshot->hunter_parks = json_unsigned(hunter, "parks");
                snapshot->hunter_qsos = json_unsigned(hunter, "qsos");
            }
            if (cJSON_IsObject(activator)) {
                snapshot->activator_parks = json_unsigned(activator, "parks");
                snapshot->activator_activations = json_unsigned(activator, "activations");
                snapshot->activator_qsos = json_unsigned(activator, "qsos");
            }
            if (cJSON_IsObject(attempts)) {
                snapshot->attempted_parks = json_unsigned(attempts, "parks");
                snapshot->attempted_activations = json_unsigned(attempts, "activations");
                snapshot->attempted_qsos = json_unsigned(attempts, "qsos");
            }
            snapshot->awards = json_unsigned(root, "awards");
            snapshot->endorsements = json_unsigned(root, "endorsements");
            cJSON_Delete(root);
        }
    }
    if (client) esp_http_client_cleanup(client);
    free(buffer.data);
    if (result != ESP_OK)
        ESP_LOGW(TAG, "POTA profile failed for %s: %s (HTTP %d)", callsign,
                 esp_err_to_name(result), code);
    return result;
}

static void profile_task(void *argument)
{
    (void)argument;
    char callsign[sizeof(profile_requested_callsign)];
    xSemaphoreTake(lock, portMAX_DELAY);
    strlcpy(callsign, profile_requested_callsign, sizeof(callsign));
    xSemaphoreGive(lock);
    publish_profile(POTA_LOADING, ESP_OK, NULL);
    pota_profile_snapshot_t *cached = heap_caps_calloc(1, sizeof(*cached),
                                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (cached && profile_cache_load(callsign, cached)) publish_profile(POTA_CACHED, ESP_OK, cached);
    pota_profile_snapshot_t *snapshot = heap_caps_calloc(1, sizeof(*snapshot),
                                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    esp_err_t result = snapshot ? ESP_OK : ESP_ERR_NO_MEM;
    if (result == ESP_OK && network_gate_acquire_named("POTA PROFILE", portMAX_DELAY)) {
        result = fetch_profile(callsign, snapshot);
        network_gate_release();
    }
    if (result == ESP_OK) {
        profile_cache_save(snapshot);
        publish_profile(POTA_CURRENT, ESP_OK, snapshot);
        ESP_LOGI(TAG, "POTA profile updated for %s: %lu hunted parks, %lu activator parks",
                 callsign, (unsigned long)snapshot->hunter_parks,
                 (unsigned long)snapshot->activator_parks);
    } else if (cached && profile_cache_load(callsign, cached)) {
        publish_profile(POTA_CACHED, result, cached);
    } else {
        publish_profile(POTA_ERROR, result, NULL);
    }
    free(cached);
    free(snapshot);
    xSemaphoreTake(lock, portMAX_DELAY);
    profile_next_attempt_ms=esp_timer_get_time()/1000+(result==ESP_OK?POTA_PROFILE_REFRESH_SECONDS*1000LL:90000);
    profile_running = false;
    xSemaphoreGive(lock);
    vTaskDelete(NULL);
}

static void pota_task(void *argument)
{
    (void)argument;
    feed_phase(FEED_WAITING_NETWORK);
    /* Do all SD access lazily, after the display is interactive. */
    pota_snapshot_t *startup_cache = heap_caps_malloc(sizeof(*startup_cache),
                                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (startup_cache && cache_load(startup_cache)) publish(POTA_CACHED, ESP_OK, startup_cache);
    free(startup_cache);
    publish(POTA_LOADING, ESP_OK, NULL);
    pota_snapshot_t *snapshot = heap_caps_calloc(1, sizeof(*snapshot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    esp_err_t result = snapshot ? ESP_OK : ESP_ERR_NO_MEM;
    if (result == ESP_OK && network_gate_acquire_named("POTA", portMAX_DELAY)) {
        feed_phase(FEED_REFRESHING);
        result = fetch_snapshot(snapshot);
        network_gate_release();
    }
    if (result == ESP_OK) {
        cache_save(snapshot); publish(POTA_CURRENT, ESP_OK, snapshot);
        ESP_LOGI(TAG, "POTA updated: %u active, %u nearest retained",
                 snapshot->total_active, snapshot->spot_count);
    } else {
        pota_snapshot_t *cached = heap_caps_malloc(sizeof(*cached), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (cached && cache_load(cached)) publish(POTA_CACHED, result, cached);
        else publish(POTA_ERROR, result, NULL);
        free(cached);
    }
    free(snapshot);
    feed_phase(FEED_UNSCHEDULED);
    running = false;
    vTaskDelete(NULL);
}

static void map_task(void *argument)
{
    (void)argument;
    unsigned loaded = 0;
    esp_err_t last_error = ESP_OK;
    for (size_t i = 0; i < map_latest.tile_count; ++i) {
        if (load_cached_map_tile(i)) {
            loaded++;
            continue;
        }
        if (!network_gate_acquire_named("POTA MAP", pdMS_TO_TICKS(30000))) {
            last_error = ESP_ERR_TIMEOUT;
            continue;
        }
        last_error = download_map_tile(i);
        network_gate_release();
        if (last_error == ESP_OK) loaded++;
        vTaskDelay(pdMS_TO_TICKS(350));
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    map_latest.loading = false;
    map_latest.ready = loaded > 0;
    map_latest.generation = ++map_generation_counter;
    snprintf(map_latest.status, sizeof(map_latest.status), loaded == map_latest.tile_count ?
             "OPENSTREETMAP  /  SD CACHED" : "OPENSTREETMAP  /  %u OF %u TILES",
             loaded, map_latest.tile_count);
    xSemaphoreGive(lock);
    ESP_LOGI(TAG, "Regional map ready: %u/%u tiles", loaded, map_latest.tile_count);
    xSemaphoreTake(lock, portMAX_DELAY);
    map_running = false;
    xSemaphoreGive(lock);
    vTaskDeleteWithCaps(NULL);
}

static esp_err_t prepare_map(double latitude, double longitude, uint8_t zoom)
{
    map_tile_owner_t *next = map_tile_owner_create();
    if (!next) return ESP_ERR_NO_MEM; /* Preserve the usable previous generation. */
    free_map_tiles();
    map_owner = next;
    memset(&map_latest, 0, sizeof(map_latest));
    map_latest.zoom = zoom;
    map_latest.center_latitude = latitude;
    map_latest.center_longitude = longitude;
    map_requested_latitude = latitude;
    map_requested_longitude = longitude;
    map_center_world_x = longitude_to_world_pixel(longitude, zoom);
    const double center_y = latitude_to_world_pixel(latitude, zoom);
    map_left_world_pixel = floor(map_center_world_x - (double)POTA_MAP_VIEW_WIDTH / 2.0);
    map_top_world_pixel = floor(center_y - (double)POTA_MAP_VIEW_HEIGHT / 2.0);
    map_latest.left_world_pixel = map_left_world_pixel;
    map_latest.top_world_pixel = map_top_world_pixel;
    map_latest.center_world_x = map_center_world_x;
    const int first_x = (int)floor(map_left_world_pixel / POTA_MAP_TILE_SIZE);
    const int last_x = (int)floor((map_left_world_pixel + POTA_MAP_VIEW_WIDTH - 1.0) /
                                  POTA_MAP_TILE_SIZE);
    const int first_y = (int)floor(map_top_world_pixel / POTA_MAP_TILE_SIZE);
    const int last_y = (int)floor((map_top_world_pixel + POTA_MAP_VIEW_HEIGHT - 1.0) /
                                  POTA_MAP_TILE_SIZE);
    const int tile_limit = 1 << zoom;
    for (int y = first_y; y <= last_y && map_latest.tile_count < POTA_MAP_MAX_TILES; ++y) {
        if (y < 0 || y >= tile_limit) continue;
        for (int x = first_x; x <= last_x && map_latest.tile_count < POTA_MAP_MAX_TILES; ++x) {
            int wrapped_x = x % tile_limit;
            if (wrapped_x < 0) wrapped_x += tile_limit;
            size_t index = map_latest.tile_count++;
            map_server_x[index] = (uint16_t)wrapped_x;
            map_server_y[index] = (uint16_t)y;
            map_latest.tiles[index].x = (int16_t)lround(x * POTA_MAP_TILE_SIZE - map_left_world_pixel);
            map_latest.tiles[index].y = (int16_t)lround(y * POTA_MAP_TILE_SIZE - map_top_world_pixel);
        }
    }
    const double circumference = 2.0 * M_PI * 3958.7613;
    map_latest.miles_per_pixel = (float)(circumference * cos(radians(latitude)) /
        (double)(POTA_MAP_TILE_SIZE << zoom));
    map_latest.loading = true;
    strlcpy(map_latest.status, "LOADING OPENSTREETMAP...", sizeof(map_latest.status));
    return map_latest.tile_count ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

esp_err_t pota_service_init(void)
{
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    memset(&latest, 0, sizeof(latest)); latest.status = POTA_IDLE;
    memset(&profile_latest, 0, sizeof(profile_latest)); profile_latest.status = POTA_IDLE;
    memset(&map_latest, 0, sizeof(map_latest));
    return ESP_OK;
}

esp_err_t pota_service_start_profile(const char *callsign)
{
    if (!lock || !callsign || !callsign[0]) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(lock,0)!=pdTRUE) return ESP_ERR_TIMEOUT;
    time_t now=time(NULL);int64_t now_ms=esp_timer_get_time()/1000;
    bool same=!strcasecmp(profile_requested_callsign,callsign);
    bool fresh=profile_latest.status==POTA_CURRENT && !strcasecmp(profile_latest.snapshot.callsign,callsign) &&
        now>=profile_latest.snapshot.fetched_at_utc && now-profile_latest.snapshot.fetched_at_utc<POTA_PROFILE_REFRESH_SECONDS;
    if(profile_running||fresh||(same&&now_ms<profile_next_attempt_ms)){xSemaphoreGive(lock);return ESP_OK;}
    strlcpy(profile_requested_callsign,callsign,sizeof(profile_requested_callsign));profile_running=true;
    xSemaphoreGive(lock);
    if(xTaskCreate(profile_task,"pota_profile",6144,NULL,3,NULL)==pdPASS)return ESP_OK;
    xSemaphoreTake(lock,portMAX_DELAY);profile_running=false;profile_next_attempt_ms=now_ms+90000;xSemaphoreGive(lock);
    return ESP_ERR_NO_MEM;
}

bool pota_service_copy_profile(pota_profile_result_t *result)
{
    if (!result || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = profile_latest;
    xSemaphoreGive(lock);
    return true;
}

esp_err_t pota_service_start(double latitude, double longitude)
{
    pota_service_set_location(latitude, longitude);
    if (running) return ESP_OK;
    running = xTaskCreate(pota_task, "pota", 6144, NULL, 3, NULL) == pdPASS;
    return running ? ESP_OK : ESP_ERR_NO_MEM;
}

void pota_service_set_location(double latitude, double longitude)
{
    home_latitude = latitude; home_longitude = longitude;
}

bool pota_service_peek(pota_status_t *status, int64_t *fetched_at_utc,
                       uint32_t *snapshot_revision)
{
    if (!lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    if (status) *status = latest.status;
    if (fetched_at_utc) *fetched_at_utc = latest.snapshot.fetched_at_utc;
    if (snapshot_revision) *snapshot_revision = latest.snapshot_revision;
    xSemaphoreGive(lock);
    return true;
}

bool pota_service_copy_latest(pota_result_t *result)
{
    if (!result || !lock) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest; xSemaphoreGive(lock);
    return true;
}

esp_err_t pota_service_request_map(double latitude, double longitude)
{
    return pota_service_request_map_zoom(latitude, longitude, POTA_MAP_ZOOM);
}

esp_err_t pota_service_request_map_zoom(double latitude, double longitude, uint8_t zoom)
{
    if (!lock) return ESP_ERR_INVALID_STATE;
    if (!isfinite(latitude) || !isfinite(longitude) || latitude < -90.0 ||
        latitude > 90.0 || longitude < -180.0 || longitude > 180.0 ||
        zoom < POTA_MAP_MIN_ZOOM || zoom > POTA_MAP_MAX_ZOOM) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return ESP_ERR_INVALID_STATE;
    if (map_running) { xSemaphoreGive(lock); return ESP_OK; }
    if (map_latest.ready && zoom == map_latest.zoom && fabs(latitude - map_requested_latitude) < 0.001 &&
        fabs(longitude - map_requested_longitude) < 0.001) {
        xSemaphoreGive(lock);
        return ESP_OK;
    }
    esp_err_t result = prepare_map(latitude, longitude, zoom);
    if (result == ESP_OK) map_running = true; /* Reserve before starting the worker. */
    xSemaphoreGive(lock);
    if (result != ESP_OK) return result;
    bool started = xTaskCreateWithCaps(map_task, "pota_map", 7168, NULL, 2, NULL,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT) == pdPASS;
    if (!started) {
        xSemaphoreTake(lock, portMAX_DELAY);
        map_running = false;
        map_latest.loading = false;
        strlcpy(map_latest.status, "MAP WORKER UNAVAILABLE", sizeof(map_latest.status));
        xSemaphoreGive(lock);
    }
    return started ? ESP_OK : ESP_ERR_NO_MEM;
}

bool pota_service_acquire_map(pota_map_result_t *result, pota_map_lease_t **lease)
{
    if (!result || !lease || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    if (!map_latest.ready || !map_owner) { xSemaphoreGive(lock); return false; }
    map_tile_owner_retain(map_owner);
    *result = map_latest;
    *lease = map_owner;
    xSemaphoreGive(lock);
    return true;
}

void pota_service_release_map(pota_map_lease_t *lease)
{
    map_tile_owner_release(lease);
}

void pota_service_retain_map(pota_map_lease_t *lease)
{
    if (lease) map_tile_owner_retain(lease);
}

bool pota_service_copy_map(pota_map_result_t *result)
{
    if (!result || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = map_latest;
    xSemaphoreGive(lock);
    return true;
}

bool pota_service_project_to_map(double latitude, double longitude, int16_t *x, int16_t *y)
{
    if (!x || !y || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    pota_map_result_t geometry = {
        .tile_count = map_latest.tile_count,
        .zoom = map_latest.zoom,
        .left_world_pixel = map_latest.left_world_pixel,
        .top_world_pixel = map_latest.top_world_pixel,
        .center_world_x = map_latest.center_world_x,
    };
    xSemaphoreGive(lock);
    return pota_map_project(&geometry, latitude, longitude, x, y);
}

void pota_service_background_deadline(uint64_t deadline_ms) {
 if (!lock) return;
 xSemaphoreTake(lock, portMAX_DELAY);
 feed_schedule.deadline_ms=deadline_ms;
 xSemaphoreGive(lock);
}
static void feed_phase(feed_action_t phase) {
 xSemaphoreTake(lock, portMAX_DELAY); feed_progress=phase; xSemaphoreGive(lock);
}
bool pota_service_timing(feed_timing_t *out) {
 if (!out || !lock || xSemaphoreTake(lock,0)!=pdTRUE) return false;
 *out=feed_schedule; out->sampled_ms=esp_timer_get_time()/1000;
 out->action=feed_progress ? feed_progress :
     out->deadline_ms ? FEED_REFRESH : FEED_UNSCHEDULED;
 out->error=latest.last_error;
 xSemaphoreGive(lock); return true;
}
