#pragma once
#include "cJSON.h"
#include "solar_history.h"
#include "solar_service.h"
int64_t solar_parse_utc(const char *);
void solar_observation_stamp(solar_snapshot_t *, unsigned, const cJSON *, uint32_t, uint8_t);
bool solar_number(const cJSON *, const char *, float *);

bool solar_xray_valid(const char *);

unsigned solar_kp_records(const cJSON *, int64_t retrieved, sh_record_t *, unsigned capacity);
