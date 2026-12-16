#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "feed_service.h"

#define RESPONSE_LIMIT 12288U
#define CACHE_NAMESPACE "sports_feed"
#define CACHE_KEY "snapshot_v1"

static const char *TAG = "feed_service";
static SemaphoreHandle_t lock;
static feed_service_result_t latest;
static char endpoint[256];
static char favorites_header[96] = "v1;NFL=00000000;NHL=00000000;MLB=00000000;NBA=00000000;MLS=00000000;NCAA=00000000";
static bool running;

typedef struct {
    char *data;
    size_t length;
    bool overflow;
} response_buffer_t;

static bool copy_text(const cJSON *object, const char *key,
                      char *destination, size_t capacity)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsString(value) && value->valuestring &&
           strlcpy(destination, value->valuestring, capacity) < capacity;
}

static bool read_number(const cJSON *object, const char *key, int *destination)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsNumber(value)) return false;
    *destination = value->valueint;
    return true;
}

esp_err_t feed_service_parse_json(const char *json, size_t length,
                                  sports_snapshot_t *snapshot)
{
    if (!json || !length || !snapshot) return ESP_ERR_INVALID_ARG;
    cJSON *root = cJSON_ParseWithLength(json, length);
    if (!root) return ESP_ERR_INVALID_RESPONSE;
    memset(snapshot, 0, sizeof(*snapshot));
    const cJSON *schema = cJSON_GetObjectItemCaseSensitive(root, "schema_version");
    const cJSON *fetched = cJSON_GetObjectItemCaseSensitive(root, "fetched_at_utc");
    const cJSON *games = cJSON_GetObjectItemCaseSensitive(root, "games");
    const cJSON *stories = cJSON_GetObjectItemCaseSensitive(root, "stories");
    esp_err_t result = ESP_ERR_INVALID_RESPONSE;
    if (!cJSON_IsNumber(schema) || schema->valueint != 1 ||
        !cJSON_IsNumber(fetched) || !cJSON_IsArray(games) || !cJSON_IsArray(stories) ||
        cJSON_GetArraySize(games) > SPORTS_DATA_MAX_GAMES ||
        cJSON_GetArraySize(stories) > SPORTS_DATA_MAX_STORIES) goto done;
    snapshot->schema_version = 1;
    snapshot->fetched_at_utc = (int64_t)fetched->valuedouble;
    const cJSON *item;
    cJSON_ArrayForEach(item, games) {
        sports_game_t *game = &snapshot->games[snapshot->game_count];
        int status, favorite, away_score, home_score;
        const cJSON *starts = cJSON_GetObjectItemCaseSensitive(item, "starts_at_utc");
        if (!copy_text(item, "id", game->id, sizeof(game->id)) ||
            !copy_text(item, "league", game->league, sizeof(game->league)) ||
            !copy_text(item, "away_team", game->away_team, sizeof(game->away_team)) ||
            !copy_text(item, "home_team", game->home_team, sizeof(game->home_team)) ||
            !copy_text(item, "clock", game->clock, sizeof(game->clock)) ||
            !copy_text(item, "detail", game->detail, sizeof(game->detail)) ||
            !read_number(item, "away_score", &away_score) ||
            !read_number(item, "home_score", &home_score) ||
            !read_number(item, "status", &status) ||
            !read_number(item, "involves_favorite", &favorite) ||
            !cJSON_IsNumber(starts)) goto done;
        game->away_score = away_score;
        game->home_score = home_score;
        game->status = status;
        game->involves_favorite = favorite != 0;
        game->starts_at_utc = (int64_t)starts->valuedouble;
        snapshot->game_count++;
    }
    cJSON_ArrayForEach(item, stories) {
        sports_story_t *story = &snapshot->stories[snapshot->story_count];
        const cJSON *published = cJSON_GetObjectItemCaseSensitive(item, "published_at_utc");
        if (!copy_text(item, "id", story->id, sizeof(story->id)) ||
            !copy_text(item, "team", story->team, sizeof(story->team)) ||
            !copy_text(item, "headline", story->headline, sizeof(story->headline)) ||
            !cJSON_IsNumber(published)) goto done;
        story->published_at_utc = (int64_t)published->valuedouble;
        snapshot->story_count++;
    }
    result = sports_data_validate(snapshot) ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
done:
    cJSON_Delete(root);
    return result;
}

static esp_err_t http_event(esp_http_client_event_t *event)
{
    response_buffer_t *buffer = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = RESPONSE_LIMIT - buffer->length;
        if ((size_t)event->data_len > available) {
            buffer->overflow = true;
            return ESP_FAIL;
        }
        memcpy(buffer->data + buffer->length, event->data, event->data_len);
        buffer->length += event->data_len;
    }
    return ESP_OK;
}

static void publish(feed_service_status_t status, esp_err_t error,
                    const sports_snapshot_t *snapshot)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    latest.status = status;
    latest.last_error = error;
    if (snapshot) latest.snapshot = *snapshot;
    xSemaphoreGive(lock);
}

static void cache_save(const sports_snapshot_t *snapshot)
{
    nvs_handle_t handle;
    if (nvs_open(CACHE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return;
    if (nvs_set_blob(handle, CACHE_KEY, snapshot, sizeof(*snapshot)) == ESP_OK)
        nvs_commit(handle);
    nvs_close(handle);
}

static bool cache_load(sports_snapshot_t *snapshot)
{
    nvs_handle_t handle;
    if (nvs_open(CACHE_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return false;
    size_t size = sizeof(*snapshot);
    esp_err_t result = nvs_get_blob(handle, CACHE_KEY, snapshot, &size);
    nvs_close(handle);
    return result == ESP_OK && size == sizeof(*snapshot) && sports_data_validate(snapshot);
}

static esp_err_t fetch_once(sports_snapshot_t *snapshot)
{
    char request_favorites[sizeof(favorites_header)];
    xSemaphoreTake(lock, portMAX_DELAY);
    strlcpy(request_favorites, favorites_header, sizeof(request_favorites));
    xSemaphoreGive(lock);
    response_buffer_t buffer = {.data = malloc(RESPONSE_LIMIT + 1)};
    if (!buffer.data) return ESP_ERR_NO_MEM;
    esp_http_client_config_t config = {
        .url = endpoint,
        .event_handler = http_event,
        .user_data = &buffer,
        .timeout_ms = 10000,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client) esp_http_client_set_header(client, "X-SportsTracker-Favorites",
                                           request_favorites);
    esp_err_t result = client ? esp_http_client_perform(client) : ESP_ERR_NO_MEM;
    if (result == ESP_OK && esp_http_client_get_status_code(client) != 200)
        result = ESP_ERR_HTTP_BASE;
    if (result == ESP_OK && buffer.overflow) result = ESP_ERR_INVALID_SIZE;
    if (result == ESP_OK) {
        buffer.data[buffer.length] = '\0';
        result = feed_service_parse_json(buffer.data, buffer.length, snapshot);
    }
    if (client) esp_http_client_cleanup(client);
    free(buffer.data);
    return result;
}

static void feed_task(void *argument)
{
    (void)argument;
    unsigned failures = 0;
    while (true) {
        publish(FEED_SERVICE_LOADING, ESP_OK, NULL);
        sports_snapshot_t snapshot;
        esp_err_t result = fetch_once(&snapshot);
        if (result == ESP_OK) {
            failures = 0;
            cache_save(&snapshot);
            publish(FEED_SERVICE_CURRENT, ESP_OK, &snapshot);
            vTaskDelay(pdMS_TO_TICKS(30000));
        } else {
            failures++;
            ESP_LOGW(TAG, "Feed request failed: %s", esp_err_to_name(result));
            sports_snapshot_t cached;
            if (cache_load(&cached)) publish(FEED_SERVICE_CACHED, result, &cached);
            else publish(FEED_SERVICE_ERROR, result, NULL);
            unsigned delay_seconds = failures < 6 ? (1U << failures) : 60U;
            vTaskDelay(pdMS_TO_TICKS(delay_seconds * 1000U));
        }
    }
}

esp_err_t feed_service_init(void)
{
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    memset(&latest, 0, sizeof(latest));
    latest.status = FEED_SERVICE_DISABLED;
    sports_snapshot_t cached;
    if (cache_load(&cached)) publish(FEED_SERVICE_CACHED, ESP_OK, &cached);
    return ESP_OK;
}

esp_err_t feed_service_start(const char *url)
{
    if (!lock || !url || !url[0] || running) return ESP_ERR_INVALID_STATE;
#if !CONFIG_SPORTS_FEED_ALLOW_HTTP
    if (strncmp(url, "https://", 8) != 0) return ESP_ERR_INVALID_ARG;
#else
    if (strncmp(url, "https://", 8) != 0 && strncmp(url, "http://", 7) != 0)
        return ESP_ERR_INVALID_ARG;
#endif
    if (strlcpy(endpoint, url, sizeof(endpoint)) >= sizeof(endpoint))
        return ESP_ERR_INVALID_SIZE;
    if (xTaskCreate(feed_task, "sports_feed", 10240, NULL, 4, NULL) != pdPASS)
        return ESP_ERR_NO_MEM;
    running = true;
    return ESP_OK;
}

esp_err_t feed_service_set_favorites(const uint32_t team_masks[6])
{
    if (!lock || !team_masks) return ESP_ERR_INVALID_ARG;
    char formatted[sizeof(favorites_header)];
    int written = snprintf(formatted, sizeof(formatted),
        "v1;NFL=%08lx;NHL=%08lx;MLB=%08lx;NBA=%08lx;MLS=%08lx;NCAA=%08lx",
        (unsigned long)team_masks[0], (unsigned long)team_masks[1],
        (unsigned long)team_masks[2], (unsigned long)team_masks[3],
        (unsigned long)team_masks[4], (unsigned long)team_masks[5]);
    if (written <= 0 || (size_t)written >= sizeof(formatted)) return ESP_ERR_INVALID_SIZE;
    xSemaphoreTake(lock, portMAX_DELAY);
    strlcpy(favorites_header, formatted, sizeof(favorites_header));
    xSemaphoreGive(lock);
    return ESP_OK;
}

bool feed_service_copy_latest(feed_service_result_t *result)
{
    if (!lock || !result) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest;
    xSemaphoreGive(lock);
    return true;
}
