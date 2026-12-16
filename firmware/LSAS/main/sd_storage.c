#include <string.h>
#include <errno.h>
#include "sd_asset_io.h"
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "bsp/esp-bsp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sd_storage.h"

static const char *TAG = "sd_storage";
static bool mounted;
static uint32_t storage_generation;
uint32_t sd_storage_generation(void){return storage_generation;}
static SemaphoreHandle_t storage_lock;

/* SDMMC allocates DMA-capable internal buffers for every transaction.  Cache
 * I/O is optional, so defer it when the display/network reserve is critically
 * low instead of making touch or TLS fail. */
#define SD_INTERNAL_DMA_RESERVE (24U * 1024U)

esp_err_t sd_storage_init(void)
{
    if (storage_lock) return ESP_OK;
    storage_lock = xSemaphoreCreateMutex();
    return storage_lock ? ESP_OK : ESP_ERR_NO_MEM;
}

static bool take_storage(TickType_t timeout)
{
    return storage_lock && xSemaphoreTake(storage_lock, timeout) == pdTRUE;
}

static void give_storage(void)
{
    if (storage_lock) xSemaphoreGive(storage_lock);
}

static bool cache_io_has_dma_budget(void)
{
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) >=
           SD_INTERNAL_DMA_RESERVE;
}

static void ensure_directories(void)
{
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/vessels", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/cache", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/aircraft", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/pota", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/satellites", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/radio", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/logbook", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/logbook/import", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/logbook/export", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/logbook/backup", 0775);
    mkdir(BSP_SD_MOUNT_POINT "/missioncontrol/cache/qrz", 0775);
}

static bool valid_blob_name(const char *name)
{
    if (!name || !name[0] || name[0] == '/' || strstr(name, "..")) return false;
    /* A single optional directory keeps services separated without turning
     * this small cache API into an unrestricted filesystem interface. */
    const char *slash = strchr(name, '/');
    return !slash || (slash != name && slash[1] && !strchr(slash + 1, '/'));
}

static void blob_path(char *path, size_t size, const char *name)
{
    /* Preserve the original unqualified aircraft cache location. */
    if (strchr(name, '/'))
        snprintf(path, size, BSP_SD_MOUNT_POINT "/missioncontrol/%s", name);
    else
        snprintf(path, size, BSP_SD_MOUNT_POINT "/missioncontrol/aircraft/%s", name);
}

static esp_err_t mount_if_needed(void)
{
    if (mounted) return ESP_OK;
    esp_err_t result = bsp_sdcard_mount();
    if (result == ESP_OK || result == ESP_ERR_INVALID_STATE) {
        mounted = true;
        storage_generation++;
        ensure_directories();
        return ESP_OK;
    }
    ESP_LOGW(TAG, "SD mount failed: %s", esp_err_to_name(result));
    return result;
}

esp_err_t sd_storage_status(sd_storage_status_t *status)
{
    if (!status) return ESP_ERR_INVALID_ARG;
    memset(status, 0, sizeof(*status));
    /* This can be called by an LVGL diagnostics timer. Never let a cache write
     * make the display task wait visibly. */
    if (!take_storage(pdMS_TO_TICKS(20))) {
        status->error = ESP_ERR_TIMEOUT;
        return status->error;
    }
    status->error = mount_if_needed();
    if (status->error == ESP_OK) {
        status->error = esp_vfs_fat_info(BSP_SD_MOUNT_POINT,
                                         &status->capacity_bytes, &status->free_bytes);
        status->mounted = status->error == ESP_OK;
    }
    give_storage();
    return status->error;
}

esp_err_t sd_storage_format(void)
{
    if (!take_storage(portMAX_DELAY)) return ESP_ERR_INVALID_STATE;
    esp_err_t result = mount_if_needed();
    if (result != ESP_OK || !bsp_sdcard) {
        give_storage();
        return result == ESP_OK ? ESP_ERR_INVALID_STATE : result;
    }
    result = esp_vfs_fat_sdcard_format(BSP_SD_MOUNT_POINT, bsp_sdcard);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "SD format failed: %s", esp_err_to_name(result));
        give_storage();
        return result;
    }
    ensure_directories();
    storage_generation++;
    give_storage();
    ESP_LOGI(TAG, "SD formatted and MissionControl directories created");
    return ESP_OK;
}

esp_err_t sd_storage_read_blob(const char *name,void *data,size_t size){return sd_storage_read_blob_wait(name,data,size,UINT32_MAX);}
esp_err_t sd_storage_read_blob_wait(const char *name, void *data, size_t size,uint32_t timeout_ms)
{
    if (!valid_blob_name(name) || !data || !size) return ESP_ERR_INVALID_ARG;
    if (!cache_io_has_dma_budget()) return ESP_ERR_NO_MEM;
    if (!take_storage(timeout_ms==UINT32_MAX?portMAX_DELAY:pdMS_TO_TICKS(timeout_ms))) return ESP_ERR_INVALID_STATE;
    esp_err_t result = mount_if_needed();
    if (result != ESP_OK) { give_storage(); return result; }
    char path[160];
    blob_path(path, sizeof(path), name);
    FILE *file = fopen(path, "rb");
    if (!file) { int error=errno;give_storage(); return error==ENOENT?ESP_ERR_NOT_FOUND:ESP_FAIL; }
    size_t read = sd_asset_read(file,data,size);
    int extra = fgetc(file);
    bool io_failed=ferror(file)!=0;
    if(fclose(file))io_failed=true;
    give_storage();
    return !io_failed&&read == size && extra == EOF ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

esp_err_t sd_storage_blob_size(const char *name, size_t *size)
{
    if (!valid_blob_name(name) || !size) return ESP_ERR_INVALID_ARG;
    if (!cache_io_has_dma_budget()) return ESP_ERR_NO_MEM;
    if (!take_storage(portMAX_DELAY)) return ESP_ERR_INVALID_STATE;
    esp_err_t result = mount_if_needed();
    if (result != ESP_OK) { give_storage(); return result; }
    char path[160];
    blob_path(path, sizeof(path), name);
    struct stat info;
    if (stat(path, &info) != 0) { give_storage(); return ESP_ERR_NOT_FOUND; }
    if (info.st_size < 0) { give_storage(); return ESP_ERR_INVALID_SIZE; }
    *size = (size_t)info.st_size;
    give_storage();
    return ESP_OK;
}

esp_err_t sd_storage_write_blob(const char *name,const void *data,size_t size){return sd_storage_write_blob_wait(name,data,size,UINT32_MAX);}
esp_err_t sd_storage_write_blob_wait(const char *name, const void *data, size_t size,uint32_t timeout_ms)
{
    if (!valid_blob_name(name) || !data || !size) return ESP_ERR_INVALID_ARG;
    if (!cache_io_has_dma_budget()) return ESP_ERR_NO_MEM;
    if (!take_storage(timeout_ms==UINT32_MAX?portMAX_DELAY:pdMS_TO_TICKS(timeout_ms))) return ESP_ERR_INVALID_STATE;
    esp_err_t result = mount_if_needed();
    if (result != ESP_OK) { give_storage(); return result; }
    char path[160], temporary[168], backup[168];
    blob_path(path, sizeof(path), name);
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    snprintf(backup, sizeof(backup), "%s.bak", path);
    FILE *file = fopen(temporary, "wb");
    if (!file) { give_storage(); return ESP_FAIL; }
    bool complete = sd_asset_write(file,data,size) == size && fflush(file) == 0;
    fclose(file);
    if (!complete) { unlink(temporary); give_storage(); return ESP_FAIL; }
    /* FatFS does not reliably replace an existing destination with rename().
     * Keep a backup so recurring cache updates remain atomic and do not get
     * stuck forever on the first file written to the card. */
    unlink(backup);
    bool had_original = rename(path, backup) == 0;
    if (rename(temporary, path) != 0) {
        if (had_original) rename(backup, path);
        unlink(temporary);
        give_storage();
        return ESP_FAIL;
    }
    if (had_original) unlink(backup);
    give_storage();
    return ESP_OK;
}

esp_err_t sd_storage_acquire(uint32_t timeout_ms, const char **root)
{
    if (!root) return ESP_ERR_INVALID_ARG;
    TickType_t timeout = timeout_ms == UINT32_MAX ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    if (!take_storage(timeout)) return ESP_ERR_TIMEOUT;
    esp_err_t result = mount_if_needed();
    if (result != ESP_OK) { give_storage(); return result; }
    *root = BSP_SD_MOUNT_POINT "/missioncontrol";
    return ESP_OK;
}

void sd_storage_release(void)
{
    give_storage();
}
