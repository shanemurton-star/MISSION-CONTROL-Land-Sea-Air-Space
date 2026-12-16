#include <stdlib.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_websocket_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "maritime_service.h"
#include "maritime_direct_model.h"
#include "sd_storage.h"
#include "network_gate.h"
#include "vessel_detail_service.h"

#define RESPONSE_LIMIT (64U * 1024U)
#define CACHE_NAMESPACE "maritime"
#define CACHE_KEY "panel_live_v1"
#define CREDENTIAL_NAMESPACE "ais_config"
#define CREDENTIAL_KEY "api_key"
#define AIS_STREAM_URL "wss://stream.aisstream.io/v0/stream"
#define AIS_MESSAGE_LIMIT (24U * 1024U)

static const char *TAG = "maritime_service";
static SemaphoreHandle_t lock;
/* Each maritime snapshot is roughly 12 KB. Three static copies previously
 * occupied internal DMA-capable RAM for the lifetime of the app, even though
 * vessel data is not used by ISR/DMA code. Keep them in PSRAM so touch, SDIO
 * and TLS retain a healthy contiguous internal reserve. */
static maritime_result_t *latest_storage;
static maritime_snapshot_t *work_snapshot_storage;
static maritime_snapshot_t *cached_snapshot_storage;
#define latest (*latest_storage)
#define work_snapshot (*work_snapshot_storage)
#define cached_snapshot (*cached_snapshot_storage)
static int64_t last_cached_feed_time;
static char endpoint[256];
static char base_endpoint[224];
static bool running;
static bool direct_mode;
static _Atomic bool direct_connected;
static _Atomic bool subscription_sent;
static char ais_api_key[128];
static char selected_region[48] = "great-lakes";
#define direct_snapshot work_snapshot
static esp_websocket_client_handle_t websocket;
static char *websocket_message;
static maritime_ais_frames_t ais_frames;
static bool logged_first_websocket_data;
static int64_t last_subscription_attempt_ms;

typedef struct {
    const char *id;
    double min_latitude, max_latitude, min_longitude, max_longitude;
} maritime_region_profile_t;

static const maritime_region_profile_t region_profiles[] = {
    {"detroit", 42.05, 42.58, -83.30, -82.65},
    {"superior", 46.10, 49.20, -92.70, -84.00},
    {"michigan", 41.50, 46.30, -88.40, -84.40},
    {"huron", 42.80, 46.70, -84.90, -79.30},
    {"erie", 41.20, 43.30, -83.60, -78.30},
    {"america", 42.90, 44.50, -80.10, -75.60},
    {"hormuz", 24.00, 27.50, 54.00, 58.50},
    {"panama", 7.00, 10.50, -81.00, -77.50},
    {"english", 48.50, 52.50, -6.00, 3.00},
    {"singapore", 0.40, 2.20, 102.70, 105.20},
    {"suez", 29.50, 31.80, 31.80, 33.20},
    {"bosporus", 40.60, 41.50, 28.50, 29.60},
};

static const maritime_region_profile_t *region_profile(const char *id)
{
    for (size_t i = 0; i < sizeof(region_profiles) / sizeof(region_profiles[0]); ++i)
        if (!strcmp(region_profiles[i].id, id)) return &region_profiles[i];
    return NULL;
}

typedef struct { char *data; size_t length, capacity; bool overflow; } response_buffer_t;
static void copy_string(const cJSON *object, const char *key, char *out, size_t size);
static double number(const cJSON *object, const char *key, double fallback);

static void ingest_ais_message(const char *text, size_t length)
{
    int64_t now = time(NULL);
    uint32_t mmsi = 0;
    double latitude = 0, longitude = 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    bool position = maritime_direct_ingest(&direct_snapshot, text, length, now);
    if (position) {
        /* Exactly one contact can have changed. Receipt may match other reports
         * in this second, so obtain identity from the parsed envelope. */
        cJSON *root = cJSON_ParseWithLength(text, length);
        const cJSON *metadata = cJSON_GetObjectItemCaseSensitive(root, "MetaData");
        mmsi = (uint32_t)number(metadata, "MMSI", 0);
        for (size_t i = 0; i < direct_snapshot.vessel_count; ++i) {
            if (direct_snapshot.vessels[i].mmsi != mmsi) continue;
            latitude = direct_snapshot.vessels[i].latitude;
            longitude = direct_snapshot.vessels[i].longitude;
            break;
        }
        cJSON_Delete(root);
    }
    xSemaphoreGive(lock);
    if (position && mmsi)
        vessel_detail_service_record_position(mmsi, latitude, longitude, now);
}

static void websocket_event(void *arg, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)arg; (void)base;
    esp_websocket_event_data_t *event = event_data;
    if (event_id == WEBSOCKET_EVENT_CONNECTED) {
        direct_connected = true;
        subscription_sent = false;
        ESP_LOGI(TAG, "Direct AISStream transport connected");
    } else if (event_id == WEBSOCKET_EVENT_DISCONNECTED) {
        direct_connected = false;
        subscription_sent = false;
        ESP_LOGW(TAG, "Direct AISStream disconnected; automatic reconnect pending");
    } else if (event_id == WEBSOCKET_EVENT_DATA) {
        if (!logged_first_websocket_data) {
            logged_first_websocket_data = true;
            ESP_LOGI(TAG, "First WebSocket data event: payload=%d chunk=%d opcode=%u final=%d",
                     event->payload_len, event->data_len, event->op_code, event->fin);
        }
        if (event->payload_offset < 0 || event->payload_len < 0 || event->data_len < 0) return;
        int complete = maritime_ais_frames_append(&ais_frames, event->op_code,
            (size_t)event->payload_offset, (size_t)event->payload_len,
            event->data_ptr, (size_t)event->data_len, event->fin);
        if (complete == 1) ingest_ais_message(ais_frames.bytes, ais_frames.used);
    }
}

static bool send_direct_subscription(void)
{
    char subscription[1024];
    const maritime_region_profile_t *profile = region_profile(selected_region);
    int length;
    if (!strcmp(selected_region, "all") || !strcmp(selected_region, "great-lakes") || !profile) {
        length = snprintf(subscription, sizeof(subscription),
            "{\"APIKey\":\"%s\",\"BoundingBoxes\":[[[49.10,-92.60],[46.10,-84.10]],[[46.30,-88.30],[41.50,-84.40]],[[46.60,-84.90],[42.90,-79.40]],[[43.30,-83.60],[41.20,-78.40]],[[44.40,-80.00],[42.90,-75.70]],[[45.30,-76.50],[44.00,-73.50]]],\"FilterMessageTypes\":[\"PositionReport\",\"StandardClassBPositionReport\",\"ExtendedClassBPositionReport\",\"ShipStaticData\",\"StaticDataReport\"]}",
            ais_api_key);
    } else {
        length = snprintf(subscription, sizeof(subscription),
            "{\"APIKey\":\"%s\",\"BoundingBoxes\":[[[%.5f,%.5f],[%.5f,%.5f]]],\"FilterMessageTypes\":[\"PositionReport\",\"StandardClassBPositionReport\",\"ExtendedClassBPositionReport\",\"ShipStaticData\",\"StaticDataReport\"]}",
            ais_api_key, profile->max_latitude, profile->min_longitude,
            profile->min_latitude, profile->max_longitude);
    }
    if (length <= 0 || (size_t)length >= sizeof(subscription)) return false;
    int sent = esp_websocket_client_send_text(websocket, subscription, length,
                                               pdMS_TO_TICKS(2000));
    ESP_LOGI(TAG, "AISStream subscription send result=%d", sent);
    return sent == length;
}

static esp_err_t http_event(esp_http_client_event_t *event)
{
    response_buffer_t *buffer = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t limit = buffer->capacity ? buffer->capacity : RESPONSE_LIMIT;
        size_t available = limit - buffer->length;
        if ((size_t)event->data_len > available) { buffer->overflow = true; return ESP_FAIL; }
        memcpy(buffer->data + buffer->length, event->data, event->data_len);
        buffer->length += event->data_len;
    }
    return ESP_OK;
}

static void publish(maritime_status_t status, esp_err_t error,
                    const maritime_snapshot_t *snapshot)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    latest.status = status; latest.last_error = error;
    if (snapshot) latest.snapshot = *snapshot;
    xSemaphoreGive(lock);
}

static void cache_save(const maritime_snapshot_t *snapshot)
{
    if(sd_storage_write_blob("cache/maritime_live_v2.bin",snapshot,sizeof(*snapshot))==ESP_OK)return;
    nvs_handle_t handle = 0;
    if (nvs_open(CACHE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return;
    if (nvs_set_blob(handle, CACHE_KEY, snapshot, sizeof(*snapshot)) == ESP_OK) nvs_commit(handle);
    nvs_close(handle);
}

static bool cache_load(maritime_snapshot_t *snapshot)
{
    bool have=false;nvs_handle_t handle;
    if(nvs_open(CACHE_NAMESPACE,NVS_READONLY,&handle)==ESP_OK){
        size_t size=sizeof(*snapshot);esp_err_t result=nvs_get_blob(handle,CACHE_KEY,snapshot,&size);nvs_close(handle);
        have=result==ESP_OK&&maritime_snapshot_upgrade(snapshot,size);
    }
    maritime_snapshot_t *saved=heap_caps_malloc(sizeof(*saved),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(saved){if(sd_storage_read_blob("cache/maritime_live_v2.bin",saved,sizeof(*saved))==ESP_OK&&maritime_snapshot_upgrade(saved,sizeof(*saved))&&(!have||saved->generated_at_utc>snapshot->generated_at_utc)){*snapshot=*saved;have=true;}free(saved);}
    return have;
}

static void copy_string(const cJSON *object, const char *key, char *out, size_t size)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    if (cJSON_IsString(value)) strlcpy(out, value->valuestring, size);
}

static double number(const cJSON *object, const char *key, double fallback)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsNumber(value) ? value->valuedouble : fallback;
}

static esp_err_t parse_feed(const char *text, size_t length, maritime_snapshot_t *out)
{
    cJSON *root = cJSON_ParseWithLength(text, length);
    if (!root) return ESP_ERR_INVALID_RESPONSE;
    memset(out, 0, sizeof(*out)); out->schema_version = 1;
    const cJSON *schema = cJSON_GetObjectItemCaseSensitive(root, "schema_version");
    const cJSON *generated = cJSON_GetObjectItemCaseSensitive(root, "generated_at_utc");
    const cJSON *connected = cJSON_GetObjectItemCaseSensitive(root, "connected");
    const cJSON *vessels = cJSON_GetObjectItemCaseSensitive(root, "vessels");
    const cJSON *waterways = cJSON_GetObjectItemCaseSensitive(root, "waterways");
    const cJSON *passages = cJSON_GetObjectItemCaseSensitive(root, "passages");
    const cJSON *fleet = cJSON_GetObjectItemCaseSensitive(root, "fleet");
    const cJSON *gateway = cJSON_GetObjectItemCaseSensitive(root, "gateway");
    if (!cJSON_IsNumber(schema) || schema->valueint != 1 || !cJSON_IsNumber(generated) ||
        !cJSON_IsArray(vessels)) { cJSON_Delete(root); return ESP_ERR_INVALID_RESPONSE; }
    out->generated_at_utc = (int64_t)generated->valuedouble;
    out->provider_connected = cJSON_IsTrue(connected);
    out->passage_count_24h = (uint16_t)number(root, "passage_count_24h", 0);
    if (cJSON_IsObject(gateway)) {
        out->gateway.messages = (uint64_t)number(gateway, "messages", 0);
        out->gateway.active_vessels = (uint32_t)number(gateway, "active_vessels", 0);
        out->gateway.stored_vessels = (uint32_t)number(gateway, "stored_vessels", 0);
        out->gateway.stored_sightings = (uint32_t)number(gateway, "stored_sightings", 0);
        out->gateway.stored_passages = (uint32_t)number(gateway, "stored_passages", 0);
        out->gateway.database_bytes = (uint32_t)number(gateway, "database_bytes", 0);
        out->gateway.last_message_utc = (int64_t)number(gateway, "last_message_utc", 0);
    }
    copy_string(root, "region", out->region, sizeof(out->region));
    const cJSON *item;
    cJSON_ArrayForEach(item, vessels) {
        if (out->vessel_count >= MARITIME_MAX_VESSELS) break;
        maritime_vessel_t *v = &out->vessels[out->vessel_count];
        v->mmsi = (uint32_t)number(item, "mmsi", 0);
        v->latitude = number(item, "latitude", 0); v->longitude = number(item, "longitude", 0);
        if (!v->mmsi || v->latitude < 40 || v->latitude > 49.5 ||
            v->longitude < -93 || v->longitude > -75.5) continue;
        copy_string(item, "name", v->name, sizeof(v->name));
        copy_string(item, "call_sign", v->call_sign, sizeof(v->call_sign));
        copy_string(item, "destination", v->destination, sizeof(v->destination));
        copy_string(item, "region", v->region, sizeof(v->region));
        copy_string(item, "movement", v->movement, sizeof(v->movement));
        copy_string(item, "next_checkpoint", v->next_checkpoint, sizeof(v->next_checkpoint));
        v->speed_knots = number(item, "speed_knots", 0); v->course = number(item, "course", 0);
        v->heading = number(item, "heading", 511); v->ship_type = number(item, "ship_type", 0);
        v->length_m = number(item, "length_m", 0); v->beam_m = number(item, "beam_m", 0);
        v->draft_m = number(item, "draft_m", 0); v->updated_at_utc = number(item, "updated_at_utc", 0);
        v->position_received_at_utc = number(item, "position_received_at_utc", 0);
        v->imo = (uint32_t)number(item, "imo", 0);
        v->navigation_status = (uint8_t)number(item, "navigation_status", 15);
        v->checkpoint_eta_minutes = (int16_t)number(item, "checkpoint_eta_minutes", -1);
        out->vessel_count++;
    }
    const cJSON *waterway;
    cJSON_ArrayForEach(waterway, waterways) {
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(waterway, "waterway");
        if (!cJSON_IsString(name)) continue;
        size_t index = strcmp(name->valuestring, "soo") == 0 ? 0 :
                       (strcmp(name->valuestring, "welland") == 0 ? 1 :
                       (strcmp(name->valuestring, "st_lawrence") == 0 ? 2 : 3));
        if (index >= 3) continue;
        maritime_waterway_t *w = &out->waterways[index];
        w->level_observed_at_utc = number(waterway, "level_observed_at_utc", 0);
        w->valid = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(waterway, "valid"));
        w->conditions_valid = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(waterway, "conditions_valid"));
        w->level_m_igld85 = number(waterway, "level_m_igld85", 0);
        w->temperature_c = number(waterway, "temperature_c", 0);
        w->wind_knots = number(waterway, "wind_knots", 0);
        w->wind_direction_deg = number(waterway, "wind_direction_deg", 0);
        copy_string(waterway, "station_name", w->station_name, sizeof(w->station_name));
        copy_string(waterway, "observed_utc", w->observed_utc, sizeof(w->observed_utc));
        copy_string(waterway, "conditions", w->conditions, sizeof(w->conditions));
        copy_string(waterway, "conditions_station", w->conditions_station, sizeof(w->conditions_station));
    }
    const cJSON *passage;
    cJSON_ArrayForEach(passage, passages) {
        if (out->passage_count >= MARITIME_MAX_PASSAGES) break;
        maritime_passage_t *p = &out->passages[out->passage_count];
        p->mmsi = (uint32_t)number(passage, "mmsi", 0);
        p->observed_at_utc = (int64_t)number(passage, "observed_at", 0);
        copy_string(passage, "name", p->name, sizeof(p->name));
        copy_string(passage, "checkpoint", p->checkpoint, sizeof(p->checkpoint));
        copy_string(passage, "direction", p->direction, sizeof(p->direction));
        if (p->mmsi && p->observed_at_utc) out->passage_count++;
    }
    const cJSON *fleet_item;
    cJSON_ArrayForEach(fleet_item, fleet) {
        if (out->fleet_count >= MARITIME_MAX_FLEET) break;
        maritime_fleet_vessel_t *f = &out->fleet[out->fleet_count];
        f->mmsi = (uint32_t)number(fleet_item, "mmsi", 0);
        if (!f->mmsi) continue;
        f->live = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(fleet_item, "live"));
        f->updated_at_utc = (int64_t)number(fleet_item, "updated_at_utc", 0);
        f->latitude = number(fleet_item, "latitude", 0);
        f->longitude = number(fleet_item, "longitude", 0);
        f->speed_knots = number(fleet_item, "speed_knots", 0);
        f->course = number(fleet_item, "course", 0);
        copy_string(fleet_item, "name", f->name, sizeof(f->name));
        copy_string(fleet_item, "region", f->region, sizeof(f->region));
        copy_string(fleet_item, "last_checkpoint", f->last_checkpoint, sizeof(f->last_checkpoint));
        out->fleet_count++;
    }
    cJSON_Delete(root); return ESP_OK;
}

static esp_err_t fetch_once(maritime_snapshot_t *snapshot)
{
    char request_url[256];
    xSemaphoreTake(lock, portMAX_DELAY);
    strlcpy(request_url, endpoint, sizeof(request_url));
    xSemaphoreGive(lock);
    response_buffer_t buffer = {.data = heap_caps_malloc(RESPONSE_LIMIT + 1,
                                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)};
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {.url = request_url, .event_handler = http_event,
        .user_data = &buffer, .timeout_ms = 10000, .crt_bundle_attach = esp_crt_bundle_attach};
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    if (result == ESP_OK && esp_http_client_get_status_code(client) != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    if (result == ESP_OK) { buffer.data[buffer.length] = 0; result = parse_feed(buffer.data, buffer.length, snapshot); }
    if (client) {
        esp_http_client_cleanup(client);
    }
    free(buffer.data);
    return result;
}

static void __attribute__((unused)) maritime_task(void *argument)
{
    (void)argument; unsigned failures = 0;
    publish(MARITIME_LOADING, ESP_OK, NULL);
    /* The P4 board's remote ESP32-C6 Wi-Fi transport has a small SDIO RX
     * buffer pool. Give the multi-request NWS startup exclusive use of TLS,
     * then bring the frequent maritime poller online. */
    vTaskDelay(pdMS_TO_TICKS(30000));
    while (true) {
        if (!network_gate_acquire_named("MARITIME HTTP", portMAX_DELAY)) continue;
        esp_err_t result = fetch_once(&work_snapshot);
        network_gate_release();
        if (result == ESP_OK) {
            failures = 0;
            /* Keep frequent live updates in RAM. Writing NVS on every five-second
             * poll stalls flash access, causes visible display blinking, and
             * needlessly wears the flash. Persist at most once every five minutes. */
            if (last_cached_feed_time == 0 ||
                work_snapshot.generated_at_utc - last_cached_feed_time >= 300) {
                cache_save(&work_snapshot);
                last_cached_feed_time = work_snapshot.generated_at_utc;
            }
            publish(MARITIME_CURRENT, ESP_OK, &work_snapshot);
            vTaskDelay(pdMS_TO_TICKS(5000));
        } else {
            failures++; ESP_LOGW(TAG, "Maritime feed failed: %s", esp_err_to_name(result));
            if (cache_load(&cached_snapshot)) publish(MARITIME_CACHED, result, &cached_snapshot);
            else publish(MARITIME_ERROR, result, NULL);
            unsigned delay = failures < 8 ? (1U << failures) : 300U;
            vTaskDelay(pdMS_TO_TICKS(delay * 1000U));
        }
    }
}

static void direct_maritime_task(void *argument)
{
    (void)argument;
    publish(MARITIME_LOADING, ESP_OK, NULL);
    vTaskDelay(pdMS_TO_TICKS(30000));
    if (!ais_api_key[0]) {
        // NOAA remains independent and usable without an AIS credential.
        while (true) {
            xSemaphoreTake(lock, portMAX_DELAY);
            direct_snapshot.ais_key_required = true;
            direct_snapshot.generated_at_utc = time(NULL);
            direct_snapshot.provider_connected = false;
            latest.status = MARITIME_CURRENT;
            latest.last_error = ESP_OK;
            latest.snapshot = direct_snapshot;
            xSemaphoreGive(lock);
            vTaskDelay(pdMS_TO_TICKS(2000));
        }
    }
    websocket_message = heap_caps_malloc(AIS_MESSAGE_LIMIT + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    while (!websocket_message) {
        ESP_LOGW(TAG, "Waiting for AIS receive buffer memory");
        vTaskDelay(pdMS_TO_TICKS(30000));
        websocket_message = heap_caps_malloc(AIS_MESSAGE_LIMIT + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    ais_frames.bytes = websocket_message;
    while (time(NULL) <= 1704067200) vTaskDelay(pdMS_TO_TICKS(1000));
    esp_websocket_client_config_t config = {
        .uri = AIS_STREAM_URL,
        .task_name = "ais_websocket",
        /* AIS must drain the ESP-Hosted receive path promptly. Priority 3 keeps
         * it below display/input work without allowing network buffers to pile
         * up during bursts of vessel reports. */
        .task_prio = 3,
        .task_stack = 6144,
        .buffer_size = 8192,
        .user_agent = "MissionControl-ESP32/1.1",
        .crt_bundle_attach = esp_crt_bundle_attach,
        .reconnect_timeout_ms = 15000,
        .network_timeout_ms = 15000,
        .ping_interval_sec = 20,
        .keep_alive_enable = true,
    };
    int64_t last_cache = 0;
    while (true) {
        /* The C6 transport shares one TLS gate. Yield for finite providers;
         * the published source state becomes offline during this pause while
         * last-received positions retain their explicit age. */
        if (!network_gate_acquire_named("AIS STREAM", portMAX_DELAY)) {
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }
        direct_connected = false;
        subscription_sent = false;
        ais_frames.used = 0;
        ais_frames.active = false;
        websocket = esp_websocket_client_init(&config);
        if (!websocket || esp_websocket_register_events(websocket, WEBSOCKET_EVENT_ANY,
                                                         websocket_event, NULL) != ESP_OK ||
            esp_websocket_client_start(websocket) != ESP_OK) {
            ESP_LOGE(TAG, "Could not start direct AISStream client");
            if (websocket) esp_websocket_client_destroy(websocket);
            websocket = NULL;
            network_gate_release();
            vTaskDelay(pdMS_TO_TICKS(30000));
            continue;
        }

        int64_t stream_started_ms = esp_timer_get_time() / 1000;
        while (true) {
            int64_t uptime_ms = esp_timer_get_time() / 1000;
            if (direct_connected && !subscription_sent &&
                uptime_ms - last_subscription_attempt_ms >= 1000) {
                subscription_sent = send_direct_subscription();
                last_subscription_attempt_ms = uptime_ms;
            }
            int64_t now = time(NULL);
            xSemaphoreTake(lock, portMAX_DELAY);
            for (size_t i = 0; i < direct_snapshot.vessel_count;) {
                if (now > 100000 && now - (direct_snapshot.vessels[i].position_received_at_utc ?
                    direct_snapshot.vessels[i].position_received_at_utc : direct_snapshot.vessels[i].updated_at_utc) > 1800) {
                    direct_snapshot.vessels[i] = direct_snapshot.vessels[--direct_snapshot.vessel_count];
                    continue;
                }
                ++i;
            }
            direct_snapshot.generated_at_utc = now; // local snapshot heartbeat, not AIS age
            direct_snapshot.ais_key_required = false;
            direct_snapshot.provider_connected = direct_connected && subscription_sent;
            direct_snapshot.gateway.active_vessels = direct_snapshot.vessel_count;
            direct_snapshot.gateway.stored_vessels = direct_snapshot.vessel_count;
            strlcpy(direct_snapshot.region, selected_region, sizeof(direct_snapshot.region));
            latest.status = MARITIME_CURRENT;
            latest.last_error = direct_connected ? ESP_OK : ESP_ERR_HTTP_CONNECT;
            latest.snapshot = direct_snapshot;
            bool should_cache = direct_snapshot.vessel_count && now - last_cache >= 300;
            if (should_cache) {
                last_cache = now;
                cached_snapshot = direct_snapshot;
            }
            xSemaphoreGive(lock);
            if (should_cache) cache_save(&cached_snapshot);
            if (network_gate_waiting() && uptime_ms - stream_started_ms >= 20000) {
                ESP_LOGI(TAG, "Yielding AIS transport for queued data service");
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(subscription_sent ? 2000 : 100));
        }
        esp_websocket_client_stop(websocket);
        esp_websocket_client_destroy(websocket);
        websocket = NULL;
        direct_connected = false;
        subscription_sent = false;
        xSemaphoreTake(lock, portMAX_DELAY);
        direct_snapshot.provider_connected = false;
        direct_snapshot.generated_at_utc = time(NULL);
        latest.status = MARITIME_CURRENT;
        latest.snapshot = direct_snapshot;
        xSemaphoreGive(lock);
        network_gate_release();
        /* Give the already-waiting finite provider the mutex before AIS joins
         * the back of the queue again. */
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}

static void noaa_water_level_task(void *argument)
{
    (void)argument;
    static const char *const stations[] = {"9076070", "9063012", "8311030", "9044030", "9014080"};
    vTaskDelay(pdMS_TO_TICKS(35000));
    while (time(NULL) <= 1704067200) vTaskDelay(pdMS_TO_TICKS(1000));
    while (true) {
        char *body = heap_caps_malloc(4097, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!body) { vTaskDelay(pdMS_TO_TICKS(30000)); continue; }
        for (size_t i = 0; i < 5; ++i) {
            if (!network_gate_acquire_named("MARITIME NOAA", portMAX_DELAY)) continue;
            response_buffer_t buffer = {.data = body, .capacity = 4096};
            char url[300];
            snprintf(url, sizeof(url), "https://api.tidesandcurrents.noaa.gov/api/prod/datagetter?product=water_level&application=MissionControl&date=latest&station=%s&datum=IGLD&time_zone=gmt&units=metric&format=json", stations[i]);
            esp_http_client_config_t config = {.url = url, .event_handler = http_event,
                .user_data = &buffer, .timeout_ms = 12000, .crt_bundle_attach = esp_crt_bundle_attach,
                .user_agent = "MissionControl-ESP32/2.0 (personal Great Lakes panel)"};
            esp_http_client_handle_t client = esp_http_client_init(&config);
            esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
            bool received = client && result == ESP_OK && !buffer.overflow && esp_http_client_get_status_code(client) == 200;
            maritime_waterway_t water = {0};
            if (received) {
                buffer.data[buffer.length] = 0;
                received = maritime_noaa_parse(buffer.data, buffer.length, time(NULL), &water);
            }
            if (client) esp_http_client_cleanup(client);
            network_gate_release();
            if (water.valid && !water.station_name[0])
                snprintf(water.station_name, sizeof(water.station_name), "%s", stations[i]);
            xSemaphoreTake(lock, portMAX_DELAY);
            direct_snapshot.waterways[i] = water;
            direct_snapshot.provider_connected = direct_connected && subscription_sent;
            direct_snapshot.generated_at_utc = time(NULL);
            latest.status = MARITIME_CURRENT;
            latest.snapshot = direct_snapshot;
            xSemaphoreGive(lock);
            if (!received) ESP_LOGW(TAG, "NOAA station %s unavailable", stations[i]);
        }
        free(body);
        vTaskDelay(pdMS_TO_TICKS(600000));
    }
}

esp_err_t maritime_service_init(void)
{
    if (lock) {
        return ESP_OK;
    }
    lock = xSemaphoreCreateMutex();
    if (!lock) {
        return ESP_ERR_NO_MEM;
    }
    latest_storage = heap_caps_calloc(1, sizeof(*latest_storage),
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    work_snapshot_storage = heap_caps_calloc(1, sizeof(*work_snapshot_storage),
                                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    cached_snapshot_storage = heap_caps_calloc(1, sizeof(*cached_snapshot_storage),
                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!latest_storage || !work_snapshot_storage || !cached_snapshot_storage) {
        free(latest_storage); latest_storage = NULL;
        free(work_snapshot_storage); work_snapshot_storage = NULL;
        free(cached_snapshot_storage); cached_snapshot_storage = NULL;
        vSemaphoreDelete(lock); lock = NULL;
        return ESP_ERR_NO_MEM;
    }
    memset(&latest, 0, sizeof(latest)); latest.status = MARITIME_DISABLED;
    memset(&direct_snapshot, 0, sizeof(direct_snapshot));
    direct_snapshot.schema_version = 2;
    nvs_handle_t credentials;
    if (nvs_open(CREDENTIAL_NAMESPACE, NVS_READONLY, &credentials) == ESP_OK) {
        size_t size = sizeof(ais_api_key);
        if (nvs_get_str(credentials, CREDENTIAL_KEY, ais_api_key, &size) != ESP_OK)
            ais_api_key[0] = 0;
        nvs_close(credentials);
    }
    if (cache_load(&cached_snapshot)) publish(MARITIME_CACHED, ESP_OK, &cached_snapshot);
    return ESP_OK;
}

esp_err_t maritime_service_start(const char *url)
{
    (void)url; // Legacy gateway setting is deliberately ignored in standalone mode.
    if (!lock || running) return ESP_ERR_INVALID_STATE;
    direct_mode = true;
    memset(&direct_snapshot, 0, sizeof(direct_snapshot));
    direct_snapshot.schema_version = 2;
    direct_snapshot.ais_key_required = !ais_api_key[0];
    if (xTaskCreate(direct_maritime_task, "maritime_direct", 6144, NULL, 2, NULL) != pdPASS)
        return ESP_ERR_NO_MEM;
    running = true;
    /* NOAA reads HTTPS and updates RAM only; it never calls flash/NVS. */
    if (xTaskCreateWithCaps(noaa_water_level_task, "maritime_noaa", 6144, NULL, 2, NULL,
                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
        ESP_LOGW(TAG, "Could not start NOAA water-level worker; stations unavailable");
    ESP_LOGI(TAG, "Maritime provider: standalone panel / AIS key %s", ais_api_key[0] ? "saved" : "required");
    return ESP_OK;
}

bool maritime_service_has_api_key(void)
{
    return ais_api_key[0] != 0;
}

uint32_t maritime_service_api_key_fingerprint(void)
{
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)ais_api_key; *p; ++p) {
        hash ^= *p;
        hash *= 16777619u;
    }
    return ais_api_key[0] ? hash : 0;
}

bool maritime_service_is_direct(void)
{
    return direct_mode;
}

esp_err_t maritime_service_set_api_key(const char *api_key)
{
    if (!api_key) return ESP_ERR_INVALID_ARG;
    size_t length = strlen(api_key);
    if (length < 16 || length >= sizeof(ais_api_key)) return ESP_ERR_INVALID_SIZE;
    nvs_handle_t handle = 0;
    esp_err_t result = nvs_open(CREDENTIAL_NAMESPACE, NVS_READWRITE, &handle);
    if (result == ESP_OK) result = nvs_set_str(handle, CREDENTIAL_KEY, api_key);
    if (result == ESP_OK) result = nvs_commit(handle);
    if (result == ESP_OK) strlcpy(ais_api_key, api_key, sizeof(ais_api_key));
    if (handle) nvs_close(handle);
    return result;
}

esp_err_t maritime_service_set_region(const char *region)
{
    if (!lock || !region || !region[0]) return ESP_ERR_INVALID_STATE;
    if (direct_mode) {
        static const char *const supported[] = {"all", "great-lakes", "detroit", "superior", "michigan", "huron", "erie", "ontario", "america"};
        bool supported_region = false;
        for (size_t i = 0; i < sizeof(supported) / sizeof(supported[0]); ++i)
            if (!strcmp(region, supported[i])) supported_region = true;
        if (!supported_region) return ESP_ERR_NOT_FOUND;
        // Dashboard lake selection filters locally; preserve all-five-lake collection.
        return ESP_OK;
    }
    if (!base_endpoint[0]) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    int length = snprintf(endpoint, sizeof(endpoint), "%s?region=%s", base_endpoint, region);
    xSemaphoreGive(lock);
    return length > 0 && (size_t)length < sizeof(endpoint) ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

esp_err_t maritime_service_set_favorites(const char *region, const uint32_t *mmsi, size_t count)
{
    if (!lock || !region || !region[0]) return ESP_ERR_INVALID_STATE;
    if (direct_mode) return ESP_OK;
    if (!base_endpoint[0]) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    int length = snprintf(endpoint, sizeof(endpoint), "%s?region=%s&favorites=", base_endpoint, region);
    for (size_t i = 0; i < count && i < MARITIME_MAX_FLEET && length > 0 &&
         (size_t)length < sizeof(endpoint); ++i) {
        if (!mmsi[i]) continue;
        int added = snprintf(endpoint + length, sizeof(endpoint) - (size_t)length,
                             "%s%lu", endpoint[length - 1] == '=' ? "" : ",",
                             (unsigned long)mmsi[i]);
        if (added < 0 || (size_t)added >= sizeof(endpoint) - (size_t)length) {
            length = sizeof(endpoint); break;
        }
        length += added;
    }
    xSemaphoreGive(lock);
    return length > 0 && (size_t)length < sizeof(endpoint) ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

bool maritime_service_copy_latest(maritime_result_t *result)
{
    if (!lock || !result) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest; xSemaphoreGive(lock); return true;
}
