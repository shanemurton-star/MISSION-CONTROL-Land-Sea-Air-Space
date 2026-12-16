#pragma once
#include "pota_history.h"
#define PC_PROGRAMS 512
/* Provider-listed park totals; not an assertion of present access/eligibility.
 */
typedef struct {
  unsigned us, outside, count;
  char prefixes[PC_PROGRAMS][8];
  unsigned totals[PC_PROGRAMS];
} pota_catalogue_t;
bool pota_catalogue_parse(const char *json, pota_catalogue_t *out);
bool ph_hunted_counts(const char *directory, const char *station,
                      const pota_catalogue_t *catalogue, unsigned *us,
                      unsigned *outside, unsigned *unmatched);
typedef struct {
  char station[20];
  unsigned us, outside, unknown, us_possible, outside_possible, revision;
  bool history_loaded, catalogue_loaded;
  int64_t catalogue_at;
  char message[128];
} pota_coverage_t;
#ifdef ESP_PLATFORM
void pota_coverage_request(const char *station);
bool pota_coverage_copy(const char *station, pota_coverage_t *out);
#endif
