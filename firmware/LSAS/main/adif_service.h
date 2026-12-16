#pragma once

#include <stdint.h>
#include "esp_err.h"

typedef struct {
    uint32_t parsed;
    uint32_t imported;
    uint32_t duplicates;
    uint32_t rejected;
} adif_import_result_t;

/* Imports /missioncontrol/logbook/import/<filename> with bounded buffers. */
esp_err_t adif_service_import_file(const char *filename, adif_import_result_t *result);

