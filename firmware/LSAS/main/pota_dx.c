#include "pota_dx.h"
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#define allocate(n, s)                                                         \
  heap_caps_calloc(n, s, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#else
#define allocate(n, s) calloc(n, s)
#endif
static const char *str(const cJSON *j) {
  return cJSON_IsString(j) ? j->valuestring : "";
}
static bool number(const cJSON *v, unsigned *n) {
  if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) || v->valuedouble < 0 ||
      v->valuedouble > UINT_MAX || floor(v->valuedouble) != v->valuedouble)
    return false;
  *n = (unsigned)v->valuedouble;
  return true;
}
static const cJSON *field(const cJSON *row, const cJSON *columns,
                          const char *name) {
  if (cJSON_IsObject(row))
    return cJSON_GetObjectItemCaseSensitive(row, name);
  unsigned i = 0;
  const cJSON *c;
  cJSON_ArrayForEach(c, columns) {
    if (!strcmp(str(c), name))
      return cJSON_GetArrayItem(row, i);
    i++;
  }
  return NULL;
}
void pd_clear(pd_snapshot_t *s) {
  if (s) {
    free(s->park);
    memset(s, 0, sizeof(*s));
  }
}
static bool add(pd_snapshot_t *s, const cJSON *row, const cJSON *columns,
                const char *entity, const char **reason) {
#define REJECT(why)                                                            \
  do {                                                                         \
    *reason = why;                                                             \
    return false;                                                              \
  } while (0)
  if (!entity[0] || strlen(entity) >= 80)
    REJECT("POTA summary has no supported entity name");
  char ref[PH_REF];
  unsigned qsos, acts = 0;
  if (!ph_reference(str(field(row, columns, "reference")), ref))
    REJECT("POTA summary has an unsupported park reference");
  if (!number(field(row, columns, "qsos"), &qsos))
    REJECT("POTA summary has no numeric QSO credit count");
  if (s->role == PH_ACTIVATED &&
      !number(field(row, columns, "activations"), &acts))
    REJECT("POTA summary has no completed-activation count");
  /* Attempts without a completed activation do not earn Activator DX credit. */
  if (!qsos || (s->role == PH_ACTIVATED && !acts))
    return true;
  unsigned e = 0;
  while (e < s->entities && strcmp(s->entity[e].name, entity))
    e++;
  if (e == s->entities) {
    if (e == PD_ENTITIES)
      return false;
    snprintf(s->entity[e].name, 80, "%s", entity);
    s->entities++;
  }
  for (unsigned i = 0; i < s->parks; i++)
    if (s->park[i].entity == e && !strcmp(s->park[i].reference, ref))
      return s->park[i].qsos ==
             qsos; /* Multiple locations must not double-count a park. */
  if (s->parks == PH_MAX_PARKS || UINT_MAX - s->qsos < qsos ||
      UINT_MAX - s->entity[e].qsos < qsos)
    return false;
  pd_park_t *p = &s->park[s->parks++];
  p->entity = e;
  p->qsos = qsos;
  snprintf(p->reference, PH_REF, "%s", ref);
  const char *name = str(field(row, columns, "park"));
  if (!name[0])
    name = str(field(row, columns, "name"));
  snprintf(p->name, sizeof(p->name), "%s", name);
  s->entity[e].parks++;
  s->entity[e].qsos += qsos;
  s->qsos += qsos;
  return true;
#undef REJECT
}
bool pd_decode(const cJSON *data, const char *station, ph_role_t role,
               int64_t at, pd_snapshot_t *out, char *err, size_t n) {
  if (!out || !err || !n)
    return false;
  snprintf(err, n,
           "POTA entity summary format is unsupported; saved data retained");
  char call[20];
  if (!ph_station(station, call) || strcmp(call, station) ||
      (unsigned)role > PH_ACTIVATED || at <= 0)
    return false;
  pd_snapshot_t *s = allocate(1, sizeof(*s));
  if (!s)
    return false;
  snprintf(s->station, 20, "%s", station);
  s->role = role;
  s->updated = at;
  const cJSON *columns = cJSON_GetObjectItemCaseSensitive(data, "columns"),
              *locations = cJSON_GetObjectItemCaseSensitive(data, "locations");
  unsigned count = 0;
  bool ok = true;
  const char *reason =
      "POTA summary is incomplete, conflicting or exceeds its supported limits";
  if (cJSON_IsArray(data))
    count = cJSON_GetArraySize(data);
  else if (cJSON_IsObject(data) && cJSON_IsArray(columns) &&
           cJSON_IsArray(locations)) {
    const cJSON *l;
    cJSON_ArrayForEach(l, locations) {
      const cJSON *parks = cJSON_GetObjectItemCaseSensitive(l, "parks");
      if (!cJSON_IsArray(parks) ||
          !str(cJSON_GetObjectItemCaseSensitive(l, "entity"))[0]) {
        ok = false;
        break;
      }
      unsigned x = cJSON_GetArraySize(parks);
      if (x > PH_MAX_PARKS - count) {
        ok = false;
        break;
      }
      count += x;
    }
    const char *pagination[] = {"nextToken", "next", "hasMore", "truncated"};
    for (unsigned i = 0; i < 4; i++) {
      const cJSON *v = cJSON_GetObjectItemCaseSensitive(data, pagination[i]);
      if (v && !cJSON_IsNull(v) && !cJSON_IsFalse(v) &&
          !(cJSON_IsString(v) && !v->valuestring[0]))
        ok = false;
    }
  } else
    ok = false;
  if (count > PH_MAX_PARKS)
    ok = false;
  if (ok)
    s->park = allocate(count ? count : 1, sizeof(*s->park));
  if (!s->park)
    ok = false;
  if (ok && cJSON_IsArray(data)) {
    const cJSON *r;
    cJSON_ArrayForEach(r, data) {
      if (!cJSON_IsObject(r) ||
          !add(s, r, NULL, str(cJSON_GetObjectItemCaseSensitive(r, "entity")),
               &reason)) {
        ok = false;
        break;
      }
    }
  } else if (ok) {
    const cJSON *l;
    cJSON_ArrayForEach(l, locations) {
      const cJSON *r;
      cJSON_ArrayForEach(r, cJSON_GetObjectItemCaseSensitive(l, "parks")) {
        if (!cJSON_IsArray(r) ||
            !add(s, r, columns,
                 str(cJSON_GetObjectItemCaseSensitive(l, "entity")), &reason)) {
          ok = false;
          break;
        }
      }
      if (!ok)
        break;
    }
  }
  if (ok) {
    pd_clear(out);
    *out = *s;
    err[0] = 0;
  } else {
    snprintf(err, n, "%s; saved data retained", reason);
    free(s->park);
  }
  free(s);
  return ok;
}
static bool contains(const char *s, const char *q) {
  if (!q[0])
    return true;
  for (; *s; s++)
    if (!strncasecmp(s, q, strlen(q)))
      return true;
  return false;
}
void pd_select(const pd_snapshot_t *s, const pd_query_t *q, pd_view_t *v) {
  memset(v, 0, sizeof(*v));
  v->role = q->role;
  snprintf(v->station, 20, "%s", q->station);
  if (!s || !s->park || strcmp(s->station, q->station) || s->role != q->role)
    return;
  v->loaded = true;
  v->entities = s->entities;
  v->parks = s->parks;
  v->qsos = s->qsos;
  v->updated = s->updated;
  unsigned order[PD_ENTITIES], count = 0;
  for (unsigned i = 0; i < s->entities; i++)
    if (contains(s->entity[i].name, q->search)) {
      unsigned j = count;
      while (j) {
        const pd_entity_t *a = &s->entity[i], *b = &s->entity[order[j - 1]];
        int cmp = strcasecmp(a->name, b->name);
        if (q->sort == 1 && a->qsos != b->qsos)
          cmp = a->qsos > b->qsos ? -1 : 1;
        if (q->sort == 2 && a->parks != b->parks)
          cmp = a->parks > b->parks ? -1 : 1;
        if (cmp >= 0)
          break;
        order[j] = order[j - 1];
        j--;
      }
      order[j] = i;
      count++;
    }
  v->matched = count;
  v->page = count && q->page > (count - 1) / PD_PAGE ? (count - 1) / PD_PAGE
                                                     : q->page;
  if (!count)
    v->page = 0;
  unsigned selected = UINT_MAX;
  for (unsigned i = 0; i < count; i++)
    if (!strcmp(s->entity[order[i]].name, q->selected))
      selected = order[i];
  for (unsigned i = v->page * PD_PAGE; i < count && v->rows < PD_PAGE; i++)
    v->entity[v->rows++] = s->entity[order[i]];
  if (selected == UINT_MAX && v->rows) {
    snprintf(v->selected, 80, "%s", v->entity[0].name);
    v->selection = v->entity[0];
  } else if (selected != UINT_MAX) {
    snprintf(v->selected, 80, "%s", s->entity[selected].name);
    v->selection = s->entity[selected];
  }
}
static int refcmp(const void *a, const void *b) { return strcmp(a, b); }
bool pd_refs(const pd_snapshot_t *s, const char *entity, char (**refs)[PH_REF],
             unsigned *n) {
  if (!s || !entity || !refs || !n)
    return false;
  *refs = NULL;
  *n = 0;
  unsigned e = 0;
  while (e < s->entities && strcmp(s->entity[e].name, entity))
    e++;
  if (e == s->entities)
    return false;
  *refs = allocate(s->entity[e].parks ? s->entity[e].parks : 1, PH_REF);
  if (!*refs)
    return false;
  for (unsigned i = 0; i < s->parks; i++)
    if (s->park[i].entity == e)
      snprintf((*refs)[(*n)++], PH_REF, "%s", s->park[i].reference);
  qsort(*refs, *n, PH_REF, refcmp);
  return true;
}

bool pd_retry_ready(const pd_view_t *v, int64_t now) {
  return v && !v->busy && v->retry_us > 0 && now >= v->retry_us;
}

static void park_row(const pd_snapshot_t *s, unsigned i, ph_park_t *p) {
  const pd_park_t *r = &s->park[i];
  memset(p, 0, sizeof(*p));
  snprintf(p->reference, sizeof(p->reference), "%s", r->reference);
  snprintf(p->name, sizeof(p->name), "%s", r->name);
  snprintf(p->region, sizeof(p->region), "%.47s",
           r->region[0] ? r->region : s->entity[r->entity].name);
  p->contacts = r->qsos;
  p->contacts_known = true;
  p->role = s->role;
  p->coordinates = r->coordinates;
  p->latitude = r->latitude;
  p->longitude = r->longitude;
}
static int park_compare(const pd_snapshot_t *s, unsigned a, unsigned b,
                        ph_sort_t sort) {
  const pd_park_t *x = s->park + a, *y = s->park + b;
  if (sort == PH_CONTACTS && x->qsos != y->qsos)
    return x->qsos > y->qsos ? -1 : 1;
  if (sort == PH_NAME) {
    int c = strcasecmp(x->name[0] ? x->name : x->reference,
                       y->name[0] ? y->name : y->reference);
    if (c)
      return c;
  }
  return strcmp(x->reference, y->reference);
}
void pd_select_parks(const pd_snapshot_t *s, const ph_query_t *q,
                     ph_view_t *v) {
  memset(v, 0, sizeof(*v));
  v->source = PH_POTA_ACCOUNT;
  v->metric = q->metric;
  snprintf(v->station, sizeof(v->station), "%s", q->station);
  if (!s || !s->park || strcmp(s->station, q->station) || s->role != q->role)
    return;
  v->loaded = true;
  v->summary_only = true;
  v->contacts_known = true;
  v->parks = s->parks;
  v->contacts = v->park_contacts = s->qsos;
  v->imported_at = s->updated;
  v->official_total_known = true;
  v->official_total = s->parks;
  unsigned *order = allocate(s->parks ? s->parks : 1, sizeof(*order));
  if (!order) {
    v->failed = true;
    snprintf(v->message, sizeof(v->message),
             "Official park list memory unavailable; retry");
    return;
  }
  /* Deduplicate by reference across geographic groups; inconsistent credit must
   * be surfaced instead of choosing or adding conflicting provider values. */
  for (unsigned i = 0; i < s->parks; i++) {
    const pd_park_t *p = s->park + i;
    bool duplicate = false;
    for (unsigned j = 0; j < i; j++)
      if (!strcmp(p->reference, s->park[j].reference)) {
        if (p->qsos != s->park[j].qsos) {
          v->failed = true;
          v->loaded = false;
          snprintf(v->message, sizeof(v->message),
                   "POTA returned conflicting park totals; refresh required");
          free(order);
          return;
        }
        duplicate = true;
        break;
      }
    if (!p->metadata_available)
      v->metadata_pending = true;
    if (duplicate) {
      v->parks--;
      v->contacts -= p->qsos;
      v->park_contacts -= p->qsos;
      continue;
    }
    if (!contains(p->reference, q->search) && !contains(p->name, q->search) &&
        !contains(s->entity[p->entity].name, q->search))
      continue;
    if (q->region[0] && strcmp(q->region, p->region) &&
        strcmp(q->region, s->entity[p->entity].name))
      continue;
    if (q->geography &&
        ((q->geography == 1) != (!strncmp(p->reference, "US-", 3))))
      continue;
    unsigned at = v->matched;
    while (at && park_compare(s, i, order[at - 1], q->sort) < 0) {
      order[at] = order[at - 1];
      at--;
    }
    order[at] = i;
    v->matched++;
    v->map_total++;
    if (p->coordinates && isfinite(p->latitude) && isfinite(p->longitude) &&
        fabs(p->latitude) <= 90 && fabs(p->longitude) <= 180) {
      v->map_known++;
      if (v->map_count < PH_MAP_POINTS)
        v->map_points[v->map_count++] =
            (ph_map_point_t){p->latitude, p->longitude};
    }
  }
  v->official_total = v->parks;
  v->page = v->matched ? q->page > (v->matched - 1) / PH_PAGE
                             ? (v->matched - 1) / PH_PAGE
                             : q->page
                       : 0;
  unsigned selected = UINT_MAX;
  for (unsigned i = 0; i < v->matched; i++)
    if (!strcmp(s->park[order[i]].reference, q->selected))
      selected = order[i];
  for (unsigned i = v->page * PH_PAGE; i < v->matched && v->row_count < PH_PAGE;
       i++)
    park_row(s, order[i], &v->rows[v->row_count++]);
  if (selected == UINT_MAX && v->row_count) {
    v->selected = v->rows[0];
    v->has_selected = true;
  } else if (selected != UINT_MAX) {
    park_row(s, selected, &v->selected);
    v->has_selected = true;
  }
  snprintf(v->message, sizeof(v->message),
           "Official POTA parks / %u of %u matching parks located",
           v->map_known, v->map_total);
  free(order);
}
