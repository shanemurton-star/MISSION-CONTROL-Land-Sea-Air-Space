#include <stdbool.h>
#include <stddef.h>
#include "vessel_art.h"

#define DECLARE_ASSET(name) \
    extern const uint8_t name##_start[] asm("_binary_" #name "_png_start"); \
    extern const uint8_t name##_end[] asm("_binary_" #name "_png_end")

DECLARE_ASSET(vessel_laker);
DECLARE_ASSET(vessel_cargo);
DECLARE_ASSET(vessel_tanker);
DECLARE_ASSET(vessel_tug);
DECLARE_ASSET(vessel_passenger);
DECLARE_ASSET(vessel_sail);

static lv_image_dsc_t images[6];
static bool initialized;

static void initialize_images(void)
{
    if (initialized) return;
    const uint8_t *starts[] = {vessel_laker_start, vessel_cargo_start, vessel_tanker_start,
                               vessel_tug_start, vessel_passenger_start, vessel_sail_start};
    const uint8_t *ends[] = {vessel_laker_end, vessel_cargo_end, vessel_tanker_end,
                             vessel_tug_end, vessel_passenger_end, vessel_sail_end};
    for (size_t i = 0; i < 6; ++i) {
        images[i].header.magic = LV_IMAGE_HEADER_MAGIC;
        images[i].header.cf = LV_COLOR_FORMAT_RAW_ALPHA;
        images[i].header.w = 360;
        images[i].header.h = 120;
        images[i].header.stride = 0;
        images[i].data = starts[i];
        images[i].data_size = (uint32_t)(ends[i] - starts[i]);
    }
    initialized = true;
}

vessel_art_class_t vessel_art_classify(uint8_t type, uint16_t length_m)
{
    (void)length_m;
    if (type >= 36 && type <= 37) return VESSEL_ART_SAIL;
    if (type == 31 || type == 32 || type == 52 || type == 53) return VESSEL_ART_TUG;
    if (type >= 60 && type <= 69) return VESSEL_ART_PASSENGER;
    if (type >= 80 && type <= 89) return VESSEL_ART_TANKER;
    if (type >= 70 && type <= 79) return VESSEL_ART_CARGO;
    return VESSEL_ART_UNKNOWN;
}

const lv_image_dsc_t *vessel_art_image(vessel_art_class_t vessel_class)
{
    initialize_images();
    if ((unsigned)vessel_class >= 6) vessel_class = VESSEL_ART_CARGO;
    return &images[vessel_class];
}

const char *vessel_art_class_name(vessel_art_class_t vessel_class)
{
    static const char *names[] = {
        "GREAT LAKES FREIGHTER", "CARGO VESSEL", "TANKER",
        "TUG / WORKBOAT", "PASSENGER / FERRY", "SAIL / PLEASURE"
    };
    return (unsigned)vessel_class < 6 ? names[vessel_class] : "UNSPECIFIED VESSEL";
}
