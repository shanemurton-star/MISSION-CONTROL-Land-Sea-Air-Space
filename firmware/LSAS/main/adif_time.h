#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* ADIF times are UTC HHMM or HHMMSS. Normalize before storing or hashing;
 * numeric magnitude cannot distinguish HHMM from a time after midnight. */
static inline bool adif_time_parse(const char *value, uint32_t *hhmmss)
{
    if (!value || !hhmmss) return false;
    size_t length = strlen(value);
    if (length != 4 && length != 6) return false;
    uint32_t parsed = 0;
    for (size_t i = 0; i < length; ++i) {
        if (value[i] < '0' || value[i] > '9') return false;
        parsed = parsed * 10U + (unsigned)(value[i] - '0');
    }
    if (length == 4) parsed *= 100U;
    if (parsed / 10000U > 23 || (parsed / 100U) % 100U > 59 || parsed % 100U > 59)
        return false;
    *hhmmss = parsed;
    return true;
}
