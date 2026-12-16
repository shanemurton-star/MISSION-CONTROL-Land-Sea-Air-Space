#include "pota_history.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static FILE *strfile(const char *s) {
  FILE *f = tmpfile();
  assert(f);
  fputs(s, f);
  rewind(f);
  return f;
}
static const char *a = "<STATION_CALLSIGN:6>KF8EFV<CALL:5>N7JFB<QSO_DATE:8>"
                       "20261015<TIME_ON:4>0137<BAND:3>20M<MODE:3>FT8<POTA_REF:"
                       "15>US-0001,US-0002<MY_POTA_REF:7>US-0003<EOR>";
int main(int argc, char **argv) {
  char root[] = "/tmp/pota-history-test-XXXXXX";
  assert(mkdtemp(root));
  char error[160];
  ph_import_report_t report;
  ph_query_t q = {.role = PH_HUNTED};
  strcpy(q.station, "KF8EFV");
  ph_view_t v;
  char ref[20];
  assert(ph_reference(" k-1234 ", ref) && !strcmp(ref, "K-1234"));
  assert(!ph_reference("../US-1", ref));
  assert(!ph_reference("XXXXXXXXXXXXXXXXXXXXXXXXXX-1", ref));
  FILE *f = tmpfile();
  fputs(a, f);
  fputs(a, f);
  rewind(f);
  assert(ph_import(root, q.station, 0, f, 1800000000, &report, error,
                   sizeof(error)));
  fclose(f);
  assert(report.parks == 3 && report.relations == 3 && report.duplicates == 3);
  assert(ph_query(root, &q, &v) && v.parks == 2 && v.contacts == 1 &&
         v.contact_count == 1 && v.selected.contacts == 1 &&
         v.contacts_page[0].time == 13700 &&
         v.contacts_page[0].minute_precision);
  assert(!v.selected.coordinates && !v.regions_known);
  assert(!strcmp(v.contacts_page[0].call, "N7JFB"));
  q.role = PH_ACTIVATED;
  assert(ph_query(root, &q, &v) && v.parks == 1 && v.contacts == 1 &&
         !strcmp(v.rows[0].reference, "US-0003"));
  q.role = PH_BOTH;
  assert(ph_query(root, &q, &v) && v.parks == 3 && v.contacts == 1);
  f = strfile(
      "<STATION_CALLSIGN:6>KF8EFV<CALL:5>N7JFB<POTA_REF:7>US-1234<EOR>");
  assert(!ph_import(root, q.station, 0, f, 0, &report, error, sizeof(error)));
  fclose(f);
  assert(ph_query(root, &q, &v) && v.parks == 3);
  f = strfile("<CALL:5>N7JFB<STATION_CALLSIGN:4>W1AW<QSO_DATE:8>20261015<TIME_"
              "ON:4>0137<POTA_REF:7>US-1234<EOR>");
  assert(!ph_import(root, q.station, 0, f, 0, &report, error, sizeof(error)));
  fclose(f);
  assert(ph_query(root, &q, &v) && v.parks == 3);
  f = strfile("<CALL:999>truncated");
  assert(!ph_import(root, q.station, 0, f, 0, &report, error, sizeof(error)));
  fclose(f);
  assert(ph_query(root, &q, &v) && v.parks == 3);
  strcpy(q.station, "W1AW");
  assert(!ph_query(root, &q, &v) && !v.loaded);
  strcpy(q.station, "KF8EFV");
  q.source = PH_PARK_SUMMARY;
  q.role = PH_HUNTED;
  const char *summary =
      "{\"format\":\"mission-control-park-summary\",\"schema\":1,\"station\":"
      "\"KF8EFV\",\"completeness\":\"partial\"}\n{\"reference\":\"US-0001\","
      "\"role\":\"hunted\",\"name\":\"Long Park – "
      "forêt\",\"region\":\"Michigan\",\"contacts\":12,\"latitude\":42.1,"
      "\"longitude\":-83.2,\"first_date\":20241001,\"last_date\":20261113}\n{"
      "\"reference\":\"K-0001\",\"role\":\"hunted\"}\n";
  f = strfile(summary);
  assert(ph_import(root, q.station, 1, f, 1800000001, &report, error,
                   sizeof(error)));
  fclose(f);
  assert(ph_query(root, &q, &v) && v.parks == 2 && v.summary_only &&
         !v.contacts_known && v.contact_count == 0);
  assert(v.has_selected && v.selected.coordinates && v.selected.contacts == 12);
  strcpy(q.search, "forêt");
  assert(ph_query(root, &q, &v) && v.matched == 1);
  strcpy(q.region, "Ohio");
  assert(ph_query(root, &q, &v) && v.matched == 0 && !v.has_selected);
  q.region[0] = q.search[0] = 0;
  f = strfile("{\"schema\":1}\n");
  assert(!ph_import(root, q.station, 1, f, 0, &report, error, sizeof(error)));
  fclose(f);
  assert(ph_query(root, &q, &v) && v.parks == 2);
  // Summary metadata enriches names/coordinates only; never replaces local
  // dates/counts.
  q.source = PH_LOCAL_ADIF;
  q.role = PH_HUNTED;
  strcpy(q.selected, "US-0001");
  assert(ph_query(root, &q, &v) && v.selected.contacts == 1 &&
         v.selected.first == 20261015 && v.selected.coordinates &&
         strstr(v.selected.name, "forêt"));
  strcpy(q.band, "40M");
  assert(ph_query(root, &q, &v) && v.contact_total == 0);
  strcpy(q.band, "20M");
  strcpy(q.mode, "FT8");
  assert(ph_query(root, &q, &v) && v.contact_total == 1);
  q.band[0] = q.mode[0] = q.selected[0] = 0;
  // A successful second generation plus corrupt/incomplete inactive files
  // recovers the earlier generation.
  f = strfile(a);
  assert(ph_import(root, q.station, 0, f, 1800000003, &report, error,
                   sizeof(error)));
  fclose(f);
  assert(ph_query(root, &q, &v) && v.contacts == 1);
  char broken[512];
  snprintf(broken, sizeof(broken), "%s/KF8EFV-local-1.ph1", root);
  f = fopen(broken, "r+b");
  assert(f);
  assert(!fseek(f, 96 + 20, SEEK_SET));
  fputc('!', f);
  fclose(f);
  assert(ph_query(root, &q, &v) && v.contacts == 1 && v.parks == 2);
  snprintf(broken, sizeof(broken), "%s/KF8EFV-local-1.ph1.tmp", root);
  f = fopen(broken, "wb");
  assert(f);
  fputs("interrupted import", f);
  fclose(f);
  assert(ph_query(root, &q, &v) && v.parks == 2);
  f = strfile("");
  assert(!ph_import(root, q.station, 0, f, 0, &report, error, sizeof(error)));
  fclose(f);
  assert(ph_query(root, &q, &v) && v.parks == 2);
  // Scale: actual 10,000-park/100,000-relation path, source-scoped dedupe.
  if (argc > 1 && !strcmp(argv[1], "--capacity")) {
    f = tmpfile();
    for (unsigned i = 0; i < 100000; i++)
      fprintf(
          f,
          "<STATION_CALLSIGN:6>KF8EFV<CALL:5>N7JFB<QSO_DATE:8>20261113<TIME_ON:"
          "6>%02u%02u%02u<BAND:3>20M<MODE:3>SSB<POTA_REF:8>US-%05u<EOR>",
          (i / 3600) % 24, (i / 60) % 60, i % 60, i % 10000);
    rewind(f);
    assert(ph_import(root, "KF8EFV", 0, f, 1800000002, &report, error,
                     sizeof(error)));
    fclose(f);
    assert(report.parks == 10000 && report.relations == 100000);
    q.source = 0;
    q.role = PH_HUNTED;
    q.page = 1666;
    assert(ph_query(root, &q, &v) && v.parks == 10000 && v.row_count == 4 &&
           v.matched == 10000);
  }
  puts("POTA history PASS: operator/role separation, P2P/multipark/dedupe, UTC "
       "precision, unknowns, partial summaries, filter, previous-generation "
       "retention and missing scopes.");
}
