#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>
#include "esp_err.h"

typedef struct {
    uint32_t version;
    char destination[32];
    char grid[7];
    uint16_t watts, tx_height_m, rx_height_m;
    uint8_t mode; /* SSB, CW, FT8, FT4, RTTY, WSPR */
    uint8_t tx_antenna, rx_antenna; /* Dipole, vertical, three-element Yagi */
    uint8_t path; /* Short, long */
} voacap_settings_t;

static inline void voacap_settings_defaults(voacap_settings_t *s)
{
    memset(s, 0, sizeof(*s)); s->version = 1; s->watts = 100;
    s->tx_height_m = s->rx_height_m = 10;
}

static inline bool voacap_settings_valid(const voacap_settings_t *s, bool require_destination)
{
    if (!s || s->version != 1 || !memchr(s->destination, 0, sizeof(s->destination)) ||
        !memchr(s->grid, 0, sizeof(s->grid)) || !s->watts || s->watts > 1500 ||
        !s->tx_height_m || s->tx_height_m > 100 || !s->rx_height_m || s->rx_height_m > 100 ||
        s->mode > 5 || s->tx_antenna > 2 || s->rx_antenna > 2 || s->path > 1) return false;
    size_t length = strlen(s->grid);
    if (!length) return !require_destination;
    if (length != 4 && length != 6) return false;
    for (unsigned i = 0; i < 2; ++i)
        if (toupper((unsigned char)s->grid[i]) < 'A' || toupper((unsigned char)s->grid[i]) > 'R') return false;
    if (!isdigit((unsigned char)s->grid[2]) || !isdigit((unsigned char)s->grid[3])) return false;
    for (unsigned i = 4; i < length; ++i)
        if (toupper((unsigned char)s->grid[i]) < 'A' || toupper((unsigned char)s->grid[i]) > 'X') return false;
    return true;
}

esp_err_t voacap_settings_load(voacap_settings_t *settings);
esp_err_t voacap_settings_save(const voacap_settings_t *settings);
