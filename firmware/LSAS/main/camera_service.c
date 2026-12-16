#include <stdlib.h>
#include <string.h>
#include "camera_service.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "network_gate.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define CAMERA_MAX_JPEG (256U * 1024U)

static const char *TAG = "camera_service";
static SemaphoreHandle_t lock;
static camera_result_t latest;
static uint8_t *frame;
static bool running;

typedef struct { uint8_t *data; size_t length; bool overflow; } frame_buffer_t;

static esp_err_t camera_http_event(esp_http_client_event_t *event)
{
    frame_buffer_t *buffer = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t available = CAMERA_MAX_JPEG - buffer->length;
        if ((size_t)event->data_len > available) {
            buffer->overflow = true;
            return ESP_FAIL;
        }
        memcpy(buffer->data + buffer->length, event->data, event->data_len);
        buffer->length += event->data_len;
    }
    return ESP_OK;
}

static void camera_task(void *argument)
{
    char *url = argument;
    uint8_t *incoming = malloc(CAMERA_MAX_JPEG);
    frame_buffer_t buffer = {.data = incoming};
    esp_err_t result = incoming ? ESP_OK : ESP_ERR_NO_MEM;
    esp_http_client_handle_t client = NULL;
    bool network_session = false;
    if (result == ESP_OK) {
        esp_http_client_config_t config = {
            .url = url, .event_handler = camera_http_event, .user_data = &buffer,
            .timeout_ms = 45000,
        };
        client = esp_http_client_init(&config);
        network_session = client && network_gate_acquire_named("CAMERA", portMAX_DELAY);
        result = network_session ? esp_http_client_perform(client) :
                 client ? ESP_ERR_TIMEOUT : ESP_ERR_NO_MEM;
        if (result == ESP_OK && esp_http_client_get_status_code(client) != 200)
            result = ESP_ERR_HTTP_BASE;
        if (result == ESP_OK && (buffer.overflow || buffer.length < 4))
            result = ESP_ERR_INVALID_SIZE;
    }
    if (client) esp_http_client_cleanup(client);
    if (network_session) network_gate_release();
    free(url);
    xSemaphoreTake(lock, portMAX_DELAY);
    if (result == ESP_OK) {
        free(frame);
        frame = incoming;
        latest.data = frame;
        latest.data_size = buffer.length;
        latest.status = CAMERA_READY;
        latest.error = ESP_OK;
        latest.version++;
        ESP_LOGI(TAG, "Detroit camera frame ready: %u bytes", (unsigned)buffer.length);
    } else {
        free(incoming);
        latest.status = CAMERA_ERROR;
        latest.error = result;
        ESP_LOGW(TAG, "Camera frame failed: %s", esp_err_to_name(result));
    }
    running = false;
    xSemaphoreGive(lock);
    vTaskDelete(NULL);
}

esp_err_t camera_service_init(void)
{
    if (lock) return ESP_OK;
    lock = xSemaphoreCreateMutex();
    return lock ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t camera_service_request(const char *url)
{
    if (!lock || !url || !url[0]) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (running) { xSemaphoreGive(lock); return ESP_ERR_INVALID_STATE; }
    running = true;
    latest.status = CAMERA_LOADING;
    latest.error = ESP_OK;
    xSemaphoreGive(lock);
    char *copy = strdup(url);
    if (!copy || xTaskCreate(camera_task, "camera_frame", 6144, copy, 4, NULL) != pdPASS) {
        free(copy);
        xSemaphoreTake(lock, portMAX_DELAY);
        running = false; latest.status = CAMERA_ERROR; latest.error = ESP_ERR_NO_MEM;
        xSemaphoreGive(lock);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool camera_service_copy_latest(camera_result_t *result)
{
    if (!lock || !result) return false;
    if (xSemaphoreTake(lock, 0) != pdTRUE) return false;
    *result = latest;
    xSemaphoreGive(lock);
    return true;
}
