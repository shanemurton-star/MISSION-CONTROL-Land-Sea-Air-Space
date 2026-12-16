#include "pota_dx.h"
#include "pota_dx_service.h"
#include "pota_history_panel.h"
#include "pota_history_service.h"
#include "pota_park_metadata.h"
#include "pota_public_activity.h"
#include "sharp_map.h"
#include "src/libs/lodepng/lodepng.h"
#include "ui_theme.h"
#include "world_map_asset.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
static unsigned actions;
static ph_query_t last_request;
void pota_history_request(const ph_query_t *q, bool import) {
  last_request = *q;
  (void)import;
  actions++;
}
bool pota_history_sync_status(ph_sync_status_t *out) {
  (void)out;
  return false;
}
bool pota_history_copy(ph_view_t *v) {
  (void)v;
  return false;
}
bool pota_dx_parks_copy(ph_view_t *v) {
  (void)v;
  return false;
}
static void noop(lv_event_t *e) { (void)e; }
const lv_image_dsc_t *world_map_asset(void) {
  static lv_image_dsc_t d;
  static uint8_t *data;
  if (!data) {
    FILE *f = fopen("main/assets/world_map.png", "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    data = malloc(n);
    assert(fread(data, 1, n, f) == (size_t)n);
    fclose(f);
    d = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC,
                                    .cf = LV_COLOR_FORMAT_RAW_ALPHA,
                                    .w = 512,
                                    .h = 256},
                         .data_size = n,
                         .data = data};
  }
  return &d;
}
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p) {
  (void)a;
  (void)p;
  lv_display_flush_ready(d);
}
static lv_obj_t *find(lv_obj_t *p, const char *s) {
  if (lv_obj_check_type(p, &lv_label_class) && !strcmp(lv_label_get_text(p), s))
    return p;
  for (unsigned i = 0; i < lv_obj_get_child_count(p); i++) {
    lv_obj_t *f = find(lv_obj_get_child(p, i), s);
    if (f)
      return f;
  }
  return NULL;
}
static void bounds_inside(lv_obj_t *p, bool clipped) {
  lv_area_t a;
  lv_obj_get_coords(p, &a);
  if (!clipped)
    assert(a.x1 >= 0 && a.y1 >= 0 && a.x2 < 1024 && a.y2 < 600);
  for (unsigned i = 0; i < lv_obj_get_child_count(p); i++) {
    lv_obj_t *c = lv_obj_get_child(p, i);
    if (!lv_obj_has_flag(c, LV_OBJ_FLAG_HIDDEN) &&
        !lv_obj_check_type(c, &lv_image_class))
      bounds_inside(c, clipped || lv_obj_has_flag(p, LV_OBJ_FLAG_SCROLLABLE));
  }
}
static void shot(const char *root, const char *name) {
  if (getenv("MC_SHARP_MAP_ROOT"))
    sharp_map_host_settle(12000);
  lv_obj_update_layout(lv_layer_top());
  bounds_inside(lv_layer_top(), false);
  lv_draw_buf_t *s = lv_snapshot_take(lv_layer_top(), LV_COLOR_FORMAT_ARGB8888);
  assert(s);
  unsigned char *rgba = malloc(1024 * 600 * 4);
  for (unsigned y = 0; y < 600; y++)
    for (unsigned x = 0; x < 1024; x++) {
      const uint8_t *p = s->data + y * s->header.stride + x * 4;
      uint8_t *d = rgba + (y * 1024 + x) * 4;
      d[0] = p[2];
      d[1] = p[1];
      d[2] = p[0];
      d[3] = 255;
    }
  unsigned char *png = NULL;
  size_t n;
  assert(!lodepng_encode32(&png, &n, rgba, 1024, 600));
  char path[512];
  snprintf(path, sizeof(path), "%s/%s.png", root, name);
  FILE *f = fopen(path, "wb");
  assert(f);
  assert(fwrite(png, 1, n, f) == n);
  fclose(f);
  free(png);
  free(rgba);
  lv_draw_buf_destroy(s);
}
static void click(const char *s) {
  lv_obj_t *l = find(lv_layer_top(), s);
  assert(l);
  lv_obj_send_event(lv_obj_get_parent(l), LV_EVENT_SHORT_CLICKED, NULL);
}
static lv_obj_t *class_find(lv_obj_t *p, const lv_obj_class_t *type) {
  if (lv_obj_check_type(p, type))
    return p;
  for (unsigned i = 0; i < lv_obj_get_child_count(p); i++) {
    lv_obj_t *f = class_find(lv_obj_get_child(p, i), type);
    if (f)
      return f;
  }
  return NULL;
}
int main(int argc, char **argv) {
  assert(argc >= 2);
  lv_init();
  lv_display_t *d = lv_display_create(1024, 600);
  static uint8_t buffer[1024 * 24 * 4];
  lv_display_set_buffers(d, buffer, NULL, sizeof(buffer),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(d, flush);
  ui_theme_install(d);
  lv_obj_clear_flag(lv_layer_top(), LV_OBJ_FLAG_SCROLLABLE);
  char dir[512];
  snprintf(dir, sizeof(dir), "%s/ui-data", argv[1]);
  mkdir(dir, 0775);
  ph_query_t q = {.role = PH_HUNTED, .metric = 9, .source = PH_PARK_SUMMARY};
  strcpy(q.station, "KF8EFV");
  ph_import_report_t report;
  char error[160];
  FILE *f = tmpfile();
  fputs("{\"format\":\"mission-control-park-summary\",\"schema\":1,\"station\":"
        "\"KF8EFV\",\"completeness\":\"partial\"}\n",
        f);
  const char *names[] = {
      "Pine Ridge State Park",
      "Silver Lake Recreation Area",
      "Cedar Creek State Park",
      "North Shore State Park",
      "Maple Grove Nature Preserve",
      "River Bend State Park",
      "A very long park name with forêt and conservation area"};
  for (unsigned i = 0; i < 7; i++)
    fprintf(
        f,
        "{\"reference\":\"US-%04u\",\"name\":\"%s\",\"region\":\"Michigan\","
        "\"role\":\"hunted\",\"contacts\":%u,\"first_date\":20240618,\"last_"
        "date\":202611%02u,\"latitude\":42.7,\"longitude\":-83.3}\n",
        i + 1, names[i], 12 - i, 13 - i);
  rewind(f);
  assert(ph_import(dir, q.station, 1, f, 1795000000, &report, error,
                   sizeof(error)));
  fclose(f);
  ph_view_t v;
  assert(ph_query(dir, &q, &v));
  snprintf(v.message, sizeof(v.message),
           "TEST FIXTURE / partial park summaries / not personal live data");
  pota_history_panel_show(&q, &v, noop);
  shot(argv[1], "summary-list");
  assert(!find(lv_layer_top(), "View contacts"));
  click("List / Map");
  shot(argv[1], "summary-map");
  strcpy(q.search, "forêt");
  assert(ph_query(dir, &q, &v));
  snprintf(v.message, sizeof(v.message),
           "TEST FIXTURE / filtered long UTF-8 park name");
  pota_history_panel_show(&q, &v, noop);
  shot(argv[1], "filtered-long-name");
  // A fixture ADIF joins summary metadata, but keeps its own QSO counts/dates.
  f = tmpfile();
  for (unsigned i = 0; i < 8; i++)
    fprintf(f,
            "<STATION_CALLSIGN:6>KF8EFV<CALL:5>N7JFB<QSO_DATE:8>20261113<TIME_"
            "ON:6>01%02u00<BAND:3>20M<MODE:3>FT8<POTA_REF:7>US-0001<EOR>",
            i);
  rewind(f);
  assert(ph_import(dir, "KF8EFV", 0, f, 1795000001, &report, error,
                   sizeof(error)));
  fclose(f);
  q.search[0] = 0;
  q.source = 0;
  assert(ph_query(dir, &q, &v) && v.selected.contacts == 8 &&
         v.selected.coordinates);
  strcpy(v.message,
         "TEST FIXTURE / ADIF + imported metadata / not personal live data");
  pota_history_panel_show(&q, &v, noop);
  shot(argv[1], "fixture-local-with-map");
  click("View contacts");
  shot(argv[1], "fixture-contact-list");
  click("Filters");
  shot(argv[1], "contact-filters");
  click("Cancel");
  memset(&v, 0, sizeof(v));
  v.failed = true;
  strcpy(v.message, "SD unavailable / no detailed history loaded");
  pota_history_panel_show(&q, &v, noop);
  shot(argv[1], "unavailable");
  if (argc > 2) {
    snprintf(dir, sizeof(dir), "%s/actual-data", argv[1]);
    mkdir(dir, 0775);
    f = fopen(argv[2], "rb");
    assert(f);
    assert(ph_import(dir, "KF8EFV", 0, f, 1795000000, &report, error,
                     sizeof(error)));
    fclose(f);
    memset(&q, 0, sizeof(q));
    strcpy(q.station, "KF8EFV");
    q.metric = 9;
    q.role = PH_HUNTED;
    assert(ph_query(dir, &q, &v));
    printf("ACTUAL ADIF: parsed=%u, imported QSOs=%u, relations=%u, parks=%u\n",
           report.parsed, report.accepted, report.relations, report.parks);
    pota_history_panel_show(&q, &v, noop);
    shot(argv[1], "actual-local-parks");
    click("View contacts");
    shot(argv[1], "actual-park-contacts");
    char record_label[96];
    snprintf(record_label, sizeof(record_label), "%s   %s %s",
             v.contacts_page[0].call, v.contacts_page[0].band,
             v.contacts_page[0].mode);
    click(record_label);
    shot(argv[1], "actual-contact-detail");
    click("Close");
    lv_obj_t *label = find(lv_layer_top(), v.contacts_page[0].call);
    (void)label;
  }
  if (argc > 3) {
    f = fopen(argv[2], "rb");
    assert(f);
    assert(ph_import(dir, "KF8EFV", PH_QRZ, f, 1795000002, &report, error,
                     sizeof(error)));
    fclose(f);
    FILE *metadata = fopen(argv[3], "rb");
    assert(metadata);
    char body[8193];
    size_t length = fread(body, 1, 8192, metadata);
    body[length] = 0;
    fclose(metadata);
    assert(ph_metadata_store(dir, "US-2958", body, 1795000002));
    q.source = PH_QRZ;
    assert(ph_query(dir, &q, &v));
    snprintf(v.message, sizeof(v.message),
             "Native test: QRZ-format archive + verified POTA metadata / not a "
             "live QRZ connection");
    pota_history_panel_show(&q, &v, noop);
    shot(argv[1], "qrz-linked-preview");
    click("View contacts");
    shot(argv[1], "qrz-linked-contacts");
  }
  if (argc > 4) {
    FILE *profile = fopen(argv[4], "rb");
    assert(profile);
    char raw[98304];
    size_t n = fread(raw, 1, sizeof(raw) - 1, profile);
    raw[n] = 0;
    fclose(profile);
    ph_query_t activation = {
        .source = PH_POTA_PROFILE, .metric = 4, .role = PH_ACTIVATED};
    strcpy(activation.station, "KF8EFV");
    if (argc > 5) {
      FILE *park = fopen(argv[5], "rb");
      assert(park);
      char meta[8193];
      size_t m = fread(meta, 1, 8192, park);
      meta[m] = 0;
      fclose(park);
      assert(ph_metadata_store(dir, "US-1537", meta, 1795000010));
    }
    ph_view_t official;
    assert(ph_public_activity_parse(dir, &activation, raw, &official));
    pota_history_panel_show(&activation, &official, noop);
    assert(!find(lv_layer_top(), "View contacts"));
    shot(argv[1], "pota-activation-record");
    activation.metric = 0;
    assert(ph_public_activity_parse(dir, &activation, raw, &official));
    pota_history_panel_show(&activation, &official, noop);
    assert(find(lv_layer_top(), "Bronze Hunter"));
    assert(find(lv_layer_top(), "Refresh POTA"));
    shot(argv[1], "pota-awards");
    click("Next");
    activation.metric = 1;
    assert(ph_public_activity_parse(dir, &activation, raw, &official));
    pota_history_panel_show(&activation, &official, noop);
    shot(argv[1], "pota-endorsements");
  }
  for (unsigned i = 0; i < 20; i++) {
    pota_history_panel_show(&q, &v, noop);
    assert(pota_history_panel_active());
    lv_obj_clean(lv_layer_top());
    assert(!pota_history_panel_active());
  }
  pota_history_open("KF8EFV", 9, noop);
  unsigned before = actions;
  lv_obj_t *search = class_find(lv_layer_top(), &lv_textarea_class);
  assert(search);
  lv_obj_send_event(search, LV_EVENT_FOCUSED, NULL);
  lv_obj_t *keyboard = class_find(lv_layer_top(), &lv_keyboard_class);
  assert(keyboard);
  lv_textarea_set_text(search, "US-2958");
  shot(argv[1], "search-keyboard");
  lv_obj_send_event(keyboard, LV_EVENT_READY, NULL);
  assert(!class_find(lv_layer_top(), &lv_keyboard_class) && actions > before);
  lv_obj_clean(lv_layer_top());
  q.metric = 0;
  memset(&v, 0, sizeof(v));
  pota_history_panel_show(&q, &v, noop);
  shot(argv[1], "award-access-gap");
  assert(!find(lv_layer_top(), "View contacts"));
  lv_obj_clean(lv_layer_top());
  /* The real tree must distinguish an official 394-park list from 248 local
   * references. Multiple map dots are actual supplied test coordinates. */
  pd_snapshot_t *official = calloc(1, sizeof(*official));
  assert(official);
  strcpy(official->station, "KF8EFV");
  official->role = PH_HUNTED;
  official->parks = 394;
  official->entities = 1;
  official->updated = 1795000000;
  strcpy(official->entity[0].name, "United States");
  official->park = calloc(394, sizeof(*official->park));
  assert(official->park);
  for (unsigned i = 0; i < 394; i++) {
    pd_park_t *park = &official->park[i];
    snprintf(park->reference, PH_REF, "US-%04u", i + 1);
    snprintf(park->name, sizeof(park->name), "Fixture Park %04u", i + 1);
    park->qsos = i % 7 + 1;
    official->qsos += park->qsos;
    park->coordinates = park->metadata_available = true;
    park->latitude = 34 + (i % 16) * .45f;
    park->longitude = -110 + (i / 16) * .7f;
  }
  ph_query_t account = {.metric = 9,
                        .source = PH_POTA_ACCOUNT,
                        .role = PH_HUNTED,
                        .sort = PH_REFERENCE};
  strcpy(account.station, "KF8EFV");
  ph_view_t *account_view = calloc(1, sizeof(*account_view));
  assert(account_view);
  pd_select_parks(official, &account, account_view);
  account_view->summary_only = false;
  account_view->contact_total = 1;
  account_view->contact_count = 1;
  strcpy(account_view->contacts_page[0].call, "WRONGQSO");
  pota_history_panel_show(&account, account_view, noop);
  assert(!find(lv_layer_top(), "View contacts") &&
         !find(lv_layer_top(), "WRONGQSO") &&
         !find(lv_layer_top(), "No linked QRZ QSOs available"));
  assert(find(lv_layer_top(), "OFFICIAL PARKS HUNTED") &&
         find(lv_layer_top(), "394") && !find(lv_layer_top(), "POTA ACCOUNT"));
  for (unsigned i = 0; i < lv_obj_get_child_count(lv_layer_top()); i++) {
    lv_obj_t *root = lv_obj_get_child(lv_layer_top(), i);
    for (unsigned j = 0; j < lv_obj_get_child_count(root); j++) {
      lv_obj_t *child = lv_obj_get_child(root, j);
      assert(!lv_obj_check_type(child, &lv_dropdown_class) ||
             lv_obj_get_y(child) < 550);
    }
  }
  assert(!find(lv_layer_top(), "POTA account / park summary"));
  lv_obj_t *refresh = find(lv_layer_top(), "Refresh Park Summary");
  assert(refresh);
  lv_obj_t *refresh_button = lv_obj_get_parent(refresh);
  assert(lv_obj_get_x(refresh_button) == 808 &&
         lv_obj_get_width(refresh_button) == 194);
  lv_obj_update_layout(lv_layer_top());
  lv_area_t label_area, button_area;
  lv_obj_get_coords(refresh, &label_area);
  lv_obj_get_coords(refresh_button, &button_area);
  assert(abs((label_area.y1 + label_area.y2) -
             (button_area.y1 + button_area.y2)) <= 2);
  shot(argv[1], "official-parks-list");
  lv_obj_t *all_map = find(lv_layer_top(), "All parks map");
  assert(all_map);
  lv_obj_send_event(lv_obj_get_parent(all_map), LV_EVENT_SHORT_CLICKED, NULL);
  assert(find(lv_layer_top(), "Park list"));
  shot(argv[1], "official-parks-map");
  lv_obj_t *list = find(lv_layer_top(), "Park list");
  lv_obj_send_event(lv_obj_get_parent(list), LV_EVENT_SHORT_CLICKED, NULL);
  assert(find(lv_layer_top(), "394"));
  lv_obj_clean(lv_layer_top());
  official->role = PH_ACTIVATED;
  official->parks = 1;
  official->qsos = official->park[0].qsos;
  account.metric = 10;
  account.role = PH_ACTIVATED;
  pd_select_parks(official, &account, account_view);
  pota_history_panel_show(&account, account_view, noop);
  assert(find(lv_layer_top(), "OFFICIAL PARKS ACTIVATED") &&
         find(lv_layer_top(), "OFFICIAL PARK SUMMARY") &&
         !find(lv_layer_top(), "View contacts"));
  shot(argv[1], "official-activated-summary");
  lv_obj_clean(lv_layer_top());
  free(account_view);
  pd_clear(official);
  free(official);
  /* Opening from a remembered QRZ source must migrate to the official list. */
  ph_query_t legacy = {.source = PH_QRZ,
                       .metric = 9,
                       .role = PH_HUNTED,
                       .sort = PH_LAST,
                       .page = 12};
  strcpy(legacy.station, "KF8EFV");
  strcpy(legacy.region, "Old region");
  ph_view_t *empty = calloc(1, sizeof(*empty));
  assert(empty);
  pota_history_panel_show(&legacy, empty, noop);
  lv_obj_clean(lv_layer_top());
  free(empty);
  pota_history_open("KF8EFV", 9, noop);
  assert(last_request.source == PH_POTA_ACCOUNT && last_request.page == 0 &&
         last_request.region[0] == 0 && last_request.sort == PH_NAME);
  lv_obj_clean(lv_layer_top());
  pota_history_open("KF8EFV", 10, noop);
  assert(last_request.source == PH_POTA_ACCOUNT &&
         last_request.role == PH_ACTIVATED && last_request.contact_page == 0);
  lv_obj_clean(lv_layer_top());
  /* Reference-matching test records flow through the real import/query model.
   * These files and SAMPLE DATA labels never enter the firmware. */
  snprintf(dir,sizeof(dir),"%s/reference-data",argv[1]);mkdir(dir,0775);
  ph_query_t target_query={.role=PH_HUNTED,.metric=9,.source=PH_LOCAL_ADIF,.sort=PH_REFERENCE};strcpy(target_query.station,"K1TEST");strcpy(target_query.selected,"US-0001");
  FILE *metadata=tmpfile();assert(metadata);fputs("{\"format\":\"mission-control-park-summary\",\"schema\":1,\"station\":\"K1TEST\",\"completeness\":\"partial\"}\n",metadata);
  const char *sample_names[]={"Sample Park Alpha","Sample Park Bravo","Sample Park Charlie","Sample Park Delta","Sample Park Echo"};
  for(unsigned i=1;i<=204;i++){char name[64];snprintf(name,sizeof(name),"Sample Park %04u",i);fprintf(metadata,"{\"reference\":\"US-%04u\",\"name\":\"%s\",\"region\":\"Tennessee\",\"role\":\"hunted\",\"contacts\":1,\"first_date\":20261206,\"last_date\":20261208,\"latitude\":36.0,\"longitude\":-86.0}\n",i,i<=5?sample_names[i-1]:name);}
  rewind(metadata);assert(ph_import(dir,"K1TEST",PH_PARK_SUMMARY,metadata,1796832000,&report,error,sizeof(error)));fclose(metadata);
  FILE *adif=tmpfile();assert(adif);unsigned record=0;
  for(unsigned park=1;park<=204;park++){unsigned n=park==1?3:park==2||park==4?2:park==5?4:park>=6&&park<=22?2:1;for(unsigned j=0;j<n;j++){record++;fprintf(adif,"<STATION_CALLSIGN:6>K1TEST<CALL:7>N0X%04u<QSO_DATE:8>20261208<TIME_ON:6>%02u%02u00<BAND:3>20M<MODE:3>FT8<POTA_REF:7>US-%04u<EOR>\n",record,record/60,record%60,park);}}
  assert(record==228);rewind(adif);assert(ph_import(dir,"K1TEST",PH_LOCAL_ADIF,adif,1796832000,&report,error,sizeof(error)));fclose(adif);
  ph_view_t *target_view=calloc(1,sizeof(*target_view));assert(target_view&&ph_query(dir,&target_query,target_view)&&target_view->parks==204&&target_view->contacts==228&&target_view->selected.contacts==3);
  pota_history_panel_show(&target_query,target_view,noop);lv_obj_t*sample=ui_text(lv_obj_get_child(lv_layer_top(),0),"SAMPLE DATA",UI_TYPE_SMALL,UI_MUTED,860,577,142,22);lv_obj_set_style_bg_color(sample,lv_color_hex(UI_PAGE_SURFACE),0);lv_obj_set_style_bg_opa(sample,LV_OPA_COVER,0);lv_obj_set_style_text_align(sample,LV_TEXT_ALIGN_RIGHT,0);shot(argv[1],"pota-reference-fixture");lv_obj_clean(lv_layer_top());free(target_view);
  sharp_map_host_stop();
  lv_deinit();
  puts("POTA native UI PASS: bounded layouts, summary/no-QSO semantics, "
       "map/UTF8/empty states and repeated teardown.");
}
