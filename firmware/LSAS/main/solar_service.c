#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "snapshot_policy.h"
#include "refresh_schedule.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "solar_service.h"
#include "solar_history.h"
#include "solar_observations.h"
#include <math.h>
#include "network_gate.h"

#define SOLAR_RESPONSE_LIMIT (96U * 1024U)
#define SOLAR_REFRESH_SECONDS (30U * 60U)
#define SOLAR_RETRY_SECONDS 90U
#define SOLAR_SCHEMA 2U

static const char *TAG = "solar_service";
static const char *BASE = "https://services.swpc.noaa.gov";
static SemaphoreHandle_t lock;
static solar_result_t latest;
static refresh_schedule_t schedule;

typedef struct { char *data; size_t length; bool overflow; } buffer_t;

static esp_err_t http_event(esp_http_client_event_t *event)
{
    buffer_t *buffer = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = SOLAR_RESPONSE_LIMIT - buffer->length;
        if ((size_t)event->data_len > available) { buffer->overflow = true; return ESP_FAIL; }
        memcpy(buffer->data + buffer->length, event->data, event->data_len);
        buffer->length += event->data_len;
    }
    return ESP_OK;
}

static esp_err_t fetch_json(const char *path, cJSON **document)
{
    char url[220]; snprintf(url, sizeof(url), "%s%s", BASE, path);
    buffer_t buffer = {.data = heap_caps_malloc(SOLAR_RESPONSE_LIMIT + 1,
                                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)};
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
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    *document = NULL;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0';
        *document = cJSON_ParseWithLength(buffer.data, buffer.length);
        if (!*document) result = ESP_ERR_INVALID_RESPONSE;
    }
    if (client) esp_http_client_cleanup(client);
    free(buffer.data);
    if (result != ESP_OK) ESP_LOGW(TAG, "%s failed: %s (HTTP %d)", path, esp_err_to_name(result), code);
    return result;
}

static const cJSON *first(const cJSON *root)
{
    return cJSON_IsArray(root) ? cJSON_GetArrayItem(root, 0) : NULL;
}

static float number(const cJSON *object, const char *name)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsNumber(item) ? (float)item->valuedouble : 0.0f;
}

static uint8_t scale_value(const cJSON *root, const char *name)
{
    const cJSON *zero = cJSON_GetObjectItemCaseSensitive(root, "0");
    const cJSON *group = cJSON_GetObjectItemCaseSensitive(zero, name);
    const cJSON *scale = cJSON_GetObjectItemCaseSensitive(group, "Scale");
    if (cJSON_IsNumber(scale)) return (uint8_t)scale->valueint;
    if (cJSON_IsString(scale)) return (uint8_t)atoi(scale->valuestring);
    return 0;
}

static void publish(solar_status_t status, esp_err_t error, const solar_snapshot_t *snapshot)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (snapshot && status == SOLAR_CACHED &&
        !snapshot_cache_should_restore(latest.snapshot.schema_version != 0,
            latest.snapshot.fetched_at_utc, snapshot->fetched_at_utc)) {
        snapshot = NULL;
        if (error == ESP_OK) { xSemaphoreGive(lock); return; }
    }
    latest.status = status; latest.last_error = error;
    if (snapshot) latest.snapshot = *snapshot;
    xSemaphoreGive(lock);
}

static void cache_save(const solar_snapshot_t *snapshot)
{
    nvs_handle_t handle;
    if (nvs_open("solar", NVS_READWRITE, &handle) != ESP_OK) return;
    if (nvs_set_blob(handle, "snapshot_v1", snapshot, sizeof(*snapshot)) == ESP_OK) nvs_commit(handle);
    nvs_close(handle);
}

static bool cache_load(solar_snapshot_t *snapshot)
{
    nvs_handle_t handle;
    if (nvs_open("solar", NVS_READONLY, &handle) != ESP_OK) return false;
    memset(snapshot,0,sizeof(*snapshot));
    size_t size = sizeof(*snapshot);
    esp_err_t result = nvs_get_blob(handle, "snapshot_v1", snapshot, &size);
    nvs_close(handle);
    return result == ESP_OK && ((size == sizeof(*snapshot) && snapshot->schema_version == SOLAR_SCHEMA) || (size == offsetof(solar_snapshot_t,observations) && snapshot->schema_version == 1));
}

static esp_err_t fetch_snapshot(solar_snapshot_t *out)
{
    memset(out, 0, sizeof(*out)); out->schema_version = SOLAR_SCHEMA;
    cJSON *json = NULL; esp_err_t result;
    if ((result = fetch_json("/products/summary/10cm-flux.json", &json)) != ESP_OK) return result;
    if(solar_number(first(json),"flux",&out->solar_flux)&&out->solar_flux>0)out->valid_metrics|=1U;
    solar_observation_stamp(out,0,first(json),0,1);cJSON_Delete(json);
    if ((result = fetch_json("/products/noaa-planetary-k-index.json", &json)) != ESP_OK) return result;
    const cJSON *last = cJSON_GetArrayItem(json, cJSON_GetArraySize(json) - 1);
    if(solar_number(last,"Kp",&out->kp_index)&&out->kp_index>=0&&out->kp_index<=9)out->valid_metrics|=1U<<1;
    float a;if(solar_number(last,"a_running",&a)&&a>=0&&a<1000){out->a_index=(int)a;out->valid_metrics|=1U<<2;}
    solar_observation_stamp(out,1,last,10800,2);solar_observation_stamp(out,2,last,0,2);
    sh_record_t *history=heap_caps_calloc(128,sizeof(*history),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(history){unsigned count=solar_kp_records(json,time(NULL),history,128);solar_history_offer_observations(history,count);}cJSON_Delete(json);
    if ((result = fetch_json("/json/goes/primary/xray-flares-latest.json", &json)) != ESP_OK) return result;
    const cJSON *xray = first(json); const cJSON *value;
    value = cJSON_GetObjectItemCaseSensitive(xray, "current_class");
    if (cJSON_IsString(value)&&solar_xray_valid(value->valuestring)) strlcpy(out->xray_class, value->valuestring, sizeof(out->xray_class));
    value = cJSON_GetObjectItemCaseSensitive(xray, "max_class");
    if (cJSON_IsString(value)&&solar_xray_valid(value->valuestring)) strlcpy(out->flare_peak_class, value->valuestring, sizeof(out->flare_peak_class));
    if(out->xray_class[0])out->valid_metrics|=1U<<3;
    solar_observation_stamp(out,3,xray,0,1);
    cJSON_Delete(json);
    if ((result = fetch_json("/products/noaa-scales.json", &json)) != ESP_OK) return result;
    out->radio_blackout = scale_value(json, "R"); out->radiation_storm = scale_value(json, "S");
    out->geomagnetic_storm = scale_value(json, "G");
    const cJSON *scale_row=cJSON_GetObjectItemCaseSensitive(json,"0");
    const cJSON *date=cJSON_GetObjectItemCaseSensitive(scale_row,"DateStamp"),*clock=cJSON_GetObjectItemCaseSensitive(scale_row,"TimeStamp");
    char stamp[64]="";if(cJSON_IsString(date)&&cJSON_IsString(clock))snprintf(stamp,sizeof(stamp),"%sT%s",date->valuestring,clock->valuestring);
    const char *scale_names[]={"R","S","G"};for(unsigned i=0;i<3;i++){const cJSON *group=cJSON_GetObjectItemCaseSensitive(scale_row,scale_names[i]);float level;if(solar_number(group,"Scale",&level)&&level>=0&&level<=5&&floorf(level)==level)out->valid_metrics|=1U<<(6+i);out->observations[6+i]=(solar_metric_stamp_t){.observed_utc=solar_parse_utc(stamp),.quality=3};}
    cJSON_Delete(json);
    if ((result = fetch_json("/products/summary/solar-wind-speed.json", &json)) != ESP_OK) return result;
    if(solar_number(first(json),"proton_speed",&out->solar_wind_speed)&&out->solar_wind_speed>0)out->valid_metrics|=1U<<4;
    solar_observation_stamp(out,4,first(json),0,1);cJSON_Delete(json);
    if ((result = fetch_json("/products/summary/solar-wind-mag-field.json", &json)) != ESP_OK) return result;
    if(solar_number(first(json),"bt",&out->magnetic_field)&&out->magnetic_field>=0)out->valid_metrics|=1U<<5;
    solar_observation_stamp(out,5,first(json),0,1);cJSON_Delete(json);
    out->fetched_at_utc = time(NULL);
    return ESP_OK;
}

static void solar_task(void *argument)
{
    (void)argument;
    publish(SOLAR_LOADING, ESP_OK, NULL);
    solar_snapshot_t snapshot;
    esp_err_t result = ESP_ERR_TIMEOUT;
    if (network_gate_acquire_named("SOLAR", portMAX_DELAY)) {
        result = fetch_snapshot(&snapshot);
        network_gate_release();
    }
    if (result == ESP_OK) {
        solar_history_offer(&snapshot);
        cache_save(&snapshot); publish(SOLAR_CURRENT, ESP_OK, &snapshot);
        ESP_LOGI(TAG, "NOAA SWPC solar conditions updated");
    } else {
        xSemaphoreTake(lock, portMAX_DELAY);
        bool have_snapshot = latest.snapshot.schema_version != 0;
        xSemaphoreGive(lock);
        publish(have_snapshot ? SOLAR_CACHED : SOLAR_ERROR, result, NULL);
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    refresh_schedule_finish(&schedule, esp_timer_get_time(),
        (result == ESP_OK ? SOLAR_REFRESH_SECONDS : SOLAR_RETRY_SECONDS) * 1000000LL);
    xSemaphoreGive(lock);
    vTaskDelete(NULL);
}

esp_err_t solar_service_init(void)
{
    solar_history_init();
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    memset(&latest, 0, sizeof(latest)); latest.status = SOLAR_IDLE;
    solar_snapshot_t cached;
    if (cache_load(&cached)) publish(SOLAR_CACHED, ESP_OK, &cached);
    return ESP_OK;
}

esp_err_t solar_service_start(void)
{
    if (!lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    bool admitted = refresh_schedule_try_start(&schedule, esp_timer_get_time());
    xSemaphoreGive(lock);
    if (!admitted) return ESP_OK;
    /* Reserve before task creation: a fast task must not have its completed
     * state overwritten by the caller after xTaskCreate returns. */
    if (xTaskCreate(solar_task, "solar", 6144, NULL, 3, NULL) == pdPASS) return ESP_OK;
    xSemaphoreTake(lock, portMAX_DELAY);
    refresh_schedule_finish(&schedule, esp_timer_get_time(), SOLAR_RETRY_SECONDS * 1000000LL);
    latest.last_error = ESP_ERR_NO_MEM;
    latest.status = latest.snapshot.schema_version ? SOLAR_CACHED : SOLAR_ERROR;
    xSemaphoreGive(lock);
    return ESP_ERR_NO_MEM;
}

bool solar_service_copy_latest(solar_result_t *result)
{
    if (!result || !lock) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest; xSemaphoreGive(lock);
    return true;
}
