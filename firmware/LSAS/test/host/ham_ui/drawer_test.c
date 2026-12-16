#include "lvgl.h"
#include "ui_theme.h"
#include "ui_stall_watch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "src/libs/lodepng/lodepng.h"

static lv_obj_t *navigation_drawer;
static bool reported_open, pressed;
static unsigned selected;
static bool maritime_demo_visible;
static void stability_diagnostics_set_drawer(bool open) { reported_open = open; }
static lv_indev_t *fake_touch(void) { return (lv_indev_t *)(uintptr_t)1; }
static lv_indev_state_t fake_state(lv_indev_t *touch)
{ (void)touch; return pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED; }
#define bsp_display_get_input_dev fake_touch
#define lv_indev_get_state fake_state
static bool maritime_live_active(void) { return true; }
static void action(lv_event_t *event)
{ (void)event; selected++; lv_obj_clean(lv_layer_top()); }
#define create_mission_dashboard action
#define create_settings_screen action
#define turn_off_display action
#define create_dashboard action
#define create_maritime_dashboard action
#define create_aircraft_dashboard action
#define create_satellite_dashboard action
#define create_ham_dashboard action
#define create_system_health_screen action
#define create_solar_dashboard action
#define create_radio_spots_dashboard action
#define create_pota_dashboard action
#define create_logbook_dashboard action
#define create_signal_reach_dashboard action
#define create_hf_forecast_dashboard action
#define create_contact_lookup_placeholder action
#define create_aprs_dashboard action
#define create_my_pota_dashboard action
#define show_opportunity_inbox action
#define create_maritime_demo action
#include "drawer_controller.inc"

static uint32_t framebuffer[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*(a->x2-a->x1+1)*4,(a->x2-a->x1+1)*4);lv_display_flush_ready(d);}
static void screenshot(const char *directory,unsigned kind)
{lv_obj_invalidate(lv_screen_active());lv_obj_invalidate(lv_layer_top());lv_refr_now(lv_display_get_default());unsigned char *rgba=malloc(sizeof(framebuffer));assert(rgba);for(unsigned i=0;i<1024*600;i++){uint8_t *s=(uint8_t *)(framebuffer+i),*d=rgba+i*4;d[0]=s[2];d[1]=s[1];d[2]=s[0];d[3]=255;}unsigned char *png;size_t size;assert(!lodepng_encode32(&png,&size,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/drawer-%u.png",directory,kind);FILE *f=fopen(path,"wb");assert(f);assert(fwrite(png,1,size,f)==size);fclose(f);free(png);free(rgba);}
static unsigned objects(lv_obj_t *o)
{ unsigned n=1; for(unsigned i=0;i<lv_obj_get_child_count(o);i++) n+=objects(lv_obj_get_child(o,i)); return n; }
static void watch_tests(void)
{
    ui_stall_watch_t state={0};
    assert(ui_stall_watch_poll(&state,4999,0)==UI_STALL_QUIET);
    assert(ui_stall_watch_poll(&state,5000,0)==UI_STALL_REPORT);
    assert(ui_stall_watch_poll(&state,14999,0)==UI_STALL_QUIET);
    assert(ui_stall_watch_poll(&state,15000,0)==UI_STALL_REPORT);
    assert(ui_stall_watch_poll(&state,25000,0)==UI_STALL_REPORT);
    assert(ui_stall_watch_poll(&state,30001,30000)==UI_STALL_RECOVERED);
    assert(ui_stall_watch_poll(&state,31000,31000)==UI_STALL_QUIET);
    assert(ui_stall_watch_poll(&state,36000,31000)==UI_STALL_REPORT);
    state=(ui_stall_watch_t){0};
    assert(ui_stall_watch_poll(&state,3000,UINT32_MAX-1999)==UI_STALL_REPORT);
    assert(ui_stall_watch_poll(&state,4000,4000)==UI_STALL_RECOVERED);
}
int main(int argc,char **argv)
{
    watch_tests(); lv_init();
    lv_display_t *display=lv_display_create(1024,600);
    static uint32_t buffer[1024*40];
    lv_display_set_buffers(display,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display,flush);
    lv_display_set_color_format(display,LV_COLOR_FORMAT_XRGB8888);ui_theme_page(lv_screen_active());
    const lv_event_cb_t menus[]={show_main_menu,show_ham_menu,show_maritime_menu};
    const unsigned expected[]={6,11,2};
    for(unsigned cycle=0;cycle<20;cycle++) for(unsigned kind=0;kind<3;kind++) {
        lv_tick_inc(500); assert(ui_heavy_refresh_allowed());
        pressed=true; assert(!ui_heavy_refresh_allowed()); pressed=false;
        lv_display_trigger_activity(display); assert(!ui_heavy_refresh_allowed());
        lv_tick_inc(500); menus[kind](NULL); lv_obj_update_layout(lv_layer_top());
        assert(navigation_drawer&&reported_open&&lv_obj_get_child_count(lv_layer_top())==1);
        unsigned count=objects(lv_layer_top()); menus[kind](NULL); assert(objects(lv_layer_top())==count);
        lv_tick_inc(30000); assert(!ui_heavy_refresh_allowed());
        lv_obj_t *panel=lv_obj_get_child(navigation_drawer,0);
        lv_obj_t *links=lv_obj_get_child(panel,2);
        assert(lv_obj_get_child_count(links)==expected[kind]);
        assert(lv_obj_get_style_border_width(panel,0)==UI_PANEL_BORDER_PX);
        if(!cycle&&argc>1)screenshot(argv[1],kind);
        unsigned before=selected;
        lv_obj_scroll_by(links,0,-120,LV_ANIM_OFF); assert(selected==before);
        if(cycle%3==0) {
            lv_obj_t *row=lv_obj_get_child(links,expected[kind]-1);
            assert(lv_obj_get_height(row)==44);
            lv_obj_send_event(row,LV_EVENT_SHORT_CLICKED,NULL); assert(selected==before+1);
        } else if(cycle%3==1) {
            lv_obj_send_event(navigation_drawer,LV_EVENT_PRESSED,NULL);
            assert(navigation_drawer&&!ui_heavy_refresh_allowed());
            lv_tick_inc(10); lv_timer_handler();
        } else lv_obj_clean(lv_layer_top());
        assert(!navigation_drawer&&!reported_open&&lv_obj_get_child_count(lv_layer_top())==0);
        lv_tick_inc(500); assert(ui_heavy_refresh_allowed());
    }
    puts("Drawer admission/lifecycle, duplicate-open, navigation/scroll, async close and 30-second stall/recovery checks passed");
    return 0;
}
