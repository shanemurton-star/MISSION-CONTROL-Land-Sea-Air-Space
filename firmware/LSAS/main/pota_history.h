#pragma once
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
_Static_assert(UINT_MAX == 0xffffffffU,
               "History counters require 32-bit unsigned");
#define PH_PAGE 6
#define PH_CONTACT_PAGE 6
#define PH_MAX_PARKS 10000U
#define PH_MAX_RELATIONS 100000U
#define PH_REF 20
#define PH_MAP_POINTS 1024
typedef struct {
  float latitude, longitude;
} ph_map_point_t;
/* Separate sidecar; never changes the persisted logbook schema or credit. */
typedef enum {
  PH_LOCAL_ADIF,
  PH_PARK_SUMMARY,
  PH_QRZ,
  PH_POTA_PROFILE,
  PH_POTA_ACCOUNT
} ph_source_t;
typedef enum { PH_HUNTED, PH_ACTIVATED, PH_BOTH } ph_role_t;
typedef enum { PH_LAST, PH_NAME, PH_REFERENCE, PH_CONTACTS } ph_sort_t;
typedef struct {
  char reference[PH_REF], name[96], region[48];
  unsigned contacts, first, last, head;
  double latitude, longitude;
  bool contacts_known, coordinates;
  uint8_t role;
} ph_park_t;
typedef struct {
  uint64_t id;
  unsigned date, time;
  char call[20], station[20], band[10], mode[16], submode[16], sent[8],
      received[8];
  bool minute_precision;
} ph_contact_t;
typedef struct {
  char station[20], search[80], region[48], selected[PH_REF];
  char band[10], mode[16];
  ph_source_t source;
  ph_role_t role;
  ph_sort_t sort;
  ph_role_t selected_role;
  unsigned page, contact_page;
  unsigned metric, selected_date, selected_award;
  bool map;
  unsigned geography; /* 0 all, 1 US programme, 2 outside US */
} ph_query_t;
typedef struct {
  char name[96], endorsements[768];
  unsigned id, granted, last_endorsed, endorsement_count;
  bool truncated;
} ph_award_t;
typedef struct {
  unsigned revision;
  bool busy, loaded, failed, partial, summary_only;
  char station[20], message[160], filename[112];
  ph_source_t source;
  unsigned metric;
  int64_t imported_at;
  unsigned parks, contacts, park_contacts, relations, regions, matched, page,
      contact_page, contact_total;
  bool contacts_known, regions_known, has_selected;
  unsigned row_count, contact_count;
  ph_park_t rows[PH_PAGE], selected;
  ph_contact_t contacts_page[PH_CONTACT_PAGE];
  unsigned activity_count, official_total, selected_mode_counts[3];
  bool official_total_known, selected_modes_known;
  char region_options[768];
  unsigned map_count, map_known, map_total;
  bool metadata_pending;
  ph_map_point_t map_points[PH_MAP_POINTS];
  unsigned award_total, endorsement_total, award_rows;
  bool award_selected;
  ph_award_t awards[PH_PAGE], selected_award;
} ph_view_t;
typedef struct {
  unsigned parsed, accepted, duplicates, unattributed, foreign, relations,
      parks;
} ph_import_report_t;
/* Pure file/index engine: caller owns the SD lease and runs outside LVGL. */
bool ph_reference(const char *input, char out[PH_REF]);
bool ph_station(const char *input, char out[20]);
bool ph_import(const char *directory, const char *station, ph_source_t source,
               FILE *input, int64_t now, ph_import_report_t *report,
               char *error, size_t error_size);
bool ph_merge_qrz(const char *directory, const char *station, FILE *input,
                  int64_t now, ph_import_report_t *report, char *error,
                  size_t error_size);
bool ph_metadata_next_missing(const char *directory, const char *station,
                              unsigned *cursor, char reference[PH_REF],
                              int64_t now);
bool ph_qrz_backfilled(const char *directory, const char *station);
bool ph_query(const char *directory, const ph_query_t *query, ph_view_t *view);
const char *ph_metric_title(unsigned metric);
const char *ph_metric_help(unsigned metric);

/* QRZ-linked QSO page for an exact, sorted official park-reference set.
 * Unique QSOs are deduplicated across multi-park relations. */
#define PH_LINKED_PAGE 5
typedef struct {
  ph_contact_t qso;
  char park[PH_REF];
  unsigned park_count;
} ph_linked_contact_t;
typedef struct {
  bool available, failed;
  unsigned total, page, rows;
  ph_linked_contact_t row[PH_LINKED_PAGE];
} ph_linked_page_t;
bool ph_linked_contacts(const char *directory, const char *station,
                        ph_role_t role, const char (*sorted_refs)[PH_REF],
                        unsigned references, unsigned page,
                        ph_linked_page_t *out);
