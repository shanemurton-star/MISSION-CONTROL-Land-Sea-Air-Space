#include "ui_navigation.h"
#include "editorial_widgets.h"
static nav_id_t navigation_current;
#include "weather_observatory.h"
#include "observatory_dossiers.h"
#include "weather_icons.h"
#include "weather_locked_art.h"
#include "aircraft_art.h"
#include "recovery_art.h"
#include "aircraft_panel.h"
#include "aircraft_view_model.h"
#include "satellite_panel.h"
#include "satellite_pass_view.h"
#include "air_space_style.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <time.h>
#define ESP_ERROR_CHECK_WITHOUT_ABORT(x) ((void)(x))
#define UI_PAGE_WEATHER 1
static struct {bool setup_complete,use_fahrenheit;char location_name[96];double latitude,longitude;}app_state={true,true,"WATERFORD, MI",42.79,-83.63};
static weather_observatory_t weather_view;
static aircraft_dossier_t aircraft_dossier_view;
static satellite_dossier_t satellite_dossier_view;
static lv_obj_t *weather_source_label,*weather_status_lamp,*weather_temperature_label,*weather_condition_label,*weather_wind_label,*weather_gust_label,*weather_humidity_label,*weather_aqi_label,*weather_aqi_caption,*weather_forecast_label,*weather_tomorrow_label,*weather_alert_label,*weather_current_icon,*weather_today_icon,*weather_tomorrow_icon,*weather_local_clock_label,*weather_date_label,*weather_utc_clock_label;
static int64_t weather_rendered_at;
static weather_result_t provider;
static bool provider_available=true,heavy_allowed=true;
static aircraft_result_t air_data,*aircraft_ui_result=&air_data;
static aircraft_target_t aircraft_selected_target,aircraft_alias_target;
static size_t aircraft_selected_index;
static bool aircraft_selected_valid,aircraft_detail_open,aircraft_view_dirty;
static lv_obj_t *aircraft_route_label,*aircraft_alias_field,*aircraft_alias_star;
static aircraft_route_result_t route_provider;
static aircraft_favorite_t saved[AIRCRAFT_FAVORITES_MAX];
static unsigned saved_count,route_requests,track_opens,menus,settings,setup_saves;
static satellite_result_t satellite_ui_result;
static uint32_t satellite_dossier_catalog,satellite_row_catalog[SATELLITE_COUNT];
static lv_obj_t *satellite_dossier_status;
static time_t fake_now=1794166500;
static time_t fixture_time(time_t *p){if(p)*p=fake_now;return fake_now;}
static bool label_update_if_changed(lv_obj_t *o,const char *text){return as_update(o,text);}
static bool ui_heavy_refresh_allowed(void){return heavy_allowed;}
static void stability_diagnostics_set_ui_page(int page){(void)page;}
static esp_err_t app_state_save(void *state){(void)state;setup_saves++;return ESP_OK;}
static void show_main_menu(lv_event_t *e){(void)e;menus++;}
static void create_settings_screen(lv_event_t *e){(void)e;settings++;}
static void prepare_screen(void)
{
 lv_obj_clean(lv_layer_top());lv_obj_clean(lv_screen_active());
 memset(&weather_view,0,sizeof(weather_view));memset(&aircraft_dossier_view,0,sizeof(aircraft_dossier_view));memset(&satellite_dossier_view,0,sizeof(satellite_dossier_view));
 weather_temperature_label=weather_source_label=NULL;weather_rendered_at=0;aircraft_route_label=NULL;aircraft_detail_open=false;aircraft_alias_field=aircraft_alias_star=NULL;satellite_dossier_catalog=0;satellite_dossier_status=NULL;
}
static void create_aircraft_track_page(lv_event_t *e){(void)e;track_opens++;prepare_screen();}
static void close_vessel_details(lv_event_t *e){lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(lv_event_get_target_obj(e))));}
bool weather_service_copy_latest(weather_result_t *out){if(!provider_available)return false;*out=provider;return true;}
esp_err_t aircraft_service_request_route(const char *callsign){(void)callsign;route_requests++;return ESP_OK;}
bool aircraft_service_copy_route(aircraft_route_result_t *out){*out=route_provider;return true;}
bool aircraft_service_is_favorite(const char *hex){for(unsigned i=0;i<saved_count;i++)if(!strcasecmp(saved[i].hex,hex))return true;return false;}
size_t aircraft_service_copy_favorite_records(aircraft_favorite_t *out,size_t n){size_t count=saved_count<n?saved_count:n;memcpy(out,saved,count*sizeof(*saved));return count;}
esp_err_t aircraft_service_set_favorite(const char *hex,bool enabled)
{
 for(unsigned i=0;i<saved_count;i++)if(!strcasecmp(saved[i].hex,hex)){if(!enabled){saved[i]=saved[--saved_count];}return ESP_OK;}
 if(!enabled)return ESP_OK;if(saved_count==8)return ESP_ERR_NO_MEM;memset(&saved[saved_count],0,sizeof(saved[0]));snprintf(saved[saved_count++].hex,9,"%s",hex);return ESP_OK;
}
esp_err_t aircraft_service_set_favorite_target(const aircraft_target_t *t,bool enabled){return aircraft_service_set_favorite(t->hex,enabled);}
esp_err_t aircraft_service_set_favorite_label(const char *hex,const char *name){for(unsigned i=0;i<saved_count;i++)if(!strcasecmp(saved[i].hex,hex)){snprintf(saved[i].friendly_name,28,"%s",name);return ESP_OK;}return ESP_ERR_INVALID_ARG;}
#define time fixture_time
#include "weather_dossiers_controller.inc"
#undef time
static uint32_t framebuffer[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{
#ifdef MC_HOST_DIRECT
 (void)a;if(lv_display_flush_is_last(d))memcpy(framebuffer,p,sizeof(framebuffer));
#else
 unsigned width=a->x2-a->x1+1;for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*lv_display_get_buf_active(d)->header.stride,width*4);
#endif
 lv_display_flush_ready(d);
}
static unsigned objects(lv_obj_t *o){unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=objects(lv_obj_get_child(o,i));return n;}
static void bounds(lv_obj_t *o)
{
 if(lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return;lv_area_t a;lv_obj_get_coords(o,&a);
 if(a.x1<0||a.y1<0||a.x2>=1024||a.y2>=600)fprintf(stderr,"Bounds %d,%d..%d,%d: %s\n",a.x1,a.y1,a.x2,a.y2,lv_obj_check_type(o,&lv_label_class)?lv_label_get_text(o):"object");
 assert(a.x1>=0&&a.y1>=0&&a.x2<1024&&a.y2<600);
 if(lv_obj_has_flag(o,LV_OBJ_FLAG_SCROLLABLE)&&o!=lv_screen_active()&&o!=lv_layer_top())return;
 for(unsigned i=0;i<lv_obj_get_child_count(o);i++)bounds(lv_obj_get_child(o,i));
}
static void shot(const char *dir,const char *name)
{

 lv_obj_update_layout(lv_screen_active());lv_obj_update_layout(lv_layer_top());bounds(lv_screen_active());bounds(lv_layer_top());
 lv_obj_invalidate(lv_screen_active());lv_obj_invalidate(lv_layer_top());lv_refr_now(lv_display_get_default());
 lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());
 uint8_t *rgba=malloc(sizeof(framebuffer));assert(rgba);
 for(unsigned i=0;i<1024*600;i++){const uint8_t *s=(uint8_t*)&framebuffer[i];rgba[i*4]=s[2];rgba[i*4+1]=s[1];rgba[i*4+2]=s[0];rgba[i*4+3]=255;}
 unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f);assert(fwrite(png,1,n,f)==n);fclose(f);free(png);free(rgba);
}
static lv_obj_t *find(lv_obj_t *o,const char *text)
{if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),text))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=find(lv_obj_get_child(o,i),text);if(r)return r;}return NULL;}
static lv_obj_t *find_button(lv_obj_t *o,const char *text)
{lv_obj_t *t=find(o,text);return t?lv_obj_get_parent(t):NULL;}
static void press(lv_obj_t *o){assert(o);lv_obj_send_event(o,LV_EVENT_PRESSED,NULL);lv_timer_handler();}
static void weather_fixture(void)
{
 memset(&provider,0,sizeof(provider));provider.status=WEATHER_CURRENT;weather_snapshot_t *w=&provider.snapshot;
 w->fetched_at_utc=fake_now;w->temperature_f=52;w->humidity_percent=64;w->dew_point_f=40;w->wind_speed_mph=8;w->wind_gust_mph=14;w->pressure_in_hg=30.12;w->uv_index=1.4;w->us_aqi=28;w->air_quality_valid=true;w->alert_status_valid=true;
 w->has_today_high=w->has_today_low=w->has_tomorrow_high=w->has_tomorrow_low=true;w->today_high_f=56;w->today_low_f=39;w->tomorrow_high_f=51;w->tomorrow_low_f=42;
 snprintf(w->condition,64,"Partly cloudy");snprintf(w->today_condition,48,"Partly cloudy");snprintf(w->tomorrow_condition,48,"Chance of rain");snprintf(w->wind_direction,8,"WNW");
 int temps[]={52,53,51,49,47,46,45,44,44,43,42,42},prec[]={10,10,15,20,30,40,50,60,55,40,30,25};w->hourly_count=12;
 for(unsigned i=0;i<12;i++){weather_hour_t *h=&w->hourly[i];h->temperature_f=temps[i];h->precipitation_percent=prec[i];snprintf(h->condition,48,"%s",i<3?"partly cloudy":i>=6&&i<10?"rain":"cloudy");snprintf(h->wind,24,"%u MPH",i<3?8:i<6?6:4);snprintf(h->time,20,"2026-11-%02uT%02u:00",8+(15+i)/24,(15+i)%24);}
}
static void weather_checks(const char *dir)
{
 weather_fixture();app_state.use_fahrenheit=true;create_dashboard(NULL);refresh_weather_dashboard(NULL);
 shot(dir,"weather-actual");
 assert(!strcmp(lv_label_get_text(weather_view.temperature),"52"));assert(!strcmp(lv_label_get_text(weather_view.category),"Good"));
 assert(find(lv_screen_active(),"56° / 39°"));assert(strstr(lv_label_get_text(weather_view.environment[0]),"30.12"));
 unsigned n=objects(lv_screen_active());for(unsigned i=0;i<100;i++)refresh_weather_dashboard(NULL);assert(n==objects(lv_screen_active()));
 unsigned cats[]={0,50,51,100,101,150,151,200,201,300,301};const char *expected[]={"Good","Good","Moderate","Moderate","Sensitive groups","Sensitive groups","Unhealthy","Unhealthy","Very unhealthy","Very unhealthy","Hazardous"};
 for(unsigned i=0;i<11;i++){provider.snapshot.us_aqi=cats[i];provider.snapshot.fetched_at_utc++;refresh_weather_dashboard(NULL);assert(!strcmp(lv_label_get_text(weather_view.category),expected[i]));}
 provider.snapshot.temperature_f=NAN;provider.snapshot.wind_speed_mph=NAN;provider.snapshot.wind_gust_mph=NAN;provider.snapshot.humidity_percent=NAN;provider.snapshot.dew_point_f=NAN;provider.snapshot.pressure_in_hg=NAN;provider.snapshot.uv_index=NAN;provider.snapshot.air_quality_valid=false;
 provider.snapshot.has_today_high=false;provider.snapshot.has_tomorrow_low=false;provider.snapshot.fetched_at_utc++;refresh_weather_dashboard(NULL);
 assert(!strcmp(lv_label_get_text(weather_view.temperature),"--"));assert(!strcmp(lv_label_get_text(weather_view.aqi),"--"));assert(strstr(lv_label_get_text(weather_view.high_low[0]),"--°"));shot(dir,"weather-missing-actual");
 weather_fixture();provider.snapshot.fetched_at_utc++;provider.snapshot.wind_speed_mph=.1;app_state.use_fahrenheit=false;refresh_weather_dashboard(NULL);assert(!strcmp(lv_label_get_text(weather_view.temperature),"11"));assert(!strcmp(lv_label_get_text(weather_view.direction),"Calm"));assert(strstr(lv_label_get_text(weather_view.environment[1]),"4°C"));
 provider.status=WEATHER_CACHED;refresh_weather_dashboard(NULL);assert(strstr(lv_label_get_text(weather_view.source),"Cached"));
 provider.status=WEATHER_ERROR;refresh_weather_dashboard(NULL);assert(strstr(lv_label_get_text(weather_view.alerts),"unavailable"));
 weather_fixture();provider.snapshot.fetched_at_utc++;provider.snapshot.alert_count=3;snprintf(provider.snapshot.alert,96,"Severe thunderstorm warning for a large region with multiple active warnings");snprintf(provider.snapshot.alert_severity,24,"Severe");snprintf(provider.snapshot.alert_urgency,24,"Immediate");snprintf(provider.snapshot.alert_expires,40,"2026-11-08T19:00:00-05:00");
 for(unsigned i=0;i<5;i++)strlcat(provider.snapshot.alert_description,"Illustrative alert description for layout testing. This is sample text, not an active warning. ",sizeof(provider.snapshot.alert_description));
 for(unsigned i=0;i<4;i++)strlcat(provider.snapshot.alert_instruction,"Illustrative instructions for the scrolling alert-details test. No active weather guidance is provided. ",sizeof(provider.snapshot.alert_instruction));refresh_weather_dashboard(NULL);
 lv_obj_send_event(weather_view.alert_control,LV_EVENT_SHORT_CLICKED,NULL);assert(lv_obj_get_child_count(lv_layer_top())==1&&weather_source_label);shot(dir,"weather-alert-actual");
 press(find_button(lv_layer_top(),LV_SYMBOL_CLOSE));assert(!lv_obj_get_child_count(lv_layer_top()));
 heavy_allowed=false;provider.snapshot.temperature_f=100;provider.snapshot.fetched_at_utc++;refresh_weather_dashboard(NULL);assert(!strcmp(lv_label_get_text(weather_view.temperature),"11"));heavy_allowed=true;refresh_weather_dashboard(NULL);assert(!strcmp(lv_label_get_text(weather_view.temperature),"38"));
 lv_obj_send_event(weather_view.menu,LV_EVENT_SHORT_CLICKED,NULL);assert(menus&&!settings);
 lv_obj_send_event(weather_view.forecast_card,LV_EVENT_SHORT_CLICKED,NULL);assert(find(lv_screen_active(),"NEXT 12 HOURS"));press(find_button(lv_screen_active(),LV_SYMBOL_CLOSE));assert(weather_source_label);
 prepare_screen();refresh_weather_dashboard(NULL);
}
static void locked_reference(const char *dir)
{
 weather_fixture();app_state.use_fahrenheit=true;snprintf(app_state.location_name,sizeof(app_state.location_name),"Holly, Michigan");
 create_dashboard(NULL);weather_snapshot_t *w=&provider.snapshot;
 w->temperature_f=54;w->humidity_percent=94;w->dew_point_f=52;w->wind_speed_mph=6;w->wind_gust_mph=NAN;w->pressure_in_hg=29.96;w->uv_index=0;w->us_aqi=50;
 w->today_high_f=52;w->today_low_f=41;w->tomorrow_high_f=56;w->tomorrow_low_f=35;
 snprintf(w->condition,64,"Cloudy");snprintf(w->today_condition,48,"Chance light rain, then mostly cloudy");snprintf(w->tomorrow_condition,48,"Rain");snprintf(w->wind_direction,8,"WSW");
 weather_observatory_data(&weather_view,w,true,WEATHER_CURRENT);weather_observatory_source(&weather_view,"NWS • Live",WX_POSITIVE);
 struct tm local={.tm_year=126,.tm_mon=11,.tm_mday=5,.tm_hour=6,.tm_min=41,.tm_sec=14},utc=local;utc.tm_hour=11;
 weather_observatory_time(&weather_view,&local,&utc,"7:49 AM","5:01 PM","Waning crescent");shot(dir,"weather-locked-actual");
}
static void locked_edge_checks(const char *dir)
{
 weather_fixture();snprintf(app_state.location_name,sizeof(app_state.location_name),"Village of Lake Isabella, Michigan");app_state.use_fahrenheit=true;
 create_dashboard(NULL);provider.snapshot.temperature_f=-105;provider.snapshot.wind_speed_mph=125;provider.snapshot.humidity_percent=100;provider.snapshot.us_aqi=500;
 snprintf(provider.snapshot.condition,64,"Light freezing rain and fog/mist");snprintf(provider.snapshot.tomorrow_condition,48,"Chance thunderstorms and heavy rain after noon");refresh_weather_dashboard(NULL);
 assert(!strcmp(lv_label_get_text(weather_view.temperature),"-105"));assert(!strcmp(lv_label_get_text(weather_view.category),"Hazardous"));
 assert(lv_color_eq(lv_obj_get_style_text_color(weather_view.temperature,0),lv_color_hex(WX_PRIMARY)));
 assert(lv_color_eq(lv_obj_get_style_bg_color(lv_screen_active(),0),lv_color_hex(WX_BACKGROUND)));
 assert(lv_obj_has_state(weather_view.alert_control,LV_STATE_DISABLED));shot(dir,"weather-long-warning-actual");
 provider.status=WEATHER_CACHED;refresh_weather_dashboard(NULL);assert(strstr(lv_label_get_text(weather_view.source),"Cached"));assert(!strcmp(lv_label_get_text(weather_view.alerts),"Alert status cached"));shot(dir,"weather-cached-actual");
 provider.status=WEATHER_CURRENT;provider.snapshot.alert_status_valid=false;refresh_weather_dashboard(NULL);assert(!strcmp(lv_label_get_text(weather_view.alerts),"Alert status unavailable"));
 provider.snapshot.temperature_f=105;provider.snapshot.fetched_at_utc++;refresh_weather_dashboard(NULL);assert(!strcmp(lv_label_get_text(weather_view.temperature),"105"));
 app_state.use_fahrenheit=false;create_dashboard(NULL);refresh_weather_dashboard(NULL);assert(!strcmp(lv_label_get_text(weather_view.unit),"C"));shot(dir,"weather-celsius-actual");
 snprintf(app_state.location_name,sizeof(app_state.location_name),"Holly, Michigan");
}
static void weather_followup_checks(const char *dir)
{
 weather_fixture();app_state.use_fahrenheit=true;snprintf(app_state.location_name,sizeof(app_state.location_name),"Holly, MI");
 create_dashboard(NULL);refresh_weather_dashboard(NULL);lv_obj_update_layout(lv_screen_active());
 assert(!strcmp(lv_label_get_text(weather_view.location),"Holly, Michigan"));
 assert(!strcmp(app_state.location_name,"Holly, MI"));
 assert(lv_obj_has_flag(weather_view.lamp,LV_OBJ_FLAG_HIDDEN));
 int group_center_twice=lv_obj_get_x(weather_view.alert_icon)+lv_obj_get_x(weather_view.alerts)+lv_obj_get_width(weather_view.alerts);
 int pill_center_twice=2*lv_obj_get_x(weather_view.forecast_card)+lv_obj_get_width(weather_view.forecast_card);
 assert(abs(group_center_twice-pill_center_twice)<=1);shot(dir,"weather-followup-actual");
 snprintf(app_state.location_name,sizeof(app_state.location_name),"Village of Lake Isabella, Michigan");create_dashboard(NULL);refresh_weather_dashboard(NULL);
 assert(!strcmp(lv_label_get_text(weather_view.location),"Village of Lake Isabella, MI"));shot(dir,"weather-followup-long-city");
 snprintf(app_state.location_name,sizeof(app_state.location_name),"Waterford, MI");create_dashboard(NULL);refresh_weather_dashboard(NULL);
 assert(!strcmp(lv_label_get_text(weather_view.location),"Waterford, Michigan"));shot(dir,"weather-followup-waterford");
 provider.status=WEATHER_CACHED;refresh_weather_dashboard(NULL);assert(lv_obj_has_flag(weather_view.lamp,LV_OBJ_FLAG_HIDDEN));
 snprintf(app_state.location_name,sizeof(app_state.location_name),"Holly, Michigan");
}
static void forecast_columns(unsigned count)
{
 lv_obj_t *title=find(lv_screen_active(),"HOURLY TEMPERATURE TREND (°F)");
 if(!title)title=find(lv_screen_active(),"HOURLY TEMPERATURE TREND (°C)");assert(title);
 lv_obj_t *card=lv_obj_get_parent(title);lv_obj_update_layout(card);unsigned images=0,precip=0,wind=0;
 for(unsigned i=0;i<lv_obj_get_child_count(card);i++) {
  lv_obj_t *o=lv_obj_get_child(card,i);
  if(lv_obj_check_type(o,&lv_image_class)) {
   int center=lv_obj_get_x(o)+lv_obj_get_width(o)/2;int expected=92+(2*images+1)*896/(2*count);assert(abs(center-expected)<=1);images++;
  }
  if(lv_obj_check_type(o,&lv_label_class)&&lv_obj_get_x(o)>90) {
   const char *text=lv_label_get_text(o);int y=lv_obj_get_y(o);
   if(strchr(text,'%'))precip++;
   if(y>340&&strcmp(text,"PRECIP\nCHANCE %")) {
    lv_point_t size;lv_text_get_size(&size,text,lv_obj_get_style_text_font(o,0),0,0,lv_obj_get_width(o),LV_TEXT_FLAG_NONE);
    assert(size.y<=lv_obj_get_height(o));wind++;
   }
  }
 }
 if(images!=count||precip!=count||wind!=count)fprintf(stderr,"Columns count=%u images=%u precip=%u wind=%u\n",count,images,precip,wind);
 assert(images==count&&precip==count&&wind==count);
}
static void forecast_checks(const char *dir)
{
 weather_fixture();app_state.use_fahrenheit=true;create_hourly_weather_screen(NULL);shot(dir,"forecast-actual");forecast_columns(12);
 assert(find(lv_screen_active(),"3PM")&&find(lv_screen_active(),"2AM"));assert(find(lv_screen_active(),"PRECIP\nCHANCE %"));
 assert(find(lv_screen_active(),"52°F"));
 for(unsigned i=0;i<12;i++){provider.snapshot.hourly[i].temperature_f=-20;snprintf(provider.snapshot.hourly[i].wind,24,"NW 10 to 25 MPH gusts");provider.snapshot.hourly[i].precipitation_percent=i%2?100:0;snprintf(provider.snapshot.hourly[i].condition,48,"snow");}
 provider.status=WEATHER_CACHED;app_state.use_fahrenheit=false;create_hourly_weather_screen(NULL);shot(dir,"forecast-cached-celsius-actual");forecast_columns(12);assert(find(lv_screen_active(),"-29°C"));assert(find(lv_screen_active(),"NW 10 to 25 MPH gusts"));
 provider.snapshot.hourly_count=1;create_hourly_weather_screen(NULL);shot(dir,"forecast-one-hour-actual");forecast_columns(1);
 provider.snapshot.hourly_count=12;for(unsigned i=0;i<12;i++){memset(provider.snapshot.hourly[i].wind,'W',23);provider.snapshot.hourly[i].wind[23]=0;}
 create_hourly_weather_screen(NULL);forecast_columns(12);shot(dir,"forecast-long-wind-actual");
 provider.snapshot.hourly_count=0;create_hourly_weather_screen(NULL);assert(find(lv_screen_active(),"HOURLY FORECAST IS UPDATING"));
 provider_available=false;create_hourly_weather_screen(NULL);assert(find(lv_screen_active(),"HOURLY FORECAST IS UPDATING"));provider_available=true;
}
static void air_fixture(void)
{
 prepare_screen();aircraft_panel_widgets_t p;aircraft_panel_create(&p,show_main_menu,create_settings_screen,show_main_menu);as_update(p.source,"ADS-B / PREVIEW FIXTURE");
 memset(&air_data,0,sizeof(air_data));air_data.snapshot.target_count=1;air_data.snapshot_revision=10;
 aircraft_target_t *t=&air_data.snapshot.targets[0];snprintf(t->callsign,12,"DAL1427");snprintf(t->hex,9,"abc123");snprintf(t->registration,16,"N123AB");snprintf(t->type,12,"A320");snprintf(t->operator_name,44,"SAMPLE AIRLINE");snprintf(t->squawk,8,"1243");t->distance_nm=4.2;t->bearing_degrees=72;t->latitude=42.808;t->longitude=-83.537;t->track_degrees=70;t->position_valid=t->altitude_valid=t->speed_valid=t->course_valid=t->vertical_rate_valid=t->position_age_valid=true;t->altitude_feet=7200;t->ground_speed_knots=248;t->vertical_rate_fpm=640;t->seen_seconds=3;
 memset(&route_provider,0,sizeof(route_provider));route_provider.status=AIRCRAFT_ROUTE_CURRENT;snprintf(route_provider.callsign,12,"DAL1427");snprintf(route_provider.airline,48,"SAMPLE AIRLINE");snprintf(route_provider.origin_code,8,"DTW");snprintf(route_provider.destination_code,8,"ORD");snprintf(route_provider.origin_city,40,"Detroit");snprintf(route_provider.destination_city,40,"Chicago");saved_count=1;snprintf(saved[0].hex,9,"abc123");
}
static void aircraft_checks(const char *dir)
{
 air_fixture();show_aircraft_detail_index(0);shot(dir,"aircraft-dossier-actual");assert(aircraft_detail_open&&find(lv_layer_top(),"7200")&&find(lv_layer_top(),"ft")&&find(lv_layer_top(),"CLIMBING"));assert(find(lv_layer_top(),"DTW  >  ORD"));
 snprintf(route_provider.callsign,12,"WRONG123");refresh_aircraft_route_label();assert(strstr(lv_label_get_text(aircraft_dossier_view.route),"AWAITING"));
 route_provider.status=AIRCRAFT_ROUTE_ERROR;snprintf(route_provider.callsign,12,"DAL1427");snprintf(route_provider.message,40,"ROUTE NOT PUBLISHED");refresh_aircraft_route_label();assert(find(lv_layer_top(),"ROUTE NOT PUBLISHED"));
 assert(lv_obj_get_style_text_font(aircraft_dossier_view.route,0)->line_height<=ui_type_font(UI_TYPE_CAPTION)->line_height);shot(dir,"aircraft-route-unavailable-secondary");
 route_provider.status=AIRCRAFT_ROUTE_LOADING;refresh_aircraft_route_label();assert(find(lv_layer_top(),"LOOKING UP FLIGHT ROUTE..."));
 press(aircraft_dossier_view.favorite);assert(aircraft_alias_field);lv_textarea_set_text(aircraft_alias_field,"DAD'S PLANE");press(find_button(lv_layer_top(),"SAVE CHANGES"));assert(!strcmp(saved[0].friendly_name,"DAD'S PLANE"));
 press(aircraft_dossier_view.favorite);press(find_button(lv_layer_top(),"REMOVE FAVORITE"));assert(!saved_count);
 press(aircraft_dossier_view.close);assert(!aircraft_detail_open&&lv_obj_get_child_count(lv_layer_top())==0);
 const char *types[]={"A320","B752","A330","RJ85","CL60","SF34","BE23","H60","F16","B744","A388","B77W","B788","A359","CRJ9","E190","AT76","DH8D","GLF4","C56X","C182","PA18","PA28","PA34","PA46","DHC2","DHC6","BE36","BE35","BE58","BE20"};
 for(unsigned i=0;i<AIRCRAFT_ART_COUNT;i++) {
  aircraft_target_t *t=&air_data.snapshot.targets[0];snprintf(t->type,12,"%s",types[i]);snprintf(t->description,44,"%s",i==7?"HELICOPTER":i==8?"FIGHTER":"");
  assert(aircraft_art_classify(t->type,t->description)==i);show_aircraft_detail_index(0);
  lv_obj_update_layout(lv_layer_top());bounds(lv_layer_top());
  if(getenv("MC_RECOVERY_ART_ROOT")) {
   assert(recovery_art_live_bytes()>0);
   char artwork[80];snprintf(artwork,sizeof(artwork),"aircraft-family-%02u-artwork",i);shot(dir,artwork);
  }
  if(i==20)shot(dir,"aircraft-legacy-family-native-size");
  press(aircraft_dossier_view.close);assert(!lv_obj_get_child_count(lv_layer_top()));
 }
 aircraft_target_t *t=&air_data.snapshot.targets[0];memset(t->operator_name,'W',43);t->operator_name[43]=0;
 show_aircraft_detail_index(0);lv_obj_update_layout(aircraft_dossier_view.details);lv_obj_set_height(aircraft_dossier_view.details,140);lv_obj_scroll_to_y(aircraft_dossier_view.details,500,LV_ANIM_OFF);lv_obj_update_layout(aircraft_dossier_view.details);assert(lv_obj_get_scroll_y(aircraft_dossier_view.details)>0);shot(dir,"aircraft-long-details-actual");press(aircraft_dossier_view.close);
 saved_count=8;for(unsigned i=0;i<8;i++)snprintf(saved[i].hex,9,"fed%03u",i);
 show_aircraft_detail_index(0);press(aircraft_dossier_view.favorite);lv_textarea_set_text(aircraft_alias_field,"CAPACITY TEST");press(find_button(lv_layer_top(),"SAVE FAVORITE"));assert(saved_count==8&&aircraft_alias_field);
 press(find_button(lv_obj_get_child(lv_layer_top(),1),LV_SYMBOL_CLOSE));press(aircraft_dossier_view.close);
 t->on_ground=true;t->hex[0]=0;t->callsign[0]=0;t->operator_name[0]=0;t->registration[0]=0;t->squawk[0]=0;show_aircraft_detail_index(0);assert(!aircraft_dossier_view.favorite&&find(lv_layer_top(),"GROUND")&&find(lv_layer_top(),"ROUTE NOT BROADCAST"));press(aircraft_dossier_view.close);
 t->on_ground=false;snprintf(t->emergency,12,"general");show_aircraft_detail_index(0);assert(find(lv_layer_top(),"EMERGENCY"));press(aircraft_dossier_view.close);
 t->emergency[0]=0;t->vertical_rate_fpm=-640;show_aircraft_detail_index(0);assert(find(lv_layer_top(),"DESCENDING"));press(aircraft_dossier_view.close);
 t->vertical_rate_fpm=0;show_aircraft_detail_index(0);assert(find(lv_layer_top(),"LEVEL"));press(aircraft_dossier_view.track);assert(track_opens==1&&!aircraft_detail_open&&!lv_obj_get_child_count(lv_layer_top()));lv_timer_handler();
}
static void satellite_checks(const char *dir)
{
 prepare_screen();satellite_panel_t p;satellite_panel_create(&p,show_main_menu,create_settings_screen,show_main_menu);as_update(p.source,"AMSAT / PREVIEW FIXTURE");
 const uint32_t cats[]={25544,27607,43017,44909,24278,7530,28654,33591,999999};
 for(unsigned i=0;i<9;i++) {
  memset(&satellite_ui_result,0,sizeof(satellite_ui_result));satellite_ui_result.snapshot.calculated_at_utc=fake_now-3;satellite_record_t *s=&satellite_ui_result.snapshot.satellites[0];s->catalog_number=cats[i];snprintf(s->name,25,"%s",i==0?"ISS (ZARYA)":"LONG SATELLITE NAME");s->above_horizon=true;s->valid=true;s->azimuth=72;s->elevation=48;s->range_km=670;s->aos_utc=fake_now+500;s->max_utc=s->aos_utc+240;s->los_utc=s->aos_utc+660;s->max_elevation=62;satellite_row_catalog[0]=s->catalog_number;
  lv_obj_t *b=as_box(lv_screen_active(),0,0,1,1,false);lv_obj_add_event_cb(b,show_satellite_dossier,LV_EVENT_PRESSED,0);press(b);lv_obj_delete(b);
  if(i==0)shot(dir,"satellite-dossier-actual");
  assert(lv_obj_has_flag(satellite_dossier_view.radio_scroll,LV_OBJ_FLAG_CLICKABLE));
  if(i==0){s->range_km=12345;refresh_satellite_dossier();lv_obj_update_layout(lv_layer_top());lv_area_t number,unit;lv_obj_get_coords(satellite_dossier_view.pointing[2],&number);lv_obj_get_coords(satellite_dossier_view.range_unit,&unit);assert(number.y2<unit.y1);shot(dir,"satellite-five-digit-range");s->range_km=670;refresh_satellite_dossier();}

  for(unsigned k=0;k<lv_obj_get_child_count(satellite_dossier_view.card);k++) {
   lv_obj_t *o=lv_obj_get_child(satellite_dossier_view.card,k);if(o!=satellite_dossier_view.close)assert(lv_obj_get_style_border_width(o,0)==0);
  }
  const satellite_radio_profile_t *profile=satellite_radio_profile(cats[i]);
  if(profile){assert(find(satellite_dossier_view.radio_scroll,profile->notes));char text[1024];snprintf(text,sizeof(text),"%s",profile->radio);char *save=NULL;for(char *line=strtok_r(text,"\n",&save);line;line=strtok_r(NULL,"\n",&save))assert(find(satellite_dossier_view.radio_scroll,line));}
  assert(satellite_dossier_catalog==cats[i]);assert(!strcmp(lv_label_get_text(satellite_dossier_view.pointing[0]),"072°"));
  lv_obj_update_layout(lv_layer_top());bounds(lv_layer_top());lv_obj_scroll_to_y(satellite_dossier_view.radio_scroll,1000,LV_ANIM_OFF);lv_obj_update_layout(satellite_dossier_view.radio_scroll);if(i==0||i==5)assert(lv_obj_get_scroll_y(satellite_dossier_view.radio_scroll)>0);
  if(i==5)shot(dir,"satellite-radio-scrolled-actual");
  s->range_km=NAN;s->valid=false;refresh_satellite_dossier();assert(!strcmp(lv_label_get_text(satellite_dossier_view.pointing[2]),"--")&&!strcmp(lv_label_get_text(satellite_dossier_view.pointing[0]),"072°"));assert(find(lv_layer_top(),"No prediction"));
  satellite_record_t copy=*s;satellite_ui_result.snapshot.satellites[1]=copy;s->catalog_number=0;refresh_satellite_dossier();assert(!strcmp(lv_label_get_text(satellite_dossier_view.pointing[0]),"072°"));
  satellite_ui_result.snapshot.satellites[1].above_horizon=false;satellite_ui_result.snapshot.satellites[1].valid=true;satellite_ui_result.snapshot.satellites[1].elevation=-10;
  refresh_satellite_dossier();assert(find(lv_layer_top(),"BELOW HORIZON"));
  satellite_ui_result.snapshot.satellites[1].valid=false;refresh_satellite_dossier();assert(find(lv_layer_top(),"ORBIT UNAVAILABLE"));
  press(satellite_dossier_view.close);assert(!satellite_dossier_status&&!satellite_dossier_catalog&&!lv_obj_get_child_count(lv_layer_top()));
 }
}
static void condition_repairs(const char *dir) {
 const char *codes[]={"skc","few","sct","bkn","ovc","wind_skc","wind_few","wind_sct","wind_bkn","wind_ovc","snow","rain_snow","rain_sleet","snow_sleet","fzra","rain_fzra","snow_fzra","sleet","rain","rain_showers","rain_showers_hi","tsra","tsra_sct","tsra_hi","tornado","hurricane","tropical_storm","dust","smoke","haze","hot","cold","blizzard","fog"};
 for(unsigned i=0;i<sizeof(codes)/sizeof(*codes);i++)for(unsigned night=0;night<2;night++) {char uri[128];snprintf(uri,sizeof(uri),"https://api.weather.gov/icons/land/%s/%s,30?size=medium",night?"night":"day",codes[i]);const void *art=weather_condition_asset("",uri);assert(art!=&wx_art_unknown&&art!=&wx_art_unreported);}
 assert(weather_condition_asset("Fair",NULL)==&wx_art_sun);
 assert(weather_condition_asset("Mostly Clear","/night/skc")==&wx_art_partly_night);
 assert(weather_condition_asset("",NULL)==&wx_art_unreported);
 assert(weather_condition_asset("Unrecognized provider text",NULL)==&wx_art_unknown);
 const char *titles[]={"Aircraft Profile & Status","Satellite Profile & Status","Spotting"};
 const char *caps[]={"AIRCRAFT PROFILE & STATUS","SATELLITE PROFILE & STATUS","SPOTTING"};
 for(unsigned i=0;i<3;i++) {prepare_screen();ed_header(lv_screen_active(),titles[i],NULL,NULL);lv_obj_t *heading=lv_obj_get_child(lv_screen_active(),2);
   assert(!strcmp(lv_label_get_text(heading),caps[i]));lv_point_t extent;const lv_font_t *f=lv_obj_get_style_text_font(heading,0);lv_text_get_size(&extent,caps[i],f,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);assert(extent.x<=650&&f->line_height==ui_type_font(UI_TYPE_PAGE)->line_height);
   lv_obj_t *ordinary=ed_text(lv_screen_active(),"United States / Current",UI_TYPE_BODY,UI_TEXT,22,70,650,30);assert(!strcmp(lv_label_get_text(ordinary),"United States / Current"));
 }
 weather_fixture();create_dashboard(NULL);provider.snapshot.condition[0]=0;provider.snapshot.fetched_at_utc++;refresh_weather_dashboard(NULL);
 assert(lv_image_get_src(weather_view.icons[0])==&wx_art_unreported);assert(strstr(lv_label_get_text(weather_view.condition),"not reported"));shot(dir,"weather-condition-unreported");
 strcpy(provider.snapshot.condition,"Fair");strcpy(provider.snapshot.condition_icon,"https://api.weather.gov/icons/land/night/skc");provider.snapshot.fetched_at_utc++;refresh_weather_dashboard(NULL);
 assert(lv_image_get_src(weather_view.icons[0])==&wx_art_clear_night);shot(dir,"weather-condition-clear-night");prepare_screen();
}
int main(int argc,char **argv)
{
 assert(argc==2);setenv("TZ","America/Detroit",1);tzset();lv_init();lv_display_t *d=lv_display_create(1024,600);
#ifdef MC_HOST_DIRECT
 static uint32_t buffer[1024*600];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_DIRECT);
#else
 static uint32_t buffer[1024*20];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);
#endif
 lv_display_set_flush_cb(d,flush);
 locked_reference(argv[1]);locked_edge_checks(argv[1]);weather_checks(argv[1]);weather_followup_checks(argv[1]);condition_repairs(argv[1]);forecast_checks(argv[1]);aircraft_checks(argv[1]);satellite_checks(argv[1]);
 for(unsigned i=0;i<15;i++){weather_fixture();create_dashboard(NULL);refresh_weather_dashboard(NULL);create_hourly_weather_screen(NULL);prepare_screen();}
 lv_deinit();puts("Weather/dossiers PASS: production controllers, metric/forecast edge cases, route identity, favorite edits, modal cleanup, all aircraft families and satellite references; native LVGL captures.");
}
