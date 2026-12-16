#include "pota_history.h"
#include "pota_park_metadata.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static FILE *input(const char *s) {
  FILE *f = tmpfile();
  assert(f);
  fputs(s, f);
  rewind(f);
  return f;
}
static const char *first = "<STATION_CALLSIGN:6>KF8EFV<CALL:5>N7JFB<QSO_DATE:8>"
                           "20261113<TIME_ON:4>0137<BAND:3>20M<MODE:3>FT8<POTA_"
                           "REF:15>US-0001,US-0002<MY_POTA_REF:7>US-0003<EOR>";
static const char *second =
    "<STATION_CALLSIGN:6>KF8EFV<CALL:5>N7JFB<QSO_DATE:8>20261118<TIME_ON:4>"
    "1400<BAND:3>40M<MODE:2>CW<POTA_REF:7>US-0004<EOR>";
int main(int argc, char **argv) {
  char dir[] = "/tmp/pota-qrz-XXXXXX";
  assert(mkdtemp(dir));
  ph_import_report_t report;
  char error[160];
  ph_query_t q = {.source = PH_QRZ, .role = PH_HUNTED};
  strcpy(q.station, "KF8EFV");
  ph_view_t v;
  assert(!ph_qrz_backfilled(dir, q.station));
  FILE *f = input(first);
  assert(ph_import(dir, q.station, PH_QRZ, f, 1800000000, &report, error,
                   sizeof(error)));
  fclose(f);
  assert(ph_qrz_backfilled(dir, q.station));
  assert(ph_query(dir, &q, &v) && v.parks == 2 && v.contacts == 1);
  for (unsigned i = 0; i < 2; i++) {
    f = input(second);
    assert(ph_merge_qrz(dir, q.station, f, 1800000001, &report, error,
                        sizeof(error)));
    fclose(f);
    assert(ph_query(dir, &q, &v) && v.parks == 3 && v.contacts == 2 &&
           ph_qrz_backfilled(dir, q.station));
  }
  f = input("<STATION_CALLSIGN:6>KF8EFV<CALL:5>N7JFB<QSO_DATE:8>20261118<TIME_"
            "ON:4>1500<EOR>");
  assert(ph_merge_qrz(dir, q.station, f, 1800000002, &report, error,
                      sizeof(error)));
  fclose(f);
  assert(ph_query(dir, &q, &v) && v.parks == 3 && v.contacts == 2);
  f = input("<CALL:99>broken");
  assert(!ph_merge_qrz(dir, q.station, f, 1800000003, &report, error,
                       sizeof(error)));
  fclose(f);
  assert(ph_query(dir, &q, &v) && v.parks == 3);
  // Full resync replaces stale QRZ-only attribution; independent manual
  // datasets remain separate.
  f = input(second);
  assert(ph_import(dir, q.station, PH_QRZ, f, 1800000004, &report, error,
                   sizeof(error)));
  fclose(f);
  assert(ph_query(dir, &q, &v) && v.parks == 1 && v.contacts == 1 &&
         !strcmp(v.selected.reference, "US-0004"));
  q.source = PH_LOCAL_ADIF;
  assert(!ph_query(dir, &q, &v));
  q.source = PH_QRZ;
  f = input("");
  assert(ph_import(dir, q.station, PH_QRZ, f, 1800000005, &report, error,
                   sizeof(error)));
  fclose(f);
  assert(ph_qrz_backfilled(dir, q.station) && ph_query(dir, &q, &v) &&
         v.loaded && v.parks == 0 && v.contacts == 0);
  if (argc > 1) {
    f = fopen(argv[1], "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    assert(n < 8192);
    rewind(f);
    char *json = calloc(n + 1, 1);
    assert(fread(json, 1, n, f) == (size_t)n);
    fclose(f);
    assert(ph_metadata_store(dir, "US-2958", json, 1800000000));
    ph_park_t park;
    int64_t stamp;
    assert(ph_metadata_get(dir, "US-2958", &park, &stamp) &&
           strstr(park.name, "Montgomery Bell") &&
           !strcmp(park.region, "Tennessee") && park.latitude == 36.0912 &&
           park.longitude == -87.2807 && stamp == 1800000000);
    assert(!ph_metadata_store(dir, "US-0004", json, 0));
    free(json);
  }
  assert(!ph_metadata_store(dir, "US-2958",
                            "{\"reference\":\"US-2958\",\"name\":\"X\","
                            "\"latitude\":999,\"longitude\":0}",
                            0));
  assert(ph_metadata_store(dir, "US-0004",
                           "{\"reference\":\"US-0004\",\"name\":\"Name without "
                           "a point\",\"latitude\":null,\"longitude\":null}",
                           1800000000));
  ph_park_t unknown;
  assert(ph_metadata_get(dir, "US-0004", &unknown, NULL) &&
         !unknown.coordinates);
  puts("QRZ POTA PASS: automatic-source backfill marker, incremental "
       "union/idempotence, unattributed preservation, failed merge recovery, "
       "full replacement, scope separation, empty-source truth and verified "
       "POTA park metadata.");
}
