#include "pota_dx.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static cJSON *json(const char *s) {
  cJSON *j = cJSON_Parse(s);
  assert(j);
  return j;
}
static void official_park_list(void){
 pd_snapshot_t s={.role=PH_HUNTED,.updated=1800000000,.parks=394,.entities=1};strcpy(s.station,"KF8EFV");strcpy(s.entity[0].name,"United States");s.park=calloc(1100,sizeof(*s.park));assert(s.park);
 for(unsigned i=0;i<394;i++){pd_park_t*p=s.park+i;snprintf(p->reference,PH_REF,"US-%04u",i+1);snprintf(p->name,sizeof(p->name),"Park %04u",i+1);p->qsos=i+1;s.qsos+=p->qsos;p->coordinates=i<391;p->metadata_available=i<391;p->latitude=35+(i%12)*.2f;p->longitude=-100+(i/12)*.2f;}
 ph_query_t q={.source=PH_POTA_ACCOUNT,.role=PH_HUNTED,.metric=9,.sort=PH_REFERENCE};strcpy(q.station,"KF8EFV");ph_view_t *v=calloc(1,sizeof(*v));assert(v);
 pd_select_parks(&s,&q,v);assert(v->loaded&&v->source==PH_POTA_ACCOUNT&&v->parks==394&&v->official_total==394&&v->matched==394&&v->map_count==391&&v->map_total==394&&v->metadata_pending&&v->summary_only&&v->contact_count==0);
 assert(v->row_count==6&&!strcmp(v->rows[0].reference,"US-0001"));
 q.page=999;pd_select_parks(&s,&q,v);assert(v->page==65&&v->row_count==4&&v->parks==394);
 q.page=0;strcpy(q.search,"Park 0001");pd_select_parks(&s,&q,v);assert(v->parks==394&&v->official_total==394&&v->matched==1&&v->map_count==1);
 q.search[0]=0;q.sort=PH_CONTACTS;pd_select_parks(&s,&q,v);assert(!strcmp(v->rows[0].reference,"US-0394"));
 strcpy(q.station,"W1AW");pd_select_parks(&s,&q,v);assert(!v->loaded&&!v->parks&&!v->map_count);strcpy(q.station,"KF8EFV");
 /* A reference duplicated in another geographic group is one unique park. */
 s.park[394]=s.park[0];s.parks=395;s.qsos++;pd_select_parks(&s,&q,v);assert(v->parks==394&&v->matched==394&&v->map_count==391);
 s.park[394].qsos=999;pd_select_parks(&s,&q,v);assert(v->failed&&!v->loaded);s.parks=394;
 for(unsigned i=394;i<1100;i++){s.park[i]=s.park[0];snprintf(s.park[i].reference,PH_REF,"US-%04u",i+1);}
 s.parks=1100;for(unsigned i=0;i<1100;i++){s.park[i].coordinates=true;s.park[i].metadata_available=true;}pd_select_parks(&s,&q,v);assert(v->parks==1100&&v->map_count==PH_MAP_POINTS&&v->map_known==1100);
 free(v);pd_clear(&s);
 puts("PASS: 394 official parks independent of partial QRZ; exact scope/search/sort/paging, unknown coordinates, duplicate/conflicting references, bounded multi-park map");
}
int main(void) {
  official_park_list();
  pd_snapshot_t *s = calloc(1, sizeof(*s));
  assert(s);
  char err[192];
  cJSON *j = json(
      "{\"columns\":[\"reference\",\"park\",\"qsos\"],\"locations\":[{"
      "\"entity\":\"Entity Alpha\",\"parks\":[[\"US-0001\",\"First "
      "Park\",5],[\"US-0002\",\"Second Park\",3]]},{\"entity\":\"Entity "
      "Beta\",\"parks\":[[\"CA-0001\",\"Third Park\",2]]},{\"entity\":\"Entity "
      "Alpha\",\"parks\":[[\"US-0001\",\"First Park\",5]]}]}");
  assert(pd_decode(j, "KF8EFV", PH_HUNTED, 1800000000, s, err, sizeof(err)));
  cJSON_Delete(j);
  assert(s->entities == 2 && s->parks == 3 && s->qsos == 10);
  pd_query_t q = {.role = PH_HUNTED};
  strcpy(q.station, "KF8EFV");
  pd_view_t v;
  pd_select(s, &q, &v);
  assert(v.loaded && v.rows == 2 && !strcmp(v.selected, "Entity Alpha") &&
         v.selection.qsos == 8);
  strcpy(q.search, "beta");
  pd_select(s, &q, &v);
  assert(v.matched == 1 && !strcmp(v.selected, "Entity Beta"));
  q.search[0] = 0;
  q.sort = 1;
  pd_select(s, &q, &v);
  assert(!strcmp(v.entity[0].name, "Entity Alpha"));
  j = json("{\"columns\":[\"reference\",\"qsos\"],\"locations\":[{\"entity\":"
           "\"Entity Bad\",\"parks\":[[\"US-1234\",-1]]}]}");
  assert(!pd_decode(j, "KF8EFV", PH_HUNTED, 1800000000, s, err, sizeof(err)));
  cJSON_Delete(j);
  assert(s->entities == 2 && s->qsos == 10);
  j = json("{\"columns\":[],\"locations\":[],\"nextToken\":\"more\"}");
  assert(!pd_decode(j, "KF8EFV", PH_HUNTED, 1800000000, s, err, sizeof(err)));
  cJSON_Delete(j);
  char (*refs)[PH_REF] = NULL;
  unsigned nr;
  assert(pd_refs(s, "Entity Alpha", &refs, &nr) && nr == 2 &&
         !strcmp(refs[0], "US-0001"));
  char dir[] = "/tmp/pota-dx-test-XXXXXX";
  assert(mkdtemp(dir));
  FILE *f = tmpfile();
  assert(f);
  fputs("<STATION_CALLSIGN:6>KF8EFV<CALL:5>W1AAA<QSO_DATE:8>20261120<TIME_ON:4>"
        "0137<BAND:3>20M<MODE:3>FT8<POTA_REF:15>US-0001,US-0002<MY_POTA_REF:7>"
        "US-0003<EOR>",
        f);
  for (unsigned i = 0; i < 6; i++)
    fprintf(f,
            "<STATION_CALLSIGN:6>KF8EFV<CALL:5>W1AA%u<QSO_DATE:8>20261121<TIME_"
            "ON:4>01%02u<BAND:3>40M<MODE:2>CW<POTA_REF:7>US-0001<EOR>",
            i, i);
  /* A local QSO to an unrelated park must not enter this entity. */
  fputs("<STATION_CALLSIGN:6>KF8EFV<CALL:5>W2AAA<QSO_DATE:8>20261122<TIME_ON:4>"
        "1200<BAND:3>20M<MODE:3>FT8<POTA_REF:7>CA-0001<EOR>",
        f);
  rewind(f);
  ph_import_report_t report;
  assert(ph_import(dir, "KF8EFV", PH_QRZ, f, 1800000000, &report, err,
                   sizeof(err)));
  fclose(f);
  ph_linked_page_t p;
  assert(ph_linked_contacts(dir, "KF8EFV", PH_HUNTED,
                            (const char (*)[PH_REF])refs, nr, 0, &p));
  assert(p.available && p.total == 7 && p.rows == 5 &&
         p.row[0].qso.date == 20261121);
  assert(ph_linked_contacts(dir, "KF8EFV", PH_HUNTED,
                            (const char (*)[PH_REF])refs, nr, 1, &p));
  assert(p.rows == 2 && !strcmp(p.row[1].qso.call, "W1AAA") &&
         p.row[1].qso.time == 13700 && p.row[1].qso.minute_precision &&
         p.row[1].park_count == 2);
  assert(ph_linked_contacts(dir, "KF8EFV", PH_HUNTED,
                            (const char (*)[PH_REF])refs, nr, 999, &p) &&
         p.page == 1);
  assert(!ph_linked_contacts(dir, "W1AW", PH_HUNTED,
                             (const char (*)[PH_REF])refs, nr, 0, &p) &&
         !p.available);
  free(refs);
  char own[1][PH_REF] = {"US-0003"};
  assert(ph_linked_contacts(dir, "KF8EFV", PH_ACTIVATED, own, 1, 0, &p) &&
         p.total == 1 && !strcmp(p.row[0].qso.call, "W1AAA"));
  j = json(
      "[{\"entity\":\"Entity "
      "Alpha\",\"reference\":\"US-0003\",\"qsos\":11,\"activations\":1},{"
      "\"entity\":\"Entity "
      "Attempt\",\"reference\":\"US-0004\",\"qsos\":5,\"activations\":0}]");
  assert(pd_decode(j, "KF8EFV", PH_ACTIVATED, 1800000001, s, err, sizeof(err)));
  cJSON_Delete(j);
  assert(s->entities == 1 && s->parks == 1 && s->qsos == 11);
  j = cJSON_CreateArray();
  for (unsigned i = 0; i < 7; i++) {
    cJSON *r = cJSON_CreateObject();
    char name[40], refname[20];
    snprintf(name, sizeof(name), "Entity %02u", i);
    snprintf(refname, sizeof(refname), "US-%04u", i + 10);
    cJSON_AddStringToObject(r, "entity", name);
    cJSON_AddStringToObject(r, "reference", refname);
    cJSON_AddNumberToObject(r, "qsos", i + 1);
    cJSON_AddItemToArray(j, r);
  }
  assert(pd_decode(j, "KF8EFV", PH_HUNTED, 1800000002, s, err, sizeof(err)));
  cJSON_Delete(j);
  q.role = PH_HUNTED;
  q.sort = 1;
  q.page = 999;
  q.selected[0] = 0;
  pd_select(s, &q, &v);
  assert(v.page == 1 && v.rows == 2 && !strcmp(v.entity[0].name, "Entity 01") &&
         v.qsos == 28);
  j = json("[]");
  assert(pd_decode(j, "KF8EFV", PH_HUNTED, 1800000002, s, err, sizeof(err)));
  cJSON_Delete(j);
  assert(!s->entities && !s->qsos && s->park);
  v.retry_us = 60000000;
  v.busy = false;
  assert(!pd_retry_ready(&v, 59999999) && pd_retry_ready(&v, 60000000));
  v.busy = true;
  assert(!pd_retry_ready(&v, 70000000));
  v.busy = false;
  v.retry_us = 0;
  assert(!pd_retry_ready(&v, 70000000));
  pd_clear(s);
  free(s);
  puts("PASS: grouped/flat official summaries, deduplication, attempts "
       "excluded, invalid/paged response retention, search/sort, exact QRZ "
       "park joins, multi-park QSO dedup, role/scope isolation, UTC minute "
       "precision and paging");
}
