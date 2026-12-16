#include <stdbool.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_crt_bundle.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "ota_service.h"

static const char *TAG = "ota_service";
static bool busy;
static char update_url[512];
static ota_service_callback_t status_callback;

bool ota_service_is_busy(void)
{
    return busy;
}

esp_err_t ota_service_confirm_running_image(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    esp_err_t result = esp_ota_get_state_partition(running, &state);
    if (result == ESP_ERR_NOT_FOUND || state != ESP_OTA_IMG_PENDING_VERIFY)
        return ESP_OK;
    ESP_LOGI(TAG, "Confirming OTA image after successful health checks");
    return esp_ota_mark_app_valid_cancel_rollback();
}

static void report(ota_service_status_t status, size_t bytes, esp_err_t error)
{
    if (status_callback) status_callback(status, bytes, error);
}

static void ota_task(void *argument)
{
    (void)argument;
    esp_http_client_config_t http = {
        .url = update_url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .keep_alive_enable = true,
    };
    esp_https_ota_config_t config = {
        .http_config = &http,
    };
    report(OTA_SERVICE_DOWNLOADING, 0, ESP_OK);
    esp_err_t result = esp_https_ota(&config);
    if (result == ESP_OK) {
        report(OTA_SERVICE_READY_TO_REBOOT, 0, ESP_OK);
        ESP_LOGI(TAG, "OTA image verified and staged; reboot required");
    } else {
        report(OTA_SERVICE_FAILED, 0, result);
        ESP_LOGE(TAG, "OTA failed: %s", esp_err_to_name(result));
    }
    busy = false;
    vTaskDelete(NULL);
}

esp_err_t ota_service_start(const char *https_url, ota_service_callback_t callback)
{
    if (!https_url || strncmp(https_url, "https://", 8) != 0)
        return ESP_ERR_INVALID_ARG;
    if (busy) return ESP_ERR_INVALID_STATE;
    if (strlcpy(update_url, https_url, sizeof(update_url)) >= sizeof(update_url))
        return ESP_ERR_INVALID_SIZE;
    status_callback = callback;
    busy = true;
    if (xTaskCreate(ota_task, "ota_update", 8192, NULL, 4, NULL) != pdPASS) {
        busy = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
