#include "aprs_service.h"
#include "ham_alert_service.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "aprs_parser.h"
#include "aprs_store.h"
#include "aprs_cache.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "sd_storage.h"

#define APRS_CONFIG_NAMESPACE "aprs"
#define APRS_CONFIG_KEY "config_v1"
#define APRS_CACHE_PATH "cache/aprs_stations_v2.bin"
#define APRS_CACHE_SCHEMA 2U

static const char *TAG = "aprs_service";
static SemaphoreHandle_t lock;
/* A result contains up to 64 complete TNC2 observations and is intentionally
 * large.  Keeping it as a static object consumed scarce internal DMA memory,
 * starving touch, SDMMC and TLS while APRS was active. */
static aprs_result_t *latest;
static aprs_config_t configuration;
static aprs_store_t *station_store;
static aprs_snapshot_t *snapshot_work;
static bool running;
static int active_socket = -1;
static char requested_callsign[APRS_CALLSIGN_LENGTH];
static double home_latitude;
static double home_longitude;
static char favorites[APRS_FAVORITES_MAX][APRS_CALLSIGN_LENGTH];
static bool favorites_saving;
static esp_err_t favorites_error;

static void config_defaults(aprs_config_t *config)
{
    memset(config, 0, sizeof(*config));
    config->enabled = true;
    strlcpy(config->server, "rotate.aprs2.net", sizeof(config->server));
    config->port = 14580;
    config->radius_km = 160;
    config->expiration_minutes = 120;
}

static void load_config(void)
{
    config_defaults(&configuration);
    nvs_handle_t handle;
    if (nvs_open(APRS_CONFIG_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return;
    size_t size = sizeof(configuration);
    aprs_config_t saved;
    if (nvs_get_blob(handle, APRS_CONFIG_KEY, &saved, &size) == ESP_OK &&
        size == sizeof(saved) && saved.server[0] && saved.port && saved.radius_km &&
        saved.expiration_minutes) configuration = saved;
    size = sizeof(favorites);
    if (nvs_get_blob(handle, "favorites_v1", favorites, &size) != ESP_OK || size != sizeof(favorites))
        memset(favorites, 0, sizeof(favorites));
    for (size_t i = 0; i < APRS_FAVORITES_MAX; ++i) favorites[i][APRS_CALLSIGN_LENGTH - 1] = 0;
    nvs_close(handle);
}

static void set_status(aprs_status_t status, esp_err_t error, bool connected,
                       const char *message, int64_t retry)
{
    if (!latest || xSemaphoreTake(lock, pdMS_TO_TICKS(100)) != pdTRUE) return;
    latest->status = status; latest->last_error = error; latest->connected = connected;
    latest->next_retry_utc = retry;
    if (message) strlcpy(latest->server_message, message, sizeof(latest->server_message));
    xSemaphoreGive(lock);
}

static void publish_snapshot(uint32_t packets, uint32_t revision)
{
    if (!snapshot_work) return;
    time_t now = time(NULL);
    if (xSemaphoreTake(lock, pdMS_TO_TICKS(100)) != pdTRUE) return;
    aprs_store_expire(station_store, now);
    aprs_store_set_favorites(station_store, favorites);
    aprs_store_snapshot(station_store, packets, revision, now, snapshot_work);
    latest->snapshot = *snapshot_work;
    xSemaphoreGive(lock);
}

static void save_cache(void)
{
    if (!snapshot_work) return;
    if (xSemaphoreTake(lock, pdMS_TO_TICKS(100)) != pdTRUE) return;
    *snapshot_work = latest->snapshot;
    xSemaphoreGive(lock);
    if (snapshot_work->station_count)
        ESP_ERROR_CHECK_WITHOUT_ABORT(sd_storage_write_blob(APRS_CACHE_PATH, snapshot_work,
                                                             sizeof(*snapshot_work)));
}

static void load_cache(void)
{
    if(!snapshot_work)return;
    bool restored=sd_storage_read_blob(APRS_CACHE_PATH,snapshot_work,sizeof(*snapshot_work))==ESP_OK&&aprs_cache_valid(snapshot_work);
    if(!restored){aprs_snapshot_v1_t *old=heap_caps_malloc(sizeof(*old),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(old){restored=sd_storage_read_blob("cache/aprs_stations_v1.bin",old,sizeof(*old))==ESP_OK&&aprs_cache_upgrade_v1(old,snapshot_work);free(old);}
    }
    if(!restored)return;
    latest->snapshot = *snapshot_work;
    latest->status = APRS_CACHED;
    for (size_t i = 0; i < snapshot_work->station_count; ++i)
        aprs_store_apply(station_store, &snapshot_work->stations[i].observation);
    ESP_LOGI(TAG, "Restored %u APRS stations from microSD", snapshot_work->station_count);
}

static int connect_server(const aprs_config_t *config)
{
    char port[8]; snprintf(port, sizeof(port), "%u", config->port);
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *addresses = NULL;
    int result = getaddrinfo(config->server, port, &hints, &addresses);
    if (result != 0 || !addresses) return -1;
    int socket_fd = -1;
    for (struct addrinfo *address = addresses; address; address = address->ai_next) {
        socket_fd = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (socket_fd < 0) continue;
        struct timeval timeout = {.tv_sec = 35, .tv_usec = 0};
        setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        int keepalive = 1;
        setsockopt(socket_fd, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));
        if (connect(socket_fd, address->ai_addr, address->ai_addrlen) == 0) break;
        close(socket_fd); socket_fd = -1;
    }
    freeaddrinfo(addresses);
    return socket_fd;
}

static void aprs_task(void *argument)
{
    (void)argument;
    uint32_t packets = latest->snapshot.packets_received;
    uint32_t revision = latest->snapshot.revision;
    unsigned retry_seconds = 5;
    while (true) {
        aprs_config_t config;
        char callsign[APRS_CALLSIGN_LENGTH];
        if (xSemaphoreTake(lock, portMAX_DELAY) == pdTRUE) {
            config = configuration;
            strlcpy(callsign, requested_callsign, sizeof(callsign));
            xSemaphoreGive(lock);
        }
        if (!config.enabled || !callsign[0]) {
            set_status(APRS_CONFIG_REQUIRED, ESP_ERR_INVALID_STATE, false,
                       !config.enabled ? "APRS IS DISABLED" : "SAVE HAM STATION CALLSIGN", 0);
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }
        set_status(APRS_CONNECTING, ESP_OK, false, "CONNECTING TO APRS-IS", 0);
        int socket_fd = connect_server(&config);
        if (socket_fd < 0) {
            time_t retry = time(NULL) + retry_seconds;
            set_status(latest->snapshot.station_count ? APRS_CACHED : APRS_ERROR,
                       ESP_FAIL, false, "APRS-IS CONNECTION FAILED", retry);
            vTaskDelay(pdMS_TO_TICKS(retry_seconds * 1000));
            if (retry_seconds < 300) retry_seconds *= 2;
            if (retry_seconds > 300) retry_seconds = 300;
            continue;
        }
        char login[192];
        int length = snprintf(login, sizeof(login),
            "user %s pass -1 vers MissionControl 1.0 filter r/%.5f/%.5f/%u\r\n",
            callsign, home_latitude, home_longitude, config.radius_km);
        if (send(socket_fd, login, length, 0) != length) {
            close(socket_fd);
            vTaskDelay(pdMS_TO_TICKS(retry_seconds * 1000));
            continue;
        }
        ESP_LOGI(TAG, "APRS-IS connected to %s:%u with %u km filter",
                 config.server, config.port, config.radius_km);
        active_socket = socket_fd;
        set_status(APRS_CURRENT, ESP_OK, true, "FILTERED APRS-IS FEED", 0);
        retry_seconds = 5;
        char input[768]; size_t used = 0;
        int64_t last_publish_us = 0;
        time_t last_cache = time(NULL);
        bool socket_ok = true;
        while (socket_ok) {
            ssize_t received = recv(socket_fd, input + used, sizeof(input) - used - 1, 0);
            if (received < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    publish_snapshot(packets, revision);
                    continue;
                }
                socket_ok = false; break;
            }
            if (received == 0) { socket_ok = false; break; }
            used += (size_t)received; input[used] = 0;
            char *start = input;
            for (;;) {
                char *newline = memchr(start, '\n', used - (size_t)(start - input));
                if (!newline) break;
                *newline = 0;
                if (newline > start && newline[-1] == '\r') newline[-1] = 0;
                if (start[0] == '#') {
                    if (strstr(start, "logresp") || strstr(start, "server"))
                        set_status(APRS_CURRENT, ESP_OK, true, start, 0);
                } else {
                    aprs_observation_t observation;
                    if (aprs_parser_parse_line(start, time(NULL), APRS_SOURCE_IS,
                                               &observation)) {
                        xSemaphoreTake(lock, portMAX_DELAY);
                        aprs_store_apply(station_store, &observation);
                        latest->last_packet_at_utc=observation.heard_at_utc;
                        bool watched=false;for(unsigned f=0;f<APRS_FAVORITES_MAX;f++)if(favorites[f][0]&&!strcasecmp(favorites[f],observation.identity))watched=true;
                        double home_lat=home_latitude,home_lon=home_longitude;
                        xSemaphoreGive(lock);
                        if(observation.has_position && watched)
                            ham_alert_service_aprs(&observation,home_lat,home_lon);
                        packets++; revision++;
                    }
                }
                start = newline + 1;
            }
            size_t remaining = used - (size_t)(start - input);
            if (start != input && remaining) memmove(input, start, remaining);
            used = remaining;
            if (used >= sizeof(input) - 1) used = 0;
            int64_t now_us = esp_timer_get_time();
            /* APRS packets may arrive in bursts. Keep ingesting every packet,
             * but build/sort the UI snapshot at an instrument-friendly cadence
             * so PSRAM traffic does not compete with touch and display work. */
            if (now_us - last_publish_us >= 3000000) {
                publish_snapshot(packets, revision); last_publish_us = now_us;
            }
            time_t now = time(NULL);
            if (now - last_cache >= 300) { save_cache(); last_cache = now; }
        }
        active_socket = -1;
        close(socket_fd);
        publish_snapshot(packets, revision);
        save_cache();
        time_t retry = time(NULL) + retry_seconds;
        set_status(latest->snapshot.station_count ? APRS_CACHED : APRS_CONNECTING,
                   ESP_FAIL, false, "APRS-IS LINK INTERRUPTED", retry);
        vTaskDelay(pdMS_TO_TICKS(retry_seconds * 1000));
        if (retry_seconds < 300) retry_seconds *= 2;
    }
}

esp_err_t aprs_service_init(void)
{
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    latest = heap_caps_calloc(1, sizeof(*latest), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!latest) {
        vSemaphoreDelete(lock); lock = NULL;
        return ESP_ERR_NO_MEM;
    }
    latest->status = APRS_IDLE;
    load_config();
    station_store = aprs_store_create(0, 0, configuration.expiration_minutes);
    if (!station_store) return ESP_ERR_NO_MEM;
    snapshot_work = heap_caps_calloc(1, sizeof(*snapshot_work),
                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!snapshot_work) return ESP_ERR_NO_MEM;
    load_cache();
    return ESP_OK;
}

esp_err_t aprs_service_start(const char *callsign, double latitude, double longitude)
{
    if (!lock || !station_store) return ESP_ERR_INVALID_STATE;
    if (!callsign || !callsign[0]) {
        set_status(APRS_CONFIG_REQUIRED, ESP_ERR_INVALID_ARG, false,
                   "SAVE HAM STATION CALLSIGN", 0);
        return ESP_ERR_INVALID_ARG;
    }
    bool identity_changed = false;
    if (xSemaphoreTake(lock, portMAX_DELAY) == pdTRUE) {
        identity_changed = strcasecmp(requested_callsign, callsign) != 0;
        strlcpy(requested_callsign, callsign, sizeof(requested_callsign));
        home_latitude = latitude; home_longitude = longitude;
        aprs_store_set_home(station_store, latitude, longitude);
        xSemaphoreGive(lock);
    }
    if (identity_changed && active_socket >= 0) shutdown(active_socket, SHUT_RDWR);
    if (running) return ESP_OK;
    /* Socket receive and parsing do not touch flash/NVS, so this persistent
     * stack can safely live in PSRAM and leave internal RAM for DMA/TLS. */
    running = xTaskCreateWithCaps(aprs_task, "aprs_is", 7168, NULL, 2, NULL,
                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    return running ? ESP_OK : ESP_ERR_NO_MEM;
}

void aprs_service_set_location(double latitude, double longitude)
{
    if (!lock) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    home_latitude = latitude; home_longitude = longitude;
    if (station_store) aprs_store_set_home(station_store, latitude, longitude);
    ham_alert_service_reset_aprs();
    xSemaphoreGive(lock);
}

bool aprs_service_copy_track(const char *identity, aprs_track_t *track)
{
    if (!lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    bool found = aprs_store_copy_track(station_store, identity, track);
    xSemaphoreGive(lock); return found;
}

bool aprs_service_is_favorite(const char *identity)
{
    if (!identity || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    bool found = false;
    for (size_t i = 0; i < APRS_FAVORITES_MAX; ++i)
        if (favorites[i][0] && !strcasecmp(favorites[i], identity)) { found = true; break; }
    xSemaphoreGive(lock); return found;
}

bool aprs_service_favorite_save_state(bool *saving, esp_err_t *error)
{
    if (!saving || !error || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *saving = favorites_saving; *error = favorites_error; xSemaphoreGive(lock); return true;
}

static void save_favorite_task(void *argument)
{
    char (*updated)[APRS_CALLSIGN_LENGTH] = argument;
    nvs_handle_t handle;
    esp_err_t result = nvs_open(APRS_CONFIG_NAMESPACE, NVS_READWRITE, &handle);
    if (result == ESP_OK) {
        result = nvs_set_blob(handle, "favorites_v1", updated, sizeof(favorites));
        if (result == ESP_OK) result = nvs_commit(handle);
        nvs_close(handle);
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    if (result == ESP_OK) memcpy(favorites, updated, sizeof(favorites));
    favorites_saving = false; favorites_error = result; xSemaphoreGive(lock);
    if(result==ESP_OK)ham_alert_service_reset_aprs();
    if (result != ESP_OK) ESP_LOGW(TAG, "Could not save APRS favorite: %s", esp_err_to_name(result));
    free(updated); vTaskDeleteWithCaps(NULL);
}

esp_err_t aprs_service_toggle_favorite(const char *identity)
{
    if (!lock || !identity || !identity[0] || strlen(identity) >= APRS_CALLSIGN_LENGTH) return ESP_ERR_INVALID_ARG;
    char (*updated)[APRS_CALLSIGN_LENGTH] = malloc(sizeof(favorites));
    if (!updated) return ESP_ERR_NO_MEM;
    if (xSemaphoreTake(lock, 0) != pdTRUE) { free(updated); return ESP_ERR_INVALID_STATE; }
    if (favorites_saving) { xSemaphoreGive(lock); free(updated); return ESP_ERR_INVALID_STATE; }
    memcpy(updated, favorites, sizeof(favorites));
    size_t slot = APRS_FAVORITES_MAX, existing = APRS_FAVORITES_MAX;
    for (size_t i = 0; i < APRS_FAVORITES_MAX; ++i) {
        if (!updated[i][0] && slot == APRS_FAVORITES_MAX) slot = i;
        if (!strcasecmp(updated[i], identity)) existing = i;
    }
    if (existing < APRS_FAVORITES_MAX) updated[existing][0] = 0;
    else if (slot < APRS_FAVORITES_MAX) strlcpy(updated[slot], identity, APRS_CALLSIGN_LENGTH);
    else { xSemaphoreGive(lock); free(updated); return ESP_ERR_NO_MEM; }
    favorites_saving = true; favorites_error = ESP_OK; xSemaphoreGive(lock);
    /* NVS writes require an internal stack and never run on the LVGL thread. */
    if (xTaskCreateWithCaps(save_favorite_task, "aprs_fav", 4096, updated, 1, NULL,
                           MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) != pdPASS) {
        xSemaphoreTake(lock, portMAX_DELAY); favorites_saving = false; xSemaphoreGive(lock);
        free(updated); return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool aprs_service_copy_latest(aprs_result_t *result)
{
    if (!result || !lock || !latest || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = *latest; xSemaphoreGive(lock); return true;
}

bool aprs_service_copy_overview(aprs_overview_t *out)
{
    if(!out||!lock||!latest||xSemaphoreTake(lock,0)!=pdTRUE)return false;
    bool copied=aprs_overview_collect(latest,out);
    xSemaphoreGive(lock);return copied;
}

bool aprs_service_peek(aprs_status_t *status, bool *connected, uint32_t *revision)
{
    if (!status || !connected || !revision || !lock || !latest ||
        xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *status = latest->status;
    *connected = latest->connected;
    *revision = latest->snapshot.revision;
    xSemaphoreGive(lock);
    return true;
}

bool aprs_service_get_config(aprs_config_t *config)
{
    if (!config || !lock || xSemaphoreTake(lock, pdMS_TO_TICKS(100)) != pdTRUE) return false;
    *config = configuration; xSemaphoreGive(lock); return true;
}

esp_err_t aprs_service_set_config(const aprs_config_t *config)
{
    if (!config || !config->server[0] || !config->port || !config->radius_km ||
        !config->expiration_minutes) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t result = nvs_open(APRS_CONFIG_NAMESPACE, NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    result = nvs_set_blob(handle, APRS_CONFIG_KEY, config, sizeof(*config));
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    if (result == ESP_OK && xSemaphoreTake(lock, portMAX_DELAY) == pdTRUE) {
        configuration = *config;
        aprs_store_set_expiration(station_store, config->expiration_minutes);
        xSemaphoreGive(lock);
        if (active_socket >= 0) shutdown(active_socket, SHUT_RDWR);
    }
    return result;
}

bool aprs_service_health(aprs_health_t *out){
 if(!out||!lock||!latest||xSemaphoreTake(lock,0)!=pdTRUE)return false;
 *out=(aprs_health_t){.status=latest->status,.enabled=configuration.enabled,.connected=latest->connected,.last_snapshot=latest->snapshot.fetched_at_utc,.next_retry=latest->next_retry_utc,.error=latest->last_error};
 snprintf(out->message,sizeof(out->message),"%s",latest->server_message);xSemaphoreGive(lock);return true;
}
