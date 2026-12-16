#pragma once
#include "pota_history.h"
/* Nonblocking, coalesced worker requests. No SD/network work from UI callbacks.
 */
void pota_history_request(const ph_query_t *query, bool import_file);
bool pota_history_copy(ph_view_t *view);

typedef struct {
  unsigned revision, metadata_revision;
  bool busy, fetching, configured;
  int64_t next_check;
  char message[144];
} ph_sync_status_t;
bool pota_history_sync_status(ph_sync_status_t *out);
