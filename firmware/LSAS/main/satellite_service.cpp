#include "satellite_service.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include "Sgp4.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "network_gate.h"
#include "sd_storage.h"

extern "C" const char mission_control_gts_we1_cert[];

namespace {
constexpr uint32_t SCHEMA = 1;
constexpr uint32_t REFRESH_SECONDS = 12U * 60U * 60U;
constexpr uint32_t RETRY_SECONDS = 90;
constexpr uint32_t CACHE_MAX_AGE = 7U * 24U * 60U * 60U;
constexpr char CACHE_FILE[] = "satellites/tle_v1.bin";
constexpr char TLE_FEED_URL[] = "https://www.amsat.org/tle/current/nasabare.txt";
constexpr size_t TLE_RESPONSE_LIMIT = 24U * 1024U;
const char *TAG = "satellite_service";

struct Definition { const char *name; uint32_t catalog; };
constexpr Definition DEFINITIONS[SATELLITE_COUNT] = {
    {"ISS (ZARYA)", 25544}, {"SO-50", 27607}, {"AO-91", 43017},
    {"RS-44", 44909}, {"FO-29", 24278}, {"AO-7", 7530},
    {"NOAA 18", 28654}, {"NOAA 19", 33591}
};

struct TleEntry { char name[25]; char line1[80]; char line2[80]; uint32_t updated_at; };
struct TleCache { uint32_t schema; TleEntry entries[SATELLITE_COUNT]; };
struct Buffer { char *data; size_t length; bool overflow; };

SemaphoreHandle_t lock;
satellite_result_t latest;
uint32_t health_oldest_tle_fetch;
Sgp4 predictors[SATELLITE_COUNT];
TleCache cache;
bool loaded[SATELLITE_COUNT];
bool running;
double site_latitude = 42.7900;
double site_longitude = -83.6300;
double requested_latitude = 42.7900;
double requested_longitude = -83.6300;
uint32_t requested_site_revision = 1;
uint32_t applied_site_revision;

/* Only satellite_task may mutate Sgp4 objects. Settings callers publish a
 * short command under the snapshot mutex, never wait for pass calculation. */
void apply_requested_site()
{
    xSemaphoreTake(lock, portMAX_DELAY);
    uint32_t revision = requested_site_revision;
    double latitude = requested_latitude, longitude = requested_longitude;
    xSemaphoreGive(lock);
    if (revision == applied_site_revision) return;
    site_latitude = latitude; site_longitude = longitude;
    for (unsigned i = 0; i < SATELLITE_COUNT; ++i)
        predictors[i].site(latitude, longitude, 0.0);
    applied_site_revision = revision;
}

esp_err_t http_event(esp_http_client_event_t *event)
{
    Buffer *buffer = static_cast<Buffer *>(event->user_data);
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) return ESP_OK;
    if (buffer->length + event->data_len >= TLE_RESPONSE_LIMIT) {
        buffer->overflow = true; return ESP_FAIL;
    }
    memcpy(buffer->data + buffer->length, event->data, event->data_len);
    buffer->length += event->data_len;
    return ESP_OK;
}

uint32_t julian_to_unix(double julian)
{
    return static_cast<uint32_t>((julian - 2440587.5) * 86400.0 + 0.5);
}

void publish(satellite_status_t status, esp_err_t error,
             const satellite_snapshot_t *snapshot = nullptr)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    latest.status = status; latest.last_error = error;
    if (snapshot) {latest.snapshot = *snapshot;
        uint32_t oldest=0;for(unsigned i=0;i<SATELLITE_COUNT;i++)if(loaded[i]&&cache.entries[i].updated_at&&(!oldest||cache.entries[i].updated_at<oldest))oldest=cache.entries[i].updated_at;
        health_oldest_tle_fetch=oldest;
    }
    xSemaphoreGive(lock);
}

bool initialize(unsigned index, const TleEntry &entry)
{
    char line1[130] = {}, line2[130] = {};
    strlcpy(line1, entry.line1, sizeof(line1));
    strlcpy(line2, entry.line2, sizeof(line2));
    /* The library returns false when an identical TLE is already active. */
    bool changed = predictors[index].init(entry.name, line1, line2);
    predictors[index].site(site_latitude, site_longitude, 0.0);
    return changed || strcmp(predictors[index].line1, entry.line1) == 0;
}

bool load_cache()
{
    memset(&cache, 0, sizeof(cache));
    if (sd_storage_read_blob(CACHE_FILE, &cache, sizeof(cache)) != ESP_OK || cache.schema != SCHEMA)
        return false;
    uint32_t now = static_cast<uint32_t>(time(nullptr));
    bool any = false;
    for (unsigned i = 0; i < SATELLITE_COUNT; ++i) {
        const TleEntry &entry = cache.entries[i];
        if (!entry.line1[0] || !entry.line2[0] || !entry.updated_at ||
            now < entry.updated_at || now - entry.updated_at > CACHE_MAX_AGE) continue;
        loaded[i] = initialize(i, entry); any |= loaded[i];
    }
    return any;
}

esp_err_t fetch_all(TleCache &download)
{
    Buffer buffer = {.data = static_cast<char *>(heap_caps_malloc(
        TLE_RESPONSE_LIMIT + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)),
        .length = 0, .overflow = false};
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {};
    config.url = TLE_FEED_URL;
    config.event_handler = http_event;
    config.user_data = &buffer;
    config.timeout_ms = 12000;
    /* AMSAT is served by the same GTS WE1 chain used by PSK Reporter. The
     * ESP-IDF bundle on this target lacks that intermediate. */
    config.cert_pem = mission_control_gts_we1_cert;
    config.user_agent = "MissionControl-ESP32/2.0";
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    if (client) esp_http_client_cleanup(client);
    if (result != ESP_OK) { free(buffer.data); return result; }
    buffer.data[buffer.length] = '\0';
    char *save = nullptr;
    char *name = strtok_r(buffer.data, "\r\n", &save);
    unsigned found = 0;
    while (name) {
        char *line1 = strtok_r(nullptr, "\r\n", &save);
        char *line2 = strtok_r(nullptr, "\r\n", &save);
        if (!line1 || !line2) break;
        if (!strncmp(line1, "1 ", 2) && !strncmp(line2, "2 ", 2)) {
            uint32_t catalog = strtoul(line1 + 2, nullptr, 10);
            for (unsigned i = 0; i < SATELLITE_COUNT; ++i) {
                if (DEFINITIONS[i].catalog != catalog) continue;
                TleEntry &entry = download.entries[i];
                memset(&entry, 0, sizeof(entry));
                strlcpy(entry.name, name, sizeof(entry.name));
                strlcpy(entry.line1, line1, sizeof(entry.line1));
                strlcpy(entry.line2, line2, sizeof(entry.line2));
                entry.updated_at = static_cast<uint32_t>(time(nullptr));
                found++; break;
            }
        }
        name = strtok_r(nullptr, "\r\n", &save);
    }
    free(buffer.data);
    return found ? ESP_OK : ESP_ERR_NOT_FOUND;
}

void calculate(satellite_snapshot_t &snapshot)
{
    apply_requested_site();
    memset(&snapshot, 0, sizeof(snapshot)); snapshot.schema_version = SCHEMA;
    uint32_t now = static_cast<uint32_t>(time(nullptr));
    for (unsigned i = 0; i < SATELLITE_COUNT; ++i) {
        satellite_record_t &record = snapshot.satellites[i];
        strlcpy(record.name, DEFINITIONS[i].name, sizeof(record.name));
        record.catalog_number = DEFINITIONS[i].catalog;
        if (!loaded[i]) continue;
        predictors[i].site(site_latitude, site_longitude, 0.0);
        predictors[i].findsat(static_cast<unsigned long>(now));
        record.azimuth = predictors[i].satAz;
        record.elevation = predictors[i].satEl;
        record.range_km = predictors[i].satDist;
        record.above_horizon = std::isfinite(record.elevation) && std::isfinite(record.azimuth) && record.elevation >= 0.0f;
        passinfo pass = {};
        bool prediction_ready = predictors[i].initpredpoint(static_cast<unsigned long>(now), 0.0);
        record.valid = prediction_ready && predictors[i].nextpass(&pass, 30, false, 5.0);
        if (record.valid) {
            record.aos_utc = julian_to_unix(pass.jdstart);
            record.max_utc = julian_to_unix(pass.jdmax);
            record.los_utc = julian_to_unix(pass.jdstop);
            record.max_elevation = pass.maxelevation;
            record.aos_azimuth = pass.azstart;
            record.los_azimuth = pass.azstop;
            snapshot.valid_count++;
        }
    }
    snapshot.calculated_at_utc = now;
}

void satellite_task(void *)
{
    apply_requested_site();
    bool cached = load_cache();
    if (cached) {
        satellite_snapshot_t snapshot; calculate(snapshot);
        publish(SATELLITE_CACHED, ESP_OK, &snapshot);
    }
    /* Let weather, the first aircraft sweep and the initial AIS handshake
     * establish before requesting the twice-daily orbital data document. */
    vTaskDelay(pdMS_TO_TICKS(45000));
    while (true) {
        publish(SATELLITE_LOADING, ESP_OK);
        unsigned successes = 0; esp_err_t last_error = ESP_FAIL;
        /* AMSAT publishes the relevant amateur fleet in one compact document.
         * One transfer is dramatically gentler on ESP-Hosted than eight TLS
         * sessions and remains independent from the unreachable CelesTrak host. */
        bool network_session = network_gate_acquire_named("SATELLITES", portMAX_DELAY);
        TleCache download = {};
        last_error = network_session ? fetch_all(download) : ESP_ERR_TIMEOUT;
        /* fetch_all has already destroyed the HTTP client. Pass prediction is
         * CPU work, not transport work, and must not hold every feed waiting. */
        if (network_session) network_gate_release();
        for (unsigned i = 0; i < SATELLITE_COUNT; ++i) {
            TleEntry &entry = download.entries[i];
            if (last_error == ESP_OK && entry.line1[0] && initialize(i, entry)) {
                cache.entries[i] = entry; loaded[i] = true; successes++;
                /* Initialize the fleet, then calculate once below. Repeating
                 * all next-pass searches after each entry wastes CPU. */
                ESP_LOGI(TAG, "Orbit data ready for %s (%u/%u)",
                         DEFINITIONS[i].name, successes, SATELLITE_COUNT);
            } else if (!loaded[i]) {
                ESP_LOGW(TAG, "TLE update failed for %s: %s",
                         DEFINITIONS[i].name, entry.line1[0] ?
                         esp_err_to_name(last_error) : "not present in AMSAT feed");
            }
        }
        if (successes) {
            cached = true;
            cache.schema = SCHEMA;
            sd_storage_write_blob(CACHE_FILE, &cache, sizeof(cache));
            satellite_snapshot_t snapshot; calculate(snapshot);
            publish(SATELLITE_CURRENT, ESP_OK, &snapshot);
            ESP_LOGI(TAG, "Orbit data updated for %u/%u satellites", successes, SATELLITE_COUNT);
        } else if (!cached) publish(SATELLITE_ERROR, last_error);

        uint32_t elapsed = 0;
        const uint32_t interval = successes ? REFRESH_SECONDS : RETRY_SECONDS;
        while (elapsed < interval) {
            vTaskDelay(pdMS_TO_TICKS(1000)); elapsed++;
            if (elapsed % 30 == 0) {
                satellite_snapshot_t snapshot; calculate(snapshot);
                publish(successes ? SATELLITE_CURRENT :
                        cached ? SATELLITE_CACHED : SATELLITE_ERROR,
                        successes ? ESP_OK : last_error, &snapshot);
            }
        }
    }
}
} // namespace

extern "C" esp_err_t satellite_service_init(void)
{
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    memset(&latest, 0, sizeof(latest)); latest.status = SATELLITE_IDLE;
    memset(&cache, 0, sizeof(cache)); memset(loaded, 0, sizeof(loaded));
    return ESP_OK;
}

extern "C" esp_err_t satellite_service_start(double latitude, double longitude)
{
    if (!lock) return ESP_ERR_INVALID_STATE;
    if (!std::isfinite(latitude) || !std::isfinite(longitude) ||
        latitude < -90 || latitude > 90 || longitude < -180 || longitude > 180)
        return ESP_ERR_INVALID_ARG;
    satellite_service_set_location(latitude, longitude);
    xSemaphoreTake(lock, portMAX_DELAY);
    if (running) { xSemaphoreGive(lock); return ESP_OK; }
    running = true;
    xSemaphoreGive(lock);
    if (xTaskCreateWithCaps(satellite_task, "satellite", 8192, nullptr, 3, nullptr,
                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS) return ESP_OK;
    xSemaphoreTake(lock, portMAX_DELAY);
    running = false;
    xSemaphoreGive(lock);
    return ESP_ERR_NO_MEM;
}

extern "C" void satellite_service_set_location(double latitude, double longitude)
{
    if (!lock || !std::isfinite(latitude) || !std::isfinite(longitude) ||
        latitude < -90 || latitude > 90 || longitude < -180 || longitude > 180) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (requested_latitude != latitude || requested_longitude != longitude) {
        requested_latitude = latitude; requested_longitude = longitude;
        requested_site_revision++;
    }
    xSemaphoreGive(lock);
}

extern "C" bool satellite_service_copy_latest(satellite_result_t *result)
{
    if (!result || !lock) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest; xSemaphoreGive(lock);
    return true;
}

extern "C" uint32_t satellite_service_tle_fetched_at(void){
 if(!lock||xSemaphoreTake(lock,0)!=pdTRUE) return 0;
 uint32_t at=health_oldest_tle_fetch;
 xSemaphoreGive(lock);
 return at;
}
