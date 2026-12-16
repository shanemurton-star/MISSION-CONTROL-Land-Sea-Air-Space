#include "maritime_direct_model.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double num(const cJSON *o, const char *key, double fallback) {
  const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, key);
  return cJSON_IsNumber(x) && isfinite(x->valuedouble) ? x->valuedouble
                                                       : fallback;
}
static void copy(const cJSON *o, const char *key, char *out, size_t capacity) {
  const cJSON *x = cJSON_GetObjectItemCaseSensitive(o, key);
  if (cJSON_IsString(x))
    snprintf(out, capacity, "%s", x->valuestring);
}
static bool coordinates(const cJSON *metadata, double *lat, double *lon) {
  *lat = num(metadata, "latitude", num(metadata, "Latitude", NAN));
  *lon = num(metadata, "longitude", num(metadata, "Longitude", NAN));
  // Reject contacts outside the five-lake display region.
  return isfinite(*lat) && isfinite(*lon) && *lat >= 41.0 && *lat <= 49.3 &&
         *lon >= -93.0 && *lon <= -73.5;
}
static maritime_vessel_t *find(maritime_snapshot_t *s, uint32_t mmsi) {
  for (size_t i = 0; i < s->vessel_count && i < MARITIME_MAX_VESSELS; i++)
    if (s->vessels[i].mmsi == mmsi)
      return &s->vessels[i];
  size_t at;
  if (s->vessel_count < MARITIME_MAX_VESSELS)
    at = s->vessel_count++;
  else {
    at = 0;
    for (size_t i = 1; i < MARITIME_MAX_VESSELS; i++)
      if (s->vessels[i].position_received_at_utc <
          s->vessels[at].position_received_at_utc)
        at = i;
  }
  maritime_vessel_t *v = &s->vessels[at];
  memset(v, 0, sizeof(*v));
  v->mmsi = mmsi;
  v->speed_knots = 102.3f;
  v->course = 360;
  v->heading = 511;
  v->navigation_status = 15;
  v->checkpoint_eta_minutes = -1;
  snprintf(v->name, sizeof(v->name), "UNNAMED AIS CONTACT");
  return v;
}
bool maritime_direct_ingest(maritime_snapshot_t *s, const char *json,
                            size_t length, int64_t now) {
  if (!s || !json || !length || length > MARITIME_AIS_FRAME_LIMIT ||
      now <= 1704067200)
    return false;
  cJSON *root = cJSON_ParseWithLength(json, length);
  if (!root)
    return false;
  const cJSON *meta = cJSON_GetObjectItemCaseSensitive(root, "MetaData"),
              *type = cJSON_GetObjectItemCaseSensitive(root, "MessageType");
  const cJSON *messages = cJSON_GetObjectItemCaseSensitive(root, "Message");
  if (!cJSON_IsObject(meta) || !cJSON_IsString(type) ||
      !cJSON_IsObject(messages)) {
    cJSON_Delete(root);
    return false;
  }
  bool position = !strcmp(type->valuestring, "PositionReport") ||
                  !strcmp(type->valuestring, "StandardClassBPositionReport") ||
                  !strcmp(type->valuestring, "ExtendedClassBPositionReport");
  bool details = !strcmp(type->valuestring, "ShipStaticData") ||
                 !strcmp(type->valuestring, "StaticDataReport");
  const cJSON *body =
      cJSON_GetObjectItemCaseSensitive(messages, type->valuestring);
  double id = num(meta, "MMSI", 0), lat, lon;
  if ((!position && !details) || !cJSON_IsObject(body) || id < 100000000 ||
      id > 999999999 || floor(id) != id || !coordinates(meta, &lat, &lon)) {
    cJSON_Delete(root);
    return false;
  }
  if (cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(body, "Valid"))) {
    cJSON_Delete(root);
    return false;
  }
  maritime_vessel_t *v = find(s, (uint32_t)id);
  copy(meta, "ShipName", v->name, sizeof(v->name));
  if (details && !strcmp(type->valuestring, "StaticDataReport")) {
    const cJSON *a = cJSON_GetObjectItemCaseSensitive(body, "ReportA");
    if (cJSON_IsObject(a) &&
        !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(a, "Valid")))
      copy(a, "Name", v->name, sizeof(v->name));
    const cJSON *b = cJSON_GetObjectItemCaseSensitive(body, "ReportB");
    if (cJSON_IsObject(b) &&
        !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(b, "Valid")))
      body = b;
  }
  bool extended = !strcmp(type->valuestring, "ExtendedClassBPositionReport");
  if (details || extended) {
    if (!strcmp(type->valuestring, "ShipStaticData") || extended)
      copy(body, "Name", v->name, sizeof(v->name));
    copy(body, "CallSign", v->call_sign, sizeof(v->call_sign));
    copy(body, "Destination", v->destination, sizeof(v->destination));
    double ship = num(body, "Type", num(body, "ShipType", v->ship_type)),
           imo = num(body, "ImoNumber", v->imo);
    if (ship >= 0 && ship <= 255)
      v->ship_type = (uint8_t)ship;
    if (imo >= 0 && imo <= 9999999)
      v->imo = (uint32_t)imo;
    double draft = num(body, "MaximumStaticDraught", v->draft_m);
    if (draft >= 0 && draft <= 25.5)
      v->draft_m = (float)draft;
    const cJSON *d = cJSON_GetObjectItemCaseSensitive(body, "Dimension");
    if (cJSON_IsObject(d)) {
      double a = num(d, "A", 0), b = num(d, "B", 0), c = num(d, "C", 0),
             e = num(d, "D", 0);
      v->length_m =
          a > 0 && a < 511 && b > 0 && b < 511 ? (uint16_t)(a + b) : 0;
      v->beam_m = c > 0 && c < 63 && e > 0 && e < 63 ? (uint16_t)(c + e) : 0;
    }
  }
  if (position) {
    v->latitude = lat;
    v->longitude = lon;
    v->position_received_at_utc = now;
    double speed = num(body, "Sog", 102.3);
    v->speed_knots = speed >= 0 && speed < 102.3 ? (float)speed : 102.3f;
    double course = num(body, "Cog", 360);
    v->course = course >= 0 && course < 360 ? (float)course : 360;
    double heading = num(body, "TrueHeading", 511);
    v->heading = heading >= 0 && heading < 360 ? (uint16_t)heading : 511;
    double nav = num(body, "NavigationalStatus", 15);
    v->navigation_status = nav >= 0 && nav <= 15 ? (uint8_t)nav : 15;
  }
  v->updated_at_utc = now;
  const char *region = lat > 46.3 && lon < -84.5 ? "superior"
                       : lon < -84.8             ? "michigan"
                       : lat > 43 && lon < -79.8 ? "huron"
                       : lat < 43.15             ? "erie"
                                                 : "ontario";
  snprintf(v->region, sizeof(v->region), "%s", region);
  snprintf(v->movement, sizeof(v->movement), "%s",
           v->navigation_status == 1                         ? "anchored"
           : v->navigation_status == 5                       ? "moored"
           : v->speed_knots > .5f && v->speed_knots < 102.3f ? "underway"
                                                             : "unknown");
  s->gateway.messages++;
  s->gateway.last_message_utc = now;
  s->gateway.active_vessels = s->vessel_count;
  cJSON_Delete(root);
  return position;
}
static bool leap(int y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }
static int64_t utc_minute(const char *t) {
  if (!t || strlen(t) != 16)
    return 0;
  int y, m, d, h, min, used = 0;
  if (sscanf(t, "%4d-%2d-%2d %2d:%2d%n", &y, &m, &d, &h, &min, &used) != 5 ||
      used != 16 || y < 2024 || y > 2099 || m < 1 || m > 12 || h < 0 ||
      h > 23 || min < 0 || min > 59)
    return 0;
  const int month_days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (d < 1 || d > month_days[m - 1] + (m == 2 && leap(y)))
    return 0;
  int64_t days = 0;
  for (int year = 1970; year < y; year++)
    days += 365 + leap(year);
  for (int month = 1; month < m; month++)
    days += month_days[month - 1] + (month == 2 && leap(y));
  return ((days + d - 1) * 24 + h) * 3600 + min * 60;
}
bool maritime_noaa_parse(const char *json, size_t length, int64_t now,
                         maritime_waterway_t *w) {
  if (!w)
    return false;
  memset(w, 0, sizeof(*w));
  if (!json || !length || length > 4096 || now <= 1704067200)
    return false;
  cJSON *r = cJSON_ParseWithLength(json, length);
  if (!r)
    return false;
  const cJSON *sample =
      cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(r, "data"), 0);
  const cJSON *value = cJSON_GetObjectItemCaseSensitive(sample, "v"),
              *stamp = cJSON_GetObjectItemCaseSensitive(sample, "t");
  char *end = NULL;
  double level = cJSON_IsString(value) ? strtod(value->valuestring, &end) : NAN;
  int64_t at = cJSON_IsString(stamp) ? utc_minute(stamp->valuestring) : 0;
  bool valid = cJSON_IsObject(sample) && isfinite(level) && level >= 0 &&
               level <= 1000 && end && end != value->valuestring && !*end &&
               at > 0 && at <= now + 30 && now - at <= 1200;
  if (valid) {
    w->valid = true;
    w->level_m_igld85 = (float)level;
    w->level_observed_at_utc = at;
    snprintf(w->observed_utc, sizeof(w->observed_utc), "%s",
             stamp->valuestring);
    copy(cJSON_GetObjectItemCaseSensitive(r, "metadata"), "name",
         w->station_name, sizeof(w->station_name));
  }
  cJSON_Delete(r);
  return valid;
}
int maritime_ais_frames_append(maritime_ais_frames_t *s, unsigned op,
                               size_t offset, size_t payload, const char *bytes,
                               size_t length, bool final) {
  if (!s || !s->bytes)
    return -1;
  if (op != 0 && op != 1 && op != 2)
    return 0; // Control frames may interleave fragments.
  if (offset == 0) {
    if (op == 1 || op == 2) {
      s->used = 0;
      s->active = true;
    } else if (!s->active)
      return -1;
    s->frame_received = 0;
    s->frame_length = payload;
    s->final_frame = final;
  }
  if (!s->active || payload != s->frame_length || offset != s->frame_received ||
      s->used > MARITIME_AIS_FRAME_LIMIT ||
      length > MARITIME_AIS_FRAME_LIMIT - s->used ||
      payload > MARITIME_AIS_FRAME_LIMIT || offset > payload ||
      length > payload - offset || (length && !bytes)) {
    s->active = false;
    s->used = 0;
    return -1;
  }
  if (length)
    memcpy(s->bytes + s->used, bytes, length);
  s->used += length;
  s->frame_received += length;
  if (s->frame_received == payload && s->final_frame) {
    s->bytes[s->used] = 0;
    s->active = false;
    return 1;
  }
  return 0;
}

bool maritime_snapshot_upgrade(maritime_snapshot_t *s, size_t size) {
  if (!s)
    return false;
  size_t legacy = sizeof(*s) - 2 * sizeof(maritime_waterway_t);
  if (size == legacy && s->schema_version == 1) {
    memmove((char *)s + offsetof(maritime_snapshot_t, passages),
            (char *)s + offsetof(maritime_snapshot_t, waterways) +
                3 * sizeof(maritime_waterway_t),
            sizeof(*s) - offsetof(maritime_snapshot_t, passages));
    memset(&s->waterways[3], 0, 2 * sizeof(maritime_waterway_t));
    s->schema_version = 2;
  }
  if ((size != sizeof(*s) && size != legacy) || s->schema_version != 2 ||
      s->vessel_count > MARITIME_MAX_VESSELS ||
      s->passage_count > MARITIME_MAX_PASSAGES ||
      s->fleet_count > MARITIME_MAX_FLEET)
    return false;
  for (unsigned i = 0; i < s->vessel_count; i++) {
    const maritime_vessel_t *v = &s->vessels[i];
    if (v->mmsi < 100000000 || v->mmsi > 999999999 ||
        !memchr(v->name, 0, sizeof(v->name)) ||
        !memchr(v->call_sign, 0, sizeof(v->call_sign)) ||
        !memchr(v->destination, 0, sizeof(v->destination)))
      return false;
  }
  for (unsigned i = 0; i < 5; i++)
    if (!memchr(s->waterways[i].station_name, 0,
                sizeof(s->waterways[i].station_name)) ||
        !memchr(s->waterways[i].observed_utc, 0,
                sizeof(s->waterways[i].observed_utc)))
      return false;
  return true;
}
