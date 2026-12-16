#include "waterway_maps.h"
extern const lv_image_dsc_t soo_pilot_map, waterway_welland_map,
    waterway_detroit_map, waterway_stclair_map, waterway_seaway_map,
    waterway_welland_focus, waterway_detroit_focus, waterway_seaway_focus;
static const waterway_map_label_t labels_0[] = {
    {"SAULT STE. MARIE / CANADA", 46.519, -84.341, -88, 0, 230, 1, 0},
    {"SAULT STE. MARIE / U.S.", 46.488, -84.372, -35, 0, 210, 1, 0},
    {"ST. MARYS RIVER", 46.505, -84.316, -80, 0, 150, 1, 0},
    {"POE LOCK", 46.5029555, -84.35210155, -96, -32, 112, 1, 1},
    {"MACARTHUR", 46.5023073846, -84.3504651, 30, 20, 112, 1, 1},
};
static const waterway_map_label_t labels_1[] = {
    {"LAKE ONTARIO", 43.3, -79.1, -30, 0, 150, 1, 0},
    {"ST. CATHARINES", 43.16, -79.25, -130, -16, 145, 1, 0},
    {"THOROLD", 43.12, -79.23, 18, 0, 105, 1, 0},
    {"WELLAND", 43.0, -79.24, 18, 0, 100, 1, 0},
    {"PORT COLBORNE", 42.89, -79.25, -140, -16, 145, 1, 0},
};
static const waterway_map_label_t labels_2[] = {
    {"DETROIT", 42.3314, -83.0458, -98, -12, 110, 1, 0},
    {"WINDSOR", 42.3167, -83.0333, 18, 14, 115, 1, 0},
    {"BELLE ISLE", 42.34, -82.98, 14, -10, 110, 2, 0},
    {"DETROIT RIVER", 42.22, -83.125, -50, 0, 140, 1, 0},
    {"GROSSE ILE", 42.13, -83.15, 18, -10, 115, 1, 0},
    {"AMHERSTBURG", 42.1, -83.1, 22, 6, 150, 1, 0},
    {"AMBASSADOR BRIDGE", 42.311, -83.075, -155, -14, 160, 2, 0},
};
static const waterway_map_label_t labels_3[] = {
    {"PORT HURON", 42.98, -82.44, -132, -12, 135, 1, 0},
    {"SARNIA", 42.97, -82.4, 18, 4, 100, 1, 0},
    {"MARINE CITY", 42.72, -82.49, -134, -12, 135, 1, 0},
    {"ALGONAC", 42.615, -82.53, -106, -14, 100, 1, 0},
    {"WALPOLE ISLAND", 42.585, -82.46, 22, -22, 150, 1, 0},
    {"LAKE HURON", 43.03, -82.45, -55, 0, 130, 2, 0},
};
static const waterway_map_label_t labels_4[] = {
    {"THOUSAND ISLANDS", 44.35, -76.0, 20, 0, 170, 1, 0},
    {"BROCKVILLE", 44.59, -75.68, 18, 8, 120, 1, 0},
    {"OGDENSBURG", 44.7, -75.49, 18, 8, 130, 1, 0},
    {"CORNWALL", 45.018, -74.73, -65, -14, 120, 1, 0},
    {"LAKE ST. FRANCIS", 45.16, -74.35, -70, 6, 160, 1, 0},
    {"PRESCOTT", 44.71, -75.52, -130, -20, 120, 2, 0},
};
const waterway_map_t waterway_maps[5] = {
    {"SOO LOCKS", "ST. MARYS RIVER", "LOCK APPROACHES", -84.405, 46.481, -84.3,
     46.526, &soo_pilot_map, NULL, 0, 0, 0, 0, labels_0,
     sizeof(labels_0) / sizeof(labels_0[0]), 1, 46.503, -84.352, SHARP_SOO},
    {"WELLAND CANAL", "LAKE ONTARIO TO LAKE ERIE", "CANAL CORRIDOR", -79.78,
     42.83, -78.6, 43.36, &waterway_welland_map, &waterway_welland_focus,
     -79.56875000000001, 42.98429822767947, -78.83125, 43.31525375939854,
     labels_1, sizeof(labels_1) / sizeof(labels_1[0]), 2, 43.15, -79.2,
     SHARP_WELLAND},
    {"DETROIT RIVER", "LAKE ST. CLAIR TO LAKE ERIE", "RIVER APPROACHES", -83.52,
     42.02, -82.62, 42.43, &waterway_detroit_map, &waterway_detroit_focus,
     -83.195625, 42.25600111411357, -82.914375, 42.383933858968675, labels_2,
     sizeof(labels_2) / sizeof(labels_2[0]), 4, 42.32, -83.055, SHARP_DETROIT},
    {"ST. CLAIR RIVER", "LAKE HURON TO LAKE ST. CLAIR", "RIVER & DELTA", -83.15,
     42.52, -81.97, 43.06, &waterway_stclair_map, NULL, 0, 0, 0, 0, labels_3,
     sizeof(labels_3) / sizeof(labels_3[0]), 1, 42.79, -82.56, SHARP_STCLAIR},
    {"ST. LAWRENCE", "GREAT LAKES / SEAWAY CORRIDOR", "RIVER & ISLANDS", -76.5,
     44.0, -73.5, 45.3, &waterway_seaway_map, &waterway_seaway_focus, -76.4275,
     44.29265180477882, -74.5525, 45.104502329723225, labels_4,
     sizeof(labels_4) / sizeof(labels_4[0]), 2, 44.7, -75.49, SHARP_SEAWAY},
};
