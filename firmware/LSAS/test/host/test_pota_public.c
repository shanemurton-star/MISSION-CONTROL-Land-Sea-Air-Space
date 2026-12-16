#include "pota_catalogue.h"
#include "pota_public_activity.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static char *readall(const char *path) {
  FILE *f = fopen(path, "rb");
  assert(f);
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  char *s = calloc(n + 1, 1);
  assert(fread(s, 1, n, f) == (size_t)n);
  fclose(f);
  return s;
}
int main(int argc, char **argv) {
  assert(argc == 3);
  char dir[] = "/tmp/pota-public-XXXXXX";
  assert(mkdtemp(dir));
  char *raw = readall(argv[1]);
  ph_query_t q = {.source = PH_POTA_PROFILE, .metric = 4, .role = PH_ACTIVATED};
  strcpy(q.station, "KF8EFV");
  ph_view_t v;
  assert(ph_public_activity_parse(dir, &q, raw, &v));
  assert(v.loaded && v.activity_count == 1 && v.parks == 1 &&
         v.contacts == 11 && !v.partial);
  assert(v.summary_only && v.contact_count == 0 &&
         v.selected.last == 20261017 &&
         !strcmp(v.selected.reference, "US-1537"));
  assert(v.selected_modes_known && v.selected_mode_counts[1] == 11);
  assert(v.official_total_known && v.official_total == 1);
  strcpy(q.search, "NO MATCH");
  assert(ph_public_activity_parse(dir, &q, raw, &v) && !v.matched &&
         !v.has_selected);
  q.search[0] = 0;
  strcpy(q.station, "OTHER");
  assert(!ph_public_activity_parse(dir, &q, raw, &v));
  strcpy(q.station, "KF8EFV");
  assert(!ph_public_activity_parse(dir, &q, "null", &v));
  assert(!ph_public_activity_parse(
      dir, &q,
      "{\"callsign\":\"KF8EFV\",\"recent_activity\":{\"activations\":[{"
      "\"reference\":\"US-0001\",\"date\":\"2026-02-30\"}]}}",
      &v));
  q.metric=0;assert(ph_public_activity_parse(dir,&q,raw,&v));
  assert(v.award_total==12 && v.endorsement_total==45 && v.matched==12 && v.award_rows==6 && v.award_selected && !v.partial);
  assert(!strcmp(v.awards[0].name,"Bronze Hunter") && v.awards[0].endorsement_count==7 && v.awards[0].granted==20260916);
  assert(strstr(v.selected_award.endorsements,"FT8"));
  q.page=1;assert(ph_public_activity_parse(dir,&q,raw,&v)&&v.award_rows==6&&!strcmp(v.awards[5].name,"DX Hunter"));
  q.metric=1;q.page=0;assert(ph_public_activity_parse(dir,&q,raw,&v)&&v.matched==11&&v.endorsement_total==45);
  strcpy(q.search,"Autumn");assert(ph_public_activity_parse(dir,&q,raw,&v)&&v.matched==2);
  strcpy(q.search,"NO MATCH");assert(ph_public_activity_parse(dir,&q,raw,&v)&&!v.award_rows&&!v.award_selected);q.search[0]=0;
  strcpy(q.station,"OTHER");assert(!ph_public_activity_parse(dir,&q,raw,&v));strcpy(q.station,"KF8EFV");
  assert(!ph_public_activity_parse(dir,&q,"{\"callsign\":\"KF8EFV\",\"awards\":[{\"name\":\"Invalid\",\"granted\":\"2026-02-30\",\"endorsements\":[]}]}",&v));
  free(raw);
  raw = readall(argv[2]);
  pota_catalogue_t cat;
  assert(pota_catalogue_parse(raw, &cat));
  assert(cat.us == 13062 && cat.outside == 86631 && cat.count == 248);
  free(raw);
  assert(!pota_catalogue_parse("null", &cat));
  assert(!pota_catalogue_parse(
      "[{\"prefix\":\"US\",\"parks\":1},{\"prefix\":\"US\",\"parks\":2}]",
      &cat));
  assert(!pota_catalogue_parse(
      "[{\"prefix\":\"US\",\"parks\":1},{\"prefix\":\"CA\",\"parks\":-1}]",
      &cat));
  assert(pota_catalogue_parse(
      "[{\"prefix\":\"US\",\"parks\":5},{\"prefix\":\"CA\",\"parks\":8}]",
      &cat));
  FILE *f = tmpfile();
  assert(f);
  fputs("<STATION_CALLSIGN:6>KF8EFV<CALL:4>W1AW<QSO_DATE:8>20261119<TIME_ON:4>"
        "0137<POTA_REF:23>US-0001,CA-0001,ZZ-0001<MY_POTA_REF:7>US-0002<EOR>",
        f);
  rewind(f);
  ph_import_report_t report;
  char error[160];
  assert(ph_import(dir, "KF8EFV", PH_QRZ, f, 1800000000, &report, error,
                   sizeof(error)));
  fclose(f);
  unsigned us, out, unknown;
  assert(ph_hunted_counts(dir, "KF8EFV", &cat, &us, &out, &unknown) &&
         us == 1 && out == 1 && unknown == 1);
  q = (ph_query_t){
      .source = PH_QRZ, .metric = 7, .role = PH_HUNTED, .geography = 1};
  strcpy(q.station, "KF8EFV");
  assert(ph_query(dir, &q, &v) && v.parks == 1 && v.row_count == 1 &&
         !strcmp(v.rows[0].reference, "US-0001"));
  puts("PASS: real public activation, no invented QSO rows, operator scope, "
       "dates, catalogue validation, non-double-counted programme totals, US "
       "partition and unmatched references");
}
