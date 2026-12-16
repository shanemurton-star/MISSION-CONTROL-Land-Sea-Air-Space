#include "aircraft_history.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
bool aircraft_history_make_record(ah_record_t *record,
                                  const aircraft_target_t *t, int64_t receipt,
                                  const char *provider,
                                  aircraft_history_source_t source,
                                  bool favorite, bool current) {
  if (!record || !t || !favorite || !current || !t->position_valid ||
      !isfinite(t->latitude) || !isfinite(t->longitude) ||
      fabs(t->latitude) > 90 || fabs(t->longitude) > 180)
    return false;
  memset(record, 0, sizeof(*record));
  if (!ah_normalize(t->hex, record->hex))
    return false;
  if (t->position_age_valid && (!isfinite(t->seen_seconds) ||
                                t->seen_seconds < 0 || t->seen_seconds > 300))
    return false;
  ah_record_t *r = record;
  snprintf(r->provider, sizeof(r->provider), "%s",
           provider ? provider : "UNKNOWN");
  snprintf(r->registration, sizeof(r->registration), "%s", t->registration);
  snprintf(r->callsign, sizeof(r->callsign), "%s", t->callsign);
  snprintf(r->type, sizeof(r->type), "%s", t->type);
  r->received_utc = receipt > 1577836800 ? receipt : 0;
  r->flags = AH_POSITION;
  r->source = source;
  r->latitude = t->latitude;
  r->longitude = t->longitude;
  r->altitude = t->altitude_feet;
  r->speed = t->ground_speed_knots;
  r->course = t->track_degrees;
  r->vertical_fpm = t->vertical_rate_fpm;
  if (t->vertical_rate_valid)
    r->flags |= AH_VERTICAL;
  if (t->on_ground)
    r->flags |= AH_GROUND;
  if (t->altitude_valid && isfinite(r->altitude))
    r->flags |= AH_ALTITUDE;
  if (t->speed_valid && isfinite(r->speed))
    r->flags |= AH_SPEED;
  if (t->course_valid && isfinite(r->course) && r->course >= 0 &&
      r->course < 360)
    r->flags |= AH_COURSE;
  if (t->position_age_valid) {
    r->position_age = t->seen_seconds;
    r->flags |= AH_AGE;
    if (r->received_utc) {
      r->observed_utc = r->received_utc - (int64_t)ceil(t->seen_seconds);
      r->flags |= AH_TIME_ESTIMATED;
    }
  }
  return true;
}
