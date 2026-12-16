#include "ui_navigation.h"
static nav_id_t navigation_current;
#include "ham_overview.h"
#include "mission_home.h"
#include "mission_editorial.h"
#include "weather_locked_art.h"
#include "ui_theme.h"
#include "weather_service.h"
#include "maritime_service.h"
#include "aircraft_service.h"
#include "satellite_service.h"
#include "satellite_pass_view.h"
#include "solar_service.h"
#include "esp_heap_caps.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define ESP_ERROR_CHECK_WITHOUT_ABORT(x) ((void)(x))
#define UI_PAGE_HOME 0
static struct{bool setup_complete,use_fahrenheit;}app_state={true,true};
static weather_result_t weather_provider,weather_copy,*mission_weather_result=&weather_copy;
static aircraft_result_t air_provider,air_copy,*aircraft_ui_result=&air_copy;
static maritime_result_t sea_provider,maritime_latest_result;
static satellite_result_t sat_provider,satellite_ui_result;
static solar_result_t solar_provider;
static char saved_call[20]="KF8EFV",saved_grid[9]="EN82FS";
static unsigned clicked[7],reads;
static bool heavy_allowed=true,maritime_direct=false;
bool maritime_service_is_direct(void){return maritime_direct;}
static int64_t fake_us=10000000;
static time_t fake_now;
static time_t fixture_time(time_t *p){if(p)*p=fake_now;return fake_now;}
static int64_t esp_timer_get_time(void){return fake_us;}
static bool ui_heavy_refresh_allowed(void){return heavy_allowed;}
static esp_err_t app_state_save(void *x){(void)x;return ESP_OK;}
static void stability_diagnostics_set_ui_page(int page){(void)page;}
static void prepare_screen(void){ham_overview_reset();lv_obj_clean(lv_screen_active());lv_obj_clean(lv_layer_top());}
static void weather_action(lv_event_t *e){(void)e;clicked[0]++;}
static void sea_action(lv_event_t *e){(void)e;clicked[1]++;}
static void air_action(lv_event_t *e){(void)e;clicked[2]++;}
static void sat_action(lv_event_t *e){(void)e;clicked[3]++;}
static void ham_action(lv_event_t *e){(void)e;clicked[4]++;}
static void menu_action(lv_event_t *e){(void)e;clicked[5]++;}
static void settings_action(lv_event_t *e){(void)e;clicked[6]++;}
#define create_dashboard weather_action
#define create_maritime_dashboard sea_action
#define create_aircraft_dashboard air_action
#define create_satellite_dashboard sat_action
#define create_ham_dashboard ham_action
#define show_main_menu menu_action
#define create_settings_screen settings_action
static void radio_spots_service_get_station_callsign(char *out,size_t n){snprintf(out,n,"%s",saved_call);}
static void radio_spots_service_get_station_grid(char *out,size_t n){snprintf(out,n,"%s",saved_grid);}
bool weather_service_copy_latest(weather_result_t *out){reads++;*out=weather_provider;return true;}
bool maritime_service_copy_latest(maritime_result_t *out){reads++;*out=sea_provider;return true;}
bool aircraft_service_copy_latest(aircraft_result_t *out){reads++;*out=air_provider;return true;}
bool satellite_service_copy_latest(satellite_result_t *out){reads++;*out=sat_provider;return true;}
bool solar_service_copy_latest(solar_result_t *out){reads++;*out=solar_provider;return true;}
#define time fixture_time
#include "mission_home_controller.inc"
#undef time
static uint32_t framebuffer[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{
#ifdef MC_HOST_DIRECT
 (void)a;if(lv_display_flush_is_last(d))memcpy(framebuffer,p,sizeof(framebuffer));
#else
 unsigned w=a->x2-a->x1+1;for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*lv_display_get_buf_active(d)->header.stride,w*4);
#endif
 lv_display_flush_ready(d);
}
static unsigned objects(lv_obj_t *o){unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=objects(lv_obj_get_child(o,i));return n;}
static void bounds(lv_obj_t *o)
{lv_area_t a;lv_obj_get_coords(o,&a);if(a.x1<0||a.x2>=1024||a.y1<0||a.y2>=600)fprintf(stderr,"bounds %d %d %d %d\n",a.x1,a.y1,a.x2,a.y2);assert(a.x1>=0&&a.x2<1024&&a.y1>=0&&a.y2<600);for(unsigned i=0;i<lv_obj_get_child_count(o);i++)bounds(lv_obj_get_child(o,i));}
static lv_obj_t *find(lv_obj_t *o,const char *text)
{if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),text))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=find(lv_obj_get_child(o,i),text);if(r)return r;}return NULL;}
static void shot(const char *dir,const char *name)
{
 lv_obj_update_layout(lv_screen_active());bounds(lv_screen_active());lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());
 uint8_t *rgba=malloc(sizeof(framebuffer));assert(rgba);for(unsigned i=0;i<1024*600;i++){uint8_t *p=(uint8_t*)&framebuffer[i];rgba[4*i]=p[2];rgba[4*i+1]=p[1];rgba[4*i+2]=p[0];rgba[4*i+3]=255;}
 unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f);assert(fwrite(png,1,n,f)==n);fclose(f);free(png);free(rgba);
}
static void fixture(void)
{
 struct tm now={.tm_year=126,.tm_mon=10,.tm_mday=9,.tm_hour=19,.tm_min=35,.tm_sec=18};fake_now=timegm(&now);
 weather_provider=(weather_result_t){.status=WEATHER_CURRENT,.snapshot={.schema_version=1,.temperature_f=68,.wind_speed_mph=8,.alert_count=0,.alert_status_valid=true}};
 snprintf(weather_provider.snapshot.condition,64,"Partly sunny");snprintf(weather_provider.snapshot.wind_direction,8,"WSW");
 sea_provider=(maritime_result_t){.status=MARITIME_CACHED,.snapshot={.schema_version=1,.vessel_count=32,.passage_count_24h=437}};snprintf(sea_provider.snapshot.region,48,"Great Lakes");for(unsigned i=0;i<32;i++)sea_provider.snapshot.vessels[i].speed_knots=i<21?1.0f:.5f;
 air_provider=(aircraft_result_t){.status=AIRCRAFT_CURRENT,.snapshot={.schema_version=1,.target_count=24,.reported_count=123}};
 for(unsigned i=0;i<24;i++){air_provider.snapshot.targets[i].distance_nm=i+10;air_provider.snapshot.targets[i].position_valid=true;}
 air_provider.snapshot.targets[0].distance_nm=NAN;air_provider.snapshot.targets[1].distance_nm=-1;air_provider.snapshot.targets[2].distance_nm=6.4;
 snprintf(air_provider.snapshot.targets[2].registration,16,"N123AB");snprintf(air_provider.snapshot.targets[2].callsign,12,"DIFFERENT");
 sat_provider=(satellite_result_t){.status=SATELLITE_CURRENT,.snapshot={.schema_version=1,.valid_count=8}};
 sat_provider.snapshot.satellites[0]=(satellite_record_t){.above_horizon=true,.valid=true,.elevation=38,.azimuth=120,.name="AO-7",.aos_utc=(uint32_t)fake_now+86400};
 sat_provider.snapshot.satellites[1]=(satellite_record_t){.valid=true,.aos_utc=(uint32_t)fake_now+3162,.max_elevation=40};
 solar_provider=(solar_result_t){.status=SOLAR_CURRENT,.snapshot={.schema_version=1,.solar_flux=162,.kp_index=2,.a_index=8}};
}
static lv_indev_t *pointer;
static lv_point_t pointer_at;
static bool pointer_down;
static void pointer_read(lv_indev_t *i,lv_indev_data_t *data){(void)i;data->point=pointer_at;data->state=pointer_down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;}
static void tap(int x,int y){pointer_at=(lv_point_t){x,y};pointer_down=true;lv_indev_read(pointer);lv_tick_inc(30);lv_timer_handler();pointer_down=false;lv_indev_read(pointer);lv_tick_inc(30);lv_timer_handler();}
static void source_state_checks(const char *dir)
{
 app_state.use_fahrenheit=true;fixture();create_mission_dashboard(NULL);weather_provider.snapshot.alert_status_valid=false;refresh_mission_overview(NULL);assert(find(lv_screen_active(),"Unavailable")&&!find(lv_screen_active(),"None"));
 weather_provider.status=WEATHER_CACHED;weather_provider.snapshot.alert_status_valid=true;weather_provider.snapshot.alert_count=3;solar_provider.status=SOLAR_CACHED;sea_provider.status=MARITIME_CACHED;air_provider.status=AIRCRAFT_CACHED;sat_provider.status=SATELLITE_CACHED;refresh_mission_overview(NULL);
 assert(find(lv_screen_active(),"NWS")&&find(lv_screen_active(),"3 cached")&&!find(lv_screen_active(),"SAVED")&&!find(lv_screen_active(),"LIVE"));
 assert(lv_color_eq(lv_obj_get_style_text_color(find(lv_screen_active(),"GOOD"),0),lv_color_hex(UI_MUTED)));shot(dir,"mission-editorial-cached-actual");
 weather_provider.status=WEATHER_ERROR;air_provider.status=AIRCRAFT_ERROR;sea_provider.status=MARITIME_ERROR;sat_provider.status=SATELLITE_ERROR;solar_provider.status=SOLAR_ERROR;refresh_mission_overview(NULL);assert(!find(lv_screen_active(),"OFFLINE")&&find(lv_screen_active(),"NWS"));shot(dir,"mission-editorial-error-actual");
 fixture();maritime_direct=true;sea_provider.snapshot.passage_count_24h=0;create_mission_dashboard(NULL);assert(find(lv_screen_active(),"—"));maritime_direct=false;
 for(unsigned i=0;i<AIRCRAFT_MAX_TARGETS;i++)air_provider.snapshot.targets[i].position_valid=false;solar_provider.snapshot.solar_flux=NAN;refresh_mission_overview(NULL);assert(!find(lv_screen_active(),"N123AB")&&!find(lv_screen_active(),"GOOD"));
 fixture();weather_provider.snapshot.temperature_f=-105;weather_provider.snapshot.wind_speed_mph=125;snprintf(weather_provider.snapshot.condition,64,"Light freezing rain and fog/mist, then snow showers");air_provider.snapshot.reported_count=65535;create_mission_dashboard(NULL);shot(dir,"mission-editorial-long-actual");
 lv_obj_t *condition=find(lv_screen_active(),weather_provider.snapshot.condition);assert(condition);lv_point_t content;lv_text_get_size(&content,lv_label_get_text(condition),lv_obj_get_style_text_font(condition,0),lv_obj_get_style_text_letter_space(condition,0),0,lv_obj_get_width(condition),LV_TEXT_FLAG_NONE);assert(content.y<=lv_obj_get_height(condition));
 float values[]={-105,125,999,1e30f,NAN};for(unsigned i=0;i<5;i++){weather_provider.snapshot.temperature_f=values[i];refresh_mission_overview(NULL);lv_obj_update_layout(lv_screen_active());bounds(lv_screen_active());}
}
static lv_obj_t *find_image(lv_obj_t *o,const void *src)
{if(lv_obj_check_type(o,&lv_image_class)&&lv_image_get_src(o)==src)return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=find_image(lv_obj_get_child(o,i),src);if(r)return r;}return NULL;}
static void weather_art_checks(const char *dir)
{
 fixture();app_state.use_fahrenheit=true;snprintf(saved_call,20,"KF8EFV");snprintf(saved_grid,9,"EN82FS");weather_provider.snapshot.temperature_f=48;weather_provider.snapshot.wind_speed_mph=12;snprintf(weather_provider.snapshot.wind_direction,8,"ESE");
 create_mission_dashboard(NULL);unsigned count=objects(lv_screen_active());
 const char *names[]={"Light Rain and Fog/Mist","Snow showers","Thunderstorm","Fog","Partly sunny","Clear","Cloudy","Unknown"};
 const lv_image_dsc_t *arts[]={&wx_art_rain,&wx_art_snow,&wx_art_storm,&wx_art_fog,&wx_art_partly,&wx_art_sun,NULL,&wx_art_unknown};
 for(unsigned i=0;i<8;i++){
  snprintf(weather_provider.snapshot.condition,64,"%s",names[i]);refresh_mission_overview(NULL);lv_obj_update_layout(lv_screen_active());
  assert(objects(lv_screen_active())==count);assert(!find(lv_screen_active(),"LIVE")&&!find(lv_screen_active(),"UPDATING"));
  if(arts[i]){lv_obj_t *img=find_image(lv_screen_active(),arts[i]);assert(img);lv_obj_t *clip=lv_obj_get_parent(img);lv_area_t area;lv_obj_get_coords(clip,&area);assert(area.x1==93&&area.y1==132&&lv_obj_get_width(clip)==202&&lv_obj_get_height(clip)==132);assert(!lv_obj_has_flag(clip,LV_OBJ_FLAG_OVERFLOW_VISIBLE));assert(arts[i]->header.h*lv_image_get_scale_y(img)/256<=132);assert(arts[i]->header.w*lv_image_get_scale_x(img)/256<=202);}
  if(i==0)shot(dir,"mission-control-rain-spacing");if(i==6)shot(dir,"mission-control-cloud-spacing");
 }
 weather_provider.snapshot.condition[0]=0;refresh_mission_overview(NULL);assert(find_image(lv_screen_active(),&wx_art_unreported));shot(dir,"mission-control-condition-unreported");
 strcpy(weather_provider.snapshot.condition,"Fair");strcpy(weather_provider.snapshot.condition_icon,"https://api.weather.gov/icons/land/night/skc");refresh_mission_overview(NULL);assert(find_image(lv_screen_active(),&wx_art_clear_night));shot(dir,"mission-control-condition-clear-night");

}
static void reference_capture(const char *dir)
{
 fixture();struct tm now={.tm_year=126,.tm_mon=11,.tm_mday=6,.tm_hour=14,.tm_min=41,.tm_sec=14};fake_now=timegm(&now);
 weather_provider.snapshot.temperature_f=54;weather_provider.snapshot.wind_speed_mph=6;snprintf(weather_provider.snapshot.condition,64,"Cloudy");
 sea_provider.status=MARITIME_CURRENT;sea_provider.snapshot.provider_connected=true;sea_provider.snapshot.vessel_count=24;
 for(unsigned i=0;i<24;i++)sea_provider.snapshot.vessels[i].speed_knots=i<15?1:.1f;
 maritime_direct=true;air_provider.snapshot.reported_count=11;air_provider.snapshot.target_count=8;
 air_provider.snapshot.targets[2].distance_nm=12/1.150779448;
 memset(sat_provider.snapshot.satellites,0,sizeof(sat_provider.snapshot.satellites));sat_provider.snapshot.valid_count=8;
 for(unsigned i=0;i<7;i++){sat_provider.snapshot.satellites[i]=(satellite_record_t){.valid=true,.above_horizon=true,.elevation=20+i,.azimuth=72};snprintf(sat_provider.snapshot.satellites[i].name,25,"AO-%u",i);}
 sat_provider.snapshot.satellites[7]=(satellite_record_t){.valid=true,.aos_utc=(uint32_t)(fake_now+646)};
 create_mission_dashboard(NULL);shot(dir,"mission-editorial-controller-actual");
 /* Presentation-only reference fixture: the concept's satellite numbers are
  * illustrative, beyond this panel's eight-entry orbital roster. Runtime
  * controllers keep the real count and highest active satellite identity. */
 mission_editorial_row(MISSION_SATELLITES,0,"8",UI_TEXT);
 mission_editorial_row(MISSION_SATELLITES,1,"16",UI_AMBER);
 mission_editorial_row(MISSION_SATELLITES,2,"2",UI_AMBER);
 mission_editorial_row(MISSION_SATELLITES,3,"14:52",UI_AMBER);
 shot(dir,"mission-editorial-reference-actual");maritime_direct=false;
}
int main(int argc,char **argv)
{
 assert(argc==2);setenv("TZ","America/Detroit",1);tzset();lv_init();lv_display_t *d=lv_display_create(1024,600);
#ifdef MC_HOST_DIRECT
 static uint32_t buffer[1024*600];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_DIRECT);
#else
 static uint32_t buffer[1024*24];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);
#endif
 lv_display_set_flush_cb(d,flush);pointer=lv_indev_create();lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(pointer,pointer_read);reference_capture(argv[1]);fixture();create_mission_dashboard(NULL);
 const char *fields[]={"68","Partly sunny","8 mph","None","32","21","437","Great Lakes","123","24","N123AB","7.4 mi","1","8","AO-7","20:28","GOOD","162","2.0","8"};
 for(unsigned i=0;i<20;i++)assert(find(lv_screen_active(),fields[i]));
 assert(find(lv_screen_active(),"14:35:18")&&find(lv_screen_active(),"19:35:18"));shot(argv[1],"mission-control-actual");
 assert(!find(lv_screen_active(),LV_SYMBOL_RIGHT));
 unsigned tiles=0;
 for(unsigned i=0;i<lv_obj_get_child_count(lv_screen_active());i++){
  lv_obj_t *o=lv_obj_get_child(lv_screen_active(),i);
  if(lv_obj_check_type(o,&lv_button_class)){assert(lv_obj_get_width(o)>=44&&lv_obj_get_height(o)>=44);if(lv_obj_get_width(o)>200){tiles++;assert(!ui_theme_is_panel(o)&&!lv_obj_get_style_border_width(o,0)&&!lv_obj_get_style_bg_opa(o,0));lv_area_t a;lv_obj_get_coords(o,&a);tap(a.x1+2,a.y1+2);tap(a.x2-2,a.y2-2);}else lv_obj_send_event(o,LV_EVENT_SHORT_CLICKED,NULL);}
 }
 assert(tiles==5);for(unsigned i=0;i<5;i++)assert(clicked[i]==2);assert(clicked[5]==1);assert(clicked[6]==0);
 unsigned count=objects(lv_screen_active()),old_reads=reads;
 for(unsigned i=0;i<100;i++){fake_us+=1000;refresh_mission_overview((lv_timer_t*)1);}assert(reads==old_reads&&objects(lv_screen_active())==count);
 heavy_allowed=false;fake_us+=6000000;refresh_mission_overview((lv_timer_t*)1);assert(reads==old_reads);heavy_allowed=true;refresh_mission_overview((lv_timer_t*)1);assert(reads==old_reads+5);
 app_state.use_fahrenheit=false;weather_provider.snapshot.temperature_f=NAN;weather_provider.snapshot.wind_speed_mph=NAN;weather_provider.status=WEATHER_ERROR;fake_us+=6000000;refresh_mission_overview(NULL);assert(find(lv_screen_active(),"NWS")&&find(lv_screen_active(),"--")&&!find(lv_screen_active(),"OFFLINE"));shot(argv[1],"mission-control-offline");
 fixture();app_state.use_fahrenheit=false;fake_us+=6000000;refresh_mission_overview(NULL);assert(find(lv_screen_active(),"20")&&find(lv_screen_active(),"13 km/h"));
 air_provider.snapshot.reported_count=0;air_provider.snapshot.targets[2].registration[0]=0;refresh_mission_overview(NULL);assert(find(lv_screen_active(),"DIFFERENT"));
 fake_now+=8*3600;refresh_mission_overview(NULL);assert(find(lv_screen_active(),"November 9, 2026")&&find(lv_screen_active(),"03:35:18"));
 memset(&weather_provider,0,sizeof(weather_provider));memset(&sea_provider,0,sizeof(sea_provider));memset(&air_provider,0,sizeof(air_provider));memset(&sat_provider,0,sizeof(sat_provider));memset(&solar_provider,0,sizeof(solar_provider));saved_call[0]=saved_grid[0]=0;create_mission_dashboard(NULL);assert(find(lv_screen_active(),"SET CALLSIGN • SET GRID"));assert(!find(lv_screen_active(),"NONE"));shot(argv[1],"mission-control-waiting");
 snprintf(saved_call,20,"LONGCALLSIGN/P");snprintf(saved_grid,9,"AA00AA00");for(unsigned i=0;i<20;i++){fixture();create_mission_dashboard(NULL);refresh_mission_overview(NULL);lv_obj_update_layout(lv_screen_active());bounds(lv_screen_active());}source_state_checks(argv[1]);weather_art_checks(argv[1]);ham_overview_reset();lv_deinit();puts("Mission Control PASS: actual20 fields, count/nearest/source semantics, clocks across midnight, five actions/menu/settings, cadence, bounded navigation and theme insets");
}
