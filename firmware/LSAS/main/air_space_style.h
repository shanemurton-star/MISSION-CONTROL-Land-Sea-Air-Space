#pragma once
#include "lvgl.h"
#include "ham_overview.h"
#include "instrument_style.h"
#include <string.h>

#define AS_NAVY UI_PAGE_SURFACE
#define AS_PANEL UI_PANEL_SURFACE
#define AS_WHITE UI_TEXT
#define AS_MUTED UI_MUTED
#define AS_CYAN UI_ICON
#define AS_MINT UI_MINT
#define AS_AMBER UI_AMBER

static inline lv_obj_t *as_text(lv_obj_t *p,const char *text,const lv_font_t *font,
    uint32_t color,int x,int y,int w,int h)
{
    lv_obj_t *o=lv_label_create(p);lv_label_set_text(o,text);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
    lv_obj_set_style_text_font(o,font,0);lv_obj_set_style_text_color(o,lv_color_hex(color),0);
    lv_label_set_long_mode(o,LV_LABEL_LONG_DOT);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_EVENT_BUBBLE);return o;
}
static inline lv_obj_t *as_box(lv_obj_t *p,int x,int y,int w,int h,bool frame)
{
    lv_obj_t *o=lv_obj_create(p);lv_obj_remove_style_all(o);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_EVENT_BUBBLE);
    if(frame) ui_theme_panel(o,1);
    return o;
}
static inline void as_rule(lv_obj_t *p,int x,int y,int w,int h)
{
    lv_obj_t *o=as_box(p,x,y,w,h,false);lv_obj_set_style_bg_color(o,lv_color_hex(0x28566D),0);
    ui_theme_separator(o);
}
static inline void as_graphic_rule(lv_obj_t *p,int x,int y,int w,int h)
{
 lv_obj_t *o=as_box(p,x,y,w,h,false);ui_theme_graphic(o);
 lv_obj_set_style_bg_color(o,lv_color_hex(UI_ACCENT_BLUE),0);lv_obj_set_style_bg_opa(o,LV_OPA_40,0);
}
static inline bool as_update(lv_obj_t *o,const char *text)
{
    if(!strcmp(lv_label_get_text(o),text)) return false;
    lv_label_set_text(o,text);
    return true;
}
static inline void as_color(lv_obj_t *o,uint32_t color)
{
    if(!lv_color_eq(lv_obj_get_style_text_color(o,0),lv_color_hex(color)))
        lv_obj_set_style_text_color(o,lv_color_hex(color),0);
}
static inline void as_fit(lv_obj_t *o)
{
    const lv_font_t *fonts[]={&ham_title_font,&lv_font_montserrat_16,&lv_font_montserrat_14};
    int width=lv_obj_get_style_width(o,0);
    for(unsigned i=0;i<3;i++) {
        lv_point_t size;lv_text_get_size(&size,lv_label_get_text(o),fonts[i],0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
        if(size.x<=width||i==2){lv_obj_set_style_text_font(o,fonts[i],0);break;}
    }
}
static inline lv_obj_t *as_header(const char *title,lv_event_cb_t menu,lv_event_cb_t settings)
{
    lv_obj_t *s=lv_screen_active();ui_theme_page(s);lv_obj_set_style_pad_all(s,12,0);
    lv_obj_set_style_bg_color(s,lv_color_hex(AS_NAVY),0);lv_obj_clear_flag(s,LV_OBJ_FLAG_SCROLLABLE);
    lv_event_cb_t actions[]={menu,settings};const char *symbols[]={LV_SYMBOL_BARS,LV_SYMBOL_WIFI};
    for(unsigned i=0;i<2;i++) {
        lv_obj_t *b=lv_button_create(s);lv_obj_remove_style_all(b);lv_obj_set_pos(b,i?942:0,0);lv_obj_set_size(b,58,48);
        lv_obj_set_style_bg_opa(b,LV_OPA_20,LV_STATE_PRESSED);lv_obj_set_style_bg_color(b,lv_color_hex(AS_CYAN),LV_STATE_PRESSED);
        lv_obj_t *icon=as_text(b,symbols[i],&lv_font_montserrat_28,AS_CYAN,0,0,40,34);lv_obj_center(icon);
        if(!i)lv_obj_add_event_cb(b,actions[i],LV_EVENT_SHORT_CLICKED,NULL);else lv_obj_clear_flag(b,LV_OBJ_FLAG_CLICKABLE);
    }
    as_rule(s,68,2,1,48);as_rule(s,934,2,1,48);
    as_text(s,title,&ham_header_font,AS_WHITE,80,-2,540,45);
    return as_text(s,"WAITING",&lv_font_montserrat_16,AS_MUTED,82,36,640,22);
}
