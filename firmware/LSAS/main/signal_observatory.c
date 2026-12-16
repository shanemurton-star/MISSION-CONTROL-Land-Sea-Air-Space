#include "signal_observatory.h"
#include "editorial_widgets.h"
#include "editorial_widget_fonts.h"
#include "ham_overview.h"
#include "instrument_style.h"
#include "mission_editorial_fonts.h"
#include "mission_home.h"
#include "reach_dot_draw.h"
#include "weather_locked_art.h"
#include "weather_locked_fonts.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
/* Survives page navigation, but not a change of station identity. */
static reach_viewport_t saved_viewport = {287.5f, 143.5f, 1};
static char viewport_call[32];

#define NAVY UI_PAGE_SURFACE
#define PANEL UI_PANEL_SURFACE
#define WHITE UI_TEXT
#define CYAN UI_ICON
#define MUTED UI_MUTED
static const char *const bands[] = {"160m", "80m", "60m", "40m", "30m", "20m",
                                    "17m",  "15m", "12m", "10m", "6m"};
uint32_t signal_observatory_band_color(unsigned band) {
  static const uint32_t colors[] = {0xFF8C32, 0xE8B43A, 0xFFE04A, 0xA8E04A,
                                    0x4CD47A, 0x36C9A5, 0x32C7E8, 0x7B7CFF,
                                    0xD85CFF, 0xB64CFF, 0xF472B6, 0x91A4BC};
  return colors[band < 12 ? band : 11];
}
static void text(lv_obj_t *o, const char *s) {
  if (strcmp(lv_label_get_text(o), s))
    lv_label_set_text(o, s);
}
static lv_obj_t *label(lv_obj_t *p, const char *s, int x, int y, int w,
                       const lv_font_t *font, uint32_t color) {
  lv_obj_t *o = lv_label_create(p);
  lv_label_set_text(o, s);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_width(o, w);
  lv_obj_set_style_text_font(o, font, 0);
  lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
  lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}
static lv_obj_t *rect(lv_obj_t *p, int x, int y, int w, int h, uint32_t color) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  return o;
}
static void draw_spots(lv_event_t *event) {
  signal_observatory_t *v = lv_event_get_user_data(event);
  const signal_reach_snapshot_t *s = v->snapshot;
  lv_area_t bounds;
  lv_obj_get_coords(lv_event_get_target_obj(event), &bounds);
  lv_layer_t *layer = lv_event_get_layer(event);
  /* Sharp-map composition retains edge samples outside a source extent. Mask
   * that unused area here so World shows honest letterboxing, not stretched
   * polar pixels. The same viewport endpoints govern image, dots and input. */
  int west,north,east,south;
  reach_viewport_project_canvas(&v->viewport,v->canvas,90,-180,&west,&north);
  reach_viewport_project_canvas(&v->viewport,v->canvas,-90,180,&east,&south);
  lv_area_t empty[]={
    {bounds.x1,bounds.y1,bounds.x2,bounds.y1+north-1},
    {bounds.x1,bounds.y1+south+1,bounds.x2,bounds.y2},
    {bounds.x1,bounds.y1,bounds.x1+west-1,bounds.y2},
    {bounds.x1+east+1,bounds.y1,bounds.x2,bounds.y2}};
  lv_draw_rect_dsc_t background;lv_draw_rect_dsc_init(&background);
  background.bg_color=lv_color_hex(UI_EDITORIAL_BACKGROUND);background.bg_opa=LV_OPA_COVER;
  for(unsigned i=0;i<4;i++)if(empty[i].x1<=empty[i].x2&&empty[i].y1<=empty[i].y2)lv_draw_rect(layer,&background,&empty[i]);
  if(!s||!s->schema_version)return;
  reach_dot_area_t clip = {layer->_clip_area.x1, layer->_clip_area.y1,
                           layer->_clip_area.x2, layer->_clip_area.y2};
  lv_draw_rect_dsc_t dot;
  lv_draw_rect_dsc_init(&dot);
  dot.bg_opa = LV_OPA_COVER;
  dot.radius = LV_RADIUS_CIRCLE;
  for (uint16_t i = 0; i < s->receiver_count && i < SIGNAL_REACH_MAX; i++) {
    const signal_reach_spot_t *spot = &s->spots[i];
    reach_dot_area_t prepared;
    int x, y;
    if (!reach_viewport_project_canvas(&v->viewport,v->canvas, spot->latitude, spot->longitude,
                                &x, &y))
      continue;
    prepared = (reach_dot_area_t){bounds.x1 + x - 1, bounds.y1 + y - 1,
                                  bounds.x1 + x + 1, bounds.y1 + y + 1};
    if (prepared.x2 < clip.x1 || prepared.x1 > clip.x2 ||
        prepared.y2 < clip.y1 || prepared.y1 > clip.y2)
      continue;
    lv_area_t a = {prepared.x1, prepared.y1, prepared.x2, prepared.y2};
    dot.bg_color =
        lv_color_hex(signal_observatory_band_color(spot->band_index));
    lv_draw_rect(layer, &dot, &a);
  }
}
static void viewport_apply(signal_observatory_t *v) {
  saved_viewport = v->viewport;
  float scale=v->viewport.zoom*v->canvas.scale;
  float x=v->canvas.cx-v->viewport.x*scale,y=v->canvas.cy-v->viewport.y*scale;
  sharp_map_set(v->sharp,x,y,scale,scale);
  lv_image_set_scale_x(v->map_image,lroundf(scale*575.f/(v->fallback_width-1)*256));
  lv_image_set_scale_y(v->map_image,lroundf(scale*287.f/(v->fallback_height-1)*256));
  lv_obj_set_pos(v->map_image,lroundf(x),lroundf(y));
  char t[32];
  snprintf(t, sizeof(t), "%u×", v->viewport.zoom);
  text(v->zoom_label, t);
  if (v->viewport.zoom == 4)
    lv_obj_add_state(v->zoom_in, LV_STATE_DISABLED);
  else
    lv_obj_remove_state(v->zoom_in, LV_STATE_DISABLED);
  if (v->viewport.zoom == 1)
    lv_obj_add_state(v->zoom_out, LV_STATE_DISABLED);
  else
    lv_obj_remove_state(v->zoom_out, LV_STATE_DISABLED);
  lv_obj_invalidate(v->map_overlay);
}
static void viewport_control(lv_event_t *e) {
  signal_observatory_t *v = lv_event_get_user_data(e);
  lv_obj_t *o = lv_event_get_target_obj(e);
  if (o == v->zoom_in)
    reach_viewport_zoom_canvas(&v->viewport,v->canvas, v->viewport.zoom * 2, v->canvas.cx, v->canvas.cy);
  else if (o == v->zoom_out)
    reach_viewport_zoom_canvas(&v->viewport,v->canvas, v->viewport.zoom / 2, v->canvas.cx, v->canvas.cy);
  else
    reach_viewport_reset(&v->viewport);
  viewport_apply(v);
}
static void viewport_drag(lv_event_t *e) {
  signal_observatory_t *v = lv_event_get_user_data(e);
  lv_indev_t *in = lv_indev_active();
  if (!in)
    return;
  lv_event_code_t code = lv_event_get_code(e);
  lv_point_t p;
  lv_indev_get_point(in, &p);
  if (code == LV_EVENT_ROTARY) {
    int32_t diff = lv_event_get_rotary_diff(e);
    lv_area_t area;
    lv_obj_get_coords(v->map_overlay, &area);
    reach_viewport_zoom_canvas(&v->viewport,v->canvas,
                        diff > 0 ? v->viewport.zoom * 2 : v->viewport.zoom / 2,
                        p.x - area.x1, p.y - area.y1);
    viewport_apply(v);
    return;
  }
  if (code == LV_EVENT_PRESSED) {
    v->drag_last = p;
    v->dragging = true;
  } else if (code == LV_EVENT_PRESSING && v->dragging) {
    int dx = p.x - v->drag_last.x, dy = p.y - v->drag_last.y;
    if (abs(dx) + abs(dy) >= 3) {
      reach_viewport_pan_canvas(&v->viewport,v->canvas, dx, dy);
      v->drag_last = p;
      viewport_apply(v);
    }
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST)
    v->dragging = false;
}
void signal_observatory_create(signal_observatory_t *v, const char *call,
                               bool configured, const lv_image_dsc_t *map,
                               const signal_reach_snapshot_t *snapshot,
                               lv_event_cb_t menu, lv_event_cb_t settings,
                               lv_event_cb_t station) {
  memset(v, 0, sizeof(*v));
  v->snapshot = snapshot;v->canvas=reach_canvas(SIGNAL_MAP_WIDTH,SIGNAL_MAP_HEIGHT);v->fallback_width=map->header.w;v->fallback_height=map->header.h;
  if (strcmp(viewport_call, call)) {
    reach_viewport_reset(&saved_viewport);
    snprintf(viewport_call, sizeof(viewport_call), "%s", call);
  }
  v->viewport = saved_viewport;
  lv_obj_t *s = lv_screen_active();
  ui_theme_page(s);
  lv_obj_set_style_pad_all(s, 0, 0);
  lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  v->wifi = ed_header(s, "SIGNAL REACH", menu, settings);
  v->menu = lv_obj_get_child(s, 0);
  lv_obj_set_width(lv_obj_get_child(s, 2), 250);
  v->settings = lv_obj_get_parent(v->wifi);
  editorial_rule(s, 348, 10, 1, 28);
  snprintf(v->callsign, sizeof(v->callsign), "%s", call);
  v->call_label = label(s, configured ? call : "SET CALLSIGN", 366, 15, 210,
                        &mission_label_font, MUTED);
  v->source_lamp=NULL;
  v->source=label(s,"PSK Reporter / Waiting",660,0,286,&mission_value_font,MUTED);
  lv_obj_set_style_text_align(v->source,LV_TEXT_ALIGN_RIGHT,0);
  v->title=lv_obj_get_child(s,2);ed_optical_center(v->title,lv_obj_get_style_text_font(v->title,0),27);
  ed_fit_label(v->call_label,UI_TYPE_BODY);ed_optical_center(v->call_label,lv_obj_get_style_text_font(v->call_label,0),27);ed_optical_center(v->source,&mission_value_font,27);
  lv_obj_set_y(v->settings,3);lv_obj_set_y(v->menu,3);
  v->station = NULL;
  (void)station;
  /* Shared header owns its single separator. */
  editorial_rule(s, 20, 133, 986, 1);
  const int metric_x[]={20,212,402},metric_w[]={192,190,210};
  const char *metric_caps[]={"RECEIVERS","REPORTS","FARTHEST"};
  for(unsigned i=0;i<3;i++){
    lv_obj_t *g=ed_box(s,metric_x[i],54,metric_w[i],80);
    lv_obj_t *caption=label(g,metric_caps[i],0,55,metric_w[i],&mission_status_font,MUTED);ed_center(caption);
    lv_obj_t *value=label(g,"--",0,0,metric_w[i],&ed_number_font,i?WHITE:UI_AMBER);
    lv_obj_set_height(value,ed_number_font.line_height);lv_obj_set_y(value,48-ed_number_font.line_height+ed_number_font.base_line);ed_center(value);
    if(!i)v->receivers=value;else if(i==1)v->reports=value;else{v->farthest=value;v->farthest_group=g;v->farthest_unit=label(g,"mi",0,0,40,&ed_heading_font,WHITE);}
    editorial_rule(s,metric_x[i]+metric_w[i]-1,61,1,59);
  }
  signal_observatory_farthest(v,NAN);
  ed_center(label(s, "REGIONAL REACH", 615, 56, 378, &mission_status_font, MUTED));
  const char *regions[] = {"NA", "SA", "EU", "AS", "AF", "OC"};
  for (unsigned i = 0; i < 6; i++) {
    int x = 616 + i * 64;
    lv_obj_t *t = label(s, regions[i], x, 78, 60, &mission_status_font, MUTED);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    v->regions[i] = label(s, "--", x, 94, 60, &ed_heading_font, UI_AMBER);
    lv_obj_set_style_text_align(v->regions[i], LV_TEXT_ALIGN_CENTER, 0);
    if (i)
      editorial_rule(s, x - 3, 79, 1, 40);
  }
  editorial_rule(s,664,145,1,335);
  ed_text(s,"Farthest receivers",UI_TYPE_SECTION,WHITE,674,142,330,34);
  label(s,"Last 30 minutes",674,175,330,&mission_value_font,MUTED);
  v->map_clip = lv_obj_create(s);
  lv_obj_remove_style_all(v->map_clip);
  lv_obj_set_pos(v->map_clip,20,144);
  lv_obj_set_size(v->map_clip,SIGNAL_MAP_WIDTH,SIGNAL_MAP_HEIGHT);
  lv_obj_clear_flag(v->map_clip, LV_OBJ_FLAG_SCROLLABLE);
  v->map_image = lv_image_create(v->map_clip);
  lv_image_set_src(v->map_image, map);
  lv_image_set_pivot(v->map_image, 0, 0);
  lv_obj_clear_flag(v->map_image, LV_OBJ_FLAG_CLICKABLE);
  v->map_overlay = lv_obj_create(v->map_clip);
  lv_obj_remove_style_all(v->map_overlay);
  lv_obj_set_size(v->map_overlay,SIGNAL_MAP_WIDTH,SIGNAL_MAP_HEIGHT);
  lv_obj_clear_flag(v->map_overlay,
                    LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_PRESS_LOCK);
  lv_obj_add_flag(v->map_overlay, LV_OBJ_FLAG_CLICKABLE);
  v->sharp = sharp_map_attach(v->map_overlay, SHARP_WORLD,SIGNAL_MAP_WIDTH,SIGNAL_MAP_HEIGHT,
                              LV_EVENT_DRAW_MAIN);
  sharp_map_require_editorial_world(v->sharp);
  sharp_map_fallback(v->sharp, v->map_image);
  lv_obj_add_event_cb(v->map_overlay, draw_spots, LV_EVENT_DRAW_MAIN, v);
  lv_obj_add_event_cb(v->map_overlay, viewport_drag, LV_EVENT_ALL, v);
  const char *ctrl[] = {"−", "+", "World"};
  const int xs[] = {412, 502, 555};
  for (unsigned i = 0; i < 3; i++) {
    lv_obj_t *o = editorial_hit(s, xs[i], 146, i == 2 ? 91 : 44, 44, NULL);
    lv_obj_set_style_bg_color(o, lv_color_hex(UI_PRESSED_SURFACE), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, 6, 0);lv_obj_set_style_opa(o,LV_OPA_40,LV_STATE_DISABLED);
    lv_obj_t *t =
        label(o, ctrl[i], 0, 0, i == 2 ? 91 : 44, &mission_label_font, WHITE);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(t);
    lv_obj_add_event_cb(o, viewport_control, LV_EVENT_SHORT_CLICKED, v);
    if (!i)
      v->zoom_out = o;
    else if (i == 1)
      v->zoom_in = o;
    else
      v->world_reset = o;
  }
  v->zoom_label = label(s, "1×", 461, 153, 37, &mission_label_font, WHITE);
  v->scope=NULL;
  v->empty = label(
      s, configured ? "Waiting for reports" : "Configure station in Settings",
      40, 290, 550, &mission_value_font, UI_AMBER);
  lv_obj_set_style_text_align(v->empty, LV_TEXT_ALIGN_CENTER, 0);
  v->list_scroll = lv_obj_create(s);
  lv_obj_remove_style_all(v->list_scroll);
  lv_obj_set_pos(v->list_scroll,674,201);
  lv_obj_set_size(v->list_scroll,330,280);
  ed_scrollable(v->list_scroll);lv_obj_set_style_width(v->list_scroll,4,LV_PART_SCROLLBAR);lv_obj_set_style_bg_color(v->list_scroll,lv_color_hex(UI_MUTED),LV_PART_SCROLLBAR);lv_obj_set_style_bg_opa(v->list_scroll,LV_OPA_60,LV_PART_SCROLLBAR);
  lv_obj_set_scroll_dir(v->list_scroll, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(v->list_scroll, LV_SCROLLBAR_MODE_AUTO);
  v->list_message = label(v->list_scroll, "Waiting for receiver records", 3, 0,
                          312, &mission_value_font, MUTED);
  for (unsigned i = 0; i < SIGNAL_OBSERVATORY_ROWS; i++) {
    signal_observatory_row_t *r = &v->rows[i];
    r->box = lv_obj_create(v->list_scroll);
    lv_obj_remove_style_all(r->box);
    lv_obj_set_pos(r->box, 0, i * 56);
    lv_obj_set_size(r->box, 324, 56);
    lv_obj_clear_flag(r->box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    editorial_rule(r->box, 2, 55, 322, 1);
    r->dot = rect(r->box, 3, 10, 9, 9, CYAN);
    lv_obj_set_style_radius(r->dot, LV_RADIUS_CIRCLE, 0);
    r->name = label(r->box, "", 25, 0, 165, &mission_label_font, WHITE);
    lv_label_set_long_mode(r->name,LV_LABEL_LONG_DOT);
    r->distance = label(r->box, "", 190, 2, 132, &mission_label_font, UI_AMBER);
    lv_obj_set_style_text_align(r->distance, LV_TEXT_ALIGN_RIGHT, 0);
    r->country = label(r->box, "", 25, 28, 123, &mission_status_font, MUTED);
    lv_label_set_long_mode(r->country,LV_LABEL_LONG_DOT);
    r->detail = label(r->box, "", 148, 28, 93, &mission_status_font, MUTED);
    r->snr = label(r->box, "", 241, 28, 75, &mission_status_font, MUTED);
    lv_obj_set_style_text_align(r->snr, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_add_flag(r->box, LV_OBJ_FLAG_HIDDEN);
  }
  editorial_rule(s, 20, 489, 986, 1);
  for (unsigned i = 0; i < 11; i++) {
    int x=20+i*984/11,w=(i+1)*984/11-i*984/11;
    lv_obj_t *t = label(s, bands[i], x, 495, w, &mission_value_font, MUTED);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    v->band_counts[i] = label(s, "--", x, 514, w, &mission_label_font, WHITE);
    lv_obj_set_style_text_align(v->band_counts[i], LV_TEXT_ALIGN_CENTER, 0);
    rect(s, x + (w-68)/2, 548, 68, 3, MUTED);
    v->bars[i] = rect(s, x + (w-68)/2, 546, 0, 5, signal_observatory_band_color(i));
    lv_obj_set_style_radius(v->bars[i], 3, 0);
    if (i)
      editorial_rule(s, x - 2, 495, 1, 58);
  }
  editorial_rule(s, 20, 560, 986, 1);
  v->updated = label(s, "Updated --", 20, 568, 620, &mission_value_font, MUTED);
  v->refresh =
      label(s, "Next refresh --", 655, 568, 350, &mission_value_font, MUTED);
  lv_obj_set_style_text_align(v->refresh, LV_TEXT_ALIGN_RIGHT, 0);
  viewport_apply(v);
}
void signal_observatory_histogram(signal_observatory_t *v,
                                  const unsigned counts[11], unsigned peak,
                                  unsigned reports) {
  char s[64];
  snprintf(s, sizeof(s), "%u", reports);
  text(v->reports, s);
  for (unsigned i = 0; i < 11; i++) {
    unsigned width = peak ? (unsigned)((uint64_t)counts[i] * 68 / peak) : 0;
    if (lv_obj_get_width(v->bars[i]) != (int)width)
      lv_obj_set_width(v->bars[i], width);
    if (counts[i])
      lv_obj_remove_flag(v->bars[i], LV_OBJ_FLAG_HIDDEN);
    else
      lv_obj_add_flag(v->bars[i], LV_OBJ_FLAG_HIDDEN);
    snprintf(s, sizeof(s), "%u", counts[i]);
    text(v->band_counts[i], s);
  }
}
void signal_observatory_row(signal_observatory_t *v, unsigned row,
                            const char *name, const char *country,
                            const char *band, const char *mode, float miles,
                            int snr, unsigned band_index) {
  if (row >= SIGNAL_OBSERVATORY_ROWS)
    return;
  signal_observatory_row_t *r = &v->rows[row];
  char s[64];
  text(r->name, name);ed_fit_label(r->name,UI_TYPE_SECTION);
  char approximate[64];
  snprintf(approximate, sizeof(approximate), "%s%s",
           country && strcmp(country, "--") ? "~ " : "",
           country ? country : "--");
  text(r->country, approximate);
  snprintf(s, sizeof(s), "%s %s", band, mode);
  text(r->detail, s);
  if (isfinite(miles) && miles >= 0 && miles <= 12500) {
    unsigned n = (unsigned)lrintf(miles);
    if (n >= 1000)
      snprintf(s, sizeof(s), "%u,%03u mi", n / 1000, n % 1000);
    else
      snprintf(s, sizeof(s), "%u mi", n);
  } else
    snprintf(s, sizeof(s), "--");
  text(r->distance, s);ed_fit_label(r->distance,UI_TYPE_SECTION);
  snprintf(s, sizeof(s), "%+d dB", snr);
  text(r->snr, s);
  lv_color_t color = lv_color_hex(signal_observatory_band_color(band_index));
  if (!lv_color_eq(lv_obj_get_style_bg_color(r->dot, 0), color))
    lv_obj_set_style_bg_color(r->dot, color, 0);
  if (!lv_color_eq(lv_obj_get_style_text_color(r->detail, 0), color))
    lv_obj_set_style_text_color(r->detail, color, 0);
  lv_obj_remove_flag(r->box, LV_OBJ_FLAG_HIDDEN);
}
void signal_observatory_farthest(signal_observatory_t *v,float miles){
 char number[32];if(isfinite(miles)&&miles>=0&&miles<=12500){unsigned n=(unsigned)lrintf(miles);if(n>=1000)snprintf(number,sizeof(number),"%u,%03u",n/1000,n%1000);else snprintf(number,sizeof(number),"%u",n);}else snprintf(number,sizeof(number),"--");
 text(v->farthest,number);lv_point_t n,u;const lv_font_t *f=&ed_number_font;
 lv_text_get_size(&u,"mi",&ed_heading_font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
 lv_text_get_size(&n,number,f,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
 if(n.x+6+u.x>210){f=&ed_number_font;lv_text_get_size(&n,number,f,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);}
 lv_obj_set_style_text_font(v->farthest,f,0);lv_obj_set_height(v->farthest,f->line_height);
 int left=(210-n.x-6-u.x)/2;lv_obj_set_width(v->farthest,n.x);lv_obj_set_x(v->farthest,left);lv_obj_set_y(v->farthest,48-f->line_height+f->base_line);
 lv_obj_set_width(v->farthest_unit,u.x);lv_obj_set_x(v->farthest_unit,left+n.x+6);lv_obj_set_y(v->farthest_unit,48-ed_heading_font.line_height+ed_heading_font.base_line);lv_obj_set_height(v->farthest_unit,ed_heading_font.line_height);
}
void signal_observatory_freshness(signal_observatory_t *v,
                                  radio_spots_status_t status, bool has,
                                  int64_t fetched, int64_t next, int64_t now,
                                  bool wifi) {
  const char *state = status == RADIO_SPOTS_CURRENT && has ? "Current"
                      : status == RADIO_SPOTS_RATE_LIMITED ? "Rate limited"
                      : status == RADIO_SPOTS_LOADING      ? "Updating"
                      : has                                ? "Cached"
                      : status == RADIO_SPOTS_ERROR        ? "Offline"
                                                           : "Waiting";
  uint32_t c = status == RADIO_SPOTS_CURRENT && has  ? UI_MINT
               : status == RADIO_SPOTS_ERROR && !has ? UI_EDITORIAL_DANGER
               : status == RADIO_SPOTS_IDLE          ? UI_MUTED
                                                     : UI_AMBER;
  char s[96];
  snprintf(s, sizeof(s), "PSK Reporter · %s", state);
  text(v->source, s);
  ed_fit_label(v->source,UI_TYPE_BODY);ed_optical_center(v->source,lv_obj_get_style_text_font(v->source,0),27);
  lv_obj_set_style_text_color(v->source,lv_color_hex(c),0);
  lv_obj_set_style_image_opa(v->wifi, wifi ? LV_OPA_COVER : LV_OPA_40, 0);
  if (has && fetched > 0) {
    int64_t age = now - fetched;
    if (age < 0)
      age = 0;
    if (status == RADIO_SPOTS_CURRENT)
      snprintf(s, sizeof(s), "Updated %lld s ago", (long long)age);
    else {
      time_t t = fetched;
      struct tm utc;
      if (gmtime_r(&t, &utc))
        strftime(s, sizeof(s), "Updated %Y-%m-%d %H:%M UTC", &utc);
      else
        snprintf(s, sizeof(s), "Saved update time unavailable");
    }
  } else
    snprintf(s, sizeof(s), "No saved reports");

  const char *map_status=sharp_map_status(v->sharp);
  if(status==RADIO_SPOTS_RATE_LIMITED)snprintf(s,sizeof(s),"PSK Reporter rate limited · Saved data retained");
  else if(status==RADIO_SPOTS_ERROR)snprintf(s,sizeof(s),has?"PSK update failed · Saved data retained":"PSK Reporter unavailable · No saved reports");
  else if(map_status&&(strstr(map_status,"UNAVAILABLE")||strstr(map_status,"MEMORY BUSY")||strstr(map_status,"UPDATE NEEDED")||strstr(map_status,"FAILED")))snprintf(s,sizeof(s),"Map · %.80s",map_status);
  text(v->updated, s);
  if (status == RADIO_SPOTS_LOADING)
    snprintf(s, sizeof(s), "PSK Reporter updating");
  else if (next > 0) {
    int64_t remaining = next - now;
    if (remaining < 0)
      remaining = 0;
    snprintf(s, sizeof(s), "PSK %s %lld:%02lld",
             status == RADIO_SPOTS_RATE_LIMITED || status == RADIO_SPOTS_ERROR
                 ? "retry"
                 : "next refresh",
             (long long)(remaining / 60), (long long)(remaining % 60));
  } else if (next > 0)
    snprintf(s, sizeof(s), "PSK refresh due / worker waiting");
  else
    snprintf(s, sizeof(s), "PSK waiting / no refresh scheduled");
  text(v->refresh, s);
}

void signal_observatory_identity(signal_observatory_t *v, const char *call) {
  if (!strcmp(v->callsign, call))
    return;
  snprintf(v->callsign, sizeof(v->callsign), "%s", call);
  snprintf(viewport_call, sizeof(viewport_call), "%s", call);
  text(v->call_label, call[0] ? call : "SET CALLSIGN");ed_fit_label(v->call_label,UI_TYPE_BODY);ed_optical_center(v->call_label,lv_obj_get_style_text_font(v->call_label,0),27);
  reach_viewport_reset(&v->viewport);
  viewport_apply(v);
  lv_obj_scroll_to_y(v->list_scroll, 0, LV_ANIM_OFF);
}
