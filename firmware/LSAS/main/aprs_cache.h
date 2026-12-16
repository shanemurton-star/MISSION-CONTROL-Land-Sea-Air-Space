#pragma once
#include "aprs_types.h"
/* Exact legacy v1 disk layout, retained solely for non-destructive migration.
 */
typedef struct {
  char identity[20], callsign[20], destination[20], path[96], comment[128],
      raw[256];
  double latitude, longitude;
  float speed_mph, course_degrees, altitude_feet, temperature_f;
  uint8_t humidity_percent;
  int64_t heard_at_utc;
  uint32_t packet_count;
  uint8_t symbol_table, symbol_code;
  aprs_station_type_t type;
  uint8_t source_mask;
  bool has_position, has_speed, has_course, has_altitude, has_weather,
      is_object;
} aprs_observation_v1_t;
typedef struct {
  aprs_observation_v1_t observation;
  float distance_miles, bearing_degrees;
} aprs_station_v1_t;
typedef struct {
  uint32_t schema_version, revision;
  int64_t fetched_at_utc;
  uint32_t packets_received;
  uint16_t tracked_total, mobile_count, fixed_count, weather_count,
      infrastructure_count;
  uint8_t station_count;
  aprs_station_v1_t stations[APRS_SNAPSHOT_MAX];
} aprs_snapshot_v1_t;
bool aprs_cache_upgrade_v1(const aprs_snapshot_v1_t *old, aprs_snapshot_t *out);

bool aprs_cache_valid(const aprs_snapshot_t *snapshot);
