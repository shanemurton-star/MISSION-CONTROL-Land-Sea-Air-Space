#include "reach_summary.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
void reach_summary_build(reach_summary_t *out,
                         const signal_reach_snapshot_t *s) {
  memset(out, 0, sizeof(*out));
  if (!s || !s->schema_version || s->fetched_at_utc <= 0 || !s->callsign[0] ||
      s->receiver_count > SIGNAL_REACH_MAX)
    return;
  out->has_snapshot = true;
  out->fetched_at_utc = s->fetched_at_utc;
  snprintf(out->callsign, sizeof(out->callsign), "%s", s->callsign);
  out->receivers = s->receiver_count;
  out->reports = s->total_reports;
  out->limited = s->receiver_limit_reached;
  for (unsigned i = 0; i < s->receiver_count; i++) {
    const signal_reach_spot_t *p = &s->spots[i];
    if (p->band_index < 11)
      out->bands[p->band_index]++;
    if (isfinite(p->distance_miles) && p->distance_miles >= 0 && p->distance_miles <= 12500 &&
        (!out->distance_valid || p->distance_miles > out->farthest_miles)) {
      out->farthest_miles = p->distance_miles;
      out->distance_valid = true;
    }
  }
}
