#include <stddef.h>
#include <stdint.h>

#include "maritime_map.h"

extern const uint8_t detroit_map_start[] asm("_binary_detroit_river_map_png_start");
extern const uint8_t detroit_map_end[] asm("_binary_detroit_river_map_png_end");

const lv_image_dsc_t *maritime_detroit_map_image(void)
{
    static lv_image_dsc_t image;
    static bool initialized;
    if (!initialized) {
        image.header.magic = LV_IMAGE_HEADER_MAGIC;
        image.header.cf = LV_COLOR_FORMAT_RAW_ALPHA;
        image.header.w = 593;
        image.header.h = 210;
        image.header.stride = 0;
        image.data_size = (uint32_t)(detroit_map_end - detroit_map_start);
        image.data = detroit_map_start;
        initialized = true;
    }
    return &image;
}
