#include "ham_observatory.h"
#include "editorial_widgets.h"
#include "ham_overview.h"
#include "recovery_art.h"
#include "instrument_style.h"
#include "mission_editorial_fonts.h"
#include "mission_home.h"
#include "signal_observatory.h"
#include "weather_locked_art.h"
#include "weather_locked_fonts.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define NAVY UI_PAGE_SURFACE
#define PANEL UI_PANEL_SURFACE
#define WHITE UI_TEXT
#define CYAN UI_ICON
#define MUTED UI_MUTED
#define MINT UI_MINT
#define AMBER UI_AMBER
static lv_obj_t *label(lv_obj_t *p,const char *s,int x,int y,int w,const lv_font_t *f,uint32_t c)
{
    lv_obj_t *o=lv_label_create(p);lv_label_set_text(o,s);lv_obj_set_pos(o,x,y);lv_obj_set_width(o,w);
    if(f==&lv_font_montserrat_14 && strcmp(s,LV_SYMBOL_OK))f=ui_type_font(UI_TYPE_SMALL);
    if(f==&lv_font_montserrat_48)f=ui_type_font(UI_TYPE_HERO);
    if(f==&lv_font_montserrat_28)f=ui_type_font(UI_TYPE_SECTION);
    if(f==&lv_font_montserrat_32)f=ui_type_font(UI_TYPE_PAGE);
    if(f==&lv_font_montserrat_20)f=ui_type_font(UI_TYPE_BODY);else if(f==&lv_font_montserrat_24)f=ui_type_font(UI_TYPE_SECTION);else if(f==&lv_font_montserrat_16)f=ui_type_font(UI_TYPE_CAPTION);
    lv_obj_set_style_text_font(o,f,0);lv_obj_set_style_text_color(o,lv_color_hex(c),0);
    lv_obj_set_height(o,lv_font_get_line_height(f));
    lv_label_set_long_mode(o,LV_LABEL_LONG_DOT);lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_EVENT_BUBBLE);return o;
}
static lv_obj_t *box(lv_obj_t *p,int x,int y,int w,int h,bool frame)
{
    lv_obj_t *o=lv_obj_create(p);lv_obj_remove_style_all(o);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_EVENT_BUBBLE);
    if(frame)ui_theme_panel(o,1);
    return o;
}
static void rule(lv_obj_t *p,int x,int y,int w,int h)
{lv_obj_t *o=box(p,x,y,w,h,false);lv_obj_set_style_bg_color(o,lv_color_hex(0x28566D),0);ui_theme_separator(o);}
static void data_rule(lv_obj_t *p,int x,int y,int w,int h)
{lv_obj_t *o=box(p,x,y,w,h,false);ui_theme_graphic(o);lv_obj_set_style_bg_color(o,lv_color_hex(UI_ACCENT_BLUE),0);lv_obj_set_style_bg_opa(o,LV_OPA_30,0);}
static lv_obj_t *button(lv_obj_t *p,const char *s,int x,int y,int w,lv_event_cb_t cb,bool icon)
{
    lv_obj_t *o=lv_button_create(p);lv_obj_remove_style_all(o);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,48);lv_obj_set_style_pad_all(o,0,0);
    lv_obj_set_style_bg_color(o,lv_color_hex(icon?NAVY:PANEL),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
    if(!icon)ui_theme_control(o,1);else lv_obj_set_style_border_width(o,0,0);
    lv_obj_set_style_radius(o,8,0);lv_obj_set_style_shadow_width(o,0,0);lv_obj_set_style_bg_color(o,lv_color_hex(0x164357),LV_STATE_PRESSED);
    lv_obj_set_style_clip_corner(o,false,0);
    if(icon) {
        if(!strcmp(s,LV_SYMBOL_BARS)) {
            for(int i=0;i<3;i++){lv_obj_t *bar=box(o,14,15+i*9,25,3,false);lv_obj_set_style_bg_color(bar,lv_color_hex(CYAN),0);lv_obj_set_style_bg_opa(bar,LV_OPA_COVER,0);}
        } else {
            for(int i=0;i<3;i++) {
                int size=24+i*18;lv_obj_t *arc=lv_arc_create(o);lv_obj_remove_style_all(arc);lv_obj_set_size(arc,size,size);lv_obj_set_pos(arc,29-size/2,38-size/2);
                lv_arc_set_bg_angles(arc,222,318);lv_obj_set_style_arc_color(arc,lv_color_hex(CYAN),0);lv_obj_set_style_arc_opa(arc,LV_OPA_COVER,0);lv_obj_set_style_arc_width(arc,3,0);
                lv_obj_clear_flag(arc,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
            }
            lv_obj_t *dot=box(o,26,35,7,7,false);lv_obj_set_style_radius(dot,LV_RADIUS_CIRCLE,0);lv_obj_set_style_bg_color(dot,lv_color_hex(CYAN),0);lv_obj_set_style_bg_opa(dot,LV_OPA_COVER,0);
        }
    }
    else {lv_obj_t *t=label(o,s,0,0,w,&lv_font_montserrat_16,WHITE);lv_obj_center(t);lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_CENTER,0);}
    if(!icon||!strcmp(s,LV_SYMBOL_BARS))lv_obj_add_event_cb(o,cb,LV_EVENT_SHORT_CLICKED,NULL);else lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE);return o;
}
static lv_obj_t *header(const char *title,const char *source,lv_event_cb_t menu,lv_event_cb_t settings,int width)
{
    lv_obj_t *s=lv_screen_active();lv_obj_set_style_pad_all(s,16,0);ui_theme_page(s);lv_obj_clear_flag(s,LV_OBJ_FLAG_SCROLLABLE);
    button(s,LV_SYMBOL_BARS,0,0,54,menu,true);button(s,LV_SYMBOL_WIFI,934,0,58,settings,true);
    label(s,title,72,0,width,&ham_header_font,WHITE);
    return label(s,source,74,42,width,&lv_font_montserrat_14,MUTED);
}
#include "my_pota_art.inc"
static void drawing(lv_obj_t *parent, int x, int y, uintptr_t kind) {
    if (kind >= 3) return;
    lv_obj_t *image = lv_image_create(parent);
    lv_image_set_src(image, pota_profile_images[kind]);
    lv_obj_set_pos(image, x, y);
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
}
static void mode_check(lv_event_t *e)
{
    lv_obj_t *check=lv_event_get_user_data(e);
    lv_obj_set_style_text_color(lv_obj_get_child(lv_event_get_target_obj(e),0),lv_color_hex(lv_obj_has_state(lv_event_get_target_obj(e),LV_STATE_CHECKED)?UI_MINT:UI_MUTED),0);
    if(lv_obj_has_state(lv_event_get_target_obj(e),LV_STATE_CHECKED))lv_obj_remove_flag(check,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(check,LV_OBJ_FLAG_HIDDEN);
}
static lv_obj_t *metric(lv_obj_t *p,int x,int y,int w,int h,const char *title,const char *value,const char *note,unsigned id,uint32_t c,lv_event_cb_t cb)
{
    bool below=(id>=2&&id<=5)||id>=9;
    ui_metric_t m=ed_metric(p,x,y,w,h,below?note:title,value,"",(below||(id>=6&&id<=8))?"":note,c,below);
    lv_obj_t *o=m.root;lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o,cb,LV_EVENT_SHORT_CLICKED,(void *)(uintptr_t)id);
    return o;
}
void pota_observatory_create(pota_observatory_t *v, const char *call,
                             const char *name, const char *role,
                             const char *const n[11], lv_event_cb_t cb,
                             lv_event_cb_t menu, lv_event_cb_t settings,
                             lv_event_cb_t live) {
  memset(v, 0, sizeof(*v));
  lv_obj_t *s = lv_screen_active();
  ed_page(s);
  ed_header(s, "My POTA", menu, settings);
  v->live = ed_button(s, "Live Parks", 815, 5, 125, 48, live, NULL);
  editorial_rule(s, 22, 548, 980, 1);
  v->source =
      ed_text(s, "POTA / Waiting", UI_TYPE_SMALL, UI_MUTED, 24, 550, 978, 18);
  v->footer_note = ed_text(s, "", UI_TYPE_SMALL, UI_MUTED, 24, 568, 978, 18);
  editorial_rule(s, 250, 77, 1, 471);
  editorial_rule(s, 628, 77, 1, 256);
  ed_text(s, "Operator", UI_TYPE_BODY, UI_MUTED, 25, 81, 210, 28);
  lv_obj_t *c = ed_text(s, call, UI_TYPE_HERO, UI_TEXT, 25, 97, 210, 55);
  ui_text_fit(c, UI_TYPE_HERO);
  lv_obj_t *operator_name = ed_box(s, 25, 180, 210, 28);
  lv_obj_add_flag(operator_name, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(operator_name, LV_DIR_VER);
  lv_obj_t *name_label = ed_text(operator_name, name, UI_TYPE_BODY, UI_MUTED, 0, 0, 210, 0);
  lv_label_set_long_mode(name_label, LV_LABEL_LONG_WRAP);
  lv_obj_set_height(name_label, LV_SIZE_CONTENT);
  v->name = name_label;
  v->role = ed_text(s, role, UI_TYPE_CAPTION, UI_MUTED, 25, 155, 210, 24);
  recovery_art_place(s,"pota_operator",24,215,220,143);
  v->metrics[0] =
      metric(s, 25, 386, 102, 105, "AWARDS", n[0], "Earned", 0, UI_MINT, cb);
  v->metrics[1] = metric(s, 130, 386, 112, 105, "HONORS", n[1], "Endorsements",
                         1, UI_AMBER, cb);
  editorial_rule(s, 129, 396, 1, 88);
  ed_text(s, "Hunter operations", UI_TYPE_SECTION, UI_TEXT, 270, 80, 340, 32);
  ed_text(s, "Activator operations", UI_TYPE_SECTION, UI_TEXT, 650, 80, 350,
          32);
  v->metrics[9] = metric(s, 270, 116, 216, 105, "", n[9], "Unique parks hunted",
                         9, UI_MINT, cb);
  recovery_art_place(s,"pota_hunter",487,126,124,100);
  v->metrics[10] = metric(s, 650, 116, 216, 105, "", n[10],
                          "Unique parks activated", 10, UI_AMBER, cb);
  recovery_art_place(s,"pota_activator",874,126,126,100);
  editorial_rule(s, 270, 236, 340, 1);
  editorial_rule(s, 650, 236, 350, 1);
  v->metrics[2] = metric(s, 270, 249, 161, 88, "CONTACTS", n[2], "Hunter QSOs",
                         2, UI_MINT, cb);
  v->metrics[3] = metric(s, 441, 249, 169, 88, "DENSITY", n[3], "QSOs / park",
                         3, UI_MINT, cb);
  v->metrics[4] = metric(s, 650, 249, 166, 88, "ACTIVATIONS", n[4],
                         "Successful", 4, UI_AMBER, cb);
  v->metrics[5] = metric(s, 826, 249, 174, 88, "CONTACTS", n[5],
                         "Activator QSOs", 5, UI_AMBER, cb);
  editorial_rule(s, 436, 253, 1, 76);
  editorial_rule(s, 821, 253, 1, 76);
  editorial_rule(s, 270, 348, 730, 1);
  ed_text(s, "Operating record", UI_TYPE_SECTION, UI_TEXT, 270, 361, 730, 32);
  ed_text(s, "Tap a metric to explore its records", UI_TYPE_BODY, UI_MUTED, 270,
          397, 730, 25);
  const char *titles[] = {"TOTAL CONTACTS", "HUNTER DX", "ACTIVATOR DX"},
             *notes[] = {"Hunter + activator", "DX entities hunted",
                         "DX entities activated"};
  for (unsigned i = 0; i < 3; i++) {
    v->metrics[6 + i] =
        metric(s, 270 + i * 244, 424, 236, 96, titles[i], n[6 + i], notes[i],
               6 + i, i == 2 ? UI_AMBER : UI_MINT, cb);
    if (i)
      editorial_rule(s, 262 + i * 244, 432, 1, 76);
  }
  for (unsigned i = 0; i < 11; i++)
    v->values[i] = lv_obj_get_child(lv_obj_get_child(v->metrics[i], 1), 0);
  for (unsigned i = 2; i < 6; i++)
    lv_obj_set_style_text_font(v->values[i], &wx_number, 0);
  for (unsigned i = 9; i < 11; i++)
    ed_fit(v->values[i]);
}
void band_observatory_create(band_observatory_t *v,unsigned mask,lv_event_cb_t mode,lv_event_cb_t menu,lv_event_cb_t settings)
{
    memset(v,0,sizeof(*v));lv_obj_t *s=lv_screen_active();ed_page(s);
    ed_header(s,"BAND ACTIVITY",menu,settings);
    v->source=ed_text(s,"PSK REPORTER / WAITING",UI_TYPE_SMALL,UI_MUTED,588,18,350,24);
    lv_obj_set_style_text_align(v->source,LV_TEXT_ALIGN_RIGHT,0);
    v->total=ed_text(s,"--",UI_TYPE_HERO,UI_TEXT,24,64,136,55);
    ed_text(s,"Matching spots",UI_TYPE_SECTION,UI_TEXT,169,78,305,32);
    ed_text(s,"Receiver-area feed · Last hour",UI_TYPE_BODY,UI_MUTED,634,80,366,28);
    editorial_rule(s,22,121,980,1);
    const char *names[]={"FT8","FT4","JS8","WSPR","PSK","RTTY","CW","Other"};
    for(unsigned i=0;i<8;i++) {
        int x=22+i*123;lv_obj_t *o=ed_button(s,names[i],x,131,116,64,NULL,NULL);v->modes[i]=o;
        lv_obj_t *name=lv_obj_get_child(o,0);lv_obj_set_align(name,LV_ALIGN_TOP_LEFT);lv_obj_set_pos(name,0,0);lv_obj_set_height(name,28);
        v->mode_counts[i]=ed_text(o,"--",UI_TYPE_BODY,UI_MUTED,0,35,116,25);ed_center(v->mode_counts[i]);
        lv_obj_add_flag(o,LV_OBJ_FLAG_CHECKABLE);lv_obj_add_event_cb(o,mode,LV_EVENT_VALUE_CHANGED,(void *)(uintptr_t)(1U<<i));
        lv_obj_set_style_border_width(o,0,LV_STATE_CHECKED);
        lv_obj_set_style_text_color(name,lv_color_hex(mask&(1U<<i)?UI_MINT:UI_MUTED),0);
        if(mask&(1U<<i))lv_obj_add_state(o,LV_STATE_CHECKED);
        lv_obj_t *check=ed_text(o,"",UI_TYPE_SMALL,UI_MINT,4,15,12,16);
        /* Keep the existing controller's child identity and check visibility. */
        if(!(mask&(1U<<i)))lv_obj_add_flag(check,LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(o,mode_check,LV_EVENT_VALUE_CHANGED,check);
        lv_obj_set_style_border_side(o,LV_BORDER_SIDE_BOTTOM,LV_STATE_CHECKED);
        lv_obj_set_style_border_width(o,2,LV_STATE_CHECKED);
        lv_obj_set_style_border_color(o,lv_color_hex(UI_MINT),LV_STATE_CHECKED);
    }
    ed_text(s,"BAND",UI_TYPE_CAPTION,UI_MUTED,26,204,100,24);
    ed_text(s,"RELATIVE ACTIVITY",UI_TYPE_CAPTION,UI_MUTED,153,204,450,24);
    lv_obj_t *t=ed_text(s,"SPOTS",UI_TYPE_CAPTION,UI_MUTED,638,204,94,24);lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_RIGHT,0);
    ed_text(s,"FARTHEST SENDER",UI_TYPE_CAPTION,UI_MUTED,754,204,248,24);
    const char *bands[]={"160m","80m","60m","40m","30m","20m","17m","15m","12m","10m","6m"};
    for(unsigned i=0;i<11;i++) {
        int y=233+i*28;editorial_rule(s,22,y-3,980,1);uint32_t c=signal_observatory_band_color(i);
        lv_obj_t *dot=ed_box(s,31,y+6,10,10);lv_obj_set_style_radius(dot,LV_RADIUS_CIRCLE,0);lv_obj_set_style_bg_color(dot,lv_color_hex(c),0);lv_obj_set_style_bg_opa(dot,LV_OPA_COVER,0);
        t=ed_text(s,bands[i],UI_TYPE_BODY,UI_TEXT,50,y,76,26);ed_center(t);
        v->bars[i]=lv_bar_create(s);lv_obj_remove_style_all(v->bars[i]);lv_obj_set_pos(v->bars[i],153,y+9);lv_obj_set_size(v->bars[i],450,6);lv_bar_set_value(v->bars[i],0,LV_ANIM_OFF);
        lv_obj_set_style_bg_color(v->bars[i],lv_color_hex(UI_EDITORIAL_RULE),0);lv_obj_set_style_bg_opa(v->bars[i],LV_OPA_COVER,0);lv_obj_set_style_bg_color(v->bars[i],lv_color_hex(c),LV_PART_INDICATOR);lv_obj_set_style_bg_opa(v->bars[i],LV_OPA_COVER,LV_PART_INDICATOR);
        v->counts[i]=ed_text(s,"--",UI_TYPE_BODY,UI_TEXT,638,y,94,26);lv_obj_set_style_text_align(v->counts[i],LV_TEXT_ALIGN_RIGHT,0);
        v->farthest[i]=ed_text(s,"--",UI_TYPE_BODY,UI_TEXT,754,y,248,26);
    }
    editorial_rule(s,22,553,980,1);v->summary=ed_text(s,"Waiting for PSK Reporter…",UI_TYPE_SMALL,UI_MUTED,24,568,978,24);
}
lv_obj_t *pota_observatory_unconfigured(lv_event_cb_t menu,lv_event_cb_t settings,lv_event_cb_t live,lv_event_cb_t station)
{
    lv_obj_t *s=lv_screen_active();lv_obj_t *source=header("MY POTA","STATION CALLSIGN REQUIRED",menu,settings,650);
    button(s,"LIVE PARKS",770,0,146,live,false);lv_obj_t *c=box(s,126,120,740,338,true);
    label(c,"YOUR PERSONAL POTA OPERATING RECORD",32,42,676,&lv_font_montserrat_24,WHITE);
    label(c,"Add your callsign in Ham Station Settings to load your public profile.",32,106,676,&lv_font_montserrat_16,MUTED);
    label(c,"Open Settings > Ham Station",160,224,430,&mission_value_font,MINT);(void)station;return source;
}
/* Scoped editorial text: other Observatory pages retain their own layouts. */
static lv_obj_t *contact_text(lv_obj_t *p, const char *s, const lv_font_t *f,
                              uint32_t c, int x, int baseline, int w) {
  lv_obj_t *o = lv_label_create(p);
  lv_obj_remove_style_all(o);
  lv_label_set_text(o, s);
  lv_obj_set_style_text_font(o, f, 0);
  lv_obj_set_style_text_color(o, lv_color_hex(c), 0);
  lv_obj_set_pos(o, x, baseline - f->line_height + f->base_line);
  lv_obj_set_size(o, w, f->line_height);
  lv_label_set_long_mode(o, LV_LABEL_LONG_DOT);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);
  return o;
}
void contact_observatory_create(contact_observatory_t *v, lv_event_cb_t menu,
                                lv_event_cb_t settings, lv_event_cb_t configure,
                                lv_event_cb_t history) {
  memset(v, 0, sizeof(*v));
  lv_obj_t *s = lv_screen_active();
  ui_theme_page(s);
  lv_obj_set_style_pad_all(s, 0, 0);
  lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  (void)configure;
  v->wifi = ed_header(s, "CONTACT LOOKUP", menu, settings);
  v->source = contact_text(s, "WSJT-X · Starting", &mission_value_font, MUTED,
                           750, 34, 210);
  v->dot = box(s, 734, 22, 10, 10, false);
  lv_obj_set_style_bg_color(v->dot, lv_color_hex(MUTED), 0);
  lv_obj_set_style_bg_opa(v->dot, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(v->dot, LV_RADIUS_CIRCLE, 0);
  /* Shared header owns its single separator. */
  editorial_rule(s, 638, 74, 1, 431);
  editorial_rule(s, 20, 533, 986, 1);
  contact_text(s, "SELECTED STATION", &mission_label_font, MUTED, 27, 104, 330);
  v->call = contact_text(s, "--", &contact_call, WHITE, 25, 197, 335);
  v->name = contact_text(s, "Waiting for contact", &mission_header_font, WHITE,
                         28, 244, 340);
  v->flag = box(s, 33, 269, 64, 34, false);
  v->country = contact_text(s, "Country pending", &mission_label_font, WHITE,
                            105, 289, 256);
  v->city = contact_text(s, "", &mc_body, MUTED, 105, 313, 256);
  v->photo = box(s, 385, 125, 232, 224, false);
  v->profile =
      contact_text(s, "Profile: waiting", &mc_body, MUTED, 32, 349, 335);
  v->lookup_ready=contact_text(s,"Lookup ready",&mission_label_font,MINT,185,349,177);
  lv_obj_add_flag(v->lookup_ready,LV_OBJ_FLAG_HIDDEN);
  v->activity = contact_text(s, "", &mission_status_font, MUTED, 0, 0, 1);
  lv_obj_add_flag(v->activity, LV_OBJ_FLAG_HIDDEN);
  editorial_rule(s, 26, 378, 591, 1);
  const char *titles[] = {"MODE", "DIAL FREQUENCY", "GRID", "DISTANCE"};
  const int x[] = {26, 119, 366, 478}, w[] = {87, 241, 105, 140};
  for (unsigned i = 0; i < 4; i++) {
    if (i)
      editorial_rule(s, x[i] - 2, 401, 1, 61);
    lv_obj_t *t = contact_text(s, titles[i], &mission_status_font, MUTED, x[i],
                               414, w[i]);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);if(i==1)v->frequency_caption=t;
    v->radio[i] = contact_text(s, "--", &mission_header_font,
                               i % 2 ? AMBER : WHITE, x[i], 452, w[i]);
    lv_obj_set_style_text_align(v->radio[i], LV_TEXT_ALIGN_CENTER, 0);
  }
  v->provenance = contact_text(s, "Local radio context / profile location",
                               &mission_value_font, MUTED, 32, 496, 585);
  contact_text(s, "Previous QSOs", &mission_header_font, WHITE, 659, 99, 345);
  contact_text(s, "LOCAL LOGBOOK", &mission_status_font, MUTED, 660, 122, 340);
  v->logged = contact_text(s, "--", &mc_satellite_count, AMBER, 660, 173, 75);
  contact_text(s, "logged", &mission_label_font, WHITE, 731, 164, 95);
  editorial_rule(s, 825, 137, 1, 35);
  v->confirmed_total = contact_text(s, "-- confirmed", &mission_label_font,
                                    MUTED, 846, 163, 160);
  v->history = contact_text(s, "Waiting for contact", &mission_status_font,
                            MUTED, 660, 187, 340);
  v->scroll = box(s, 660, 190, 345, 216, false);
  lv_obj_add_flag(v->scroll, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(v->scroll, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(v->scroll, LV_SCROLLBAR_MODE_AUTO);
  v->message =
      contact_text(v->scroll, "", &mission_value_font, MUTED, 0, 20, 335);
  lv_obj_set_height(v->message, 80);
  lv_label_set_long_mode(v->message, LV_LABEL_LONG_WRAP);
  for (unsigned i = 0; i < HAM_CONTACT_RECENT_MAX; i++) {
    lv_obj_t *row = box(v->scroll, 0, i * 55, 339, 55, false);
    v->rows[i] = row;
    editorial_rule(row, 0, 0, 339, 1);
    v->dates[i] = contact_text(row, "", &mission_value_font, WHITE, 0, 23, 339);
    v->details[i] =
        contact_text(row, "", &mission_value_font, MUTED, 0, 47, 166);
    v->confirmed[i] =
        contact_text(row, "", &mission_label_font, MINT, 226, 35, 112);
    lv_obj_set_style_text_align(v->confirmed[i], LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
  }
  v->history_action = editorial_hit(s, 679, 435, 304, 53, history);
  lv_obj_set_style_bg_color(v->history_action, lv_color_hex(UI_PRESSED_SURFACE),
                            0);
  lv_obj_set_style_bg_opa(v->history_action, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(v->history_action, 27, 0);lv_obj_set_style_opa(v->history_action,LV_OPA_40,LV_STATE_DISABLED);
  lv_obj_t *t = contact_text(v->history_action, "Full contact history",
                             &mission_label_font, WHITE, 0, 0, 304);
  lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_CENTER,0);
  lv_obj_center(t);
  lv_obj_add_state(v->history_action, LV_STATE_DISABLED);
  v->footer = contact_text(s, "STATION -- · GRID --", &mission_label_font,
                           WHITE, 23, 569, 620);
  v->listener =
      contact_text(s, "Listener --", &mission_label_font, WHITE, 685, 569, 320);
  lv_obj_set_style_text_align(v->listener, LV_TEXT_ALIGN_RIGHT, 0);
}
uint32_t contact_observatory_image_scale(unsigned width, unsigned height,
                                         unsigned area_width,
                                         unsigned area_height) {
  if (!width || !height)
    return 0;
  uint32_t x = area_width * 256U / width, y = area_height * 256U / height,
           scale = x < y ? x : y;
  if (scale > 768U)
    scale = 768U;
  return scale; /* Never force a minimum that could crop a very large image. */
}
void contact_observatory_callsign(lv_obj_t *o, const char *call) {
  if (strcmp(lv_label_get_text(o), call))
    lv_label_set_text(o, call);
  const lv_font_t *fonts[] = {&contact_call, &contact_call_compact, &mission_hero_font,
                              &mission_header_font, &mission_label_font,
                              &mission_value_font};
  int width = lv_obj_get_style_width(o, 0);
  const unsigned count=sizeof(fonts)/sizeof(fonts[0]);
  for (unsigned i = 0; i < count; i++) {
    lv_point_t size;
    lv_text_get_size(&size, call, fonts[i], 0, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    if (size.x <= width || i == count-1) {
      if (lv_obj_get_style_text_font(o, 0) != fonts[i])
        lv_obj_set_style_text_font(o, fonts[i], 0);
      lv_obj_set_y(o, 197 - fonts[i]->line_height + fonts[i]->base_line);
      lv_obj_set_height(o, fonts[i]->line_height);
      break;
    }
  }
}

static void update(lv_obj_t *o,const char *s)
{if(strcmp(lv_label_get_text(o),s))lv_label_set_text(o,s);}
static void fit(lv_obj_t *o,unsigned start)
{
    const lv_font_t *fonts[]={&ui_metric_font,&mission_header_font,&mission_label_font,&mission_label_font,&mission_value_font,&mission_status_font,&ui_dense_font};
    for(unsigned i=start;i<7;i++) {
        lv_point_t size;lv_text_get_size(&size,lv_label_get_text(o),fonts[i],0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
        if(size.x<=lv_obj_get_style_width(o,0)||i==6){lv_obj_set_style_text_font(o,fonts[i],0);break;}
    }
}
static void action_area(lv_obj_t *o,lv_event_cb_t cb,unsigned id)
{lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(o,cb,LV_EVENT_SHORT_CLICKED,(void *)(uintptr_t)id);lv_obj_set_style_bg_color(o,lv_color_hex(0x12344A),LV_STATE_PRESSED);}
static void info(lv_obj_t *p,int x,int y)
{
    lv_obj_t *o=box(p,x,y,18,18,true);lv_obj_set_style_radius(o,LV_RADIUS_CIRCLE,0);
    lv_obj_t *t=label(o,"i",0,0,18,&lv_font_montserrat_14,MUTED);lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_CENTER,0);
}
void solar_observatory_create(solar_observatory_t *v,const char *station,lv_event_cb_t menu,lv_event_cb_t settings,lv_event_cb_t explain)
{
    memset(v,0,sizeof(*v));lv_obj_t *s=lv_screen_active();ed_page(s);ed_header(s,"SOLAR CONDITIONS",menu,settings);
    v->source=ed_text(s,"NOAA SWPC / WAITING",UI_TYPE_SMALL,UI_MUTED,586,18,350,24);lv_obj_set_style_text_align(v->source,LV_TEXT_ALIGN_RIGHT,0);
    v->station=lv_obj_get_child(s,2);(void)station;
    editorial_rule(s,312,70,1,480);editorial_rule(s,672,70,1,480);
    ed_text(s,"HF propagation",UI_TYPE_SECTION,UI_TEXT,24,72,274,32);
    v->condition=ed_text(s,"WAITING FOR NOAA",UI_TYPE_PAGE,UI_MINT,24,106,274,42);ed_center(v->condition);
    ed_text(s,"Estimated band guidance",UI_TYPE_BODY,UI_MUTED,24,151,274,28);
    const int xs[]={24,112,207};const char *cols[]={"BAND","DAY","NIGHT"};
    for(unsigned i=0;i<3;i++){lv_obj_t *t=ed_text(s,cols[i],UI_TYPE_CAPTION,UI_MUTED,xs[i],186,i?86:78,24);ed_center(t);}
    const char *bands[]={"160m","80m","40m","30m","20m","17m","15m","12m","10m","6m"};
    for(unsigned i=0;i<10;i++) {
        int y=218+i*31;editorial_rule(s,24,y-5,274,1);
        lv_obj_t *t=ed_text(s,bands[i],UI_TYPE_BODY,UI_TEXT,24,y,78,27);ed_center(t);
        v->day[i]=ed_text(s,"--",UI_TYPE_BODY,UI_MUTED,112,y,86,27);ed_center(v->day[i]);
        v->night[i]=ed_text(s,"--",UI_TYPE_BODY,UI_MUTED,207,y,86,27);ed_center(v->night[i]);
    }
    ed_text(s,"Solar measurements",UI_TYPE_SECTION,UI_TEXT,332,72,320,32);
    const char *names[]={"F10.7 FLUX","PLANETARY Kp","A INDEX","X-RAY / PEAK","SOLAR WIND","B FIELD"};
    const char *units[]={"SFU","","","","km/s","nT"};
    for(unsigned i=0;i<6;i++) {
        int x=332+(i%2)*166,y=122+(i/2)*130;
        lv_obj_t *tile=ed_box(s,x,y,156,120);v->metric_tiles[i]=tile;action_area(tile,explain,i);
        lv_obj_t *t=ed_text(tile,names[i],UI_TYPE_CAPTION,UI_MUTED,0,8,156,25);ed_center(t);
        v->metrics[i]=ui_centered_value(tile,0,37,156,48,i==3?UI_TYPE_SECTION:UI_TYPE_METRIC,UI_TEXT);
        v->metric_units[i]=ed_text(tile,units[i],UI_TYPE_BODY,UI_MUTED,0,88,156,25);ed_center(v->metric_units[i]);
        if(i%2==0)editorial_rule(s,x+161,y,1,118);
        if(i>=2)editorial_rule(s,x,y-5,156,1);
    }
    v->refresh=ed_text(s,"NEXT REFRESH  --:--",UI_TYPE_BODY,UI_MUTED,332,526,320,25);ed_center(v->refresh);
    ed_text(s,"Space weather",UI_TYPE_SECTION,UI_TEXT,692,72,310,32);
    const char *scales[]={"RADIO BLACKOUT","RADIATION STORM","GEOMAGNETIC STORM"};
    for(unsigned i=0;i<3;i++) {
        lv_obj_t *tile=ed_box(s,692,121+i*142,310,133);v->scale_tiles[i]=tile;action_area(tile,explain,6+i);
        lv_obj_t *caption=ed_text(tile,scales[i],UI_TYPE_CAPTION,UI_MUTED,0,2,310,25);ed_center(caption);
        v->scale_values[i]=ed_text(tile,"--",UI_TYPE_METRIC,UI_MUTED,0,36,100,51);ed_center(v->scale_values[i]);
        v->scale_details[i]=ed_text(tile,"Waiting",UI_TYPE_SECTION,UI_MUTED,106,44,204,38);ed_center(v->scale_details[i]);
        editorial_rule(tile,14,101,282,1);
        for(unsigned j=0;j<6;j++) {
            lv_obj_t *tick=ed_box(tile,14+j*56,96,2,12);v->rails[i][j]=tick;lv_obj_set_style_bg_opa(tick,LV_OPA_COVER,0);
            char n[4];snprintf(n,sizeof(n),"%u",j);v->rail_labels[i][j]=ed_text(tile,n,UI_TYPE_SMALL,UI_MUTED,j*56,111,30,20);ed_center(v->rail_labels[i][j]);
        }
        if(i)editorial_rule(s,692,115+i*142,310,1);
    }
    editorial_rule(s,22,561,980,1);
    v->local=ed_text(s,"-- LOCAL",UI_TYPE_SMALL,UI_MUTED,24,574,244,23);
    v->date=ed_text(s,"--",UI_TYPE_SMALL,UI_MUTED,278,574,468,23);ed_center(v->date);
    v->utc=ed_text(s,"-- UTC",UI_TYPE_SMALL,UI_MUTED,748,574,254,23);lv_obj_set_style_text_align(v->utc,LV_TEXT_ALIGN_RIGHT,0);
}
void solar_observatory_scale(solar_observatory_t *v,unsigned scale,unsigned category,uint32_t color)
{
    if(scale>=3)return;
    if(category>5)category=5;
    for(unsigned j=0;j<6;j++) {
        lv_obj_set_style_bg_color(v->rails[scale][j],lv_color_hex(j==category?color:UI_EDITORIAL_RULE),0);
        lv_obj_set_style_text_color(v->rail_labels[scale][j],lv_color_hex(j==category?color:UI_MUTED),0);
    }
}
void solar_observatory_fit(solar_observatory_t *v)
{ui_text_fit(v->condition,UI_TYPE_PAGE);ed_center(v->condition);for(unsigned i=0;i<6;i++)ui_text_fit(v->metrics[i],i==3?UI_TYPE_SECTION:UI_TYPE_METRIC);}

void parks_observatory_create(parks_observatory_t *v, lv_event_cb_t menu,
                              lv_event_cb_t settings, lv_event_cb_t profile,
                              lv_event_cb_t dossier) {
  memset(v, 0, sizeof(*v));
  lv_obj_t *s = lv_screen_active();
  ed_page(s);
  ed_header(s, "Parks on the Air", menu, settings);
  ed_button(s, "My POTA", 815, 5, 125, 48, profile, NULL);
  v->source =
      ed_text(s, "POTA / Waiting", UI_TYPE_SMALL, UI_MUTED, 24, 576, 978, 22);
  const char *captions[]={"RECEIVED SPOTS","WITHIN 100 MI","ON MAP"};for(unsigned i=0;i<3;i++){ui_metric_t m=ed_metric(s,22+i*210,64,190,75,captions[i],"--","","",i?UI_TEXT:UI_AMBER,true);v->stats[i]=m.value;if(i)editorial_rule(s,12+i*210,65,1,72);}
  lv_obj_t *clip=ed_box(s,22,151,596,368);v->plot=ed_box(clip,0,0,596,368);
  lv_obj_set_style_bg_color(v->plot, lv_color_hex(UI_PAGE_SURFACE), 0);
  lv_obj_set_style_bg_opa(v->plot, LV_OPA_COVER, 0);
  v->layer = ed_box(v->plot, 0, 0, 596, 368);
  v->loading = ed_text(v->plot, "Preparing regional map…", UI_TYPE_BODY,
                       UI_MUTED, 20, 165, 556, 48);
  ed_center(v->loading);
  lv_obj_t *home = ed_box(v->plot, 291, 177, 15, 15);
  lv_obj_set_style_bg_color(home, lv_color_hex(UI_MINT), 0);
  lv_obj_set_style_bg_opa(home, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(home, LV_RADIUS_CIRCLE, 0);
  ed_text(v->plot, "HOME", UI_TYPE_SMALL, UI_TEXT, 308, 189, 70, 22);
  v->attribution = ed_text(v->plot, "(c) OpenStreetMap contributors",
                           UI_TYPE_SMALL, UI_TEXT, 0, 0, 260, 20);
  lv_obj_set_style_bg_color(v->attribution, lv_color_hex(UI_PAGE_SURFACE), 0);
  lv_obj_set_style_bg_opa(v->attribution, LV_OPA_70, 0);
  lv_obj_align(v->attribution, LV_ALIGN_BOTTOM_RIGHT, -4, -3);
  editorial_rule(s, 640, 77, 1, 470);
  v->list = ed_box(s, 660, 78, 342, 465);
  ed_text(v->list, "Nearby activations", UI_TYPE_PAGE, UI_TEXT, 0, 0, 342,
          30);
  ed_text(v->list, "Tap a park for its dossier", UI_TYPE_CAPTION, UI_MUTED, 0,
          38, 342, 24);
  v->empty = ed_text(v->list, "Waiting for POTA reports…", UI_TYPE_BODY,
                     UI_MUTED, 0, 90, 342, 90);
  for (unsigned i = 0; i < 5; i++) {
    v->rows[i] = ed_box(v->list, 0, 77 + i * 75, 342, 74);
    action_area(v->rows[i], dossier, i);
    v->dots[i] = ed_box(v->rows[i], 1, 14, 8, 8);
    lv_obj_set_style_radius(v->dots[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(v->dots[i], LV_OPA_COVER, 0);
    v->names[i] =
        ed_text(v->rows[i], "", UI_TYPE_SECTION, UI_TEXT, 17, 0, 325, 45);
    lv_label_set_long_mode(v->names[i], LV_LABEL_LONG_WRAP);
    v->distances[i] =
        ed_text(v->rows[i], "", UI_TYPE_BODY, UI_MUTED, 17, 49, 90, 24);
    v->modes[i] =
        ed_text(v->rows[i], "", UI_TYPE_BODY, UI_MUTED, 110, 49, 58, 24);
    v->frequencies[i] =
        ed_text(v->rows[i], "", UI_TYPE_BODY, UI_MUTED, 173, 49, 169, 24);
    editorial_rule(v->rows[i], 0, 73, 342, 1);
    lv_obj_add_flag(v->rows[i], LV_OBJ_FLAG_HIDDEN);
  }
  v->zoom_minus=ed_button(clip,"−",422,4,44,44,NULL,NULL);
  v->zoom_plus=ed_button(clip,"+",526,4,44,44,NULL,NULL);
  v->zoom_label=ed_text(clip,"Z6",UI_TYPE_BODY,UI_TEXT,472,10,48,26);ed_center(v->zoom_label);

  const char *modes[] = {"CW", "Phone", "Digital", "Other"};
  const uint32_t colors[] = {0xFFCF5A, 0x39D98A, 0x67D7FF, 0xC084FC};
  for (unsigned i = 0; i < 4; i++) {
    int x = 25 + i * 149;
    lv_obj_t *dot = ed_box(s, x, 545, 8, 8);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(colors[i]), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    ed_text(s, modes[i], UI_TYPE_BODY, UI_MUTED, x + 16, 539, 128, 25);
  }
  editorial_rule(s, 22, 569, 980, 1);
}
void parks_observatory_row(parks_observatory_t *v,unsigned i,const char *name,const char *distance,const char *mode,const char *frequency,uint32_t color)
{
    if(i>=5)return;
    update(v->names[i],name);update(v->distances[i],distance);update(v->modes[i],mode);update(v->frequencies[i],frequency);
    lv_obj_set_style_bg_color(v->dots[i],lv_color_hex(color),0);lv_obj_set_style_text_color(v->modes[i],lv_color_hex(color),0);
}
void parks_observatory_counts(parks_observatory_t *v,const unsigned values[3])
{for(unsigned i=0;i<3;i++){char text[24];snprintf(text,sizeof(text),"%u",values[i]);update(v->stats[i],text);ed_fit(v->stats[i]);}}

void logbook_observatory_create(logbook_observatory_t *v,lv_event_cb_t menu,lv_event_cb_t settings,lv_event_cb_t qrz,lv_event_cb_t search,lv_event_cb_t metric_cb,lv_event_cb_t continent){
 memset(v,0,sizeof(*v));(void)qrz;lv_obj_t *s=lv_screen_active();ed_page(s);ed_header(s,"Station Logbook",menu,settings);v->source=ed_text(s,"Local logbook / Opening",UI_TYPE_SMALL,UI_MUTED,22,578,980,20);
 const char *titles[]={"TOTAL QSOs","DXCC","US STATES","GRIDS","TODAY UTC"};for(unsigned i=0;i<5;i++){ui_metric_t m=ed_metric(s,22+i*198,64,188,75,titles[i],"--","","",i==2||i==4?UI_AMBER:i==1?UI_TEXT:UI_MINT,true);v->metric_tiles[i]=m.root;v->metrics[i]=m.value;action_area(m.root,metric_cb,i);if(i)editorial_rule(s,14+i*198,65,1,70);}
 editorial_rule(s,22,146,980,1);editorial_rule(s,348,160,1,397);editorial_rule(s,631,160,1,397);ed_text(s,"Contacts by continent",UI_TYPE_SECTION,UI_TEXT,22,157,320,32);recovery_art_place(s,"world_overview",22,193,313,147);ed_text(s,"Aggregate continent coverage",UI_TYPE_SMALL,UI_MUTED,22,340,313,20);
 const char *codes[]={"NA","SA","EU","AS","AF","OC","AN"};for(unsigned i=0;i<7;i++){v->regions[i]=ed_box(s,22,363+i*27,313,27);action_area(v->regions[i],continent,i);lv_obj_t *dot=ed_box(v->regions[i],3,9,9,9);lv_obj_set_style_bg_color(dot,lv_color_hex(UI_MINT),0);lv_obj_set_style_bg_opa(dot,LV_OPA_COVER,0);lv_obj_set_style_radius(dot,LV_RADIUS_CIRCLE,0);ed_text(v->regions[i],codes[i],UI_TYPE_BODY,UI_TEXT,27,2,56,24);v->region_counts[i]=ed_text(v->regions[i],"--",UI_TYPE_BODY,UI_AMBER,130,2,176,24);lv_obj_set_style_text_align(v->region_counts[i],LV_TEXT_ALIGN_RIGHT,0);v->percent[i]=ed_text(v->regions[i],"",UI_TYPE_SMALL,UI_MUTED,0,0,1,1);lv_obj_add_flag(v->percent[i],LV_OBJ_FLAG_HIDDEN);editorial_rule(v->regions[i],0,26,313,1);}
 lv_obj_t *center=ed_box(s,363,157,255,401);v->middle=center;ed_scrollable(center);
 ed_text(center,"Contacts by band",UI_TYPE_SECTION,UI_TEXT,0,0,255,32);
 ed_text(center,"Contacts by mode",UI_TYPE_SECTION,UI_TEXT,0,266,255,32);
 lv_obj_t *bucket_parents[]={ed_box(center,0,38,255,224),ed_box(center,0,304,255,224)};
 for(unsigned g=0;g<2;g++)for(unsigned i=0;i<8;i++){lv_obj_t *row=ed_box(bucket_parents[g],0,i*28,255,27);v->bucket_rows[g][i]=row;v->bucket_names[g][i]=ed_text(row,"",UI_TYPE_BODY,UI_TEXT,0,0,47,25);v->bucket_counts[g][i]=ed_text(row,"",UI_TYPE_BODY,UI_TEXT,181,0,74,25);lv_obj_set_style_text_align(v->bucket_counts[g][i],LV_TEXT_ALIGN_RIGHT,0);v->bars[g][i]=lv_bar_create(row);lv_obj_remove_style_all(v->bars[g][i]);lv_obj_set_pos(v->bars[g][i],53,9);lv_obj_set_size(v->bars[g][i],120,8);lv_obj_set_style_bg_color(v->bars[g][i],lv_color_hex(UI_EDITORIAL_RULE),0);lv_obj_set_style_bg_opa(v->bars[g][i],LV_OPA_COVER,0);lv_obj_set_style_bg_color(v->bars[g][i],lv_color_hex(UI_MINT),LV_PART_INDICATOR);lv_obj_set_style_bg_opa(v->bars[g][i],LV_OPA_COVER,LV_PART_INDICATOR);lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);}
 v->band_message=ed_text(center,"Waiting for index",UI_TYPE_BODY,UI_MUTED,0,38,255,90);v->mode_message=ed_text(center,"Waiting for index",UI_TYPE_BODY,UI_MUTED,0,304,255,90);
 lv_obj_t *right=ed_box(s,650,157,352,401);v->right=right;ed_scrollable(right);
 lv_obj_t *button=ed_button(right,"Search",0,0,352,44,search,NULL);lv_obj_set_style_bg_color(button,lv_color_hex(UI_CONTROL_SURFACE),0);lv_obj_set_style_bg_opa(button,LV_OPA_COVER,0);lv_obj_set_style_radius(button,20,0);ed_text(right,"Recent contacts",UI_TYPE_SECTION,UI_TEXT,0,51,352,32);lv_obj_t *list=ed_box(right,0,91,352,450);
 for(unsigned i=0;i<6;i++){v->recent_rows[i]=ed_box(list,0,i*75,352,74);v->recent_fields[i][0]=ed_text(v->recent_rows[i],"",UI_TYPE_PAGE,UI_TEXT,12,1,150,38);v->recent_fields[i][1]=ed_text(v->recent_rows[i],"",UI_TYPE_BODY,UI_MUTED,12,40,64,25);v->recent_fields[i][2]=ed_text(v->recent_rows[i],"",UI_TYPE_BODY,UI_MUTED,78,40,80,25);v->recent_fields[i][3]=ed_text(v->recent_rows[i],"",UI_TYPE_BODY,UI_AMBER,170,0,182,64);lv_obj_set_style_text_align(v->recent_fields[i][3],LV_TEXT_ALIGN_RIGHT,0);lv_label_set_long_mode(v->recent_fields[i][3],LV_LABEL_LONG_WRAP);editorial_rule(v->recent_rows[i],0,73,352,1);lv_obj_add_flag(v->recent_rows[i],LV_OBJ_FLAG_HIDDEN);}
 v->recent_message=ed_text(list,"Waiting for logbook",UI_TYPE_BODY,UI_MUTED,0,0,352,100);editorial_rule(s,22,568,980,1);
}
void logbook_observatory_update(logbook_observatory_t *v,const logbook_stats_t *s)
{
    if(!s)return;
    char text[80];const uint32_t values[]={s->total_qsos,s->unique_dxcc,s->unique_states,s->unique_grids,s->qsos_today};
    for(unsigned i=0;i<5;i++) {if(i==2)snprintf(text,sizeof(text),"%lu / 50",(unsigned long)values[i]);else snprintf(text,sizeof(text),"%lu",(unsigned long)values[i]);update(v->metrics[i],text);ed_fit(v->metrics[i]);}
    for(unsigned i=0;i<7;i++) {
        snprintf(text,sizeof(text),"%lu",(unsigned long)s->continent_counts[i]);update(v->region_counts[i],text);
        float percent=s->total_qsos?s->continent_counts[i]*100.0f/s->total_qsos:0.0f;snprintf(text,sizeof(text),"%.0f%%",percent);update(v->percent[i],text);
    }
    for(unsigned group=0;group<2;group++) {
        unsigned count=group?s->mode_count:s->band_count;if(count>8)count=8;
        const logbook_bucket_stat_t *b=group?s->modes:s->bands;uint32_t maximum=1;
        for(unsigned i=0;i<count;i++)if(b[i].count>maximum)maximum=b[i].count;
        lv_obj_t *message=group?v->mode_message:v->band_message;update(message,count?"":group?"NO MODE DATA":"NO BAND DATA");
        for(unsigned i=0;i<8;i++) {
            if(i>=count){lv_obj_add_flag(v->bucket_rows[group][i],LV_OBJ_FLAG_HIDDEN);continue;}
            update(v->bucket_names[group][i],b[i].name);snprintf(text,sizeof(text),"%lu",(unsigned long)b[i].count);update(v->bucket_counts[group][i],text);
            if(!group) { static const char *names[]={"160m","80m","60m","40m","30m","20m","17m","15m","12m","10m","6m"};
                for(unsigned k=0;k<11;k++) if(!strcmp(b[i].name,names[k])) {lv_obj_set_style_bg_color(v->bars[group][i],lv_color_hex(signal_observatory_band_color(k)),LV_PART_INDICATOR);break;} }
            lv_bar_set_value(v->bars[group][i],(int)((uint64_t)b[i].count*100/maximum),LV_ANIM_OFF);lv_obj_remove_flag(v->bucket_rows[group][i],LV_OBJ_FLAG_HIDDEN);
        }
    }
    update(v->recent_message,s->recent_count?"":"NO CONTACTS AVAILABLE\n\nOpen Settings > Logbook\nto check QRZ sync.");
    for(unsigned i=0;i<6;i++) {
        if(i>=s->recent_count){lv_obj_add_flag(v->recent_rows[i],LV_OBJ_FLAG_HIDDEN);continue;}
        const logbook_qso_summary_t *q=&s->recent[i];update(v->recent_fields[i][0],q->call);update(v->recent_fields[i][1],q->band);update(v->recent_fields[i][2],q->mode);
        snprintf(text,sizeof(text),"%04lu-%02lu-%02lu\n%02lu:%02lu UTC",(unsigned long)(q->qso_date/10000),(unsigned long)(q->qso_date/100%100),(unsigned long)(q->qso_date%100),(unsigned long)(q->time_on/10000),(unsigned long)(q->time_on/100%100));update(v->recent_fields[i][3],text);lv_obj_remove_flag(v->recent_rows[i],LV_OBJ_FLAG_HIDDEN);
    }
}
