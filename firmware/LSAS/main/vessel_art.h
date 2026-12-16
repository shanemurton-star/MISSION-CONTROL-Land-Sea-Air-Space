#pragma once

#include <stdint.h>
#include "lvgl.h"

typedef enum {
    VESSEL_ART_LAKER,
    VESSEL_ART_CARGO,
    VESSEL_ART_TANKER,
    VESSEL_ART_TUG,
    VESSEL_ART_PASSENGER,
    VESSEL_ART_SAIL,
    VESSEL_ART_UNKNOWN,
} vessel_art_class_t;

vessel_art_class_t vessel_art_classify(uint8_t ais_type, uint16_t length_m);
const lv_image_dsc_t *vessel_art_image(vessel_art_class_t vessel_class);
const char *vessel_art_class_name(vessel_art_class_t vessel_class);
