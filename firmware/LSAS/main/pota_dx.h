#pragma once
#include "cJSON.h"
#include "pota_history.h"
#include <stddef.h>
#define PD_ENTITIES 512
#define PD_PAGE 5
#define PD_MAX_BODY (512U * 1024U)
typedef struct {
  char name[80];
  unsigned parks, qsos;
} pd_entity_t;
typedef struct {
  char reference[PH_REF], name[96];
  unsigned qsos;
  uint16_t entity;
  char region[48];
  float latitude, longitude;
  bool coordinates, metadata_checked, metadata_available;
} pd_park_t;
typedef struct {
  char station[20];
  ph_role_t role;
  int64_t updated;
  unsigned entities, parks, qsos;
  pd_entity_t entity[PD_ENTITIES];
  pd_park_t *park;
} pd_snapshot_t;
typedef struct {
  char station[20], search[80], selected[80];
  ph_role_t role;
  unsigned sort, page, contact_page;
  bool park_mode;
  ph_query_t park_query;
} pd_query_t;
typedef struct {
  unsigned revision, entities, parks, qsos, matched, page, rows, official_total;
  bool busy, loaded, stale, failed, award_known;
  ph_role_t role;
  char station[20], selected[80], message[192];
  int64_t updated;
  pd_entity_t entity[PD_PAGE], selection;
  int64_t retry_us;
  bool retry_network;
  ph_linked_page_t contacts;
} pd_view_t;
/* Decode only real credited park summaries. No invented QSO-level records. */
bool pd_decode(const cJSON *data, const char *station, ph_role_t role,
               int64_t updated, pd_snapshot_t *out, char *error, size_t n);
void pd_clear(pd_snapshot_t *s);
void pd_select(const pd_snapshot_t *s, const pd_query_t *q, pd_view_t *v);
bool pd_refs(const pd_snapshot_t *s, const char *entity, char (**refs)[PH_REF],
             unsigned *n);

bool pd_retry_ready(const pd_view_t *view, int64_t monotonic_us);

/* Authenticated park list; QRZ is only a separate exact-reference QSO join. */
void pd_select_parks(const pd_snapshot_t *, const ph_query_t *, ph_view_t *);
