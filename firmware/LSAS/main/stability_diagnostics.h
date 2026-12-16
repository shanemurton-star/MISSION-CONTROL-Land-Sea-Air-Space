#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "ui_render_profile.h"

void stability_diagnostics_log_boot(void);
/* Bounded, infrequent startup checkpoints; do not call from allocation hooks. */
void stability_diagnostics_log_memory(const char *phase);
/* Call once while holding the display lock, after LVGL initialization. */
void stability_diagnostics_start(void);
/* LVGL-thread-only reading. This is scheduling delay, NOT touch latency. */
uint32_t stability_diagnostics_max_ui_delay_ms(void);
/* LVGL thread only. Fixed-size context; no logging/allocation in draw callbacks. */
void stability_diagnostics_set_ui_page(ui_page_t page);
void stability_diagnostics_mark_map_install(void);
void stability_diagnostics_set_drawer(bool open);

/* LVGL thread only: actual interval peaks, partial history stays partial. */
void stability_diagnostics_recent(uint32_t out[60],unsigned *count);
