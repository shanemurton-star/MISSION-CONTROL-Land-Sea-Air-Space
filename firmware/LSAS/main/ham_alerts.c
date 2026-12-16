#include "ham_alerts.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
static bool fresh(int64_t at, int64_t now, int ttl) {
  return now > 1704067200 && at > 0 && at <= now + 30 && now - at <= ttl;
}
void ham_alert_defaults(ham_alert_config_t *c) {
  memset(c, 0, sizeof(*c));
  c->bands = 0x7ff;
  c->modes = 255;
  c->radius_km = 25;
  c->dwell_seconds = 60;
  c->cooldown_seconds = 900;
  c->quiet_hours = true;
  c->quiet_start = 22;
  c->quiet_end = 7;
}
bool ham_alert_config_valid(const ham_alert_config_t *c) {
  return c && c->rules < (1U << HAM_ALERT_KIND_COUNT) && c->bands &&
         c->bands <= 0x7ff && c->modes && c->radius_km >= 1 &&
         c->radius_km <= 1000 && c->dwell_seconds >= 30 &&
         c->dwell_seconds <= 600 && c->cooldown_seconds >= 300 &&
         c->cooldown_seconds <= 3600 && c->quiet_start < 24 &&
         c->quiet_end < 24 &&
         memchr(c->watched_call, 0, sizeof(c->watched_call));
}
bool ham_alert_quiet(const ham_alert_config_t *c, unsigned h) {
  if (!c || !c->quiet_hours)
    return false;
  if (c->quiet_start == c->quiet_end)
    return true;
  return c->quiet_start < c->quiet_end
             ? h >= c->quiet_start && h < c->quiet_end
             : h >= c->quiet_start || h < c->quiet_end;
}
static uint32_t hash(const char *s, uint32_t h) {
  for (; *s; s++) {
    unsigned char c = *s;
    if (c >= 'a' && c <= 'z')
      c -= 32;
    h = (h ^ c) * 16777619U;
  }
  return h;
}
static void offer(ham_alert_state_t *s, ham_alert_kind_t k, const char *id,
                  const char *ctx, const char *band, const char *mode,
                  int64_t at, int64_t now) {
  if (!(s->config.rules & (1U << k)) ||
      !fresh(at, now, k == HAM_ALERT_SOLAR ? 3600 : 900))
    return;
  uint32_t key =
      hash(id, hash(ctx, hash(band, hash(mode, 2166136261U ^ (unsigned)k))));
  if (!key)
    key = 1;
  unsigned ledger = HAM_ALERT_LEDGER_MAX;
  for (unsigned i = 0; i < HAM_ALERT_LEDGER_MAX; i++)
    if (s->ledger[i].key == key) {
      if (at <= s->ledger[i].observed_at ||
          now - s->ledger[i].created_at < s->config.cooldown_seconds)
        return;
      ledger = i;
      break;
    }
  if (ledger == HAM_ALERT_LEDGER_MAX)
    for (unsigned i = 0; i < HAM_ALERT_LEDGER_MAX; i++)
      if (!s->ledger[i].key || s->ledger[i].expires_at < now) {
        ledger = i;
        break;
      }
  if (ledger == HAM_ALERT_LEDGER_MAX) {
    if (s->suppressed < UINT32_MAX)
      s->suppressed++;
    return;
  }
  s->ledger[ledger].key = key;
  s->ledger[ledger].created_at = now;
  s->ledger[ledger].observed_at = at;
  int ttl = k == HAM_ALERT_SOLAR ? 3600 : 900;
  s->ledger[ledger].expires_at =
      now +
      (ttl > s->config.cooldown_seconds ? ttl : s->config.cooldown_seconds);
  unsigned n = HAM_ALERT_MAX;
  for (unsigned i = 0; i < s->count; i++)
    if (s->entries[i].id == key) {
      n = i;
      break;
    }
  if (n == HAM_ALERT_MAX) {
    n = s->count < HAM_ALERT_MAX ? s->count++ : 0;
    if (n == 0 && s->count == HAM_ALERT_MAX)
      for (unsigned i = 1; i < s->count; i++)
        if (s->entries[i].created_at < s->entries[n].created_at)
          n = i;
  }
  ham_alert_t *e = &s->entries[n];
  memset(e, 0, sizeof(*e));
  e->id = key;
  e->kind = k;
  e->observed_at = at;
  e->created_at = now;
  snprintf(e->identity, sizeof(e->identity), "%s", id);
  snprintf(e->context, sizeof(e->context), "%s", ctx);
  snprintf(e->band, sizeof(e->band), "%s", band);
  snprintf(e->mode, sizeof(e->mode), "%s", mode);
  s->revision++;
}
void ham_alert_expire(ham_alert_state_t *s, int64_t now) {
  if (!s || now <= 1704067200)
    return;
  unsigned n = 0;
  for (unsigned i = 0; i < s->count && i < HAM_ALERT_MAX; i++) {
    ham_alert_t e = s->entries[i];
    int ttl = e.kind == HAM_ALERT_SOLAR ? 3600 : 900;
    if (e.created_at > now || fresh(e.created_at, now,
              ttl > s->config.cooldown_seconds ? ttl
                                               : s->config.cooldown_seconds))
      s->entries[n++] = e;
  }
  if (n != s->count)
    s->revision++;
  s->count = n;
}
static bool allowed(const ham_alert_config_t *c, const char *band,
                    uint8_t mode) {
  static const char *names[] = {"160m", "80m", "60m", "40m", "30m", "20m",
                                "17m",  "15m", "12m", "10m", "6m"};
  for (unsigned i = 0; i < 11; i++)
    if (!strcasecmp(band, names[i]))
      return (c->bands & (1U << i)) && (c->modes & mode);
  return false;
}
static uint8_t mode_bit(const char *m) {
  const char *names[] = {"FT8", "FT4", "JS8", "WSPR", "PSK", "RTTY", "CW"};
  for (unsigned i = 0; i < 7; i++)
    if (!strcasecmp(m, names[i]))
      return 1U << i;
  return RADIO_MODE_OTHER;
}
void ham_alert_evaluate(ham_alert_state_t *s, const radio_spots_result_t *spots,
                        const logbook_stats_t *stats, const pota_result_t *pota,
                        const solar_result_t *solar, int64_t now) {
  if (!s)
    return;
  ham_alert_expire(s, now);
  for (unsigned i = 0; i < s->count; i++)
    if (s->entries[i].kind == HAM_ALERT_GRID &&
        !strncmp(s->entries[i].context, "Unlogged grid ", 14)) {
      char grid[5] = {0};
      memcpy(grid, s->entries[i].context + 14, 4);
      if (ham_contact_grid_status(stats, grid) == 1 &&
          !s->entries[i].dismissed) {
        s->entries[i].dismissed = true;
        s->revision++;
      }
    }
  if (spots && spots->status == RADIO_SPOTS_CURRENT &&
      spots->snapshot.schema_version &&
      fresh(spots->snapshot.fetched_at_utc, now, 900))
    for (unsigned i = 0; i < spots->snapshot.spot_count && i < RADIO_SPOT_MAX;
         i++) {
      const radio_spot_t *p = &spots->snapshot.spots[i];
      if (!p->sender[0] || !allowed(&s->config, p->band, p->mode_bit) ||
          !fresh(p->reported_at_utc, now, 900))
        continue;
      if (ham_contact_grid_status(stats, p->sender_grid) == 0) {
        char ctx[64];
        snprintf(ctx, sizeof(ctx), "Unlogged grid %.4s / PSK observation",
                 p->sender_grid);
        offer(s, HAM_ALERT_GRID, p->sender, ctx, p->band, p->mode,
              p->reported_at_utc, now);
      }
      if (s->config.watched_call[0] &&
          !strcasecmp(p->sender, s->config.watched_call))
        offer(s, HAM_ALERT_WATCHED, p->sender, "Watched call / PSK observation",
              p->band, p->mode, p->reported_at_utc, now);
    }
  if (pota && pota->snapshot.schema_version && pota->status == POTA_CURRENT &&
      fresh(pota->snapshot.fetched_at_utc, now, 900))
    for (unsigned i = 0; i < pota->snapshot.spot_count && i < POTA_MAX_SPOTS;
         i++) {
      const pota_spot_t *p = &pota->snapshot.spots[i];
      char *end;
      double khz = strtod(p->frequency, &end);
      float mhz = khz / 1000;
      const float edges[][2] = {{1.8, 2},   {3.5, 4},   {5, 5.5},   {7, 7.3},
                                {10, 10.2}, {14, 14.4}, {18, 18.2}, {21, 21.5},
                                {24, 25},   {28, 30},   {50, 54}};
      const char *bands[] = {"160m", "80m", "60m", "40m", "30m", "20m",
                             "17m",  "15m", "12m", "10m", "6m"};
      int b = -1;
      for (unsigned n = 0; n < 11; n++)
        if (mhz >= edges[n][0] && mhz <= edges[n][1])
          b = n;
      if (b < 0 || end == p->frequency || !p->activator[0] ||
          !p->reference[0] || !allowed(&s->config, bands[b], mode_bit(p->mode)))
        continue;
      char ctx[64];
      snprintf(ctx, sizeof(ctx), "POTA %.19s / feed-listed activity",
               p->reference);
      offer(s, HAM_ALERT_POTA, p->activator, ctx, bands[b], p->mode,
            pota->snapshot.fetched_at_utc, now);
    }
  if (solar && solar->snapshot.schema_version &&
      solar->status == SOLAR_CURRENT &&
      fresh(solar->snapshot.fetched_at_utc, now, 3600)) {
    uint8_t cat[] = {solar->snapshot.radio_blackout,
                     solar->snapshot.radiation_storm,
                     solar->snapshot.geomagnetic_storm};
    const char *name[] = {"Radio blackout", "Radiation storm",
                          "Geomagnetic storm"};
    for (unsigned i = 0; i < 3; i++) {
      if (s->solar_initialized && cat[i] != s->solar_categories[i] &&
          cat[i] <= 5) {
        char ctx[64];
        snprintf(ctx, sizeof(ctx), "%s %u -> %u / NOAA", name[i],
                 s->solar_categories[i], cat[i]);
        offer(s, HAM_ALERT_SOLAR, "SOLAR CONDITIONS", ctx, "", "",
              solar->snapshot.fetched_at_utc, now);
      }
      s->solar_categories[i] = cat[i];
    }
    s->solar_initialized = true;
  }
}
void ham_alert_aprs(ham_alert_state_t *s, const aprs_observation_t *o,
                    double km, int64_t now) {
  if (!s || !o || !o->identity[0] || !o->has_position ||
      !isfinite(o->latitude) || !isfinite(o->longitude) ||
      fabs(o->latitude) > 90 || fabs(o->longitude) > 180 ||
      !fresh(o->heard_at_utc, now, 300) || !isfinite(km) || km < 0)
    return;
  unsigned slot = HAM_ALERT_FENCES;
  for (unsigned i = 0; i < HAM_ALERT_FENCES; i++)
    if (!strcasecmp(s->fences[i].identity, o->identity)) {
      slot = i;
      break;
    }
  if (slot == HAM_ALERT_FENCES)
    for (unsigned i = 0; i < HAM_ALERT_FENCES; i++)
      if (!s->fences[i].identity[0] ||
          now - s->fences[i].last_position > 3600) {
        slot = i;
        memset(&s->fences[i], 0, sizeof(s->fences[i]));
        snprintf(s->fences[i].identity, 20, "%s", o->identity);
        break;
      }
  if (slot == HAM_ALERT_FENCES)
    return;
  ham_alert_fence_t *f = &s->fences[slot];
  if (o->heard_at_utc <= f->last_position)
    return;
  bool inside = km <= s->config.radius_km;
  bool gap = f->last_position && o->heard_at_utc - f->last_position > 300;
  f->last_position = o->heard_at_utc;
  if (!f->initialized || gap) {
    f->initialized = true;
    f->inside = f->candidate = inside;
    f->candidate_at = 0;
    return;
  }
  // A 10% hysteresis band prevents GPS jitter around the configured radius.
  if ((f->inside && km < s->config.radius_km * 1.1) ||
      (!f->inside && km > s->config.radius_km * .9)) {
    f->candidate_at = 0;
    return;
  }
  if (f->candidate_at == 0 || f->candidate != inside) {
    f->candidate = inside;
    f->candidate_at = o->heard_at_utc;
    return;
  }
  if (o->heard_at_utc - f->candidate_at < s->config.dwell_seconds)
    return;
  f->inside = inside;
  f->candidate_at = 0;
  char ctx[64];
  snprintf(ctx, sizeof(ctx), "Favorite %s %u km radius / APRS-IS",
           inside ? "entered" : "left", s->config.radius_km);
  offer(s, inside ? HAM_ALERT_ARRIVAL : HAM_ALERT_DEPARTURE, o->identity, ctx,
        "", "", o->heard_at_utc, now);
}
unsigned ham_alert_unread(const ham_alert_state_t *s) {
  unsigned n = 0;
  if (s)
    for (unsigned i = 0; i < s->count && i < HAM_ALERT_MAX; i++)
      if (!s->entries[i].read && !s->entries[i].dismissed)
        n++;
  return n;
}
bool ham_alert_offer_spot(ham_alert_state_t *s,uint32_t key,const char *call,
 const char *context,const char *band,const char *mode,int64_t at,int64_t now){
 if(!s||!key||!call||!context||!band||!mode||!fresh(at,now,300))return false;
 unsigned slot=HAM_ALERT_LEDGER_MAX;
 for(unsigned i=0;i<HAM_ALERT_LEDGER_MAX;i++)if(s->ledger[i].key==key){if(at<=s->ledger[i].observed_at)return false;slot=i;break;}
 if(slot==HAM_ALERT_LEDGER_MAX)for(unsigned i=0;i<HAM_ALERT_LEDGER_MAX;i++)if(!s->ledger[i].key||s->ledger[i].expires_at<now){slot=i;break;}
 if(slot==HAM_ALERT_LEDGER_MAX){s->suppressed++;return false;}
 s->ledger[slot].key=key;s->ledger[slot].observed_at=at;s->ledger[slot].created_at=now;s->ledger[slot].expires_at=now+3600;
 bool full=s->count>=HAM_ALERT_MAX;unsigned row=full?0:s->count++;
 if(full)for(unsigned i=1;i<s->count;i++)if(s->entries[i].created_at<s->entries[row].created_at)row=i;
 ham_alert_t *e=s->entries+row;memset(e,0,sizeof(*e));e->id=key;e->kind=HAM_ALERT_WATCHED;e->observed_at=at;e->created_at=now;
 snprintf(e->identity,sizeof(e->identity),"%s",call);snprintf(e->context,sizeof(e->context),"%s",context);snprintf(e->band,sizeof(e->band),"%s",band);snprintf(e->mode,sizeof(e->mode),"%s",mode);s->revision++;return true;
}
void ham_alert_pota_event(ham_alert_state_t *s,const char *call,const char *park,
 const char *band,const char *mode,int64_t event,int64_t now){
 if(!s||!call||!park||!allowed(&s->config,band,mode_bit(mode))||!fresh(event,now,300))return;
 char context[64];snprintf(context,sizeof(context),"POTA %.19s / provider event",park);offer(s,HAM_ALERT_POTA,call,context,band,mode,event,now);
}
