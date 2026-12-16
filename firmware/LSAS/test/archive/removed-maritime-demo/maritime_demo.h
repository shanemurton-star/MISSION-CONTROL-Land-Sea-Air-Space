#pragma once
#include <stddef.h>
typedef struct {
    const char *name, *conditions, *ports;
} maritime_demo_lake_t;
typedef struct {
    const char *name, *type, *destination;
    double lat, lon;
    float speed;
    unsigned heading, lake, status;
} maritime_demo_vessel_t;
typedef struct {
    const char *name, *summary, *detail;
} maritime_demo_waterway_t;
enum { DEMO_UNDERWAY, DEMO_WAITING, DEMO_BERTH };
extern const maritime_demo_lake_t maritime_demo_lakes[5];
extern const maritime_demo_vessel_t maritime_demo_vessels[10];
extern const maritime_demo_waterway_t maritime_demo_waterways[5];
unsigned maritime_demo_count(unsigned lake, unsigned status);
