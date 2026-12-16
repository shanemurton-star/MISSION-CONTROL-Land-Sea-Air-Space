#include "ui_icons.h"
#include <stdint.h>
static void draw(lv_event_t *e) {
  uintptr_t data = (uintptr_t)lv_event_get_user_data(e);
  ui_icon_kind_t k = data & 255;
  uint32_t c = data >> 8;
  lv_obj_t *o = lv_event_get_target_obj(e);
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  float s = lv_obj_get_width(o) / 24.0f;
  lv_layer_t *layer = lv_event_get_layer(e);
  lv_draw_line_dsc_t d;
  lv_draw_line_dsc_init(&d);
  d.color = lv_color_hex(c);
  d.width = s < 1.3f ? 2 : 3;
  d.round_start = d.round_end = true;
#define LINE(ax, ay, bx, by)                                                   \
  do {                                                                         \
    d.p1 = (lv_point_precise_t){a.x1 + (ax) * s, a.y1 + (ay) * s};             \
    d.p2 = (lv_point_precise_t){a.x1 + (bx) * s, a.y1 + (by) * s};             \
    lv_draw_line(layer, &d);                                                   \
  } while (0)
#define CIRCLE(cx, cy, r)                                                      \
  do {                                                                         \
    lv_draw_arc_dsc_t arc;                                                     \
    lv_draw_arc_dsc_init(&arc);                                                \
    arc.center = (lv_point_t){a.x1 + (cx) * s, a.y1 + (cy) * s};               \
    arc.radius = (r) * s;                                                      \
    arc.width = d.width;                                                       \
    arc.start_angle = 0;                                                       \
    arc.end_angle = 360;                                                       \
    arc.color = lv_color_hex(c);                                               \
    lv_draw_arc(layer, &arc);                                                  \
  } while (0)
#define ARC(cx, cy, r, st, en)                                                 \
  do {                                                                         \
    lv_draw_arc_dsc_t arc;                                                     \
    lv_draw_arc_dsc_init(&arc);                                                \
    arc.center = (lv_point_t){a.x1 + (cx) * s, a.y1 + (cy) * s};               \
    arc.radius = (r) * s;                                                      \
    arc.width = d.width;                                                       \
    arc.start_angle = st;                                                      \
    arc.end_angle = en;                                                        \
    arc.color = lv_color_hex(c);                                               \
    lv_draw_arc(layer, &arc);                                                  \
  } while (0)
  switch (k) {
  case UI_ICON_MENU:
    LINE(3, 5, 21, 5);
    LINE(3, 12, 21, 12);
    LINE(3, 19, 21, 19);
    break;
  case UI_ICON_CLOSE:
    LINE(5, 5, 19, 19);
    LINE(19, 5, 5, 19);
    break;
  case UI_ICON_HOME:
    LINE(2, 11, 12, 2);
    LINE(12, 2, 22, 11);
    LINE(5, 10, 5, 22);
    LINE(5, 22, 19, 22);
    LINE(19, 22, 19, 10);
    LINE(10, 22, 10, 15);
    LINE(10, 15, 14, 15);
    LINE(14, 15, 14, 22);
    break;
  case UI_ICON_WEATHER:
  case UI_ICON_SUN:
    CIRCLE(10, 10, 5);
    for (unsigned i = 0; i < 8; i++) {
      static const int p[8][4] = {
          {10, 1, 10, 0},   {17, 3, 19, 1}, {19, 10, 22, 10}, {17, 17, 19, 19},
          {10, 19, 10, 22}, {3, 17, 1, 19}, {1, 10, 0, 10},   {3, 3, 1, 1}};
      LINE(p[i][0], p[i][1], p[i][2], p[i][3]);
    }
    if (k == UI_ICON_WEATHER) {
      ARC(15, 17, 6, 180, 350);
      LINE(9, 21, 20, 21);
    }
    break;
  case UI_ICON_RADIO:
  case UI_ICON_REACH:
    CIRCLE(12, 8, 2);
    LINE(12, 10, 7, 22);
    LINE(7, 22, 17, 22);
    LINE(17, 22, 12, 10);
    LINE(9, 17, 15, 17);
    ARC(12, 8, 7, 140, 220);
    ARC(12, 8, 11, 145, 215);
    ARC(12, 8, 7, 320, 40);
    ARC(12, 8, 11, 325, 35);
    break;
  case UI_ICON_WIFI:
    ARC(12, 22, 19, 225, 315);
    ARC(12, 22, 13, 225, 315);
    ARC(12, 22, 7, 225, 315);
    CIRCLE(12, 20, 1);
    break;
  case UI_ICON_LOCATION:
  case UI_ICON_GRID:
    CIRCLE(12, 8, 3);
    ARC(12, 9, 8, 180, 360);
    LINE(4, 9, 12, 23);
    LINE(12, 23, 20, 9);
    break;
  case UI_ICON_SEARCH:
    CIRCLE(10, 10, 7);
    LINE(15, 15, 22, 22);
    break;
  case UI_ICON_BOOK:
    LINE(12, 5, 12, 22);
    LINE(12, 5, 4, 2);
    LINE(4, 2, 2, 3);
    LINE(2, 3, 2, 19);
    LINE(2, 19, 12, 22);
    LINE(12, 5, 20, 2);
    LINE(20, 2, 22, 3);
    LINE(22, 3, 22, 19);
    LINE(22, 19, 12, 22);
    break;
  case UI_ICON_SHIP:
    LINE(2, 14, 12, 9);
    LINE(12, 9, 22, 14);
    LINE(22, 14, 18, 21);
    LINE(18, 21, 6, 21);
    LINE(6, 21, 2, 14);
    LINE(12, 10, 12, 19);
    LINE(7, 11, 7, 4);
    LINE(7, 4, 17, 4);
    LINE(17, 4, 17, 11);
    LINE(12, 4, 12, 0);
    break;
  case UI_ICON_AIRCRAFT:
    LINE(12, 1, 10, 9);
    LINE(10, 9, 1, 15);
    LINE(1, 15, 1, 17);
    LINE(1, 17, 10, 14);
    LINE(10, 14, 10, 20);
    LINE(10, 20, 6, 23);
    LINE(6, 23, 18, 23);
    LINE(18, 23, 14, 20);
    LINE(14, 20, 14, 14);
    LINE(14, 14, 23, 17);
    LINE(23, 17, 23, 15);
    LINE(23, 15, 14, 9);
    LINE(14, 9, 12, 1);
    break;
  case UI_ICON_SATELLITE:
    LINE(9, 7, 16, 10);
    LINE(16, 10, 13, 17);
    LINE(13, 17, 6, 14);
    LINE(6, 14, 9, 7);
    LINE(2, 3, 7, 5);
    LINE(7, 5, 3, 13);
    LINE(3, 13, 0, 11);
    LINE(17, 11, 23, 14);
    LINE(23, 14, 19, 22);
    LINE(19, 22, 14, 19);
    break;
  case UI_ICON_PARK:
  case UI_ICON_MOUNTAIN:
    LINE(7, 2, 1, 12);
    LINE(1, 12, 4, 12);
    LINE(4, 12, 0, 19);
    LINE(0, 19, 14, 19);
    LINE(14, 19, 10, 12);
    LINE(10, 12, 13, 12);
    LINE(13, 12, 7, 2);
    LINE(7, 19, 7, 23);
    LINE(15, 21, 20, 5);
    LINE(20, 5, 24, 21);
    LINE(24, 21, 15, 21);
    break;
  case UI_ICON_BANDS:
    for (int i = 0; i < 4; i++) {
      LINE(3 + i * 6, 21, 3 + i * 6, 18 - i * 5);
      LINE(4 + i * 6, 21, 4 + i * 6, 18 - i * 5);
    }
    break;
  case UI_ICON_HEALTH:
    LINE(0, 13, 5, 13);
    LINE(5, 13, 9, 4);
    LINE(9, 4, 13, 21);
    LINE(13, 21, 17, 10);
    LINE(17, 10, 20, 13);
    LINE(20, 13, 24, 13);
    break;
  case UI_ICON_APRS:
    LINE(2, 13, 5, 7);
    LINE(5, 7, 18, 7);
    LINE(18, 7, 22, 13);
    LINE(22, 13, 22, 19);
    LINE(22, 19, 2, 19);
    LINE(2, 19, 2, 13);
    LINE(3, 13, 21, 13);
    CIRCLE(6, 20, 3);
    CIRCLE(18, 20, 3);
    ARC(12, 6, 5, 230, 310);
    break;
  case UI_ICON_SCREEN:
    LINE(2, 2, 22, 2);
    LINE(22, 2, 22, 16);
    LINE(22, 16, 2, 16);
    LINE(2, 16, 2, 2);
    LINE(12, 16, 12, 22);
    LINE(6, 22, 18, 22);
    break;
  case UI_ICON_BELL:
    ARC(12, 10, 7, 180, 360);
    LINE(5, 10, 5, 17);
    LINE(5, 17, 2, 20);
    LINE(2, 20, 22, 20);
    LINE(22, 20, 19, 17);
    LINE(19, 17, 19, 10);
    CIRCLE(12, 23, 1);
    break;
  case UI_ICON_HISTORY:
    ARC(12, 12, 10, 205, 505);
    LINE(2, 4, 2, 11);
    LINE(2, 11, 9, 11);
    LINE(12, 6, 12, 12);
    LINE(12, 12, 16, 16);
    break;
  case UI_ICON_STORAGE:
    LINE(5, 1, 20, 1);
    LINE(20, 1, 20, 23);
    LINE(20, 23, 3, 23);
    LINE(3, 23, 3, 5);
    LINE(3, 5, 5, 1);
    for (int i = 0; i < 4; i++)
      LINE(7 + i * 3, 2, 7 + i * 3, 7);
    break;
  case UI_ICON_SETTINGS:
    CIRCLE(12, 12, 7);
    CIRCLE(12, 12, 2);
    LINE(12, 0, 12, 4);
    LINE(12, 20, 12, 24);
    LINE(0, 12, 4, 12);
    LINE(20, 12, 24, 12);
    LINE(3, 3, 6, 6);
    LINE(18, 18, 21, 21);
    LINE(3, 21, 6, 18);
    LINE(18, 6, 21, 3);
    break;
  case UI_ICON_DEVICE:
    CIRCLE(12, 12, 5);
    LINE(3, 3, 21, 3);
    LINE(21, 3, 21, 21);
    LINE(21, 21, 3, 21);
    LINE(3, 21, 3, 3);
    for (int i = 0; i < 4; i++) {
      LINE(5 + i * 5, 0, 5 + i * 5, 3);
      LINE(5 + i * 5, 21, 5 + i * 5, 24);
      LINE(0, 5 + i * 5, 3, 5 + i * 5);
      LINE(21, 5 + i * 5, 24, 5 + i * 5);
    }
    break;
  case UI_ICON_EDIT:
    LINE(3, 21, 6, 13);
    LINE(6, 13, 17, 2);
    LINE(17, 2, 22, 7);
    LINE(22, 7, 11, 18);
    LINE(11, 18, 3, 21);
    LINE(6, 13, 11, 18);
    break;
  }
#undef LINE
#undef CIRCLE
#undef ARC
}
lv_obj_t *ui_icon(lv_obj_t *p, ui_icon_kind_t kind, int x, int y, int size,
                  uint32_t color) {
  lv_obj_t *o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, size, size);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(o, draw, LV_EVENT_DRAW_MAIN,
                      (void *)(uintptr_t)((color << 8) | (unsigned)kind));
  return o;
}
lv_obj_t *ui_header_symbol(lv_obj_t *parent, bool wifi, lv_event_cb_t action) {
 lv_obj_t *b=lv_button_create(parent);
 lv_obj_remove_style_all(b);lv_obj_set_size(b,58,52);
 lv_obj_set_style_bg_opa(b,LV_OPA_TRANSP,0);
 lv_obj_set_style_bg_opa(b,LV_OPA_20,LV_STATE_PRESSED);
 lv_obj_set_style_bg_color(b,lv_color_hex(0x67D7FF),LV_STATE_PRESSED);
 lv_obj_set_style_outline_color(b,lv_color_hex(0x67D7FF),LV_STATE_FOCUS_KEY);
 lv_obj_set_style_outline_width(b,2,LV_STATE_FOCUS_KEY);
 lv_obj_t *l=lv_label_create(b);lv_label_set_text(l,wifi?LV_SYMBOL_WIFI:LV_SYMBOL_BARS);
 lv_obj_set_style_text_font(l,&lv_font_montserrat_28,0);
 lv_obj_set_style_text_color(l,lv_color_hex(wifi?0x67D7FF:0xBCEFFF),0);
 lv_obj_center(l);
 if(action)lv_obj_add_event_cb(b,action,LV_EVENT_PRESSED,NULL);
 return b;
}
