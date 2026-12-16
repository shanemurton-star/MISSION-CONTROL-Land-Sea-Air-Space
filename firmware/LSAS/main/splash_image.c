#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "splash_image.h"

extern const uint8_t splash_start[] asm("_binary_mission_control_splash_rgb565_start");
extern const uint8_t splash_end[] asm("_binary_mission_control_splash_rgb565_end");

const lv_image_dsc_t *mission_control_splash_image(void)
{
    static lv_image_dsc_t image;
    static bool initialized;
    if (!initialized) {
        image.header.magic = LV_IMAGE_HEADER_MAGIC;
        image.header.cf = LV_COLOR_FORMAT_RGB565;
        image.header.w = 1024;
        image.header.h = 600;
        image.header.stride = 1024 * 2;
        image.data_size = (uint32_t)(splash_end - splash_start);
        image.data = splash_start;
        initialized = true;
    }
    return &image;
}
