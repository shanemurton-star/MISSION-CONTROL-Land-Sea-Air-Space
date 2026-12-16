#include <stdbool.h>
#include <stdint.h>

#include "world_map_asset.h"

/* Keep the bitmap in flash using ESP-IDF's embedded-file mechanism.  A C byte
 * array can consume scarce DMA-capable memory before the display starts. */
extern const uint8_t world_map_start[] asm("_binary_world_map_editorial_png_start");
extern const uint8_t world_map_end[] asm("_binary_world_map_editorial_png_end");

const lv_image_dsc_t *world_map_asset(void)
{
    static lv_image_dsc_t descriptor;
    static bool initialized;
    if (!initialized) {
        descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
        descriptor.header.cf = LV_COLOR_FORMAT_RAW_ALPHA;
        descriptor.header.w = WORLD_MAP_WIDTH;
        descriptor.header.h = WORLD_MAP_HEIGHT;
        descriptor.header.stride = 0;
        descriptor.data_size = (uint32_t)(world_map_end - world_map_start);
        descriptor.data = world_map_start;
        initialized = true;
    }
    return &descriptor;
}
