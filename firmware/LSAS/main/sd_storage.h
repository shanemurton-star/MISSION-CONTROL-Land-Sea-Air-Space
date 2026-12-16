#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

typedef struct {
    bool mounted;
    uint64_t capacity_bytes;
    uint64_t free_bytes;
    esp_err_t error;
} sd_storage_status_t;

#ifdef __cplusplus
extern "C" {
#endif
esp_err_t sd_storage_init(void);
esp_err_t sd_storage_status(sd_storage_status_t *status);
esp_err_t sd_storage_format(void);
esp_err_t sd_storage_read_blob(const char *name, void *data, size_t size);
esp_err_t sd_storage_blob_size(const char *name, size_t *size);
esp_err_t sd_storage_write_blob(const char *name, const void *data, size_t size);
esp_err_t sd_storage_read_blob_wait(const char*,void*,size_t,uint32_t timeout_ms);
esp_err_t sd_storage_write_blob_wait(const char*,const void*,size_t,uint32_t timeout_ms);
/* Advanced streaming clients hold this lock for the complete file operation.
 * `root` is the mounted Mission Control directory. */
esp_err_t sd_storage_acquire(uint32_t timeout_ms, const char **root);
void sd_storage_release(void);
/* Read while holding the storage lock; changes on mount/format. */
uint32_t sd_storage_generation(void);
#ifdef __cplusplus
}
#endif
