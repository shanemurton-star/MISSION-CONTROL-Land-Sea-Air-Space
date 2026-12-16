#include "radio_spots_service.h"
#include "radio_spots_xml.h"
#include "radio_spots_xml.h"
#include "reach_summary.h"
#include "radio_band_activity.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "snapshot_policy.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "network_gate.h"
#include "nvs.h"
#include "sd_storage.h"

#define SPOTS_SCHEMA 3U
#define RESPONSE_LIMIT (256U * 1024U)
#define REFRESH_SECONDS (10U * 60U)
#define REACH_REFRESH_SECONDS (5U * 60U)
#define RETRY_SECONDS 90U
#define CACHE_FILE "radio/spots_v2.bin"
#define REACH_SCHEMA 3U
#define REACH_CACHE_FILE "radio/reach_v1.bin"
#define REACH_CACHE_FILE_V2 "radio/reach_v2.bin"
#define REACH_CACHE_MAGIC 0x52454143U

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t header_size;
    uint16_t spot_size;
    uint16_t receiver_count;
    uint16_t total_reports;
    uint16_t flags;
    int64_t fetched_at_utc;
    char callsign[20];
} reach_cache_header_t;

static const char *TAG = "radio_spots";
static SemaphoreHandle_t lock;
static radio_spots_result_t *latest;
static bool running;
static feed_timing_t feed_schedule;
static feed_action_t feed_progress;
static void feed_phase(feed_action_t);
static bool reach_running;
static int64_t reach_next_fetch_us;
static char reach_last_callsign[20];
static signal_reach_result_t *latest_reach;
static reach_summary_t reach_summary;

bool radio_spots_service_copy_reach_summary(reach_summary_t *out)
{
    if(!out || !lock || xSemaphoreTake(lock,0)!=pdTRUE) return false;
    *out=reach_summary;xSemaphoreGive(lock);return true;
}
static char station_callsign[20];
static char station_grid[9];
static double home_latitude = 42.7900, home_longitude = -83.6300;
static uint8_t selected_modes = 0xFF;
static bool grid_alerts_enabled;
bool radio_spots_service_grid_alerts_enabled(void) { return grid_alerts_enabled; }
esp_err_t radio_spots_service_set_grid_alerts(bool enabled)
{
    nvs_handle_t handle;esp_err_t result=nvs_open("radio_spots",NVS_READWRITE,&handle);
    if(result!=ESP_OK) return result;
    result=nvs_set_u8(handle,"grid_alerts",enabled?1:0);
    if(result==ESP_OK) result=nvs_commit(handle);
    nvs_close(handle);
    if(result==ESP_OK) grid_alerts_enabled=enabled;
    return result;
}

/* PSK Reporter's Cloudflare endpoint currently chains through Google Trust
 * Services WE1. The ESP-IDF bundle on this target does not contain its R4
 * chain, so trust the public intermediate explicitly (valid through 2029). */
const char mission_control_gts_we1_cert[] =
    "-----BEGIN CERTIFICATE-----\n"
    "MIICnzCCAiWgAwIBAgIQf/MZd5csIkp2FV0TttaF4zAKBggqhkjOPQQDAzBHMQsw\n"
    "CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU\n"
    "MBIGA1UEAxMLR1RTIFJvb3QgUjQwHhcNMjMxMjEzMDkwMDAwWhcNMjkwMjIwMTQw\n"
    "MDAwWjA7MQswCQYDVQQGEwJVUzEeMBwGA1UEChMVR29vZ2xlIFRydXN0IFNlcnZp\n"
    "Y2VzMQwwCgYDVQQDEwNXRTEwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAARvzTr+\n"
    "Z1dHTCEDhUDCR127WEcPQMFcF4XGGTfn1XzthkubgdnXGhOlCgP4mMTG6J7/EFmP\n"
    "LCaY9eYmJbsPAvpWo4H+MIH7MA4GA1UdDwEB/wQEAwIBhjAdBgNVHSUEFjAUBggr\n"
    "BgEFBQcDAQYIKwYBBQUHAwIwEgYDVR0TAQH/BAgwBgEB/wIBADAdBgNVHQ4EFgQU\n"
    "kHeSNWfE/6jMqeZ72YB5e8yT+TgwHwYDVR0jBBgwFoAUgEzW63T/STaj1dj8tT7F\n"
    "avCUHYwwNAYIKwYBBQUHAQEEKDAmMCQGCCsGAQUFBzAChhhodHRwOi8vaS5wa2ku\n"
    "Z29vZy9yNC5jcnQwKwYDVR0fBCQwIjAgoB6gHIYaaHR0cDovL2MucGtpLmdvb2cv\n"
    "ci9yNC5jcmwwEwYDVR0gBAwwCjAIBgZngQwBAgEwCgYIKoZIzj0EAwMDaAAwZQIx\n"
    "AOcCq1HW90OVznX+0RGU1cxAQXomvtgM8zItPZCuFQ8jSBJSjz5keROv9aYsAm5V\n"
    "sQIwJonMaAFi54mrfhfoFNZEfuNMSQ6/bIBiNLiyoX46FohQvKeIoJ99cx7sUkFN\n"
    "7uJW\n"
    "-----END CERTIFICATE-----\n";

typedef struct { char *data; size_t length; bool overflow; } buffer_t;

static esp_err_t http_event(esp_http_client_event_t *event)
{
    buffer_t *buffer = event->user_data;
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) return ESP_OK;
    if (buffer->length + event->data_len > RESPONSE_LIMIT) { buffer->overflow = true; return ESP_FAIL; }
    memcpy(buffer->data + buffer->length, event->data, event->data_len);
    buffer->length += event->data_len;
    return ESP_OK;
}

static void maidenhead(double latitude, double longitude, char output[5])
{
    longitude += 180.0; latitude += 90.0;
    output[0] = 'A' + (int)(longitude / 20.0);
    output[1] = 'A' + (int)(latitude / 10.0);
    output[2] = '0' + ((int)(longitude / 2.0) % 10);
    output[3] = '0' + ((int)latitude % 10); output[4] = '\0';
}

static bool grid_coordinates(const char *grid, double *latitude, double *longitude)
{
    if (!grid || strlen(grid) < 4) return false;
    char a = grid[0] >= 'a' ? grid[0] - 32 : grid[0];
    char b = grid[1] >= 'a' ? grid[1] - 32 : grid[1];
    if (a < 'A' || a > 'R' || b < 'A' || b > 'R' ||
        grid[2] < '0' || grid[2] > '9' || grid[3] < '0' || grid[3] > '9') return false;
    *longitude = -180.0 + (a - 'A') * 20.0 + (grid[2] - '0') * 2.0 + 1.0;
    *latitude = -90.0 + (b - 'A') * 10.0 + (grid[3] - '0') + 0.5;
    if (strlen(grid) >= 6) {
        char c = grid[4] >= 'A' && grid[4] <= 'Z' ? grid[4] + 32 : grid[4];
        char d = grid[5] >= 'A' && grid[5] <= 'Z' ? grid[5] + 32 : grid[5];
        if (c >= 'a' && c <= 'x' && d >= 'a' && d <= 'x') {
            *longitude += (c - 'a') * (2.0 / 24.0) - 1.0 + (1.0 / 24.0);
            *latitude += (d - 'a') * (1.0 / 24.0) - 0.5 + (0.5 / 24.0);
        }
    }
    return true;
}

static float distance_miles(const char *grid)
{
    double lat, lon; if (!grid_coordinates(grid, &lat, &lon)) return 0.0f;
    double p1 = home_latitude * M_PI / 180.0, p2 = lat * M_PI / 180.0;
    double dp = (lat - home_latitude) * M_PI / 180.0;
    double dl = (lon - home_longitude) * M_PI / 180.0;
    double a = sin(dp / 2) * sin(dp / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
    return (float)(3958.7613 * 2.0 * atan2(sqrt(a), sqrt(1.0 - a)));
}

static float bearing_degrees(const char *grid)
{
    double lat, lon; if (!grid_coordinates(grid, &lat, &lon)) return 0.0f;
    double p1 = home_latitude * M_PI / 180.0, p2 = lat * M_PI / 180.0;
    double dl = (lon - home_longitude) * M_PI / 180.0;
    double value = atan2(sin(dl) * cos(p2), cos(p1) * sin(p2) -
                         sin(p1) * cos(p2) * cos(dl));
    double degrees = value * 180.0 / M_PI;
    return (float)(degrees < 0 ? degrees + 360.0 : degrees);
}

static void attribute(const char *tag, const char *name, char *output, size_t size)
{
    output[0] = '\0'; char needle[40]; snprintf(needle, sizeof(needle), "%s=\"", name);
    const char *start = strstr(tag, needle); if (!start) return; start += strlen(needle);
    const char *end = strchr(start, '"'); if (!end) return;
    size_t length = (size_t)(end - start); if (length >= size) length = size - 1;
    memcpy(output, start, length); output[length] = '\0';
}

static uint8_t mode_bit(const char *mode)
{
    if (!strcasecmp(mode, "FT8")) return RADIO_MODE_FT8;
    if (!strcasecmp(mode, "FT4")) return RADIO_MODE_FT4;
    if (!strcasecmp(mode, "JS8")) return RADIO_MODE_JS8;
    if (!strcasecmp(mode, "WSPR")) return RADIO_MODE_WSPR;
    if (strcasestr(mode, "PSK")) return RADIO_MODE_PSK;
    if (strcasestr(mode, "RTTY")) return RADIO_MODE_RTTY;
    if (!strcasecmp(mode, "CW")) return RADIO_MODE_CW;
    return RADIO_MODE_OTHER;
}

static int band_index(uint32_t hz, const char **name)
{
    struct { uint32_t low, high; const char *name; } bands[] = {
        {1800000, 2000000, "160m"}, {3500000, 4000000, "80m"},
        {5000000, 5500000, "60m"}, {7000000, 7300000, "40m"},
        {10100000, 10150000, "30m"}, {14000000, 14350000, "20m"},
        {18068000, 18168000, "17m"}, {21000000, 21450000, "15m"},
        {24890000, 24990000, "12m"}, {28000000, 29700000, "10m"},
        {50000000, 54000000, "6m"}
    };
    for (int i = 0; i < 11; ++i) if (hz >= bands[i].low && hz <= bands[i].high) {
        *name = bands[i].name; return i;
    }
    *name = "--"; return -1;
}

static void publish(radio_spots_status_t status, esp_err_t error,
                    const radio_spots_snapshot_t *snapshot)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (snapshot && status == RADIO_SPOTS_CACHED &&
        !snapshot_cache_should_restore(latest->snapshot.schema_version != 0,
            latest->snapshot.fetched_at_utc, snapshot->fetched_at_utc)) {
        snapshot = NULL;
        if (error == ESP_OK) { xSemaphoreGive(lock); return; }
    }
    latest->status = status; latest->last_error = error; latest->mode_mask = selected_modes;
    if (snapshot) latest->snapshot = *snapshot;
    xSemaphoreGive(lock);
}

static void publish_reach(radio_spots_status_t status, esp_err_t error,
                          const signal_reach_snapshot_t *snapshot)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if(snapshot && station_callsign[0] && strcasecmp(snapshot->callsign,station_callsign)){xSemaphoreGive(lock);return;}
    if (snapshot && latest_reach->snapshot.fetched_at_utc > snapshot->fetched_at_utc) {
        /* Retain the newest successful result even if an older SD cache is
         * encountered after a rate limit or a page revisit. */
        snapshot = NULL;
    }
    latest_reach->status = status;
    latest_reach->last_error = error;
    int64_t remaining_us = reach_next_fetch_us - esp_timer_get_time();
    latest_reach->next_refresh_utc = time(NULL) +
        (remaining_us > 0 ? (remaining_us + 999999) / 1000000 : 0);
    if (snapshot) latest_reach->snapshot = *snapshot;
    if(snapshot)reach_summary_build(&reach_summary,snapshot);
    reach_summary.status=status;reach_summary.next_refresh_utc=latest_reach->next_refresh_utc;
    xSemaphoreGive(lock);
}

static void encode_callsign(const char *input, char *output, size_t size)
{
    size_t used = 0;
    for (; input && *input && used + 1 < size; ++input) {
        unsigned char c = (unsigned char)*input;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') {
            output[used++] = (char)c;
        } else if (c == '/' && used + 3 < size) {
            output[used++] = '%'; output[used++] = '2'; output[used++] = 'F';
        }
    }
    output[used] = '\0';
}

static esp_err_t parse_reach_xml(char *xml, signal_reach_snapshot_t *snapshot)
{
    char *cursor = xml;
    while ((cursor = strstr(cursor, "<receptionReport "))) {
        char *end = strstr(cursor, "/>"); if (!end) break;
        char saved = end[2]; end[2] = '\0';
        signal_reach_spot_t spot = {0}; char value[32];
        attribute(cursor, "receiverCallsign", spot.receiver, sizeof(spot.receiver));
        attribute(cursor, "receiverLocator", spot.receiver_grid, sizeof(spot.receiver_grid));
        attribute(cursor, "mode", spot.mode, sizeof(spot.mode));
        attribute(cursor, "frequency", value, sizeof(value)); uint32_t hz = strtoul(value, NULL, 10);
        attribute(cursor, "sNR", value, sizeof(value)); spot.snr = (int16_t)atoi(value);
        attribute(cursor, "flowStartSeconds", value, sizeof(value)); spot.reported_at_utc = strtoll(value, NULL, 10);
        spot.mode_bit = mode_bit(spot.mode);
        const char *band; int index = band_index(hz, &band);
        double latitude, longitude;
        if (spot.receiver_grid[0] && grid_coordinates(spot.receiver_grid, &latitude, &longitude)) {
            spot.latitude = (float)latitude; spot.longitude = (float)longitude;
            spot.frequency_mhz = hz / 1000000.0f;
            spot.distance_miles = distance_miles(spot.receiver_grid);
            spot.bearing_degrees = bearing_degrees(spot.receiver_grid);
            spot.band_index = index >= 0 ? (uint8_t)index : 11;
            strlcpy(spot.band, band, sizeof(spot.band));
            snapshot->total_reports++;
            int existing = -1;
            for (uint16_t i = 0; i < snapshot->receiver_count; ++i) {
                /* Different callsigns can share a Maidenhead grid. Prefer
                 * callsign identity and use the locator only if absent. */
                if ((spot.receiver[0] && snapshot->spots[i].receiver[0] &&
                     !strcasecmp(snapshot->spots[i].receiver, spot.receiver)) ||
                    (!spot.receiver[0] && !snapshot->spots[i].receiver[0] &&
                     !strcasecmp(snapshot->spots[i].receiver_grid, spot.receiver_grid))) {
                    existing = i; break;
                }
            }
            if (existing >= 0) {
                if (spot.reported_at_utc >= snapshot->spots[existing].reported_at_utc)
                    snapshot->spots[existing] = spot;
            } else if (snapshot->receiver_count < SIGNAL_REACH_MAX) {
                snapshot->spots[snapshot->receiver_count++] = spot;
            } else snapshot->receiver_limit_reached = true;
        }
        end[2] = saved; cursor = end + 2;
    }
    return ESP_OK;
}

static esp_err_t fetch_reach(signal_reach_snapshot_t *snapshot, const char *callsign,
                             int *http_status)
{
    char encoded[64], url[320]; encode_callsign(callsign, encoded, sizeof(encoded));
    snprintf(url, sizeof(url),
             "https://retrieve.pskreporter.info/query?senderCallsign=%s&flowStartSeconds=-1800&rptlimit=300&rronly=1&noactive=1",
             encoded);
    buffer_t buffer = {.data = heap_caps_malloc(RESPONSE_LIMIT + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)};
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {.url = url, .event_handler = http_event, .user_data = &buffer,
        .timeout_ms = 15000, .cert_pem = mission_control_gts_we1_cert,
        .user_agent = "MissionControl-ESP32/2.0"};
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (http_status) *http_status = code;
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0'; memset(snapshot, 0, sizeof(*snapshot));
        if (!strstr(buffer.data, "<receptionReports")) result = ESP_ERR_INVALID_RESPONSE;
        else {
            snapshot->schema_version = REACH_SCHEMA; snapshot->fetched_at_utc = time(NULL);
            strlcpy(snapshot->callsign, callsign, sizeof(snapshot->callsign));
            result = parse_reach_xml(buffer.data, snapshot);
        }
    }
    if (client) esp_http_client_cleanup(client);
    free(buffer.data);
    if (result != ESP_OK) ESP_LOGW(TAG, "Signal reach failed: %s (HTTP %d)", esp_err_to_name(result), code);
    return result;
}

static esp_err_t parse_xml(char *xml, radio_spots_snapshot_t *snapshot)
{
    if (!radio_spots_xml_valid(xml)) return ESP_ERR_INVALID_RESPONSE;
    char *cursor = xml;
    while ((cursor = radio_spots_xml_next_report(cursor))) {
        char *end = strstr(cursor, "/>"); if (!end) break;
        char saved = end[2]; end[2] = '\0';
        radio_spot_t spot = {0}; char value[32];
        attribute(cursor, "senderCallsign", spot.sender, sizeof(spot.sender));
        attribute(cursor, "senderLocator", spot.sender_grid, sizeof(spot.sender_grid));
        attribute(cursor, "receiverCallsign", spot.receiver, sizeof(spot.receiver));
        attribute(cursor, "mode", spot.mode, sizeof(spot.mode));
        attribute(cursor, "frequency", value, sizeof(value)); uint32_t hz = strtoul(value, NULL, 10);
        attribute(cursor, "sNR", value, sizeof(value)); spot.snr = (int16_t)atoi(value);
        attribute(cursor, "flowStartSeconds", value, sizeof(value)); spot.reported_at_utc = strtoll(value, NULL, 10);
        spot.mode_bit = mode_bit(spot.mode); unsigned mode_index = __builtin_ctz(spot.mode_bit);
        snapshot->mode_counts[mode_index]++; snapshot->total_reports++;
        const char *band; int band_id = band_index(hz, &band);
        if (band_id >= 0) snapshot->band_counts[band_id]++;
        strlcpy(spot.band, band, sizeof(spot.band)); spot.frequency_mhz = hz / 1000000.0f;
        spot.distance_miles = distance_miles(spot.sender_grid);
        spot.bearing_degrees = bearing_degrees(spot.sender_grid);
        radio_band_activity_add(snapshot, &spot, band_id);
        if (snapshot->spot_count < RADIO_SPOT_MAX && spot.sender[0])
            snapshot->spots[snapshot->spot_count++] = spot;
        end[2] = saved; cursor = end + 2;
    }
    snapshot->activity_complete = true;
    return ESP_OK; /* A validated zero-report document is a successful empty result. */
}

static esp_err_t fetch_snapshot(radio_spots_snapshot_t *snapshot)
{
    char grid[5], url[320]; maidenhead(home_latitude, home_longitude, grid);
    snprintf(url, sizeof(url),
             "https://retrieve.pskreporter.info/query?receiverCallsign=%s&modify=grid&flowStartSeconds=-3600&rptlimit=500&rronly=1&noactive=1",
             grid);
    buffer_t buffer = {.data = heap_caps_malloc(RESPONSE_LIMIT + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)};
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {.url = url, .event_handler = http_event, .user_data = &buffer,
        .timeout_ms = 15000, .cert_pem = mission_control_gts_we1_cert,
        .user_agent = "MissionControl-ESP32/2.0"};
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0'; memset(snapshot, 0, sizeof(*snapshot));
        snapshot->schema_version = SPOTS_SCHEMA; snapshot->fetched_at_utc = time(NULL);
        bool valid_envelope=radio_spots_xml_valid(buffer.data);
        result = parse_xml(buffer.data, snapshot);
        ESP_LOGI(TAG,"PSK response: bytes=%u envelope_valid=%u reports=%u",(unsigned)buffer.length,valid_envelope,(unsigned)snapshot->total_reports);
    }
    if (client) {
        esp_http_client_cleanup(client);
    }
    free(buffer.data);
    if (result != ESP_OK) ESP_LOGW(TAG, "PSK Reporter failed: %s (HTTP %d)", esp_err_to_name(result), code);
    return result;
}

static void load_preferences(void)
{
    nvs_handle_t handle;
    if (nvs_open("radio_spots", NVS_READONLY, &handle) != ESP_OK) return;
    nvs_get_u8(handle, "modes", &selected_modes);
    uint8_t alerts=0;nvs_get_u8(handle,"grid_alerts",&alerts);grid_alerts_enabled=alerts==1;
    size_t size = sizeof(station_callsign);
    if (nvs_get_str(handle, "station", station_callsign, &size) != ESP_OK)
        station_callsign[0] = '\0';
    size = sizeof(station_grid);
    if (nvs_get_str(handle, "grid", station_grid, &size) != ESP_OK)
        station_grid[0] = '\0';
    nvs_close(handle);
    if (!selected_modes) selected_modes = 0xFF;
}

static esp_err_t write_reach_cache(const signal_reach_snapshot_t *snapshot)
{
    size_t size = sizeof(reach_cache_header_t) +
                  (size_t)snapshot->receiver_count * sizeof(signal_reach_spot_t);
    uint8_t *data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!data) return ESP_ERR_NO_MEM;
    reach_cache_header_t header = {
        .magic = REACH_CACHE_MAGIC, .version = 1,
        .header_size = sizeof(reach_cache_header_t),
        .spot_size = sizeof(signal_reach_spot_t),
        .receiver_count = snapshot->receiver_count,
        .total_reports = snapshot->total_reports,
        .flags = snapshot->receiver_limit_reached ? 1 : 0,
        .fetched_at_utc = snapshot->fetched_at_utc
    };
    strlcpy(header.callsign, snapshot->callsign, sizeof(header.callsign));
    memcpy(data, &header, sizeof(header));
    memcpy(data + sizeof(header), snapshot->spots,
           (size_t)snapshot->receiver_count * sizeof(signal_reach_spot_t));
    esp_err_t result = sd_storage_write_blob(REACH_CACHE_FILE_V2, data, size);
    free(data);
    return result;
}

static esp_err_t read_reach_cache(signal_reach_snapshot_t *snapshot, const char *callsign)
{
    size_t size = 0;
    esp_err_t result = sd_storage_blob_size(REACH_CACHE_FILE_V2, &size);
    if (result == ESP_OK) {
        size_t maximum = sizeof(reach_cache_header_t) +
                         SIGNAL_REACH_MAX * sizeof(signal_reach_spot_t);
        if (size < sizeof(reach_cache_header_t) || size > maximum) return ESP_ERR_INVALID_SIZE;
        uint8_t *data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!data) return ESP_ERR_NO_MEM;
        result = sd_storage_read_blob(REACH_CACHE_FILE_V2, data, size);
        if (result == ESP_OK) {
            reach_cache_header_t header;
            memcpy(&header, data, sizeof(header));
            if (header.magic != REACH_CACHE_MAGIC || header.version != 1 ||
                header.header_size != sizeof(header) ||
                header.spot_size != sizeof(signal_reach_spot_t) ||
                header.receiver_count > SIGNAL_REACH_MAX ||
                size != sizeof(header) +
                        (size_t)header.receiver_count * sizeof(signal_reach_spot_t) ||
                !memchr(header.callsign, '\0', sizeof(header.callsign)) ||
                strcasecmp(header.callsign, callsign)) result = ESP_ERR_INVALID_RESPONSE;
            else {
                memset(snapshot, 0, sizeof(*snapshot));
                snapshot->schema_version = REACH_SCHEMA;
                snapshot->fetched_at_utc = header.fetched_at_utc;
                snapshot->total_reports = header.total_reports;
                snapshot->receiver_count = header.receiver_count;
                snapshot->receiver_limit_reached = (header.flags & 1) != 0;
                strlcpy(snapshot->callsign, header.callsign, sizeof(snapshot->callsign));
                memcpy(snapshot->spots, data + sizeof(header),
                       (size_t)header.receiver_count * sizeof(signal_reach_spot_t));
            }
        }
        free(data);
        return result;
    }
    /* One-time migration of the current full-size cache. Older layouts cannot
     * safely be interpreted because their spot arrays and headers changed. */
    result = sd_storage_read_blob(REACH_CACHE_FILE, snapshot, sizeof(*snapshot));
    if (result != ESP_OK) return result;
    if (snapshot->schema_version != REACH_SCHEMA ||
        snapshot->receiver_count > SIGNAL_REACH_MAX ||
        !memchr(snapshot->callsign, '\0', sizeof(snapshot->callsign)) ||
        strcasecmp(snapshot->callsign, callsign)) return ESP_ERR_INVALID_RESPONSE;
    esp_err_t saved = write_reach_cache(snapshot);
    if (saved != ESP_OK) ESP_LOGW(TAG, "Signal reach cache migration failed: %s", esp_err_to_name(saved));
    return ESP_OK;
}

static void reach_task(void *argument)
{
    char requested[20]; strlcpy(requested, argument, sizeof(requested)); free(argument);
    bool cache_loaded = false;
    signal_reach_snapshot_t *cached = heap_caps_malloc(sizeof(*cached), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    esp_err_t cache_result = cached ? read_reach_cache(cached, requested) : ESP_ERR_NO_MEM;
    if (cache_result == ESP_OK) {
        cache_loaded = true;
        ESP_LOGI(TAG, "Restored signal reach cache: %u receivers", cached->receiver_count);
        time_t now = time(NULL);
        int64_t age = now - cached->fetched_at_utc;
        if (age >= 0 && age < REACH_REFRESH_SECONDS) {
            reach_next_fetch_us = esp_timer_get_time() +
                (REACH_REFRESH_SECONDS - age) * 1000000LL;
            publish_reach(RADIO_SPOTS_CURRENT, ESP_OK, cached);
            free(cached);
            reach_running = false;
            vTaskDeleteWithCaps(NULL);
            return;
        }
        publish_reach(RADIO_SPOTS_CACHED, ESP_OK, cached);
    } else if (cache_result != ESP_ERR_NOT_FOUND)
        ESP_LOGW(TAG, "Signal reach cache unavailable: %s", esp_err_to_name(cache_result));
    if (cache_loaded) publish_reach(RADIO_SPOTS_LOADING, ESP_OK, NULL);
    else if (cached) {
        memset(cached, 0, sizeof(*cached));
        publish_reach(RADIO_SPOTS_LOADING, ESP_OK, cached);
    }
    free(cached);
    signal_reach_snapshot_t *snapshot = heap_caps_calloc(1, sizeof(*snapshot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    esp_err_t result = snapshot ? ESP_OK : ESP_ERR_NO_MEM;
    int http_status = 0;
    if (result == ESP_OK && network_gate_acquire_named("SIGNAL REACH", portMAX_DELAY)) {
        result = fetch_reach(snapshot, requested, &http_status); network_gate_release();
    }
    int64_t delay_seconds = result == ESP_OK ? REACH_REFRESH_SECONDS :
                            http_status == 429 ? 15 * 60 : RETRY_SECONDS;
    reach_next_fetch_us = esp_timer_get_time() + delay_seconds * 1000000LL;
    if (result == ESP_OK) {
        esp_err_t saved = write_reach_cache(snapshot);
        if (saved != ESP_OK) ESP_LOGW(TAG, "Signal reach cache save failed: %s", esp_err_to_name(saved));
        publish_reach(RADIO_SPOTS_CURRENT, ESP_OK, snapshot);
        ESP_LOGI(TAG, "Signal reach updated: %u receivers / %u reports",
                 snapshot->receiver_count, snapshot->total_reports);
    } else publish_reach(http_status == 429 ? RADIO_SPOTS_RATE_LIMITED : RADIO_SPOTS_ERROR,
                         result, NULL);
    free(snapshot); reach_running = false; vTaskDeleteWithCaps(NULL);
}

static void spots_task(void *argument)
{
    (void)argument;
    feed_phase(FEED_WAITING_NETWORK);
    radio_spots_snapshot_t *cached = heap_caps_malloc(sizeof(*cached), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (cached && sd_storage_read_blob(CACHE_FILE, cached, sizeof(*cached)) == ESP_OK &&
        cached->schema_version == SPOTS_SCHEMA) publish(RADIO_SPOTS_CACHED, ESP_OK, cached);
    /* Old detail-only cache remains available as an explicitly partial table. */
    else if (cached) {
        memset(cached, 0, sizeof(*cached));
        typedef struct {
            uint32_t schema_version; int64_t fetched_at_utc;
            uint16_t total_reports; uint16_t mode_counts[RADIO_MODE_COUNT];
            uint16_t band_counts[11]; uint8_t spot_count;
            radio_spot_t spots[RADIO_SPOT_MAX];
        } legacy_spots_t;
        if (sd_storage_read_blob("radio/spots_v1.bin", cached, sizeof(legacy_spots_t)) == ESP_OK &&
            cached->schema_version == 2 && cached->spot_count <= RADIO_SPOT_MAX) {
            memset(cached->activity, 0, sizeof(cached->activity));
            for (unsigned i = 0; i < cached->spot_count; ++i) {
                const char *band;
                float frequency = cached->spots[i].frequency_mhz;
                int index = isfinite(frequency) && frequency > 0 && frequency < 1000 ?
                    band_index((uint32_t)(frequency * 1000000.0f), &band) : -1;
                radio_band_activity_add(cached, &cached->spots[i], index);
            }
            cached->schema_version = SPOTS_SCHEMA;
            publish(RADIO_SPOTS_CACHED, ESP_OK, cached);
        }
    }
    free(cached);
    publish(RADIO_SPOTS_LOADING, ESP_OK, NULL);
    radio_spots_snapshot_t *snapshot = heap_caps_calloc(1, sizeof(*snapshot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    esp_err_t result = snapshot ? ESP_OK : ESP_ERR_NO_MEM;
    if (result == ESP_OK && network_gate_acquire_named("RADIO SPOTS", portMAX_DELAY)) {
        feed_phase(FEED_REFRESHING);
        result = fetch_snapshot(snapshot); network_gate_release();
    }
    if (result == ESP_OK) {
        sd_storage_write_blob(CACHE_FILE, snapshot, sizeof(*snapshot));
        publish(RADIO_SPOTS_CURRENT, ESP_OK, snapshot);
        ESP_LOGI(TAG, "PSK Reporter updated: %u reports", snapshot->total_reports);
    } else publish(RADIO_SPOTS_ERROR, result, NULL);
    free(snapshot);
    feed_phase(FEED_UNSCHEDULED);
    running = false;
    vTaskDeleteWithCaps(NULL);
}

esp_err_t radio_spots_service_init(void)
{
    lock = xSemaphoreCreateMutex(); if (!lock) return ESP_ERR_NO_MEM;
    latest = heap_caps_calloc(1, sizeof(*latest), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    latest_reach = heap_caps_calloc(1, sizeof(*latest_reach), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!latest || !latest_reach) {
        free(latest); free(latest_reach); latest = NULL; latest_reach = NULL;
        vSemaphoreDelete(lock); lock = NULL; return ESP_ERR_NO_MEM;
    }
    latest->status = RADIO_SPOTS_IDLE;
    latest_reach->status = RADIO_SPOTS_IDLE;
    load_preferences(); latest->mode_mask = selected_modes; return ESP_OK;
}

esp_err_t radio_spots_service_start(double latitude, double longitude)
{
    radio_spots_service_set_location(latitude, longitude);
    if (running) return ESP_OK;
    /* Preferences use NVS in the caller; this one-shot worker uses only
     * network/PSRAM/SD, so its stack need not consume the internal reserve. */
    running = xTaskCreateWithCaps(spots_task, "radio_spots", 6144, NULL, 3, NULL,
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    return running ? ESP_OK : ESP_ERR_NO_MEM;
}

void radio_spots_service_set_location(double latitude, double longitude)
{ home_latitude = latitude; home_longitude = longitude; }

uint8_t radio_spots_service_mode_mask(void) { return selected_modes; }

esp_err_t radio_spots_service_set_mode_mask(uint8_t mask)
{
    if (!mask) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle; esp_err_t result = nvs_open("radio_spots", NVS_READWRITE, &handle);
    if (result == ESP_OK) { result = nvs_set_u8(handle, "modes", mask); if (result == ESP_OK) result = nvs_commit(handle); nvs_close(handle); }
    if(result==ESP_OK)selected_modes=mask;
    return result;
}

bool radio_spots_service_copy_latest(radio_spots_result_t *result)
{
    if (!result || !lock) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = *latest; result->mode_mask = selected_modes;
    xSemaphoreGive(lock); return true;
}

esp_err_t radio_spots_service_set_station_callsign(const char *callsign)
{
    if (!callsign) return ESP_ERR_INVALID_ARG;
    char normalized[sizeof(station_callsign)] = {0}; size_t used = 0;
    while (*callsign && used + 1 < sizeof(normalized)) {
        char c = *callsign++;
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '-')
            normalized[used++] = c;
    }
    if (used < 3) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle = 0; esp_err_t result = nvs_open("radio_spots", NVS_READWRITE, &handle);
    if (result == ESP_OK) result = nvs_set_str(handle, "station", normalized);
    if (result == ESP_OK) result = nvs_commit(handle);
    if (handle) nvs_close(handle);
    if(result==ESP_OK){
      if(lock)xSemaphoreTake(lock,portMAX_DELAY);
      if(strcmp(station_callsign,normalized)){
        memset(&reach_summary,0,sizeof(reach_summary));
        if(latest_reach){memset(&latest_reach->snapshot,0,sizeof(latest_reach->snapshot));latest_reach->status=RADIO_SPOTS_IDLE;}
      }
      strlcpy(station_callsign,normalized,sizeof(station_callsign));
      if(lock)xSemaphoreGive(lock);
    }
    return result;
}

bool radio_spots_service_get_station_callsign(char *callsign, size_t size)
{
    if (!callsign || !size) return false;
    strlcpy(callsign, station_callsign, size); return station_callsign[0] != '\0';
}

esp_err_t radio_spots_service_set_station_grid(const char *grid)
{
    if (!grid) return ESP_ERR_INVALID_ARG;
    char normalized[sizeof(station_grid)] = {0}; size_t used = 0;
    while (*grid && used + 1 < sizeof(normalized)) {
        char c = *grid++;
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) normalized[used++] = c;
    }
    double latitude, longitude;
    /* An empty grid deliberately restores the ZIP-coordinate fallback. */
    if (used && used != 4 && used != 6) return ESP_ERR_INVALID_ARG;
    if (used && !grid_coordinates(normalized, &latitude, &longitude)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle = 0; esp_err_t result = nvs_open("radio_spots", NVS_READWRITE, &handle);
    if (result == ESP_OK) result = nvs_set_str(handle, "grid", normalized);
    if (result == ESP_OK) result = nvs_commit(handle);
    if (handle) nvs_close(handle);
    if (result == ESP_OK) strlcpy(station_grid, normalized, sizeof(station_grid));
    return result;
}

bool radio_spots_service_get_station_grid(char *grid, size_t size)
{
    if (!grid || !size) return false;
    strlcpy(grid, station_grid, size); return station_grid[0] != '\0';
}

esp_err_t radio_spots_service_start_signal_reach(const char *callsign,
                                                 double latitude,
                                                 double longitude)
{
    radio_spots_service_set_location(latitude, longitude);
    if (station_grid[0]) {
        double grid_latitude, grid_longitude;
        if (grid_coordinates(station_grid, &grid_latitude, &grid_longitude)) {
            home_latitude = grid_latitude;
            home_longitude = grid_longitude;
        }
    }
    if (!callsign || !callsign[0]) callsign = station_callsign;
    if (!callsign[0]) return ESP_ERR_INVALID_STATE;
    if (reach_running) return ESP_OK;
    if (!strcasecmp(reach_last_callsign, callsign) &&
        esp_timer_get_time() < reach_next_fetch_us) return ESP_OK;
    strlcpy(reach_last_callsign, callsign, sizeof(reach_last_callsign));
    char *copy = strdup(callsign); if (!copy) return ESP_ERR_NO_MEM;
    /* HTTPS/XML processing has a deeper call chain than the 6 KB live-spots
     * task. Keep its larger stack in PSRAM so display/Wi-Fi DMA retains
     * contiguous internal memory. */
    reach_running = xTaskCreateWithCaps(reach_task, "signal_reach", 16384, copy, 3,
                                        NULL, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    if (!reach_running) free(copy);
    return reach_running ? ESP_OK : ESP_ERR_NO_MEM;
}

bool radio_spots_service_copy_signal_reach(signal_reach_result_t *result)
{
    if (!result || !lock || !latest_reach) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = *latest_reach; xSemaphoreGive(lock); return true;
}

bool radio_spots_service_peek_signal_reach(radio_spots_status_t *status,
                                           int64_t *fetched_at_utc,
                                           int64_t *next_refresh_utc,
                                           bool *has_snapshot)
{
    if (!lock || !latest_reach) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    if (status) *status = latest_reach->status;
    if (fetched_at_utc) *fetched_at_utc = latest_reach->snapshot.fetched_at_utc;
    if (next_refresh_utc) *next_refresh_utc = latest_reach->next_refresh_utc;
    if (has_snapshot) {
        *has_snapshot = latest_reach->snapshot.schema_version != 0 &&
                        latest_reach->snapshot.fetched_at_utc > 0;
    }
    xSemaphoreGive(lock);
    return true;
}

void radio_spots_service_background_deadline(uint64_t deadline_ms) {
 if (!lock) return;
 xSemaphoreTake(lock, portMAX_DELAY);
 feed_schedule.deadline_ms=deadline_ms;
 xSemaphoreGive(lock);
}
static void feed_phase(feed_action_t phase) {
 xSemaphoreTake(lock, portMAX_DELAY); feed_progress=phase; xSemaphoreGive(lock);
}
bool radio_spots_service_timing(feed_timing_t *out) {
 if (!out || !lock || xSemaphoreTake(lock,0)!=pdTRUE) return false;
 *out=feed_schedule; out->sampled_ms=esp_timer_get_time()/1000;
 out->action=feed_progress ? feed_progress :
     out->deadline_ms ? FEED_REFRESH : FEED_UNSCHEDULED;
 out->error=latest->last_error;
 xSemaphoreGive(lock); return true;
}
