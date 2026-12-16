#include "aircraft_panel.h"
#include "satellite_panel.h"
#include "aircraft_view_model.h"
#include "satellite_pass_view.h"
#include "satellite_radio.h"
#include "observatory_dossiers.h"
#include "air_space_style.h"
#include "editorial_widgets.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <time.h>
#define AIRCRAFT_ROSTER_ROWS 12U
typedef enum {AIRCRAFT_CLASS_LIGHT,AIRCRAFT_CLASS_AIRLINER,AIRCRAFT_CLASS_MILITARY,AIRCRAFT_CLASS_OTHER} aircraft_class_t;
typedef struct {lv_obj_t *button,*glyph;aircraft_target_binding_t binding;} aircraft_marker_view_t;
typedef struct {lv_obj_t *button,*identity,*detail,*favorite,*classification,*glyph;aircraft_target_binding_t binding;} aircraft_row_view_t;
static aircraft_marker_view_t aircraft_marker_views[AIRCRAFT_MAX_TARGETS];
static aircraft_row_view_t aircraft_row_views[AIRCRAFT_ROSTER_ROWS];
static aircraft_result_t air_data,*aircraft_ui_result=&air_data;
static lv_obj_t *aircraft_count_label,*aircraft_nearest_label,*aircraft_nearest_detail_label,*aircraft_roster_label,*aircraft_scope,*aircraft_traffic_list;
static lv_obj_t *aircraft_source_label;
static bool aircraft_started=true,aircraft_detail_open,aircraft_view_dirty=true;
static uint32_t aircraft_rendered_revision;
static void request_aircraft_start(void){aircraft_started=true;}
static void refresh_aircraft_route_label(void){}
static int64_t esp_timer_get_time(void){return lv_tick_get()*1000LL;}
#define ESP_LOGD(...) ((void)0)
static satellite_panel_t satellite_panel;
static lv_obj_t *satellite_source_label;
static satellite_result_t satellite_ui_result,sat_provider;
static bool satellite_started;
uint32_t satellite_service_tle_fetched_at(void){return 1799992800;}
static int64_t satellite_rendered_at;
static uint32_t satellite_row_catalog[SATELLITE_COUNT],selected_catalog;
static struct{double latitude,longitude;}app_state;
static size_t selected_aircraft=SIZE_MAX;
static bool heavy_allowed=true;
static unsigned clicks;
static time_t fake_now=1800000000;
static time_t fixture_time(time_t *out){if(out)*out=fake_now;return fake_now;}
static bool ui_heavy_refresh_allowed(void){return heavy_allowed;}
static void label_update_if_changed(lv_obj_t *o,const char *s){as_update(o,s);}
static void format_cached_source(const char *name,int64_t t,char *out,size_t n)
{snprintf(out,n,"%s / CACHED - %lld UTC",name,(long long)t);}
static uint32_t satellite_dossier_catalog;
static lv_obj_t *satellite_dossier_status;
static satellite_dossier_t satellite_dossier_view;
static void show_satellite_dossier(lv_event_t *event);
static void satellite_time_text(uint32_t timestamp,char *output,size_t size);
esp_err_t satellite_service_start(double a,double b){(void)a;(void)b;return ESP_OK;}
bool satellite_service_copy_latest(satellite_result_t *out){*out=sat_provider;return true;}
bool aircraft_service_peek(aircraft_status_t *status,int64_t *at,uint32_t *revision){*status=air_data.status;*at=air_data.snapshot.fetched_at_utc;*revision=air_data.snapshot_revision;return true;}
bool aircraft_service_copy_latest(aircraft_result_t *out){*out=air_data;return true;}
bool aircraft_service_is_favorite(const char *hex){return !strcmp(hex,"abc000");}
static void show_bound_aircraft_detail(lv_event_t *e){selected_aircraft=aircraft_view_resolve(lv_event_get_user_data(e),aircraft_ui_result);}
static void show_aircraft_detail(lv_event_t *e){selected_aircraft=(uintptr_t)lv_event_get_user_data(e);}
static void action(lv_event_t *e){(void)e;clicks++;}
static void dossier(lv_event_t *e){unsigned row=(uintptr_t)lv_event_get_user_data(e);selected_catalog=satellite_row_catalog[row];show_satellite_dossier(e);}
#define time fixture_time
#include "air_space_controller.inc"
#undef time
static uint32_t framebuffer[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{
#ifdef MC_HOST_DIRECT
 (void)a;if(lv_display_flush_is_last(d))memcpy(framebuffer,p,sizeof(framebuffer));
#else
 unsigned w=a->x2-a->x1+1;for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*w*4,w*4);
#endif
 lv_display_flush_ready(d);
}
static unsigned objects(lv_obj_t *o){unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=objects(lv_obj_get_child(o,i));return n;}
static void bounds(lv_obj_t *o,lv_obj_t *skip)
{
 if(lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return;lv_area_t a;lv_obj_get_coords(o,&a);
 if(a.x1<0||a.y1<0||a.x2>=1024||a.y2>=600)fprintf(stderr,"Bounds %d %d %d %d %s\n",a.x1,a.y1,a.x2,a.y2,lv_obj_check_type(o,&lv_label_class)?lv_label_get_text(o):"object");
 assert(a.x1>=0&&a.y1>=0&&a.x2<1024&&a.y2<600);if(o==skip)return;
 for(unsigned i=0;i<lv_obj_get_child_count(o);i++)bounds(lv_obj_get_child(o,i),skip);
}
static void shot(const char *dir,const char *name,lv_obj_t *skip)
{
 lv_obj_update_layout(lv_screen_active());bounds(lv_screen_active(),skip);lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());
 uint8_t *rgba=malloc(sizeof(framebuffer));assert(rgba);
 for(unsigned i=0;i<1024*600;i++){const uint8_t *s=(uint8_t*)&framebuffer[i];rgba[i*4]=s[2];rgba[i*4+1]=s[1];rgba[i*4+2]=s[0];rgba[i*4+3]=255;}
 unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);
 FILE *f=fopen(path,"wb");assert(f);assert(fwrite(png,1,n,f)==n);fclose(f);free(png);free(rgba);
}
static void aircraft_fixture(void)
{
 ed_connectivity(true,action);
 aircraft_panel_widgets_t p;aircraft_panel_create(&p,action,action,action);
 aircraft_count_label=p.count;aircraft_nearest_label=p.nearest;aircraft_nearest_detail_label=p.nearest_detail;
 aircraft_roster_label=p.empty;aircraft_scope=p.scope;aircraft_traffic_list=p.list;
 aircraft_source_label=p.source;
 memset(&air_data,0,sizeof(air_data));air_data.status=AIRCRAFT_CURRENT;air_data.snapshot.schema_version=1;air_data.snapshot.fetched_at_utc=fake_now-8;aircraft_rendered_revision=0;aircraft_view_dirty=true;air_data.snapshot_revision=1;air_data.snapshot.target_count=12;
 const char *calls[]={"DAL1427","N172SP","RCH204","UAL632","N815QS"};const char *types[]={"B738","C172","C17","A320","GLF6"};
 float distances[]={4.2,6.1,10.8,14.5,18.1},bearings[]={72,270,220,315,150},speeds[]={248,110,272,284,296};
 for(unsigned i=0;i<24;i++) {
  aircraft_target_t *t=&air_data.snapshot.targets[i];t->position_valid=t->altitude_valid=t->speed_valid=t->course_valid=t->vertical_rate_valid=t->position_age_valid=true;snprintf(t->hex,sizeof(t->hex),"abc%03u",i);snprintf(t->callsign,sizeof(t->callsign),"%s",calls[i%5]);snprintf(t->type,sizeof(t->type),"%s",types[i%5]);
  t->distance_nm=i<5?distances[i%5]:12+i*.4f;t->bearing_degrees=i<5?bearings[i%5]:i*31;t->track_degrees=i*52;t->altitude_feet=7200+i*1800;t->ground_speed_knots=i<5?speeds[i]:248+i*12;
 }
 refresh_aircraft_dashboard(NULL);
}
static void header_actions(unsigned expected)
{
 unsigned before=clicks;
 for(unsigned i=0;i<lv_obj_get_child_count(lv_screen_active());i++) {
  lv_obj_t *o=lv_obj_get_child(lv_screen_active(),i);
  if(lv_obj_has_flag(o,LV_OBJ_FLAG_CLICKABLE)) {assert(lv_obj_get_style_height(o,0)>=44);lv_obj_send_event(o,LV_EVENT_SHORT_CLICKED,NULL);}
 }
 assert(clicks==before+expected);
}
static void aircraft_checks(const char *dir)
{
 aircraft_fixture();lv_obj_update_layout(lv_screen_active());header_actions(3);int cx,cy,r,x,y;aircraft_panel_geometry(aircraft_scope,&cx,&cy,&r);
 float bearings[]={0,90,180,270};for(unsigned i=0;i<4;i++) {
  assert(aircraft_panel_project(aircraft_scope,25,bearings[i],&x,&y));
  assert(x==cx+(i==1?r:i==3?-r:0));assert(y==cy+(i==2?r:i==0?-r:0));
 }
 assert(aircraft_panel_project(aircraft_scope,90,0,&x,&y)&&y==cy-r);assert(!aircraft_panel_project(aircraft_scope,NAN,0,&x,&y));
 shot(dir,"aircraft-observatory-actual",aircraft_traffic_list);
 lv_obj_t *sweep=NULL;for(unsigned i=0;i<lv_obj_get_child_count(aircraft_scope);i++){lv_obj_t *o=lv_obj_get_child(aircraft_scope,i);if(lv_obj_get_style_width(o,0)==2*r+2&&lv_obj_get_style_height(o,0)==2*r+2)sweep=o;}assert(sweep);unsigned sweep_tree=objects(lv_screen_active());lv_tick_inc(1050);lv_timer_handler();assert((uintptr_t)lv_obj_get_user_data(sweep)>=800&&(uintptr_t)lv_obj_get_user_data(sweep)<=1000);assert(sweep_tree==objects(lv_screen_active()));shot(dir,"aircraft-sweep-quarter-turn",aircraft_traffic_list);
 unsigned n=objects(lv_screen_active());for(unsigned i=0;i<100;i++)update_aircraft_dashboard_view();assert(n==objects(lv_screen_active()));
 air_data.snapshot.targets[0].ground_speed_knots++;air_data.snapshot_revision++;refresh_aircraft_dashboard(NULL);assert(n==objects(lv_screen_active()));shot(dir,"aircraft-refreshed-actual",aircraft_traffic_list);
 lv_obj_send_event(aircraft_row_views[0].button,LV_EVENT_SHORT_CLICKED,NULL);assert(selected_aircraft==0);
 aircraft_target_t tmp=air_data.snapshot.targets[0];air_data.snapshot.targets[0]=air_data.snapshot.targets[1];air_data.snapshot.targets[1]=tmp;air_data.snapshot_revision++;
 lv_obj_send_event(aircraft_row_views[0].button,LV_EVENT_SHORT_CLICKED,NULL);assert(selected_aircraft==1);
 air_data.snapshot.targets[1].hex[0]=0;lv_obj_send_event(aircraft_row_views[0].button,LV_EVENT_SHORT_CLICKED,NULL);assert(selected_aircraft==SIZE_MAX);
 air_data.snapshot.target_count=24;snprintf(air_data.snapshot.targets[0].callsign,12,"ABCDEFGHIJK");air_data.snapshot.targets[0].on_ground=true;
 update_aircraft_dashboard_view();for(unsigned i=0;i<24;i++)assert(aircraft_marker_views[i].button);assert(!strcmp(lv_label_get_text(aircraft_count_label),"24"));
 assert(strstr(lv_label_get_text(aircraft_row_views[0].detail),"GROUND"));
 air_data.snapshot.targets[2].callsign[0]=air_data.snapshot.targets[2].registration[0]=air_data.snapshot.targets[2].hex[0]=0;
 update_aircraft_dashboard_view();assert(!strcmp(lv_label_get_text(aircraft_row_views[2].identity),"UNKNOWN"));
 shot(dir,"aircraft-capacity-actual",aircraft_traffic_list);
 air_data.snapshot.targets[1].altitude_valid=false;air_data.snapshot.targets[1].speed_valid=false;air_data.snapshot.targets[1].altitude_feet=NAN;air_data.snapshot.targets[1].ground_speed_knots=NAN;update_aircraft_dashboard_view();assert(!strstr(lv_label_get_text(aircraft_row_views[1].detail),"nan"));shot(dir,"aircraft-unknown-actual",aircraft_traffic_list);
 lv_obj_scroll_to_y(aircraft_traffic_list,600,LV_ANIM_OFF);lv_obj_update_layout(lv_screen_active());assert(lv_obj_get_scroll_y(aircraft_traffic_list)>0);
 air_data.snapshot.target_count=0;update_aircraft_dashboard_view();assert(!lv_obj_has_flag(aircraft_roster_label,LV_OBJ_FLAG_HIDDEN));
 for(unsigned i=0;i<24;i++)assert(lv_obj_has_flag(aircraft_marker_views[i].button,LV_OBJ_FLAG_HIDDEN));
 shot(dir,"aircraft-empty-actual",aircraft_traffic_list);
 air_data.status=AIRCRAFT_CACHED;refresh_aircraft_dashboard(NULL);assert(strstr(lv_label_get_text(aircraft_source_label),"CACHED"));shot(dir,"aircraft-cached-actual",aircraft_traffic_list);
 air_data.status=AIRCRAFT_ERROR;refresh_aircraft_dashboard(NULL);assert(strstr(lv_label_get_text(aircraft_source_label),"OFFLINE"));shot(dir,"aircraft-error-actual",aircraft_traffic_list);
 lv_obj_clean(lv_screen_active());memset(aircraft_marker_views,0,sizeof(aircraft_marker_views));memset(aircraft_row_views,0,sizeof(aircraft_row_views));
}
static void satellite_fixture(void)
{
 ed_connectivity(true,action);satellite_panel_create(&satellite_panel,action,action,dossier);satellite_source_label=satellite_panel.source;satellite_rendered_at=0;
 memset(&sat_provider,0,sizeof(sat_provider));sat_provider.status=SATELLITE_CURRENT;sat_provider.snapshot.calculated_at_utc=fake_now;
 const char *names[]={"ISS (ZARYA)","SO-50","RS-44","FO-29","AO-7","AO-91","NOAA 18","NOAA 19"};
 for(unsigned i=0;i<8;i++) {
  satellite_record_t *s=&sat_provider.snapshot.satellites[i];snprintf(s->name,25,"%s",names[i]);const uint32_t catalogs[]={25544,27607,44909,24278,7530,43017,28654,33591};s->catalog_number=catalogs[i];
  s->valid=true;s->aos_utc=fake_now+900+i*1500;s->los_utc=s->aos_utc+720;s->max_elevation=38+i*3;s->aos_azimuth=45+i*5;s->los_azimuth=168+i*4;
 }
 sat_provider.snapshot.satellites[0].above_horizon=true;sat_provider.snapshot.satellites[0].azimuth=72;sat_provider.snapshot.satellites[0].elevation=48;sat_provider.snapshot.satellites[0].range_km=670;
 sat_provider.snapshot.satellites[1].above_horizon=true;sat_provider.snapshot.satellites[1].azimuth=235;sat_provider.snapshot.satellites[1].elevation=22;sat_provider.snapshot.satellites[1].range_km=1460;
 refresh_satellite_dashboard(NULL);
}
static void satellite_checks(const char *dir)
{
 satellite_fixture();lv_obj_update_layout(lv_screen_active());header_actions(2);int x,y,cx,cy;assert(satellite_panel_project(satellite_panel.sky,0,90,&cx,&cy));
 int r=174;for(int e=0;e<=90;e+=30){assert(satellite_panel_project(satellite_panel.sky,0,e,&x,&y));assert(x==cx&&abs(y-(cy-(90-e)*r/90))<=1);}
 assert(satellite_panel_project(satellite_panel.sky,90,0,&x,&y)&&x==cx+r&&y==cy);
 assert(satellite_panel_project(satellite_panel.sky,180,0,&x,&y)&&x==cx&&y==cy+r);
 assert(satellite_panel_project(satellite_panel.sky,270,0,&x,&y)&&x==cx-r&&y==cy);
 assert(!satellite_panel_project(satellite_panel.sky,0,-1,&x,&y));assert(!satellite_panel_project(satellite_panel.sky,NAN,1,&x,&y));
 shot(dir,"satellite-observatory-actual",satellite_panel.list);unsigned n=objects(lv_screen_active());
 for(unsigned i=0;i<100;i++){sat_provider.snapshot.calculated_at_utc++;refresh_satellite_dashboard(NULL);}assert(n==objects(lv_screen_active()));shot(dir,"satellite-refreshed-actual",satellite_panel.list);
 assert(!strcmp(lv_label_get_text(satellite_panel.badges[0]),"IN PASS"));assert(!strcmp(lv_label_get_text(satellite_panel.badges[2]),"NEXT"));
 lv_obj_send_event(satellite_panel.rows[0],LV_EVENT_SHORT_CLICKED,NULL);assert(selected_catalog==25544&&satellite_dossier_catalog==25544);
 shot(dir,"satellite-dossier-actual",satellite_panel.list);
 sat_provider.snapshot.satellites[1].elevation=60;sat_provider.snapshot.calculated_at_utc++;refresh_satellite_dashboard(NULL);
 assert(selected_catalog==25544&&satellite_dossier_catalog==25544&&satellite_row_catalog[0]==27607);
 sat_provider.snapshot.satellites[0].valid=false;sat_provider.snapshot.satellites[0].range_km=NAN;sat_provider.snapshot.calculated_at_utc++;refresh_satellite_dashboard(NULL);
 assert(!lv_obj_has_flag(satellite_panel.markers[0],LV_OBJ_FLAG_HIDDEN));assert(!strstr(lv_label_get_text(satellite_panel.details[1]),"Range"));
 assert(!strcmp(lv_label_get_text(satellite_dossier_view.pointing[0]),"072°")&&!strcmp(lv_label_get_text(satellite_dossier_view.pointing[2]),"--"));
 lv_obj_t *radio=satellite_dossier_view.radio_scroll,*close=satellite_dossier_view.close;
 assert(close&&radio);lv_obj_scroll_to_y(radio,500,LV_ANIM_OFF);lv_obj_update_layout(radio);assert(lv_obj_get_scroll_y(radio)>0);
 sat_provider.snapshot.satellites[0].catalog_number=999;sat_provider.snapshot.calculated_at_utc++;refresh_satellite_dashboard(NULL);
 assert(strstr(lv_label_get_text(satellite_dossier_status),"UNAVAILABLE"));
 lv_obj_send_event(close,LV_EVENT_PRESSED,NULL);lv_timer_handler();assert(!satellite_dossier_catalog&&lv_obj_get_child_count(lv_layer_top())==0);
 for(unsigned i=0;i<8;i++){satellite_record_t *s=&sat_provider.snapshot.satellites[i];s->catalog_number=25544+i;s->above_horizon=true;s->valid=false;s->azimuth=(i%4)*90;s->elevation=(i/4)*30;snprintf(s->name,25,"LONG SATELLITE NAME %u",i);}
 sat_provider.snapshot.calculated_at_utc++;refresh_satellite_dashboard(NULL);shot(dir,"satellite-capacity-actual",satellite_panel.list);
 for(unsigned i=0;i<8;i++){int px,py;assert(satellite_panel_project(satellite_panel.sky,sat_provider.snapshot.satellites[i].azimuth,sat_provider.snapshot.satellites[i].elevation,&px,&py));
  assert(lv_obj_get_style_x(satellite_panel.dots[i],0)==px-4&&lv_obj_get_style_y(satellite_panel.dots[i],0)==py-4);
  assert(satellite_panel.labels[i]&&satellite_panel.pointing[i]&&!satellite_panel.leaders[i]);for(unsigned row=0;row<8;row++)if(satellite_row_catalog[row]==sat_provider.snapshot.satellites[i].catalog_number){assert(!strcmp(lv_label_get_text(satellite_panel.badges[row]),"IN PASS"));assert(lv_color_eq(lv_obj_get_style_bg_color(satellite_panel.dots[i],0),lv_obj_get_style_text_color(satellite_panel.badges[row],0)));}for(unsigned j=0;j<i;j++)assert(!lv_color_eq(lv_obj_get_style_bg_color(satellite_panel.dots[i],0),lv_obj_get_style_bg_color(satellite_panel.dots[j],0)));
 }
 lv_obj_scroll_to_y(satellite_panel.list,700,LV_ANIM_OFF);lv_obj_update_layout(satellite_panel.list);assert(lv_obj_get_scroll_y(satellite_panel.list)>0);
 sat_provider.status=SATELLITE_CACHED;sat_provider.snapshot.calculated_at_utc++;refresh_satellite_dashboard(NULL);assert(strstr(lv_label_get_text(satellite_source_label),"Cached"));shot(dir,"satellite-cached-actual",satellite_panel.list);
 for(unsigned i=0;i<8;i++){sat_provider.snapshot.satellites[i].above_horizon=false;sat_provider.snapshot.satellites[i].valid=false;}
 sat_provider.snapshot.calculated_at_utc++;refresh_satellite_dashboard(NULL);assert(!lv_obj_has_flag(satellite_panel.empty,LV_OBJ_FLAG_HIDDEN));
 sat_provider.status=SATELLITE_ERROR;refresh_satellite_dashboard(NULL);assert(!strcmp(lv_label_get_text(satellite_panel.count),"-- ABOVE HORIZON"));shot(dir,"satellite-empty-error-actual",satellite_panel.list);
 lv_obj_clean(lv_screen_active());satellite_source_label=NULL;
}
int main(int argc,char **argv)
{
 assert(argc>1);setenv("TZ","America/Detroit",1);tzset();lv_init();lv_display_t *d=lv_display_create(1024,600);
#ifdef MC_HOST_DIRECT
 static uint32_t buffer[1024*600];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_DIRECT);
#else
 static uint32_t buffer[1024*20];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);
#endif
 lv_display_set_flush_cb(d,flush);
 aircraft_checks(argv[1]);satellite_checks(argv[1]);
 for(int i=0;i<12;i++){aircraft_fixture();if(!i)shot(argv[1],"aircraft-reopened-actual",aircraft_traffic_list);lv_obj_clean(lv_screen_active());memset(aircraft_marker_views,0,sizeof(aircraft_marker_views));memset(aircraft_row_views,0,sizeof(aircraft_row_views));satellite_fixture();if(!i)shot(argv[1],"satellite-reopened-actual",satellite_panel.list);lv_obj_clean(lv_screen_active());}
 lv_deinit();puts("Air/Space PASS: production controllers, geometry, pools, identity, pass ordering, errors, refreshes and navigation lifecycle; native partial-flush screenshots.");
}
