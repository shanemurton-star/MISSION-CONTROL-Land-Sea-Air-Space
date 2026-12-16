#include "lvgl.h"
#include "ui_theme.h"
#include "ham_overview.h"
#include "rf_editorial.h"
#include "solar_service.h"
#include "radio_spots_service.h"
#include "pota_service.h"
#include "logbook_service.h"
#include "spotting_service.h"
#include "wsjtx_service.h"
#include "aprs_service.h"
#include "esp_heap_caps.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
static solar_result_t solar_fixture;
static radio_spots_result_t band_fixture,band_copy,*radio_spots_ui_result=&band_copy;
static pota_result_t pota_fixture,pota_copy,*pota_ui_result=&pota_copy;
static logbook_stats_t book_fixture,book_copy,*logbook_ui_stats=&book_copy;
static logbook_state_t book_state;
static reach_summary_t reach_fixture;
static sp_view_t spots_fixture;
static wsjtx_result_t contact_fixture;
static aprs_overview_t aprs_fixture;
static bool available[8],heavy=true;
static unsigned reads,alert_refreshes,clicks[11];
static int64_t fake_us=10000000;
static time_t fake_now;
static time_t fixture_time(time_t *p){if(p)*p=fake_now;return fake_now;}
static int64_t esp_timer_get_time(void){return fake_us;}
static bool ui_heavy_refresh_allowed(void){return heavy;}
bool solar_service_copy_latest(solar_result_t *o){reads++;*o=solar_fixture;return available[0];}
bool radio_spots_service_copy_latest(radio_spots_result_t *o){reads++;*o=band_fixture;return available[1];}
bool pota_service_copy_latest(pota_result_t *o){reads++;*o=pota_fixture;return available[2];}
bool logbook_service_copy_state(logbook_state_t *o){reads++;*o=book_state;return available[3];}
bool logbook_service_copy_stats(logbook_stats_t *o){*o=book_fixture;return available[3];}
bool radio_spots_service_copy_reach_summary(reach_summary_t *o){reads++;*o=reach_fixture;return available[4];}
bool radio_spots_service_peek_signal_reach(radio_spots_status_t *s,int64_t *f,int64_t *n,bool *has){*s=RADIO_SPOTS_CURRENT;*f=fake_now;*n=fake_now+300;*has=available[4];return true;}
bool spotting_service_view(const sp_filter_t *filter,unsigned offset,bool watchlist,const uint64_t *frozen,unsigned count,sp_view_t *o){(void)offset;(void)watchlist;(void)frozen;(void)count;reads++;assert(filter->age_minutes==15);*o=spots_fixture;return available[5];}
bool wsjtx_service_copy_latest(wsjtx_result_t *o){reads++;*o=contact_fixture;return available[6];}
bool aprs_service_copy_overview(aprs_overview_t *o){reads++;*o=aprs_fixture;return available[7];}
static void refresh_grid_opportunities(void){alert_refreshes++;ham_overview_alerts(3,true);}
#define time fixture_time
#include "rf_overview_controller.inc"
#undef time
static lv_obj_t *find(lv_obj_t *o,const char *s){if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),s))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=find(lv_obj_get_child(o,i),s);if(r)return r;}return NULL;}
static unsigned objects(lv_obj_t *o){unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=objects(lv_obj_get_child(o,i));return n;}
static void bounds(lv_obj_t *o){if(lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return;lv_area_t a;lv_obj_get_coords(o,&a);if(a.x1<0||a.y1<0||a.x2>=1024||a.y2>=600)fprintf(stderr,"out of bounds %d %d %d %d\n",a.x1,a.y1,a.x2,a.y2);assert(a.x1>=0&&a.y1>=0&&a.x2<1024&&a.y2<600);for(unsigned i=0;i<lv_obj_get_child_count(o);i++)bounds(lv_obj_get_child(o,i));}
static uint32_t framebuffer[1024*600],draw_buffer[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *pixels){
#ifdef MC_HOST_DIRECT
 (void)a;if(lv_display_flush_is_last(d))memcpy(framebuffer,pixels,sizeof(framebuffer));
#else
 unsigned w=a->x2-a->x1+1;for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,pixels+(y-a->y1)*lv_display_get_buf_active(d)->header.stride,w*4);
#endif
 lv_display_flush_ready(d);
}
static void shot(const char *dir,const char *name){lv_obj_update_layout(lv_screen_active());bounds(lv_screen_active());lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());uint8_t *rgba=malloc(sizeof(framebuffer));for(unsigned i=0;i<1024*600;i++){uint8_t *p=(uint8_t*)&framebuffer[i];rgba[4*i]=p[2];rgba[4*i+1]=p[1];rgba[4*i+2]=p[0];rgba[4*i+3]=255;}unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f&&fwrite(png,1,n,f)==n);fclose(f);free(png);free(rgba);}
static void action(lv_event_t *e){clicks[(uintptr_t)lv_event_get_user_data(e)]++;}
#define CALLBACK(n) static void action##n(lv_event_t *e){(void)e;clicks[n]++;}
CALLBACK(0) CALLBACK(1) CALLBACK(2) CALLBACK(3) CALLBACK(4) CALLBACK(5) CALLBACK(6) CALLBACK(7) CALLBACK(8) CALLBACK(9) CALLBACK(10)
static void create(const char *call,const char *grid){ham_overview_reset();lv_obj_clean(lv_screen_active());lv_event_cb_t actions[]={action0,action1,action2,action3,action4,action5,action6,action7};ham_overview_create(actions,call,grid,action8,action9);ham_overview_alert_action(action10);ham_overview_alert_action(action10);}
static lv_indev_t *pointer;static lv_point_t at;static bool down;
static void pointer_read(lv_indev_t *i,lv_indev_data_t *d){(void)i;d->point=at;d->state=down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static void tap(int x,int y){at=(lv_point_t){x,y};down=true;lv_indev_read(pointer);lv_tick_inc(30);lv_timer_handler();down=false;lv_indev_read(pointer);lv_tick_inc(30);lv_timer_handler();}
static void fixture(void){
 memset(&solar_fixture,0,sizeof(solar_fixture));memset(&band_fixture,0,sizeof(band_fixture));memset(&pota_fixture,0,sizeof(pota_fixture));memset(&book_fixture,0,sizeof(book_fixture));memset(&reach_fixture,0,sizeof(reach_fixture));memset(&spots_fixture,0,sizeof(spots_fixture));memset(&contact_fixture,0,sizeof(contact_fixture));memset(&aprs_fixture,0,sizeof(aprs_fixture));for(unsigned i=0;i<8;i++)available[i]=true;
 solar_fixture=(solar_result_t){.status=SOLAR_CURRENT,.snapshot={.schema_version=1,.solar_flux=137,.a_index=6,.kp_index=1.7}};
 band_fixture.status=RADIO_SPOTS_CURRENT;band_fixture.snapshot.schema_version=1;band_fixture.snapshot.total_reports=444;band_fixture.snapshot.band_counts[5]=161;band_fixture.snapshot.band_counts[3]=75;band_fixture.snapshot.band_counts[1]=12;
 pota_fixture.status=POTA_CURRENT;pota_fixture.snapshot.schema_version=1;pota_fixture.snapshot.total_active=142;pota_fixture.snapshot.spot_count=32;pota_fixture.snapshot.spots[0].latitude=42;pota_fixture.snapshot.spots[0].distance_miles=24;snprintf(pota_fixture.snapshot.spots[0].reference,20,"US-0001");
 book_state.status=LOGBOOK_READY;book_fixture.total_qsos=24000;book_fixture.unique_callsigns=860;book_fixture.unique_dxcc=86;book_fixture.recent_count=1;snprintf(book_fixture.recent[0].call,20,"W8ABC");
 reach_fixture.has_snapshot=true;reach_fixture.status=RADIO_SPOTS_CURRENT;reach_fixture.distance_valid=true;reach_fixture.receivers=128;reach_fixture.reports=224;reach_fixture.farthest_miles=9912;for(unsigned i=0;i<8;i++)reach_fixture.bands[i]=1;
 spots_fixture.matched=247;spots_fixture.stations=128;spots_fixture.watches=6;spots_fixture.rows=1;spots_fixture.sources[0].state=SP_CONNECTED;snprintf(spots_fixture.reports[0].call,20,"K8ABC");
 contact_fixture.status=WSJTX_LIVE;contact_fixture.callbook_valid=true;snprintf(contact_fixture.callsign,20,"DL1ABC");snprintf(contact_fixture.callbook_name,64,"ANNA WEBER");snprintf(contact_fixture.callbook_country,48,"Germany");snprintf(contact_fixture.callbook_grid,9,"JO62");
 aprs_fixture.tracked=26;aprs_fixture.mobile=8;aprs_fixture.connected=true;aprs_fixture.status=APRS_CURRENT;snprintf(aprs_fixture.last_call,20,"K1TEST-9");
}
int main(int argc,char **argv){
 assert(argc==2);setenv("TZ","America/Detroit",1);tzset();struct tm now={.tm_year=126,.tm_mon=11,.tm_mday=6,.tm_hour=18,.tm_min=28,.tm_sec=6};fake_now=timegm(&now);
 lv_init();lv_display_t *d=lv_display_create(1024,600);lv_display_set_color_format(d,LV_COLOR_FORMAT_ARGB8888);lv_display_set_buffers(d,draw_buffer,NULL,sizeof(draw_buffer),
#ifdef MC_HOST_DIRECT
 LV_DISPLAY_RENDER_MODE_DIRECT
#else
 LV_DISPLAY_RENDER_MODE_PARTIAL
#endif
 );lv_display_set_flush_cb(d,flush);lv_lodepng_init();pointer=lv_indev_create();lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(pointer,pointer_read);
 fixture();create("KF8EFV","EN82FS");refresh_ham_overview(NULL);assert(find(lv_screen_active(),"24,000")&&find(lv_screen_active(),"Germany")&&find(lv_screen_active(),"DL1ABC")&&find(lv_screen_active(),"Ready"));assert(find(lv_screen_active(),"December 6, 2026")&&find(lv_screen_active(),"13:28:06")&&find(lv_screen_active(),"18:28:06"));
 lv_obj_update_layout(lv_screen_active());
 unsigned button_count=0;for(unsigned i=0;i<lv_obj_get_child_count(lv_screen_active());i++){lv_obj_t *o=lv_obj_get_child(lv_screen_active(),i);if(lv_obj_check_type(o,&lv_button_class)){button_count++;if(lv_obj_get_width(o)<44||lv_obj_get_height(o)<44)fprintf(stderr,"SMALL BUTTON %u %dx%d at%d,%d\n",i,(int)lv_obj_get_width(o),(int)lv_obj_get_height(o),(int)lv_obj_get_x(o),(int)lv_obj_get_y(o));assert(lv_obj_get_width(o)>=44&&lv_obj_get_height(o)>=44);assert(!lv_obj_get_style_border_width(o,0)&&!lv_obj_get_style_bg_opa(o,0));}}assert(button_count==11);
 const char *captions[]={"REPORTS · LAST HOUR","REPORTS · LAST 15 MIN","UNIQUE RECEIVERS"};for(unsigned i=0;i<3;i++){lv_obj_t *o=find(lv_screen_active(),captions[i]);assert(o);lv_point_t size;lv_text_get_size(&size,captions[i],lv_obj_get_style_text_font(o,0),lv_obj_get_style_text_letter_space(o,0),0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);assert(size.x<=lv_obj_get_width(o));}
 assert(!find(lv_screen_active(),"LIVE")&&!find(lv_screen_active(),LV_SYMBOL_RIGHT));shot(argv[1],"rf-controller-actual");
 /* Reference values pass through the same native renderer as production. */
 ham_overview_row(HAM_CONTACT,3,"","Ready",UI_MINT);shot(argv[1],"rf-reference-actual");refresh_ham_overview(NULL);
 for(unsigned i=0;i<8;i++){int x=(int[]){20,265,512,761}[i%4];tap(x+3,i<4?68:293);tap(x+230,i<4?282:515);assert(clicks[i]==2);}
 tap(45,25);tap(990,25);tap(930,28);assert(clicks[8]==1&&clicks[9]==1&&clicks[10]==1);
 const unsigned badge_cases[]={0,1,9,10,99,100,4294967295U};
 for(unsigned j=0;j<7;j++){ham_overview_alerts(badge_cases[j],true);lv_obj_update_layout(lv_screen_active());char filename[64];snprintf(filename,sizeof(filename),"rf-badge-%u",badge_cases[j]);shot(argv[1],filename);
 if(badge_cases[j]){char caption[8];if(badge_cases[j]>99)strcpy(caption,"99+");else snprintf(caption,sizeof(caption),"%u",badge_cases[j]);lv_obj_t *badge=find(lv_screen_active(),caption);assert(badge);lv_area_t a;lv_obj_get_coords(badge,&a);assert(a.x1>=898&&a.x2<962&&a.y1>=3&&a.y2<51);}}
 unsigned count=objects(lv_screen_active()),r=reads;for(unsigned i=0;i<100;i++){fake_us+=1000;refresh_ham_overview((lv_timer_t*)1);}assert(objects(lv_screen_active())==count&&reads==r);heavy=false;fake_us+=6000000;refresh_ham_overview((lv_timer_t*)1);assert(reads==r);heavy=true;refresh_ham_overview((lv_timer_t*)1);assert(reads==r+8);
 ham_overview_alerts(0,true);tap(930,28);assert(clicks[10]==2);ham_overview_alerts(147,true);assert(find(lv_screen_active(),"99+"));tap(946,15);assert(clicks[10]==3);ham_overview_alerts(147,false);assert(lv_obj_has_flag(lv_obj_get_parent(find(lv_screen_active(),"99+")),LV_OBJ_FLAG_HIDDEN));shot(argv[1],"rf-alert-unavailable-actual");
 for(unsigned i=0;i<8;i++)available[i]=false;refresh_ham_overview(NULL);assert(!find(lv_screen_active(),"GOOD")&&!find(lv_screen_active(),"DL1ABC")&&!find(lv_screen_active(),"Germany"));shot(argv[1],"rf-unavailable-actual");
 fixture();solar_fixture.status=SOLAR_CACHED;create("LONGCALLSIGN/P","AA00AA00");refresh_ham_overview(NULL);assert(lv_color_eq(lv_obj_get_style_text_color(find(lv_screen_active(),"GOOD"),0),lv_color_hex(UI_MUTED)));shot(argv[1],"rf-cached-actual");
 snprintf(contact_fixture.callsign,20,"LONGCALLSIGN/P");snprintf(contact_fixture.callbook_country,48,"United States of America");snprintf(contact_fixture.callbook_name,64,"A VERY LONG OPERATOR NAME THAT MUST REMAIN BOUNDED");book_fixture.total_qsos=4294967295U;reach_fixture.limited=true;refresh_ham_overview(NULL);assert(find(lv_screen_active(),"128+"));shot(argv[1],"rf-long-actual");
 snprintf(contact_fixture.callbook_country,48,"Curaçao");snprintf(contact_fixture.callbook_name,64,"José García");refresh_ham_overview(NULL);lv_obj_t *country=find(lv_screen_active(),"Curaçao");lv_obj_t *name=find(lv_screen_active(),"José García");assert(country&&name);lv_font_glyph_dsc_t glyph;assert(lv_font_get_glyph_dsc(lv_obj_get_style_text_font(country,0),&glyph,0xE7,0)&&!glyph.is_placeholder);assert(lv_font_get_glyph_dsc(lv_obj_get_style_text_font(name,0),&glyph,0xE9,0)&&!glyph.is_placeholder);shot(argv[1],"rf-international-actual");
 solar_fixture.snapshot.solar_flux=NAN;refresh_ham_overview(NULL);assert(!find(lv_screen_active(),"GOOD"));for(unsigned i=0;i<20;i++){create("KF8EFV","EN82FS");fixture();refresh_ham_overview(NULL);lv_obj_update_layout(lv_screen_active());bounds(lv_screen_active());}
 ham_overview_reset();lv_obj_clean(lv_screen_active());ham_overview_alerts(2,true);ham_overview_alert_action(action10);ham_overview_row(0,0,"","ignored",0);lv_deinit();puts("RF editorial PASS: production refresh, all eight actions/menu/Wi-Fi/bell, badge lifecycle, real metrics/country/windows, grouped counts, clocks/footer, long/unknown/cached states, heavy gating, bounded repeated refresh and teardown.");
}
