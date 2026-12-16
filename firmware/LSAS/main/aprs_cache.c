#include "aprs_cache.h"
#include <math.h>
#include <stddef.h>
#include <string.h>
_Static_assert(sizeof(aprs_observation_t) == sizeof(aprs_observation_v1_t) + 8,
               "Review APRS v1 layout migration");
_Static_assert(offsetof(aprs_snapshot_t, stations) ==
                   offsetof(aprs_snapshot_v1_t, stations),
               "Review APRS cache header layout");
#define BOOL_OK(o, k) (*(const unsigned char *)&(o)->k <= 1)
#define OBS_VALID(o)                                                           \
  (memchr((o)->identity, 0, sizeof((o)->identity)) &&                          \
   memchr((o)->callsign, 0, sizeof((o)->callsign)) &&                          \
   memchr((o)->destination, 0, sizeof((o)->destination)) &&                    \
   memchr((o)->path, 0, sizeof((o)->path)) &&                                  \
   memchr((o)->comment, 0, sizeof((o)->comment)) &&                            \
   memchr((o)->raw, 0, sizeof((o)->raw)) &&                                    \
   (unsigned)(o)->type <= APRS_STATION_OBJECT &&                               \
   (o)->source_mask <= APRS_SOURCE_BOTH && BOOL_OK(o, has_position) &&         \
   BOOL_OK(o, has_speed) && BOOL_OK(o, has_course) &&                          \
   BOOL_OK(o, has_altitude) && BOOL_OK(o, has_weather) &&                      \
   BOOL_OK(o, is_object) &&                                                    \
   (!(o)->has_position ||                                                      \
    (isfinite((o)->latitude) && fabs((o)->latitude) <= 90 &&                   \
     isfinite((o)->longitude) && fabs((o)->longitude) <= 180)) &&              \
   (!(o)->has_speed || (isfinite((o)->speed_mph) && (o)->speed_mph >= 0)) &&   \
   (!(o)->has_course ||                                                        \
    (isfinite((o)->course_degrees) && (o)->course_degrees >= 0 &&              \
     (o)->course_degrees <= 360)) &&                                           \
   (!(o)->has_altitude || isfinite((o)->altitude_feet)))
bool aprs_cache_valid(const aprs_snapshot_t *s) {
  if (!s || s->schema_version != 2 || s->station_count > APRS_SNAPSHOT_MAX)
    return false;
  for (unsigned i = 0; i < s->station_count; i++)
    if (!OBS_VALID(&s->stations[i].observation))
      return false;
  return true;
}
bool aprs_cache_upgrade_v1(const aprs_snapshot_v1_t *old,
                           aprs_snapshot_t *out) {
  if (!old || !out || old->schema_version != 1 ||
      old->station_count > APRS_SNAPSHOT_MAX)
    return false;
  for (unsigned i = 0; i < old->station_count; i++) {
    const aprs_observation_v1_t *o = &old->stations[i].observation;
    if (!OBS_VALID(o))
      return false;
  }
  memset(out, 0, sizeof(*out));
  memcpy(out, old, offsetof(aprs_snapshot_t, stations));
  out->schema_version = 2;
  for (unsigned i = 0; i < old->station_count; i++) {
    const aprs_observation_v1_t *o = &old->stations[i].observation;
    aprs_observation_t *n = &out->stations[i].observation;
    memcpy(n, o, offsetof(aprs_observation_v1_t, packet_count));
    n->position_at_utc =
        0; /* A v1 last-heard time does not prove position age. */
    n->packet_count = o->packet_count;
    n->symbol_table = o->symbol_table;
    n->symbol_code = o->symbol_code;
    n->type = o->type;
    n->source_mask = o->source_mask;
    n->has_position = o->has_position;
    n->has_speed = o->has_speed;
    n->has_course = o->has_course;
    n->has_altitude = o->has_altitude;
    n->has_weather = o->has_weather;
    n->is_object = o->is_object;
    out->stations[i].distance_miles = old->stations[i].distance_miles;
    out->stations[i].bearing_degrees = old->stations[i].bearing_degrees;
  }
  return true;
}
