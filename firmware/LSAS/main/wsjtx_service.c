#include "wsjtx_service.h"
#include "wsjtx_contact_state.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "network_gate.h"
#include "sd_storage.h"

#define WSJTX_MAGIC 0xADBCCBDAU
#define WSJTX_STATUS_MESSAGE 1U
#define WSJTX_MAX_PACKET 1024U
#define WSJTX_PROFILE_MAX_BYTES (384U * 1024U)
#define WSJTX_PROFILE_MAX_DIMENSION 1200U

static const char *TAG = "wsjtx_service";
static SemaphoreHandle_t lock;
static wsjtx_result_t *latest;
static bool running;
static bool lookup_running;
static uint32_t contact_selection_revision;
static double home_latitude;
static double home_longitude;
static char multicast_address[16] = WSJTX_MULTICAST_ADDRESS;
static uint16_t multicast_port = WSJTX_MULTICAST_PORT;
static char callbook_provider[12];
static char callbook_username[48];
static char callbook_password[64];
static uint32_t config_revision;
static uint8_t *profile_image_data;
static size_t profile_image_size;
static uint16_t profile_image_width;
static uint16_t profile_image_height;
static uint32_t profile_image_revision;
static char profile_image_callsign[20];
static wsjtx_result_t requested_profile;
static uint32_t profile_request_id;
static bool profile_request_active;

typedef struct {
    const uint8_t *data;
    size_t length;
    size_t position;
} packet_reader_t;

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
    bool overflow;
} lookup_http_buffer_t;

static esp_err_t lookup_http_event(esp_http_client_event_t *event)
{
    lookup_http_buffer_t *buffer = event->user_data;
    if (event->event_id != HTTP_EVENT_ON_DATA || event->data_len <= 0) return ESP_OK;
    size_t available = buffer->capacity - buffer->length;
    if ((size_t)event->data_len > available) { buffer->overflow = true; return ESP_FAIL; }
    memcpy(buffer->data + buffer->length, event->data, event->data_len);
    buffer->length += event->data_len;
    return ESP_OK;
}

static esp_err_t lookup_http_get(const char *url, char **response)
{
    const size_t capacity = 48U * 1024U;
    lookup_http_buffer_t buffer = {
        .data = heap_caps_malloc(capacity + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        .capacity = capacity,
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = url, .event_handler = lookup_http_event, .user_data = &buffer,
        .timeout_ms = 12000, .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "MissionControl-ESP32/2.1",
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && (buffer.overflow || !buffer.length)) result = ESP_ERR_INVALID_SIZE;
    if (client) esp_http_client_cleanup(client);
    if (result == ESP_OK) {
        buffer.data[buffer.length] = 0;
        *response = buffer.data;
    } else free(buffer.data);
    return result;
}

static bool image_dimensions(const uint8_t *data, size_t size, uint16_t *width, uint16_t *height)
{
    if (!data || size < 24 || !width || !height) return false;
    if (!memcmp(data, "\x89PNG\r\n\x1a\n", 8)) {
        uint32_t w = ((uint32_t)data[16] << 24) | ((uint32_t)data[17] << 16) |
                     ((uint32_t)data[18] << 8) | data[19];
        uint32_t h = ((uint32_t)data[20] << 24) | ((uint32_t)data[21] << 16) |
                     ((uint32_t)data[22] << 8) | data[23];
        if (!w || !h || w > UINT16_MAX || h > UINT16_MAX) return false;
        *width = (uint16_t)w; *height = (uint16_t)h; return true;
    }
    if (data[0] != 0xff || data[1] != 0xd8) return false;
    size_t offset = 2;
    while (offset + 9 < size) {
        if (data[offset] != 0xff) { offset++; continue; }
        uint8_t marker = data[offset + 1];
        offset += 2;
        if (marker == 0xd8 || marker == 0xd9 || (marker >= 0xd0 && marker <= 0xd7)) continue;
        if (offset + 2 > size) break;
        size_t segment = ((size_t)data[offset] << 8) | data[offset + 1];
        if (segment < 2 || offset + segment > size) break;
        if ((marker >= 0xc0 && marker <= 0xc3) || (marker >= 0xc5 && marker <= 0xc7) ||
            (marker >= 0xc9 && marker <= 0xcb) || (marker >= 0xcd && marker <= 0xcf)) {
            uint16_t h = ((uint16_t)data[offset + 3] << 8) | data[offset + 4];
            uint16_t w = ((uint16_t)data[offset + 5] << 8) | data[offset + 6];
            if (!w || !h) return false;
            *width = w; *height = h; return true;
        }
        offset += segment;
    }
    return false;
}

static void profile_cache_name(const char *callsign, char *name, size_t size)
{
    char safe[20] = {0}; size_t used = 0;
    for (size_t i = 0; callsign && callsign[i] && used + 1 < sizeof(safe); ++i) {
        unsigned char ch = (unsigned char)callsign[i];
        if (isalnum(ch) || ch == '-' || ch == '_') safe[used++] = (char)toupper(ch);
    }
    snprintf(name, size, "radio/qrz_%s.img", safe[0] ? safe : "unknown");
}

static esp_err_t profile_http_get(const char *url, uint8_t **data, size_t *size)
{
    lookup_http_buffer_t buffer = {
        .data = heap_caps_malloc(WSJTX_PROFILE_MAX_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
        .capacity = WSJTX_PROFILE_MAX_BYTES,
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = url, .event_handler = lookup_http_event, .user_data = &buffer,
        .timeout_ms = 18000, .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "MissionControl-ESP32/2.1",
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    int code = client ? esp_http_client_get_status_code(client) : 0;
    if (result == ESP_OK && code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && (buffer.overflow || buffer.length < 24)) result = ESP_ERR_INVALID_SIZE;
    if (client) esp_http_client_cleanup(client);
    if (result == ESP_OK) { *data = (uint8_t *)buffer.data; *size = buffer.length; }
    else free(buffer.data);
    return result;
}

static void publish_profile_image(const char *callsign, uint8_t *data, size_t size,
                                  uint16_t width, uint16_t height)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    free(profile_image_data);
    profile_image_data = data;
    profile_image_size = size;
    profile_image_width = width;
    profile_image_height = height;
    strlcpy(profile_image_callsign, callsign, sizeof(profile_image_callsign));
    profile_image_revision++;
    if (!profile_image_revision) profile_image_revision++;
    if (latest && !strcmp(latest->callsign, callsign)) latest->revision++;
    xSemaphoreGive(lock);
}

static esp_err_t load_profile_image(const char *callsign, const char *url)
{
    if (!callsign || !callsign[0] || !url || !url[0]) return ESP_ERR_INVALID_ARG;
    char cache_name[48]; profile_cache_name(callsign, cache_name, sizeof(cache_name));
    uint8_t *data = NULL; size_t size = 0; uint16_t width = 0, height = 0;
    if (sd_storage_blob_size(cache_name, &size) == ESP_OK && size >= 24 &&
        size <= WSJTX_PROFILE_MAX_BYTES) {
        data = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (data && sd_storage_read_blob(cache_name, data, size) == ESP_OK &&
            image_dimensions(data, size, &width, &height) &&
            width <= WSJTX_PROFILE_MAX_DIMENSION && height <= WSJTX_PROFILE_MAX_DIMENSION) {
            publish_profile_image(callsign, data, size, width, height);
            ESP_LOGI(TAG, "QRZ profile image loaded from SD for %s", callsign);
            return ESP_OK;
        }
        free(data); data = NULL;
    }
    esp_err_t result = profile_http_get(url, &data, &size);
    if (result != ESP_OK) return result;
    if (!image_dimensions(data, size, &width, &height) ||
        width > WSJTX_PROFILE_MAX_DIMENSION || height > WSJTX_PROFILE_MAX_DIMENSION) {
        free(data); return ESP_ERR_INVALID_SIZE;
    }
    esp_err_t cache_result = sd_storage_write_blob(cache_name, data, size);
    if (cache_result != ESP_OK)
        ESP_LOGW(TAG, "Could not cache QRZ profile for %s: %s", callsign,
                 esp_err_to_name(cache_result));
    publish_profile_image(callsign, data, size, width, height);
    ESP_LOGI(TAG, "QRZ profile image ready for %s: %ux%u, %u bytes", callsign,
             (unsigned)width, (unsigned)height, (unsigned)size);
    return ESP_OK;
}

static void url_encode(const char *input, char *output, size_t size)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;
    for (size_t i = 0; input && input[i] && used + 1 < size; ++i) {
        unsigned char ch = (unsigned char)input[i];
        if (isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') output[used++] = ch;
        else if (used + 3 < size) {
            output[used++] = '%'; output[used++] = hex[ch >> 4]; output[used++] = hex[ch & 15];
        }
    }
    output[used] = 0;
}

static bool xml_value(const char *xml, const char *tag, char *output, size_t size)
{
    char opening[48], closing[48];
    snprintf(opening, sizeof(opening), "<%s>", tag);
    snprintf(closing, sizeof(closing), "</%s>", tag);
    const char *start = strstr(xml, opening);
    if (!start) { if (size) output[0] = 0; return false; }
    start += strlen(opening);
    const char *end = strstr(start, closing);
    if (!end) { if (size) output[0] = 0; return false; }
    size_t length = (size_t)(end - start);
    if (length >= size) length = size - 1;
    memcpy(output, start, length); output[length] = 0;
    return true;
}

static void xml_unescape_url(char *text)
{
    if (!text) return;
    char *source = text, *destination = text;
    while (*source) {
        if (!strncmp(source, "&amp;", 5)) { *destination++ = '&'; source += 5; }
        else { *destination++ = *source++; }
    }
    *destination = 0;
}

static void join_location(char *output, size_t size, const char *city, const char *region)
{
    if (city && city[0] && region && region[0]) snprintf(output, size, "%s, %s", city, region);
    else strlcpy(output, city && city[0] ? city : (region ? region : ""), size);
}

static bool read_u8(packet_reader_t *reader, uint8_t *value)
{
    if (reader->position + 1 > reader->length) return false;
    *value = reader->data[reader->position++];
    return true;
}

static bool read_u32(packet_reader_t *reader, uint32_t *value)
{
    if (reader->position + 4 > reader->length) return false;
    const uint8_t *p = reader->data + reader->position;
    *value = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
             ((uint32_t)p[2] << 8) | p[3];
    reader->position += 4;
    return true;
}

static bool read_u64(packet_reader_t *reader, uint64_t *value)
{
    uint32_t high, low;
    if (!read_u32(reader, &high) || !read_u32(reader, &low)) return false;
    *value = ((uint64_t)high << 32) | low;
    return true;
}

static bool read_bytes(packet_reader_t *reader, char *output, size_t capacity)
{
    uint32_t count;
    if (!read_u32(reader, &count)) return false;
    if (count == UINT32_MAX) {
        if (capacity) output[0] = 0;
        return true;
    }
    if (count > 512 || reader->position + count > reader->length) return false;
    if (capacity) {
        size_t copied = count < capacity - 1 ? count : capacity - 1;
        memcpy(output, reader->data + reader->position, copied);
        output[copied] = 0;
    }
    reader->position += count;
    return true;
}

static void normalize_text(char *text, bool uppercase)
{
    size_t start = 0;
    while (text[start] && isspace((unsigned char)text[start])) start++;
    if (start) memmove(text, text + start, strlen(text + start) + 1);
    size_t length = strlen(text);
    while (length && isspace((unsigned char)text[length - 1])) text[--length] = 0;
    if (uppercase)
        for (size_t i = 0; text[i]; ++i) text[i] = (char)toupper((unsigned char)text[i]);
}

static bool grid_coordinates(const char *locator, double *latitude, double *longitude)
{
    size_t length = strlen(locator);
    if (length < 4) return false;
    char grid[9];
    strlcpy(grid, locator, sizeof(grid));
    normalize_text(grid, true);
    if (grid[0] < 'A' || grid[0] > 'R' || grid[1] < 'A' || grid[1] > 'R' ||
        grid[2] < '0' || grid[2] > '9' || grid[3] < '0' || grid[3] > '9') return false;
    *longitude = -180.0 + (grid[0] - 'A') * 20.0 + (grid[2] - '0') * 2.0 + 1.0;
    *latitude = -90.0 + (grid[1] - 'A') * 10.0 + (grid[3] - '0') + 0.5;
    if (strlen(grid) >= 6 && grid[4] >= 'A' && grid[4] <= 'X' &&
        grid[5] >= 'A' && grid[5] <= 'X') {
        *longitude += (grid[4] - 'A') * (2.0 / 24.0) - 1.0 + (1.0 / 24.0);
        *latitude += (grid[5] - 'A') * (1.0 / 24.0) - 0.5 + (0.5 / 24.0);
    }
    return true;
}

static void calculate_path(wsjtx_result_t *result)
{
    double target_latitude, target_longitude;
    result->distance_miles = -1.0f;
    result->bearing_degrees = -1.0f;
    if (!grid_coordinates(result->grid, &target_latitude, &target_longitude)) return;
    const double radians = M_PI / 180.0;
    double lat1 = home_latitude * radians, lat2 = target_latitude * radians;
    double dlat = (target_latitude - home_latitude) * radians;
    double dlon = (target_longitude - home_longitude) * radians;
    double a = sin(dlat / 2.0) * sin(dlat / 2.0) +
               cos(lat1) * cos(lat2) * sin(dlon / 2.0) * sin(dlon / 2.0);
    result->distance_miles = (float)(6371.0 * 2.0 * atan2(sqrt(a), sqrt(1.0 - a)) * 0.621371);
    double y = sin(dlon) * cos(lat2);
    double x = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dlon);
    double bearing = atan2(y, x) / radians;
    if (bearing < 0.0) bearing += 360.0;
    result->bearing_degrees = (float)bearing;
}

static void publish(const wsjtx_result_t *result)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if(strcmp(latest->callsign,result->callsign)) contact_selection_revision++;
    wsjtx_contact_merge_radio(latest,result);
    xSemaphoreGive(lock);
}

static bool parse_status(const uint8_t *data, size_t length, wsjtx_result_t *result)
{
    packet_reader_t reader = {.data = data, .length = length};
    uint32_t magic, schema, type;
    char discard[64];
    if (!read_u32(&reader, &magic) || magic != WSJTX_MAGIC ||
        !read_u32(&reader, &schema) || !read_u32(&reader, &type) ||
        !read_bytes(&reader, result->client_id, sizeof(result->client_id))) return false;
    (void)schema;
    if (type != WSJTX_STATUS_MESSAGE) return false;
    char previous_callsign[sizeof(result->callsign)];
    strlcpy(previous_callsign, result->callsign, sizeof(previous_callsign));
    char previous_grid[sizeof(result->grid)];strlcpy(previous_grid,result->grid,sizeof(previous_grid));
    uint8_t tx_enabled, transmitting, decoding;
    uint32_t rx_df, tx_df;
    if (!read_u64(&reader, &result->dial_frequency_hz) ||
        !read_bytes(&reader, result->mode, sizeof(result->mode)) ||
        !read_bytes(&reader, result->callsign, sizeof(result->callsign)) ||
        !read_bytes(&reader, discard, sizeof(discard)) ||
        !read_bytes(&reader, discard, sizeof(discard)) ||
        !read_u8(&reader, &tx_enabled) || !read_u8(&reader, &transmitting) ||
        !read_u8(&reader, &decoding) || !read_u32(&reader, &rx_df) ||
        !read_u32(&reader, &tx_df) ||
        !read_bytes(&reader, result->station_callsign, sizeof(result->station_callsign)) ||
        !read_bytes(&reader, result->station_grid, sizeof(result->station_grid)) ||
        !read_bytes(&reader, result->grid, sizeof(result->grid))) return false;
    (void)rx_df; (void)tx_df;
    normalize_text(result->callsign, true);
    normalize_text(result->grid, true);
    normalize_text(result->mode, true);
    normalize_text(result->station_callsign, true);
    normalize_text(result->station_grid, true);
    wsjtx_contact_selection(result,previous_callsign,previous_grid);
    result->transmitting=transmitting!=0;result->decoding=decoding!=0;
    strlcpy(result->radio_state, transmitting ? "TRANSMITTING" :
            tx_enabled ? "CALL ENABLED" : decoding ? "DECODING" : "MONITORING",
            sizeof(result->radio_state));
    result->status = WSJTX_LIVE;
    result->last_error = ESP_OK;
    result->last_packet_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
    result->revision++;
    calculate_path(result);
    return true;
}

static int open_listener(const char *group, uint16_t port)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock < 0) return -1;
    int enabled = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));
    struct sockaddr_in address = {
        .sin_family = AF_INET,
        .sin_port = htons(port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(sock, (struct sockaddr *)&address, sizeof(address)) < 0) {
        close(sock); return -1;
    }
    struct ip_mreq membership = {
        .imr_multiaddr.s_addr = inet_addr(group),
        .imr_interface.s_addr = htonl(INADDR_ANY),
    };
    if (setsockopt(sock, IPPROTO_IP, IP_ADD_MEMBERSHIP,
                   &membership, sizeof(membership)) < 0) {
        close(sock); return -1;
    }
    struct timeval timeout = {.tv_sec = 2};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    return sock;
}

static void listener_task(void *argument)
{
    (void)argument;
    uint8_t packet[WSJTX_MAX_PACKET];
    wsjtx_result_t state = *latest;
    char logged_call[20] = {0};
    char logged_mode[16] = {0};
    uint64_t logged_frequency = 0;
    int64_t last_log_ms = 0;
    while (true) {
        char group[sizeof(multicast_address)]; uint16_t port; uint32_t revision;
        xSemaphoreTake(lock, portMAX_DELAY);
        strlcpy(group, multicast_address, sizeof(group));
        port = multicast_port; revision = config_revision;
        xSemaphoreGive(lock);
        int sock = open_listener(group, port);
        if (sock < 0) {
            state.status = WSJTX_ERROR; state.last_error = ESP_FAIL; state.revision++;
            publish(&state);
            ESP_LOGW(TAG, "Could not join %s:%u (errno %d)",
                     group, port, errno);
            vTaskDelay(pdMS_TO_TICKS(10000));
            continue;
        }
        state.status = state.last_packet_ms ? WSJTX_LIVE : WSJTX_LISTENING;
        state.last_error = ESP_OK; state.revision++;
        publish(&state);
        ESP_LOGI(TAG, "Listening for WSJT-X at %s:%u",
                 group, port);
        while (true) {
            ssize_t received = recvfrom(sock, packet, sizeof(packet), 0, NULL, NULL);
            if (received > 0) {
                xSemaphoreTake(lock, portMAX_DELAY);
                state = *latest;
                xSemaphoreGive(lock);
                if (parse_status(packet, (size_t)received, &state)) {
                    publish(&state);
                    int64_t now_ms = esp_timer_get_time() / 1000;
                    bool changed = strcmp(logged_call, state.callsign) ||
                                   strcmp(logged_mode, state.mode) ||
                                   logged_frequency != state.dial_frequency_hz;
                    if ((changed && now_ms - last_log_ms >= 2000) ||
                        now_ms - last_log_ms >= 30000) {
                        ESP_LOGI(TAG, "WSJT-X %s %s %.6f MHz",
                                 state.callsign[0] ? state.callsign : "monitoring",
                                 state.mode[0] ? state.mode : "--",
                                 (double)state.dial_frequency_hz / 1000000.0);
                        strlcpy(logged_call, state.callsign, sizeof(logged_call));
                        strlcpy(logged_mode, state.mode, sizeof(logged_mode));
                        logged_frequency = state.dial_frequency_hz;
                        last_log_ms = now_ms;
                    }
                }
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                xSemaphoreTake(lock, portMAX_DELAY);
                bool changed = config_revision != revision;
                xSemaphoreGive(lock);
                if (!changed) continue;
                ESP_LOGI(TAG, "WSJT-X listener configuration changed; rejoining");
                close(sock);
                break;
            }
            ESP_LOGW(TAG, "UDP listener interrupted (errno %d); rejoining", errno);
            close(sock);
            break;
        }
    }
}

static esp_err_t fetch_callbook(const char *provider, const char *username, const char *password,
                                const char *callsign, char *session_key, size_t session_size,
                                wsjtx_result_t *result)
{
    char encoded_user[160], encoded_password[220], encoded_call[80], url[640];
    url_encode(username, encoded_user, sizeof(encoded_user));
    url_encode(password, encoded_password, sizeof(encoded_password));
    url_encode(callsign, encoded_call, sizeof(encoded_call));
    char *xml = NULL; esp_err_t error;
    if (!session_key[0]) {
        if (!strcasecmp(provider, "QRZ"))
            snprintf(url, sizeof(url),
                "https://xmldata.qrz.com/xml/current/?username=%s;password=%s;agent=MissionControl-2.1",
                encoded_user, encoded_password);
        else
            snprintf(url, sizeof(url), "https://www.hamqth.com/xml.php?u=%s&p=%s",
                     encoded_user, encoded_password);
        error = lookup_http_get(url, &xml);
        if (error != ESP_OK) return error;
        bool found = xml_value(xml, !strcasecmp(provider, "QRZ") ? "Key" : "session_id",
                               session_key, session_size);
        if (!found) {
            xml_value(xml, !strcasecmp(provider, "QRZ") ? "Error" : "error",
                      result->lookup_status, sizeof(result->lookup_status));
            if (!result->lookup_status[0])
                strlcpy(result->lookup_status, "CALLBOOK LOGIN FAILED", sizeof(result->lookup_status));
            free(xml); return ESP_ERR_INVALID_RESPONSE;
        }
        free(xml); xml = NULL;
    }
    char encoded_session[420]; url_encode(session_key, encoded_session, sizeof(encoded_session));
    if (!strcasecmp(provider, "QRZ"))
        snprintf(url, sizeof(url),
                 "https://xmldata.qrz.com/xml/current/?s=%s;callsign=%s",
                 encoded_session, encoded_call);
    else
        snprintf(url, sizeof(url),
                 "https://www.hamqth.com/xml.php?id=%s&callsign=%s&prg=MissionControl",
                 encoded_session, encoded_call);
    error = lookup_http_get(url, &xml);
    if (error != ESP_OK) return error;
    char api_error[96] = {0};
    xml_value(xml, !strcasecmp(provider, "QRZ") ? "Error" : "error",
              api_error, sizeof(api_error));
    if (api_error[0]) {
        strlcpy(result->lookup_status, api_error, sizeof(result->lookup_status));
        session_key[0] = 0; free(xml); return ESP_ERR_NOT_FOUND;
    }
    memset(result->callbook_name, 0, sizeof(result->callbook_name));
    memset(result->callbook_location, 0, sizeof(result->callbook_location));
    memset(result->callbook_country, 0, sizeof(result->callbook_country));
    memset(result->callbook_state, 0, sizeof(result->callbook_state));
    memset(result->callbook_grid, 0, sizeof(result->callbook_grid));
    memset(result->callbook_image_url, 0, sizeof(result->callbook_image_url));
    if (!strcasecmp(provider, "QRZ")) {
        char first[40] = {0}, last[40] = {0}, city[48] = {0}, region[24] = {0};
        xml_value(xml, "fname", first, sizeof(first)); xml_value(xml, "name", last, sizeof(last));
        if (first[0] && last[0]) {
            strlcpy(result->callbook_name, first, sizeof(result->callbook_name));
            strlcat(result->callbook_name, " ", sizeof(result->callbook_name));
            strlcat(result->callbook_name, last, sizeof(result->callbook_name));
        } else {
            strlcpy(result->callbook_name, first[0] ? first : last,
                    sizeof(result->callbook_name));
        }
        xml_value(xml, "addr2", city, sizeof(city)); xml_value(xml, "state", region, sizeof(region));
        strlcpy(result->callbook_state,region,sizeof(result->callbook_state));
        join_location(result->callbook_location, sizeof(result->callbook_location), city, region);
        xml_value(xml, "country", result->callbook_country, sizeof(result->callbook_country));
        xml_value(xml, "grid", result->callbook_grid, sizeof(result->callbook_grid));
        xml_value(xml, "image", result->callbook_image_url, sizeof(result->callbook_image_url));
        xml_unescape_url(result->callbook_image_url);
    } else {
        char nickname[40] = {0}, full_name[64] = {0}, city[48] = {0}, region[24] = {0};
        xml_value(xml, "nick", nickname, sizeof(nickname));
        xml_value(xml, "adr_name", full_name, sizeof(full_name));
        strlcpy(result->callbook_name, full_name[0] ? full_name : nickname,
                sizeof(result->callbook_name));
        xml_value(xml, "adr_city", city, sizeof(city)); xml_value(xml, "us_state", region, sizeof(region));
        strlcpy(result->callbook_state,region,sizeof(result->callbook_state));
        join_location(result->callbook_location, sizeof(result->callbook_location), city, region);
        if (!result->callbook_location[0])
            xml_value(xml, "qth", result->callbook_location, sizeof(result->callbook_location));
        xml_value(xml, "country", result->callbook_country, sizeof(result->callbook_country));
        xml_value(xml, "grid", result->callbook_grid, sizeof(result->callbook_grid));
    }
    free(xml);
    strlcpy(result->callbook_provider, provider, sizeof(result->callbook_provider));
    snprintf(result->lookup_status, sizeof(result->lookup_status), "%s LOOKUP COMPLETE", provider);
    result->callbook_valid = true;
    return ESP_OK;
}

static void callbook_task(void *argument)
{
    (void)argument;
    char last_call[20] = {0}, pending_call[20] = {0};
    char session_key[128] = {0}, session_provider[12] = {0};
    uint32_t seen_config = UINT32_MAX;
    uint32_t seen_selection = UINT32_MAX;
    int64_t pending_since_ms = 0;
    uint32_t handled_request = 0;
    while (true) {
        wsjtx_result_t candidate; char provider[12], username[48], password[64]; uint32_t revision,selection;
        xSemaphoreTake(lock, portMAX_DELAY);
        candidate = *latest;
        strlcpy(provider, callbook_provider, sizeof(provider));
        strlcpy(username, callbook_username, sizeof(username));
        strlcpy(password, callbook_password, sizeof(password));
        revision = config_revision;
        selection=contact_selection_revision;
        bool manual = profile_request_active;
        uint32_t request_id = profile_request_id;
        if (manual) candidate = requested_profile;
        xSemaphoreGive(lock);
        if (revision != seen_config || strcasecmp(provider, session_provider)) {
            seen_config = revision; session_key[0] = 0;
            strlcpy(session_provider, provider, sizeof(session_provider));
            last_call[0] = 0; pending_call[0] = 0;
            pending_since_ms = 0;
        }
        int64_t now_ms = esp_timer_get_time() / 1000;
        if(selection!=seen_selection) {
            seen_selection=selection;last_call[0]=pending_call[0]=0;pending_since_ms=0;
        }
        if (manual) {
            if (request_id == handled_request) { vTaskDelay(pdMS_TO_TICKS(250)); continue; }
            esp_err_t result = ESP_ERR_INVALID_STATE;
            if (!provider[0] || !username[0] || !password[0]) {
                strlcpy(candidate.lookup_status, "CONFIGURE QRZ / HAMQTH IN CONTACT LOOKUP SETTINGS", sizeof(candidate.lookup_status));
            } else if (network_gate_acquire_named("CONTACT CARD", pdMS_TO_TICKS(30000))) {
                result = fetch_callbook(provider, username, password, candidate.callsign,
                                       session_key, sizeof(session_key), &candidate);
                if (result == ESP_OK) {
                    strlcpy(candidate.grid, candidate.callbook_grid, sizeof(candidate.grid));
                    calculate_path(&candidate);
                    if (!strcasecmp(provider, "QRZ") && candidate.callbook_image_url[0])
                        load_profile_image(candidate.callsign, candidate.callbook_image_url);
                }
                network_gate_release();
            } else strlcpy(candidate.lookup_status, "NETWORK BUSY / REOPEN CONTACT TO RETRY", sizeof(candidate.lookup_status));
            xSemaphoreTake(lock, portMAX_DELAY);
            if (profile_request_active && request_id == profile_request_id) {
                candidate.revision = requested_profile.revision + 1;
                requested_profile = candidate;
            }
            xSemaphoreGive(lock);
            handled_request = request_id;
            vTaskDelay(pdMS_TO_TICKS(250)); continue;
        }
        if (!candidate.callsign[0] || !provider[0] || !username[0] || !password[0]) {
            vTaskDelay(pdMS_TO_TICKS(1000)); continue;
        }
        if(!wsjtx_contact_needs_lookup(&candidate)) { vTaskDelay(pdMS_TO_TICKS(1000));continue; }
        if (strcmp(candidate.callsign, pending_call)) {
            strlcpy(pending_call, candidate.callsign, sizeof(pending_call));
            pending_since_ms = now_ms;
            vTaskDelay(pdMS_TO_TICKS(1000)); continue;
        }
        /* Decoder activity can cycle through calls rapidly. Delay network/TLS
         * work until the selected contact has remained stable for five seconds. */
        if (now_ms - pending_since_ms < 5000 || !wsjtx_contact_should_lookup(&candidate,last_call)) {
            vTaskDelay(pdMS_TO_TICKS(1000)); continue;
        }
        strlcpy(last_call, candidate.callsign, sizeof(last_call));
        candidate.callbook_valid = false;
        snprintf(candidate.lookup_status, sizeof(candidate.lookup_status),
                 "LOOKING UP %s ON %s", candidate.callsign, provider);
        xSemaphoreTake(lock,portMAX_DELAY);
        bool still_selected=selection==contact_selection_revision && revision==config_revision &&
            !strcmp(latest->callsign,candidate.callsign);
        if(still_selected) { strlcpy(latest->lookup_status,candidate.lookup_status,sizeof(latest->lookup_status));latest->revision++; }
        xSemaphoreGive(lock);
        if(!still_selected) { vTaskDelay(pdMS_TO_TICKS(1000));continue; }
        esp_err_t result = ESP_ERR_TIMEOUT;
        if (network_gate_acquire_named("CALLBOOK", pdMS_TO_TICKS(30000))) {
            xSemaphoreTake(lock,portMAX_DELAY);
            still_selected=selection==contact_selection_revision && revision==config_revision && !strcmp(latest->callsign,candidate.callsign);
            xSemaphoreGive(lock);
            result = still_selected?fetch_callbook(provider, username, password, candidate.callsign,
                                    session_key, sizeof(session_key), &candidate):ESP_ERR_INVALID_STATE;
            if (result == ESP_OK && !strcasecmp(provider, "QRZ") &&
                candidate.callbook_image_url[0]) {
                esp_err_t image_result = load_profile_image(candidate.callsign,
                                                             candidate.callbook_image_url);
                if (image_result != ESP_OK)
                    ESP_LOGW(TAG, "QRZ profile image unavailable for %s: %s",
                             candidate.callsign, esp_err_to_name(image_result));
            }
            network_gate_release();
        }
        if (result != ESP_OK)
            snprintf(candidate.lookup_status, sizeof(candidate.lookup_status),
                     "%s FAILED / CHANGE CONTACT OR SAVE SETTINGS TO RETRY", provider);
        candidate.revision++;
        xSemaphoreTake(lock, portMAX_DELAY);
        if (selection==contact_selection_revision && revision==config_revision && !strcmp(latest->callsign, candidate.callsign)) {
            strlcpy(latest->callbook_provider, candidate.callbook_provider,
                    sizeof(latest->callbook_provider));
            strlcpy(latest->callbook_name, candidate.callbook_name, sizeof(latest->callbook_name));
            strlcpy(latest->callbook_location, candidate.callbook_location,
                    sizeof(latest->callbook_location));
            strlcpy(latest->callbook_country, candidate.callbook_country,
                    sizeof(latest->callbook_country));
            strlcpy(latest->callbook_grid, candidate.callbook_grid, sizeof(latest->callbook_grid));
            strlcpy(latest->callbook_state, candidate.callbook_state, sizeof(latest->callbook_state));
            strlcpy(latest->callbook_image_url, candidate.callbook_image_url,
                    sizeof(latest->callbook_image_url));
            strlcpy(latest->lookup_status, candidate.lookup_status, sizeof(latest->lookup_status));
            latest->callbook_valid = candidate.callbook_valid;
            latest->revision++;
        }
        xSemaphoreGive(lock);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

esp_err_t wsjtx_service_init(void)
{
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    latest = calloc(1, sizeof(*latest));
    if (!latest) { vSemaphoreDelete(lock); lock = NULL; return ESP_ERR_NO_MEM; }
    latest->status = WSJTX_IDLE;
    latest->distance_miles = latest->bearing_degrees = -1.0f;
    strlcpy(latest->radio_state, "WAITING FOR WSJT-X", sizeof(latest->radio_state));
    strlcpy(latest->lookup_status, "WAITING FOR A SELECTED CONTACT",
            sizeof(latest->lookup_status));
    nvs_handle_t handle;
    if (nvs_open("wsjtx", NVS_READONLY, &handle) == ESP_OK) {
        size_t size = sizeof(multicast_address);
        if (nvs_get_str(handle, "group", multicast_address, &size) != ESP_OK)
            strlcpy(multicast_address, WSJTX_MULTICAST_ADDRESS, sizeof(multicast_address));
        uint16_t saved_port = 0;
        if (nvs_get_u16(handle, "port", &saved_port) == ESP_OK && saved_port) multicast_port = saved_port;
        size = sizeof(callbook_provider);
        if (nvs_get_str(handle, "provider", callbook_provider, &size) != ESP_OK) callbook_provider[0] = 0;
        size = sizeof(callbook_username);
        if (nvs_get_str(handle, "user", callbook_username, &size) != ESP_OK) callbook_username[0] = 0;
        size = sizeof(callbook_password);
        if (nvs_get_str(handle, "pass", callbook_password, &size) != ESP_OK) callbook_password[0] = 0;
        nvs_close(handle);
    }
    return ESP_OK;
}

esp_err_t wsjtx_service_start(double latitude, double longitude)
{
    wsjtx_service_set_location(latitude, longitude);
    if (!running)
        running = xTaskCreateWithCaps(listener_task, "wsjtx_udp", 5120, NULL, 3, NULL,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    if (running && !lookup_running)
        lookup_running = xTaskCreateWithCaps(callbook_task, "callbook", 8192, NULL, 2, NULL,
                                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    return running ? ESP_OK : ESP_ERR_NO_MEM;
}

void wsjtx_service_set_location(double latitude, double longitude)
{
    home_latitude = latitude;
    home_longitude = longitude;
}

bool wsjtx_service_copy_latest(wsjtx_result_t *result)
{
    if (!result || !lock || !latest) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = *latest;
    xSemaphoreGive(lock);
    return true;
}

esp_err_t wsjtx_service_request_profile(const char *callsign)
{
    if (!lock || !callsign || !callsign[0] || strlen(callsign) >= sizeof(requested_profile.callsign)) return ESP_ERR_INVALID_ARG;
    for (const char *p = callsign; *p; ++p)
        if (!isalnum((unsigned char)*p) && *p != '/') return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    uint32_t revision = requested_profile.revision + 1;
    memset(&requested_profile, 0, sizeof(requested_profile));
    requested_profile.revision = revision;
    requested_profile.distance_miles = requested_profile.bearing_degrees = -1;
    strlcpy(requested_profile.callsign, callsign, sizeof(requested_profile.callsign));
    normalize_text(requested_profile.callsign, true);
    strlcpy(requested_profile.lookup_status, "PROFILE QUEUED / QSO RECORD AVAILABLE BELOW", sizeof(requested_profile.lookup_status));
    profile_request_active = true; profile_request_id++;
    xSemaphoreGive(lock);
    if (!lookup_running)
        lookup_running = xTaskCreateWithCaps(callbook_task, "callbook", 8192, NULL, 2, NULL,
                                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
    return lookup_running ? ESP_OK : ESP_ERR_NO_MEM;
}

void wsjtx_service_release_profile(void)
{
    if (!lock) return;
    xSemaphoreTake(lock, portMAX_DELAY); profile_request_active = false; xSemaphoreGive(lock);
}

bool wsjtx_service_copy_requested_profile(wsjtx_result_t *result)
{
    if (!result || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    bool active = profile_request_active;
    if (active) *result = requested_profile;
    xSemaphoreGive(lock); return active;
}

bool wsjtx_service_get_listener(char *address, size_t address_size, uint16_t *port)
{
    if (!lock || !address || !address_size || !port) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    strlcpy(address, multicast_address, address_size); *port = multicast_port;
    xSemaphoreGive(lock);
    return true;
}

esp_err_t wsjtx_service_set_listener(const char *address, uint16_t port)
{
    if (!lock || !address || !address[0] || !port) return ESP_ERR_INVALID_ARG;
    struct in_addr parsed;
    if (!inet_aton(address, &parsed)) return ESP_ERR_INVALID_ARG;
    uint32_t host = ntohl(parsed.s_addr);
    uint8_t first = (uint8_t)(host >> 24);
    if (first < 224 || first > 239) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t result = nvs_open("wsjtx", NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    if ((result = nvs_set_str(handle, "group", address)) == ESP_OK)
        result = nvs_set_u16(handle, "port", port);
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    if (result == ESP_OK) {
        xSemaphoreTake(lock, portMAX_DELAY);
        strlcpy(multicast_address, address, sizeof(multicast_address));
        multicast_port = port; config_revision++;
        xSemaphoreGive(lock);
    }
    return result;
}

bool wsjtx_service_get_callbook(char *provider, size_t provider_size,
                                char *username, size_t username_size,
                                char *password, size_t password_size)
{
    if (!lock) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (provider && provider_size) strlcpy(provider, callbook_provider, provider_size);
    if (username && username_size) strlcpy(username, callbook_username, username_size);
    if (password && password_size) strlcpy(password, callbook_password, password_size);
    bool configured = callbook_provider[0] && callbook_username[0] && callbook_password[0];
    xSemaphoreGive(lock);
    return configured;
}

esp_err_t wsjtx_service_set_callbook(const char *provider, const char *username,
                                     const char *password)
{
    if (!lock || !provider || !username || !password) return ESP_ERR_INVALID_ARG;
    if (provider[0] && strcasecmp(provider, "HAMQTH") && strcasecmp(provider, "QRZ"))
        return ESP_ERR_INVALID_ARG;
    if (provider[0] && (!username[0] || !password[0])) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t result = nvs_open("wsjtx", NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    if ((result = nvs_set_str(handle, "provider", provider)) == ESP_OK)
        result = nvs_set_str(handle, "user", username);
    if (result == ESP_OK) result = nvs_set_str(handle, "pass", password);
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    if (result == ESP_OK) {
        xSemaphoreTake(lock, portMAX_DELAY);
        strlcpy(callbook_provider, provider, sizeof(callbook_provider));
        strlcpy(callbook_username, username, sizeof(callbook_username));
        strlcpy(callbook_password, password, sizeof(callbook_password));
        config_revision++;
        latest->callbook_valid=false;latest->revision++;
        strlcpy(latest->lookup_status,"CALLBOOK CONFIGURATION UPDATED / LOOKUP QUEUED",sizeof(latest->lookup_status));
        xSemaphoreGive(lock);
    }
    return result;
}

bool wsjtx_service_get_profile_image_info(wsjtx_profile_image_info_t *info)
{
    if (!info || !lock) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    memset(info, 0, sizeof(*info));
    if (profile_image_data && profile_image_size) {
        strlcpy(info->callsign, profile_image_callsign, sizeof(info->callsign));
        info->data_size = profile_image_size;
        info->width = profile_image_width;
        info->height = profile_image_height;
        info->revision = profile_image_revision;
    }
    xSemaphoreGive(lock);
    return info->revision != 0;
}

esp_err_t wsjtx_service_copy_profile_image(uint32_t revision, void *data, size_t size)
{
    if (!lock || !data || !size || !revision) return ESP_ERR_INVALID_ARG;
    if (xSemaphoreTake(lock, pdMS_TO_TICKS(20)) != pdTRUE) return ESP_ERR_TIMEOUT;
    esp_err_t result = ESP_ERR_INVALID_STATE;
    if (profile_image_data && profile_image_revision == revision && size == profile_image_size) {
        memcpy(data, profile_image_data, size);
        result = ESP_OK;
    }
    xSemaphoreGive(lock);
    return result;
}
