#include "aircraft_art.h"

#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "esp_heap_caps.h"

/* Reuse the original MissionControl artwork byte arrays. Keeping the source
 * artwork shared prevents the P3 and P4 renderers from visually drifting. */
#include "assets/dashboard/aircraft_narrowbody.inc"
#include "assets/dashboard/aircraft_long_narrowbody.inc"
#include "assets/dashboard/aircraft_widebody.inc"
#include "assets/dashboard/aircraft_regional_jet.inc"
#include "assets/dashboard/aircraft_business_jet.inc"
#include "assets/dashboard/aircraft_turboprop.inc"
#include "assets/dashboard/aircraft_light_aircraft.inc"
#include "assets/dashboard/aircraft_helicopter.inc"
#include "assets/dashboard/aircraft_high_performance.inc"
#include "assets/dashboard/aircraft_boeing_747.inc"
#include "assets/dashboard/aircraft_airbus_a380.inc"
#include "assets/dashboard/aircraft_boeing_777.inc"
#include "assets/dashboard/aircraft_boeing_787.inc"
#include "assets/dashboard/aircraft_airbus_a350.inc"
#include "assets/dashboard/aircraft_crj.inc"
#include "assets/dashboard/aircraft_embraer_ejet.inc"
#include "assets/dashboard/aircraft_atr.inc"
#include "assets/dashboard/aircraft_dash8.inc"
#include "assets/dashboard/aircraft_gulfstream.inc"
#include "assets/dashboard/aircraft_citation.inc"
#include "assets/dashboard/aircraft_cessna.inc"
#include "assets/dashboard/aircraft_piper_super_cub.inc"
#include "assets/dashboard/aircraft_piper_cherokee.inc"
#include "assets/dashboard/aircraft_piper_seneca.inc"
#include "assets/dashboard/aircraft_piper_mclass.inc"
#include "assets/dashboard/aircraft_dhc2_beaver.inc"
#include "assets/dashboard/aircraft_dhc6_twin_otter.inc"
#include "assets/dashboard/aircraft_beech_bonanza.inc"
#include "assets/dashboard/aircraft_beech_vtail_bonanza.inc"
#include "assets/dashboard/aircraft_beech_baron.inc"
#include "assets/dashboard/aircraft_beech_king_air.inc"

/* Keep descriptors out of scarce internal RAM.  The PNG payloads remain
 * read-only in flash; these small LVGL wrappers are created only when the
 * first aircraft dossier is opened. */
static lv_image_dsc_t *images;
static bool initialized;

static void initialize_images(void)
{
    if (initialized) return;
    images = heap_caps_calloc(AIRCRAFT_ART_COUNT, sizeof(*images),
                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!images) return;
#define ART_ENTRY(index, symbol, height) do { \
    images[index].header.magic = LV_IMAGE_HEADER_MAGIC; \
    images[index].header.cf = LV_COLOR_FORMAT_RAW_ALPHA; \
    images[index].header.w = 280; images[index].header.h = height; \
    images[index].header.stride = 0; images[index].data = symbol; \
    images[index].data_size = symbol##_len; \
} while (0)
    ART_ENTRY(AIRCRAFT_ART_NARROW_BODY, aircraft_narrowbody_png, 149);
    ART_ENTRY(AIRCRAFT_ART_LONG_NARROW_BODY, aircraft_long_narrowbody_png, 102);
    ART_ENTRY(AIRCRAFT_ART_WIDE_BODY, aircraft_widebody_png, 149);
    ART_ENTRY(AIRCRAFT_ART_REGIONAL_JET, aircraft_regional_jet_png, 140);
    ART_ENTRY(AIRCRAFT_ART_BUSINESS_JET, aircraft_business_jet_png, 149);
    ART_ENTRY(AIRCRAFT_ART_TURBOPROP, aircraft_turboprop_png, 140);
    ART_ENTRY(AIRCRAFT_ART_LIGHT_AIRCRAFT, aircraft_light_aircraft_png, 140);
    ART_ENTRY(AIRCRAFT_ART_HELICOPTER, aircraft_helicopter_png, 151);
    ART_ENTRY(AIRCRAFT_ART_HIGH_PERFORMANCE, aircraft_high_performance_png, 157);
    ART_ENTRY(AIRCRAFT_ART_BOEING_747, aircraft_boeing_747_png, 79);
    ART_ENTRY(AIRCRAFT_ART_AIRBUS_A380, aircraft_airbus_a380_png, 85);
    ART_ENTRY(AIRCRAFT_ART_BOEING_777, aircraft_boeing_777_png, 79);
    ART_ENTRY(AIRCRAFT_ART_BOEING_787, aircraft_boeing_787_png, 80);
    ART_ENTRY(AIRCRAFT_ART_AIRBUS_A350, aircraft_airbus_a350_png, 77);
    ART_ENTRY(AIRCRAFT_ART_CRJ, aircraft_crj_png, 61);
    ART_ENTRY(AIRCRAFT_ART_EMBRAER_EJET, aircraft_embraer_ejet_png, 85);
    ART_ENTRY(AIRCRAFT_ART_ATR, aircraft_atr_png, 78);
    ART_ENTRY(AIRCRAFT_ART_DASH8, aircraft_dash8_png, 72);
    ART_ENTRY(AIRCRAFT_ART_GULFSTREAM, aircraft_gulfstream_png, 67);
    ART_ENTRY(AIRCRAFT_ART_CITATION, aircraft_citation_png, 78);
    ART_ENTRY(AIRCRAFT_ART_CESSNA, aircraft_cessna_png, 96);
    ART_ENTRY(AIRCRAFT_ART_PIPER_SUPER_CUB, aircraft_piper_super_cub_png, 91);
    ART_ENTRY(AIRCRAFT_ART_PIPER_CHEROKEE, aircraft_piper_cherokee_png, 102);
    ART_ENTRY(AIRCRAFT_ART_PIPER_SENECA, aircraft_piper_seneca_png, 103);
    ART_ENTRY(AIRCRAFT_ART_PIPER_MCLASS, aircraft_piper_mclass_png, 95);
    ART_ENTRY(AIRCRAFT_ART_DHC2_BEAVER, aircraft_dhc2_beaver_png, 113);
    ART_ENTRY(AIRCRAFT_ART_DHC6_TWIN_OTTER, aircraft_dhc6_twin_otter_png, 119);
    ART_ENTRY(AIRCRAFT_ART_BEECH_BONANZA, aircraft_beech_bonanza_png, 91);
    ART_ENTRY(AIRCRAFT_ART_BEECH_VTAIL_BONANZA, aircraft_beech_vtail_bonanza_png, 71);
    ART_ENTRY(AIRCRAFT_ART_BEECH_BARON, aircraft_beech_baron_png, 95);
    ART_ENTRY(AIRCRAFT_ART_BEECH_KING_AIR, aircraft_beech_king_air_png, 98);
#undef ART_ENTRY
    initialized = true;
}

static void uppercase(char *output, size_t capacity, const char *input)
{
    size_t i = 0;
    if (!input) input = "";
    for (; i + 1 < capacity && input[i]; ++i)
        output[i] = (char)toupper((unsigned char)input[i]);
    output[i] = 0;
}

static bool starts(const char *value, const char *prefix)
{
    return strncmp(value, prefix, strlen(prefix)) == 0;
}

static bool starts_any(const char *value, const char *const *prefixes, size_t count)
{
    for (size_t i = 0; i < count; ++i) if (starts(value, prefixes[i])) return true;
    return false;
}

aircraft_art_family_t aircraft_art_classify(const char *raw_type, const char *raw_description)
{
    char type[20], description[80];
    uppercase(type, sizeof(type), raw_type);
    uppercase(description, sizeof(description), raw_description);
    if (strstr(description, "HELICOPTER") || strstr(description, "ROTORCRAFT")) return AIRCRAFT_ART_HELICOPTER;
    if (strstr(description, "FIGHTER") || strstr(description, "MILITARY")) return AIRCRAFT_ART_HIGH_PERFORMANCE;
    if (starts(type, "B74")) return AIRCRAFT_ART_BOEING_747;
    if (!strcmp(type, "A388")) return AIRCRAFT_ART_AIRBUS_A380;
    if (starts(type, "B77")) return AIRCRAFT_ART_BOEING_777;
    if (starts(type, "B78")) return AIRCRAFT_ART_BOEING_787;
    if (starts(type, "A35")) return AIRCRAFT_ART_AIRBUS_A350;
    if (!strcmp(type, "PA18")) return AIRCRAFT_ART_PIPER_SUPER_CUB;
    if (starts(type, "PA28") || starts(type, "P28") || starts(type, "PA32") || starts(type, "P32")) return AIRCRAFT_ART_PIPER_CHEROKEE;
    if (starts(type, "PA34") || starts(type, "P34")) return AIRCRAFT_ART_PIPER_SENECA;
    if (starts(type, "PA46") || starts(type, "P46")) return AIRCRAFT_ART_PIPER_MCLASS;
    if (starts(type, "DHC2")) return AIRCRAFT_ART_DHC2_BEAVER;
    if (starts(type, "DHC6")) return AIRCRAFT_ART_DHC6_TWIN_OTTER;
    if (!strcmp(type, "BE33") || !strcmp(type, "BE36")) return AIRCRAFT_ART_BEECH_BONANZA;
    if (!strcmp(type, "BE35")) return AIRCRAFT_ART_BEECH_VTAIL_BONANZA;
    if (!strcmp(type, "BE55") || !strcmp(type, "BE58")) return AIRCRAFT_ART_BEECH_BARON;
    const char *king_air[] = {"BE9L", "BE9T", "BE10", "BE20", "BE30", "B300", "B350"};
    if (starts_any(type, king_air, 7)) return AIRCRAFT_ART_BEECH_KING_AIR;
    if (!strcmp(type, "BE23") || !strcmp(type, "BE24")) return AIRCRAFT_ART_LIGHT_AIRCRAFT;
    if (starts(type, "CRJ")) return AIRCRAFT_ART_CRJ;
    const char *ejets[] = {"E13", "E14", "E17", "E19", "E75", "E90", "E95"};
    if (starts_any(type, ejets, 7)) return AIRCRAFT_ART_EMBRAER_EJET;
    if (starts(type, "AT4") || starts(type, "AT7")) return AIRCRAFT_ART_ATR;
    if (starts(type, "DH8")) return AIRCRAFT_ART_DASH8;
    if (starts(type, "GLF") || !strcmp(type, "GLEX")) return AIRCRAFT_ART_GULFSTREAM;
    if (starts(type, "C25") || starts(type, "C5") || starts(type, "C6") || starts(type, "C7")) return AIRCRAFT_ART_CITATION;
    const char *cessnas[] = {"C15", "C17", "C18", "C20", "C21", "C33"};
    if (starts_any(type, cessnas, 6)) return AIRCRAFT_ART_CESSNA;
    const char *turboprops[] = {"SF34", "PC12", "C208", "C441", "JS3", "SW4", "D328"};
    if (starts_any(type, turboprops, 7) || strstr(description, "TURBOPROP")) return AIRCRAFT_ART_TURBOPROP;
    const char *business[] = {"CL3", "CL6", "FA", "LJ", "H25", "E35", "E50", "E55", "PC24", "BE40"};
    if (starts_any(type, business, 10) || strstr(description, "BUSINESS")) return AIRCRAFT_ART_BUSINESS_JET;
    if (!strcmp(type, "B752") || !strcmp(type, "B753")) return AIRCRAFT_ART_LONG_NARROW_BODY;
    const char *wide[] = {"A30", "A31", "A33", "A34", "A38", "B76", "DC10", "MD11", "L101"};
    if (starts_any(type, wide, 9)) return AIRCRAFT_ART_WIDE_BODY;
    if (strstr(description, "REGIONAL") || starts(type, "RJ") || starts(type, "BCS")) return AIRCRAFT_ART_REGIONAL_JET;
    if (strstr(description, "LIGHT") || starts(type, "C1") || starts(type, "PA") || starts(type, "SR2") || starts(type, "DA4")) return AIRCRAFT_ART_LIGHT_AIRCRAFT;
    return AIRCRAFT_ART_NARROW_BODY;
}

const lv_image_dsc_t *aircraft_art_image(aircraft_art_family_t family)
{
    initialize_images();
    if (!images) return NULL;
    if ((unsigned)family >= AIRCRAFT_ART_COUNT) family = AIRCRAFT_ART_NARROW_BODY;
    return &images[family];
}

const char *aircraft_art_family_name(aircraft_art_family_t family)
{
    static const char *const names[AIRCRAFT_ART_COUNT] = {
        "NARROW-BODY AIRLINER", "LONG-RANGE NARROW BODY", "WIDE-BODY AIRLINER",
        "REGIONAL JET", "BUSINESS JET", "TURBOPROP", "LIGHT AIRCRAFT",
        "HELICOPTER", "HIGH-PERFORMANCE", "BOEING 747 FAMILY", "AIRBUS A380",
        "BOEING 777 FAMILY", "BOEING 787 FAMILY", "AIRBUS A350 FAMILY", "CRJ FAMILY",
        "EMBRAER E-JET FAMILY", "ATR FAMILY", "DASH 8 FAMILY", "GULFSTREAM FAMILY",
        "CITATION FAMILY", "CESSNA SINGLE-ENGINE", "PIPER SUPER CUB FAMILY",
        "PIPER CHEROKEE FAMILY", "PIPER SENECA FAMILY", "PIPER M-CLASS FAMILY",
        "DHC-2 BEAVER FAMILY", "DHC-6 TWIN OTTER FAMILY", "BEECH 33 / 36 BONANZA",
        "BEECH 35 V-TAIL BONANZA", "BEECH BARON FAMILY", "BEECH KING AIR FAMILY"
    };
    return (unsigned)family < AIRCRAFT_ART_COUNT ? names[family] : names[0];
}
