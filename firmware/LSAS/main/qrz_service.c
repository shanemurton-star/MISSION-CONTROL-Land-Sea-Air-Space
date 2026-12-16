#include "qrz_service.h"
#include "pota_qrz_link.h"
#include "radio_spots_service.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "adif_service.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "logbook_service.h"
#include "network_gate.h"
#include "nvs.h"
#include "sd_storage.h"
#include "wsjtx_service.h"

#define QRZ_NAMESPACE "qrz_logbook"
#define QRZ_ENDPOINT "https://logbook.qrz.com/api"
#define QRZ_PAGE_SIZE 250U
#define QRZ_RESPONSE_LIMIT (768U * 1024U)
#define QRZ_REFRESH_SECONDS (5U * 60U)
#define QRZ_RETRY_SECONDS 60U

static const char *TAG = "qrz_service";
static SemaphoreHandle_t lock;
static TaskHandle_t task_handle;
static qrz_sync_state_t state;
static char saved_api_key[72];
static uint64_t saved_cursor;
static bool running;
static bool completed_full_sync_empty;

static void normalize_api_key(const char *source, char *destination, size_t size)
{
    size_t used = 0;
    for (size_t i = 0; source && source[i] && used + 1 < size; ++i) {
        unsigned char value = (unsigned char)source[i];
        if (isspace(value) || value == '-') continue;
        destination[used++] = (char)toupper(value);
    }
    destination[used] = 0;
}

typedef struct {
    char *data;
    size_t length;
    bool overflow;
} response_buffer_t;

static void publish(qrz_sync_status_t status, esp_err_t error, const char *message)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    state.status = status;
    state.last_error = error;
    state.revision++;
    strlcpy(state.message, message ? message : "", sizeof(state.message));
    xSemaphoreGive(lock);
}

static esp_err_t response_event(esp_http_client_event_t *event)
{
    response_buffer_t *buffer = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = QRZ_RESPONSE_LIMIT - buffer->length;
        if ((size_t)event->data_len > available) {
            buffer->overflow = true;
            return ESP_FAIL;
        }
        memcpy(buffer->data + buffer->length, event->data, event->data_len);
        buffer->length += event->data_len;
    }
    return ESP_OK;
}

static void form_encode(const char *source, char *destination, size_t size)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;
    for (const unsigned char *p = (const unsigned char *)source; *p && used + 1 < size; ++p) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            destination[used++] = (char)*p;
        } else if (used + 3 < size) {
            destination[used++] = '%';
            destination[used++] = hex[*p >> 4];
            destination[used++] = hex[*p & 15];
        } else break;
    }
    destination[used] = 0;
}

static int hex_value(char value)
{
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

static char *form_value_alloc(const char *response, const char *name)
{
    char prefix[40];
    const char *cursor = NULL;
    const char *source = NULL;
    size_t prefix_length = 0;
    // Most QRZ fields use NAME=value. Large FETCH responses have also been
    // observed as NAME%3Dvalue, with the field separator itself URL encoded.
    // Try both encodings before decoding the value.
    for (unsigned pass = 0; pass < 2 && !cursor; ++pass) {
        snprintf(prefix, sizeof(prefix), pass ? "%s%%3D" : "%s=", name);
        prefix_length = strlen(prefix);
        const char *candidate = response;
        while (candidate && *candidate) {
            candidate = strcasestr(candidate, prefix);
            if (!candidate) break;
            // QRZ normally separates response fields with '&', but some FETCH
            // responses put large values on their own line. Accept both forms
            // while retaining a boundary check against ADIF text.
            if (candidate == response || candidate[-1] == '&' || candidate[-1] == ';' ||
                candidate[-1] == '\r' || candidate[-1] == '\n') {
                cursor = candidate;
                break;
            }
            candidate += prefix_length;
        }
    }
    if (cursor && *cursor) source = cursor + prefix_length;
    // QRZ's production FETCH endpoint sometimes emits the large ADIF field
    // with a nonstandard encoded separator. The response still has an ADIF
    // field at a top-level boundary and URL-encoded records beginning with
    // "%3C" (<). Recover that payload without depending on the separator.
    if (!source && !strcasecmp(name, "ADIF")) {
        const char *marker = strcasestr(response, "ADIF");
        if (marker && (marker == response || marker[-1] == '&' || marker[-1] == ';' ||
                       marker[-1] == '\r' || marker[-1] == '\n')) {
            const char *record = strcasestr(marker + 4, "%3C");
            if (!record) record = strchr(marker + 4, '<');
            if (record && (size_t)(record - marker) < 96U) source = record;
        }
    }
    if (!source || !*source) return NULL;
    bool html_adif = !strcasecmp(name, "ADIF") &&
                     (!strncasecmp(source, "&lt;", 4) || !strncasecmp(source, "&#60;", 5));
    // An HTML-escaped ADIF payload begins with '&lt;'. It is the final FETCH
    // field, so that ampersand belongs to the value rather than separating a
    // subsequent response parameter.
    const char *end = html_adif ? NULL : strchr(source, '&');
    size_t encoded = end ? (size_t)(end - source) : strlen(source);
    char *decoded = heap_caps_malloc(encoded + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!decoded) return NULL;
    size_t out = 0;
    for (size_t i = 0; i < encoded; ++i) {
        if (html_adif && !strncasecmp(source + i, "&lt;", 4)) {
            decoded[out++] = '<'; i += 3;
        } else if (html_adif && !strncasecmp(source + i, "&gt;", 4)) {
            decoded[out++] = '>'; i += 3;
        } else if (html_adif && !strncasecmp(source + i, "&#60;", 5)) {
            decoded[out++] = '<'; i += 4;
        } else if (html_adif && !strncasecmp(source + i, "&#62;", 5)) {
            decoded[out++] = '>'; i += 4;
        } else if (html_adif && !strncasecmp(source + i, "&amp;", 5)) {
            decoded[out++] = '&'; i += 4;
        } else if (source[i] == '+') decoded[out++] = ' ';
        else if (source[i] == '%' && i + 2 < encoded) {
            int high = hex_value(source[i + 1]), low = hex_value(source[i + 2]);
            if (high >= 0 && low >= 0) {
                decoded[out++] = (char)((high << 4) | low);
                i += 2;
            } else decoded[out++] = source[i];
        } else decoded[out++] = source[i];
    }
    decoded[out] = 0;
    return decoded;
}

static bool form_value_text(const char *response, const char *name,
                            char *output, size_t output_size)
{
    char *value = form_value_alloc(response, name);
    if (!value) { if (output_size) output[0] = 0; return false; }
    strlcpy(output, value, output_size);
    free(value);
    return true;
}

static void trim_response_text(char *text)
{
    if (!text || !text[0]) return;
    char *start = text;
    while (*start && isspace((unsigned char)*start)) start++;
    if (start != text) memmove(text, start, strlen(start) + 1U);
    size_t length = strlen(text);
    while (length && isspace((unsigned char)text[length - 1U])) text[--length] = 0;
}

static void safe_qrz_reason(const char *reason, const char *api_key,
                            char *output, size_t output_size)
{
    if (!output_size) return;
    output[0] = 0;
    if (!reason || !reason[0]) return;
    if (strcasestr(reason, "invalid api key") ||
        (api_key && api_key[0] && strcasestr(reason, api_key))) {
        strlcpy(output, "QRZ REJECTED THIS LOGBOOK API KEY", output_size);
        return;
    }
    strlcpy(output, reason, output_size);
    trim_response_text(output);
}

static esp_err_t post_fetch(const char *api_key, uint64_t after_log_id,
                            char **response, size_t *response_length)
{
    *response = NULL;
    *response_length = 0;
    char encoded_key[220], option[96], encoded_option[280], body[560];
    form_encode(api_key, encoded_key, sizeof(encoded_key));
    // QRZ's documented paging form. ADIF and ALL are the defaults. Some QRZ
    // servers reject TYPE/STATUS when combined with this paging request, so
    // leave those defaults implicit.
    snprintf(option, sizeof(option), "MAX:%u,AFTERLOGID:%llu",
             QRZ_PAGE_SIZE, (unsigned long long)after_log_id);
    form_encode(option, encoded_option, sizeof(encoded_option));
    snprintf(body, sizeof(body), "KEY=%s&ACTION=FETCH&OPTION=%s", encoded_key, encoded_option);

    response_buffer_t buffer = {
        .data = heap_caps_malloc(QRZ_RESPONSE_LIMIT + 1,
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = QRZ_ENDPOINT,
        .event_handler = response_event,
        .user_data = &buffer,
        .timeout_ms = 25000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) { free(buffer.data); return ESP_ERR_NO_MEM; }
    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "Content-Type", "application/x-www-form-urlencoded");
    esp_http_client_set_header(client, "Accept", "application/x-www-form-urlencoded,text/plain");
    esp_http_client_set_header(client, "User-Agent", "LandSeaAirSpace-MissionControl/2.2 (KF8EFV)");
    esp_http_client_set_post_field(client, body, (int)strlen(body));
    esp_err_t result = esp_http_client_perform(client);
    int status_code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (result == ESP_OK && status_code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = 0;
        *response = buffer.data;
        *response_length = buffer.length;
    } else free(buffer.data);
    return result;
}

static esp_err_t post_status(const char *api_key, char **response, size_t *response_length)
{
    *response = NULL;
    *response_length = 0;
    char encoded_key[220], body[300];
    form_encode(api_key, encoded_key, sizeof(encoded_key));
    snprintf(body, sizeof(body), "KEY=%s&ACTION=STATUS", encoded_key);

    response_buffer_t buffer = {
        .data = heap_caps_malloc(QRZ_RESPONSE_LIMIT + 1,
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
    };
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = QRZ_ENDPOINT,
        .event_handler = response_event,
        .user_data = &buffer,
        .timeout_ms = 25000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) { free(buffer.data); return ESP_ERR_NO_MEM; }
    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "Content-Type", "application/x-www-form-urlencoded");
    esp_http_client_set_header(client, "Accept", "application/x-www-form-urlencoded,text/plain");
    esp_http_client_set_header(client, "User-Agent", "LandSeaAirSpace-MissionControl/2.2 (KF8EFV)");
    esp_http_client_set_post_field(client, body, (int)strlen(body));
    esp_err_t result = esp_http_client_perform(client);
    int status_code = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (result == ESP_OK && status_code != 200) result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = 0;
        *response = buffer.data;
        *response_length = buffer.length;
    } else free(buffer.data);
    return result;
}

static esp_err_t verify_full_sync_logbook(const char *api_key)
{
    if (!network_gate_acquire_named("QRZ STATUS", portMAX_DELAY)) return ESP_ERR_TIMEOUT;
    char *response = NULL;
    size_t response_length = 0;
    esp_err_t result = post_status(api_key, &response, &response_length);
    network_gate_release();
    if (result != ESP_OK) { free(response); return result; }

    char result_text[16] = {0}, raw_reason[128] = {0}, reason[96] = {0};
    form_value_text(response, "RESULT", result_text, sizeof(result_text));
    form_value_text(response, "REASON", raw_reason, sizeof(raw_reason));
    trim_response_text(result_text);
    safe_qrz_reason(raw_reason, api_key, reason, sizeof(reason));
    char *data = form_value_alloc(response, "DATA");
    ESP_LOGI(TAG, "QRZ STATUS result=%s bytes=%u data=%.*s",
             result_text[0] ? result_text : "(none)", (unsigned)response_length,
             240, data && data[0] ? data : "(none)");
    free(data);
    free(response);
    if (!strcasecmp(result_text, "OK")) return ESP_OK;

    xSemaphoreTake(lock, portMAX_DELAY);
    strlcpy(state.message, reason[0] ? reason : "QRZ REJECTED THIS LOGBOOK API KEY",
            sizeof(state.message));
    xSemaphoreGive(lock);
    return ESP_ERR_INVALID_STATE;
}

static uint32_t adif_record_count(const char *adif)
{
    uint32_t count = 0;
    const char *cursor = adif;
    while ((cursor = strcasestr(cursor, "<EOR>"))) { count++; cursor += 5; }
    return count;
}

static uint64_t adif_highest_log_id(const char *adif, uint64_t previous)
{
    const char *cursor = adif;
    while ((cursor = strcasestr(cursor, "<APP_QRZLOG_LOGID:"))) {
        const char *colon = strchr(cursor, ':');
        const char *close = colon ? strchr(colon, '>') : NULL;
        if (!close) break;
        unsigned long length = strtoul(colon + 1, NULL, 10);
        if (length && length < 24) {
            char value[24];
            size_t available = strlen(close + 1);
            size_t copy = length < available ? length : available;
            memcpy(value, close + 1, copy); value[copy] = 0;
            uint64_t log_id = strtoull(value, NULL, 10);
            if (log_id > previous) previous = log_id;
        }
        cursor = close + 1;
    }
    return previous;
}

static uint64_t logids_highest_log_id(const char *logids, uint64_t previous)
{
    const char *cursor = logids;
    while (cursor && *cursor) {
        while (*cursor && !isdigit((unsigned char)*cursor)) cursor++;
        if (!*cursor) break;
        char *end = NULL;
        uint64_t log_id = strtoull(cursor, &end, 10);
        if (end == cursor) break;
        if (log_id > previous) previous = log_id;
        cursor = end;
    }
    return previous;
}

static esp_err_t append_sync_page(const char *adif, size_t length, bool first)
{
    const char *root;
    esp_err_t result = sd_storage_acquire(UINT32_MAX, &root);
    if (result != ESP_OK) return result;
    char path[224];
    snprintf(path, sizeof(path), "%s/logbook/import/qrz_sync.adi.tmp", root);
    FILE *file = fopen(path, first ? "wb" : "ab");
    if (!file) { sd_storage_release(); return ESP_FAIL; }
    bool okay = fwrite(adif, 1, length, file) == length &&
                fputc('\n', file) != EOF && fflush(file) == 0;
    fclose(file); sd_storage_release();
    return okay ? ESP_OK : ESP_FAIL;
}

static void discard_sync_file(void)
{
    const char *root;
    if (sd_storage_acquire(UINT32_MAX, &root) != ESP_OK) return;
    char path[224]; snprintf(path, sizeof(path), "%s/logbook/import/qrz_sync.adi.tmp", root);
    unlink(path); sd_storage_release();
}

static esp_err_t finalize_sync_file(const char *station,bool full)
{
    const char *root;
    esp_err_t result = sd_storage_acquire(UINT32_MAX, &root);
    if (result != ESP_OK) return result;
    char temporary[224], ready[224];
    snprintf(temporary, sizeof(temporary), "%s/logbook/import/qrz_sync.adi.tmp", root);
    snprintf(ready, sizeof(ready), "%s/logbook/import/qrz_sync.adi", root);
    unlink(ready);
    result = rename(temporary, ready) == 0 ? ESP_OK : ESP_FAIL;
    if(result==ESP_OK && station && station[0])result=pota_qrz_link_prepare_locked(root,station,full);
    sd_storage_release();
    return result;
}

static esp_err_t save_cursor(uint64_t cursor, time_t sync_time)
{
    nvs_handle_t handle;
    esp_err_t result = nvs_open(QRZ_NAMESPACE, NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    result = nvs_set_u64(handle, "cursor", cursor);
    if (result == ESP_OK) result = nvs_set_u64(handle, "last_sync", (uint64_t)sync_time);
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    if (result == ESP_OK) saved_cursor = cursor;
    return result;
}

static esp_err_t perform_sync(void)
{
    char api_key[sizeof(saved_api_key)];
    uint64_t starting_cursor;
    xSemaphoreTake(lock, portMAX_DELAY);
    strlcpy(api_key, saved_api_key, sizeof(api_key));
    starting_cursor = saved_cursor;
    state.pages = state.fetched = state.imported = state.duplicates = state.rejected = 0;
    state.message[0] = 0;
    xSemaphoreGive(lock);
    if (!api_key[0]) return ESP_ERR_INVALID_STATE;
    esp_err_t pending=pota_qrz_link_retry_pending();
    if(pending!=ESP_OK)return pending;

    char pota_station[20]={0};
    bool pota_configured=radio_spots_service_get_station_callsign(pota_station,sizeof(pota_station));
    bool pota_backfill=pota_configured && pota_qrz_link_needs_backfill(pota_station);
    if(pota_backfill){starting_cursor=0;ESP_LOGI(TAG,"Backfilling structured POTA references through existing QRZ paging");}
    completed_full_sync_empty = false;
    if (!starting_cursor) {
        publish(QRZ_SYNC_CONNECTING, ESP_OK, "VERIFYING SELECTED QRZ LOGBOOK");
        esp_err_t verify_result = verify_full_sync_logbook(api_key);
        if (verify_result != ESP_OK) return verify_result;
    }

    discard_sync_file();
    uint64_t highest = starting_cursor;
    uint64_t request_after = starting_cursor ? starting_cursor + 1U : 0U;
    uint32_t total_records = 0;
    bool first_page = true;
    for (uint32_t page = 0; page < 1000U; ++page) {
        char message[96];
        snprintf(message, sizeof(message), "QRZ PAGE %lu  /  %lu QSOS RECEIVED",
                 (unsigned long)(page + 1U), (unsigned long)total_records);
        publish(QRZ_SYNC_FETCHING, ESP_OK, message);
        if (!network_gate_acquire_named("QRZ LOGBOOK", portMAX_DELAY)) return ESP_ERR_TIMEOUT;
        char *response = NULL; size_t response_length = 0;
        esp_err_t result = post_fetch(api_key, request_after, &response, &response_length);
        network_gate_release();
        if (result != ESP_OK) { free(response); discard_sync_file(); return result; }

        char status_text[16] = {0}, result_text[16] = {0}, count_text[20] = {0};
        char raw_reason[128] = {0}, reason[96] = {0};
        form_value_text(response, "STATUS", status_text, sizeof(status_text));
        form_value_text(response, "RESULT", result_text, sizeof(result_text));
        form_value_text(response, "COUNT", count_text, sizeof(count_text));
        form_value_text(response, "REASON", raw_reason, sizeof(raw_reason));
        trim_response_text(status_text);
        trim_response_text(result_text);
        safe_qrz_reason(raw_reason, api_key, reason, sizeof(reason));
        ESP_LOGI(TAG, "QRZ FETCH after=%llu result=%s count=%s bytes=%u",
                 (unsigned long long)request_after,
                 result_text[0] ? result_text : "(none)",
                 count_text[0] ? count_text : "(none)", (unsigned)response_length);
        if (!strcasecmp(status_text, "AUTH") || !strcasecmp(result_text, "AUTH")) {
            xSemaphoreTake(lock, portMAX_DELAY);
            strlcpy(state.message, reason[0] ? reason : "QRZ REJECTED THIS LOGBOOK API KEY",
                    sizeof(state.message));
            xSemaphoreGive(lock);
            ESP_LOGW(TAG, "QRZ authorization rejected saved key (%u normalized characters); status=%s result=%s",
                     (unsigned)strlen(api_key), status_text[0] ? status_text : "(none)",
                     result_text[0] ? result_text : "(none)");
            free(response); discard_sync_file(); return ESP_ERR_INVALID_STATE;
        }
        if (strcasecmp(result_text, "OK")) {
            // QRZ returns RESULT=FAIL with an empty REASON when a valid FETCH
            // has no matching/newer QSOs. That is a current logbook, not an
            // authentication or transport failure.
            bool empty = (!strcasecmp(result_text, "FAIL") && !reason[0]) ||
                         strcasestr(reason, "no record") || strcasestr(reason, "not found") ||
                         strcasestr(reason, "no qso");
            if (empty) { free(response); break; }
            xSemaphoreTake(lock, portMAX_DELAY);
            strlcpy(state.message, reason[0] ? reason : "QRZ FETCH REJECTED", sizeof(state.message));
            xSemaphoreGive(lock);
            ESP_LOGW(TAG, "QRZ fetch rejected; status=%s result=%s reason=%s",
                     status_text[0] ? status_text : "(none)",
                     result_text[0] ? result_text : "(none)",
                     reason[0] ? reason : "(none)");
            free(response); discard_sync_file(); return ESP_ERR_INVALID_RESPONSE;
        }
        char *adif = form_value_alloc(response, "ADIF");
        char *logids = form_value_alloc(response, "LOGIDS");
        if (!adif || !adif[0]) {
            const char *adif_marker = strcasestr(response, "ADIF");
            const char *record_marker = strcasestr(response, "<CALL:");
            ESP_LOGW(TAG,
                     "QRZ response structure: ADIF marker=%ld CALL marker=%ld first=%02x %02x %02x %02x",
                     adif_marker ? (long)(adif_marker - response) : -1L,
                     record_marker ? (long)(record_marker - response) : -1L,
                     response_length > 0 ? (unsigned char)response[0] : 0,
                     response_length > 1 ? (unsigned char)response[1] : 0,
                     response_length > 2 ? (unsigned char)response[2] : 0,
                     response_length > 3 ? (unsigned char)response[3] : 0);
        }
        free(response);
        if (!adif || !adif[0]) {
            ESP_LOGW(TAG, "QRZ returned COUNT=%s but no ADIF payload", count_text);
            free(adif); free(logids);
            if (strtoul(count_text, NULL, 10) > 0) {
                discard_sync_file(); return ESP_ERR_INVALID_RESPONSE;
            }
            break;
        }
        uint32_t page_records = adif_record_count(adif);
        uint64_t page_highest = adif_highest_log_id(adif, highest);
        if (page_highest <= highest)
            page_highest = logids_highest_log_id(logids, highest);
        ESP_LOGI(TAG, "QRZ page decoded: adif_bytes=%u records=%lu highest_logid=%llu",
                 (unsigned)strlen(adif), (unsigned long)page_records,
                 (unsigned long long)page_highest);
        free(logids);
        if (!page_records || page_highest <= highest) {
            free(adif); discard_sync_file(); return ESP_ERR_INVALID_RESPONSE;
        }
        result = append_sync_page(adif, strlen(adif), first_page);
        free(adif);
        if (result != ESP_OK) { discard_sync_file(); return result; }
        first_page = false;
        highest = page_highest;
        request_after = highest + 1U;
        total_records += page_records;
        xSemaphoreTake(lock, portMAX_DELAY);
        state.pages = page + 1U; state.fetched = total_records; state.last_log_id = highest;
        xSemaphoreGive(lock);
        if (page_records < QRZ_PAGE_SIZE) break;
    }

    adif_import_result_t report = {0};
    if (total_records) {
        esp_err_t result = finalize_sync_file(pota_configured?pota_station:NULL,starting_cursor==0);
        if (result != ESP_OK) { discard_sync_file(); return result; }
        publish(QRZ_SYNC_IMPORTING, ESP_OK, "MERGING QRZ CONTACTS INTO SD LOGBOOK");
        result = adif_service_import_file("qrz_sync.adi", &report);
        if (result != ESP_OK) return result;
        result = logbook_service_refresh_stats();
        if (result != ESP_OK) return result;
    }
    if(pota_configured){esp_err_t linked=pota_qrz_link_sync(pota_station,starting_cursor==0,total_records!=0);if(linked!=ESP_OK)ESP_LOGW(TAG,"POTA sidecar deferred (%s); QRZ logbook import preserved",esp_err_to_name(linked));}
    time_t now = time(NULL);
    esp_err_t result = save_cursor(highest, now);
    if (result != ESP_OK) return result;
    xSemaphoreTake(lock, portMAX_DELAY);
    state.fetched = total_records; state.imported = report.imported;
    state.duplicates = report.duplicates; state.rejected = report.rejected;
    state.last_log_id = highest; state.last_sync_utc = now;
    state.next_sync_utc = now + QRZ_REFRESH_SECONDS;
    xSemaphoreGive(lock);
    completed_full_sync_empty = starting_cursor == 0 && total_records == 0;
    ESP_LOGI(TAG, "QRZ sync complete: fetched=%lu imported=%lu duplicates=%lu rejected=%lu cursor=%llu",
             (unsigned long)total_records, (unsigned long)report.imported,
             (unsigned long)report.duplicates, (unsigned long)report.rejected,
             (unsigned long long)highest);
    return ESP_OK;
}

static void sync_task(void *argument)
{
    (void)argument;
    while (true) {
        xSemaphoreTake(lock, portMAX_DELAY);
        bool configured = saved_api_key[0];
        xSemaphoreGive(lock);
        if (!configured) {
            publish(QRZ_SYNC_DISABLED, ESP_OK, "QRZ LOGBOOK API KEY REQUIRED");
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        publish(QRZ_SYNC_CONNECTING, ESP_OK, "CONNECTING TO QRZ LOGBOOK");
        esp_err_t result = perform_sync();
        if (result == ESP_OK) publish(QRZ_SYNC_CURRENT, ESP_OK,
                                     completed_full_sync_empty ?
                                     "QRZ CONNECTED  /  SELECTED LOGBOOK RETURNED NO CONTACTS" :
                                     "QRZ LOGBOOK LIVE");
        else if (result == ESP_ERR_INVALID_STATE)
            publish(QRZ_SYNC_AUTH_REQUIRED, result,
                    state.message[0] ? state.message : "QRZ API KEY NOT AUTHORIZED");
        else {
            ESP_LOGW(TAG, "QRZ sync failed: %s", esp_err_to_name(result));
            publish(QRZ_SYNC_ERROR, result,
                    state.message[0] ? state.message : "QRZ SYNC TEMPORARILY UNAVAILABLE");
        }
        if (result == ESP_ERR_INVALID_STATE) {
            // An authorization failure cannot heal on its own. Wait for the user to
            // save or explicitly verify a key instead of competing for the network.
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        } else {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS((result == ESP_OK ? QRZ_REFRESH_SECONDS :
                                                    QRZ_RETRY_SECONDS) * 1000U));
        }
        ESP_LOGI(TAG, "QRZ sync task stack reserve: %u bytes",
                 (unsigned)uxTaskGetStackHighWaterMark(NULL));
    }
}

esp_err_t qrz_service_init(void)
{
    esp_err_t link_init=pota_qrz_link_init();if(link_init!=ESP_OK)return link_init;
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    state.status = QRZ_SYNC_IDLE;
    strlcpy(state.message, "QRZ LOGBOOK STANDBY", sizeof(state.message));
    nvs_handle_t handle;
    if (nvs_open(QRZ_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
        size_t size = sizeof(saved_api_key);
        if (nvs_get_str(handle, "api_key", saved_api_key, &size) != ESP_OK) saved_api_key[0] = 0;
        if (saved_api_key[0]) {
            char normalized[sizeof(saved_api_key)];
            normalize_api_key(saved_api_key, normalized, sizeof(normalized));
            strlcpy(saved_api_key, normalized, sizeof(saved_api_key));
            memset(normalized, 0, sizeof(normalized));
        }
        nvs_get_u64(handle, "cursor", &saved_cursor);
        uint64_t last_sync = 0; nvs_get_u64(handle, "last_sync", &last_sync);
        state.last_sync_utc = (time_t)last_sync;
        state.last_log_id = saved_cursor;
        nvs_close(handle);
    }
    return ESP_OK;
}

bool qrz_service_get_config(qrz_service_config_t *config)
{
    if (!config) return false;
    memset(config, 0, sizeof(*config));
    char provider[12] = {0}, password[64] = {0};
    bool ready = wsjtx_service_get_callbook(provider, sizeof(provider),
                                             config->username, sizeof(config->username),
                                             password, sizeof(password));
    config->callbook_configured = ready && !strcasecmp(provider, "QRZ");
    if (!config->callbook_configured) config->username[0] = 0;
    memset(password, 0, sizeof(password));
    if (lock && xSemaphoreTake(lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        config->api_key_saved = saved_api_key[0];
        config->api_key_length = (uint8_t)strlen(saved_api_key);
        xSemaphoreGive(lock);
    }
    config->configured = config->api_key_saved;
    return config->configured || config->callbook_configured;
}

bool qrz_service_copy_state(qrz_sync_state_t *output)
{
    if (!output || !lock || xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *output = state; output->api_key_saved=saved_api_key[0]!=0; xSemaphoreGive(lock); return true;
}

esp_err_t qrz_service_set_api_key(const char *api_key)
{
    if (!lock || !api_key) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    bool busy = state.status == QRZ_SYNC_CONNECTING || state.status == QRZ_SYNC_FETCHING ||
                state.status == QRZ_SYNC_IMPORTING;
    xSemaphoreGive(lock);
    if (busy) return ESP_ERR_INVALID_STATE;
    char normalized[sizeof(saved_api_key)];
    normalize_api_key(api_key, normalized, sizeof(normalized));
    if (!normalized[0]) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t result = nvs_open(QRZ_NAMESPACE, NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    result = nvs_set_str(handle, "api_key", normalized);
    if (result == ESP_OK) result = nvs_set_u64(handle, "cursor", 0);
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    if (result == ESP_OK) {
        xSemaphoreTake(lock, portMAX_DELAY);
        strlcpy(saved_api_key, normalized, sizeof(saved_api_key));
        saved_cursor = 0; state.last_log_id = 0; state.last_sync_utc = 0; state.next_sync_utc = 0;
        state.revision++;
        xSemaphoreGive(lock);
        ESP_LOGI(TAG, "QRZ logbook API key stored locally (%u normalized characters)",
                 (unsigned)strlen(saved_api_key));
        if (task_handle) xTaskNotifyGive(task_handle);
    } else ESP_LOGW(TAG, "Unable to store QRZ logbook API key: %s", esp_err_to_name(result));
    memset(normalized, 0, sizeof(normalized));
    return result;
}

esp_err_t qrz_service_start(void)
{
    esp_err_t result=qrz_service_init();if(result!=ESP_OK)return result;
    xSemaphoreTake(lock,portMAX_DELAY);
    if(running){xSemaphoreGive(lock);return ESP_OK;}
    if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<64U*1024U){xSemaphoreGive(lock);return ESP_ERR_NO_MEM;}
    running=true;task_handle=NULL;xSemaphoreGive(lock);
    /* NVS cursor commits require an internal task stack. Claim creation once
     * across foreground and background starters. */
    TaskHandle_t created=NULL;
    BaseType_t started=xTaskCreateWithCaps(sync_task,"qrz_sync",12288,NULL,2,&created,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    xSemaphoreTake(lock,portMAX_DELAY);if(started==pdPASS)task_handle=created;else running=false;xSemaphoreGive(lock);
    return started==pdPASS?ESP_OK:ESP_ERR_NO_MEM;
}

esp_err_t qrz_service_request_sync(void)
{
    if (!lock) {
        esp_err_t init_result = qrz_service_init();
        if (init_result != ESP_OK) return init_result;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    bool configured = saved_api_key[0];
    bool already_running = running;
    xSemaphoreGive(lock);
    if (!configured) return ESP_ERR_INVALID_STATE;
    esp_err_t result = qrz_service_start();
    if (result != ESP_OK) return result;
    if(already_running){xSemaphoreTake(lock,portMAX_DELAY);TaskHandle_t target=task_handle;xSemaphoreGive(lock);if(target)xTaskNotifyGive(target);}
    return ESP_OK;
}

esp_err_t qrz_service_request_full_sync(void)
{
    if (!lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(lock, portMAX_DELAY);
    bool configured = saved_api_key[0];
    bool busy = state.status == QRZ_SYNC_CONNECTING || state.status == QRZ_SYNC_FETCHING ||
                state.status == QRZ_SYNC_IMPORTING;
    xSemaphoreGive(lock);
    if (!configured) return ESP_ERR_INVALID_STATE;
    if (busy) return ESP_ERR_INVALID_STATE;
    nvs_handle_t handle;
    esp_err_t result = nvs_open(QRZ_NAMESPACE, NVS_READWRITE, &handle);
    if (result != ESP_OK) return result;
    result = nvs_set_u64(handle, "cursor", 0);
    if (result == ESP_OK) result = nvs_commit(handle);
    nvs_close(handle);
    if (result != ESP_OK) return result;
    xSemaphoreTake(lock, portMAX_DELAY);
    saved_cursor = 0; state.last_log_id = 0; state.revision++;
    xSemaphoreGive(lock);
    ESP_LOGI(TAG, "Full QRZ resync requested; paging cursor reset to zero");
    return qrz_service_request_sync();
}
