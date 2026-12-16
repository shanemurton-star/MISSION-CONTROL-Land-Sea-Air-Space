#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>
typedef void *esp_lcd_panel_handle_t;
typedef void *esp_lcd_dsi_bus_handle_t;
enum { LCD_COLOR_FMT_RGB565=1, LCD_COLOR_FMT_RGB888=2 };
typedef struct {
    int in_color_format;
    uint8_t num_fbs;
    struct { unsigned h_size,v_size; } video_timing;
} esp_lcd_dpi_panel_config_t;
esp_err_t esp_lcd_dpi_panel_get_frame_buffer(esp_lcd_panel_handle_t panel,uint32_t count,void **first,...);
