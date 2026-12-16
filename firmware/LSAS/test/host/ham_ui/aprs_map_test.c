#include "lvgl.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/cache/instance/lv_image_header_cache.h"
#include "ui_theme.h"
#include "ui_icons.h"
#include "ham_page_style.h"
#include "aprs_service.h"
#include "aprs_dashboard.h"
#include "mission_editorial_fonts.h"
#include "mission_home.h"
#include "aprs_parser.h"
#include "aprs_map_feedback.h"
#include "aprs_view_state.h"
#include "aprs_map_palette.h"
#include "aprs_map_style.h"
#include "map_tile_owner.h"
#include "src/libs/lodepng/lodepng.h"
#include "png.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define APRS_UI_MARKERS 40U
#define APRS_UI_ROWS APRS_FAVORITES_MAX
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_8BIT 0
#define NAV_APRS 1
#define UI_PAGE_APRS 1
#define HAM_PANEL_BORDER_COLOR UI_PANEL_BORDER_COLOR
#define ESP_LOGW(...)
#define heap_caps_malloc(n,c) malloc(n)
#define heap_caps_calloc(n,s,c) calloc(n,s)
#define vTaskDelay(n) ((void)0)
static struct{double latitude,longitude;} app_state={42.79,-83.63};
static bool aprs_started=true;static int navigation_current;
static pota_map_lease_t *aprs_tile_lease,*aprs_trail_lease;static pota_map_result_t aprs_rendered_map,fixture_map;
static aprs_result_t fixture;
static lv_point_t pointer_point;static lv_indev_state_t pointer_state;
static void pointer_read(lv_indev_t *in,lv_indev_data_t *data){(void)in;data->point=pointer_point;data->state=pointer_state;}
static void pointer_event(lv_indev_t *in,int x,int y,bool pressed){pointer_point=(lv_point_t){x,y};pointer_state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;lv_tick_inc(25);lv_indev_read(in);}
static void action(lv_event_t *e){(void)e;}
static void close_aprs_station_detail(lv_event_t *e){(void)e;lv_obj_clean(lv_layer_top());}
bool aprs_service_copy_track(const char *id,aprs_track_t *t){(void)id;t->count=5;for(unsigned i=0;i<5;i++){t->points[i].latitude=42.5+i*.2;t->points[i].longitude=-84+i*.3;}return true;}
bool ham_alert_service_track(const char *id,aprs_track_t *t){(void)id;(void)t;return false;}
void pota_service_retain_map(pota_map_lease_t *p){map_tile_owner_retain(p);}

#define show_aprs_settings action
#define show_ham_menu action
#define show_aprs_station_detail action
#define aprs_map_zoom_changed_placeholder action
static void aprs_map_zoom_changed(lv_event_t *);
static void aprs_filter_changed(lv_event_t *);
static void prepare_screen(void){lv_obj_clean(lv_screen_active());ui_theme_page(lv_screen_active());lv_obj_set_style_pad_all(lv_screen_active(),24,0);}
static void add_hamburger(lv_event_cb_t cb){lv_obj_t *o=ui_header_symbol(lv_screen_active(),false,cb);lv_obj_set_pos(o,0,0);}
static void add_settings_wifi_button(void){lv_obj_t *o=ui_header_symbol(lv_screen_active(),true,action);lv_obj_set_pos(o,930,0);}
static void stability_diagnostics_set_ui_page(int p){(void)p;}
static void stability_diagnostics_mark_map_install(void){}
static uint8_t aprs_home_zoom(void){return fixture_map.zoom;}
static void update_aprs_dashboard_objects(void);
static void label_update_if_changed(lv_obj_t *o,const char *s){if(strcmp(lv_label_get_text(o),s))lv_label_set_text(o,s);}
static void format_cached_source(const char *p,int64_t at,char *out,size_t n){(void)at;snprintf(out,n,"%s / CACHED",p);}
static const char *pota_compass(float b){(void)b;return "NE";}
bool radio_spots_service_get_station_callsign(char *out,size_t n){snprintf(out,n,"KF8EFV");return true;}
esp_err_t aprs_service_start(const char *c,double a,double b){(void)c;(void)a;(void)b;return ESP_OK;}
bool aprs_service_copy_latest(aprs_result_t *r){*r=fixture;return true;}
bool aprs_service_is_favorite(const char *id){return !strcmp(id,"K1TEST-9");}
esp_err_t pota_service_request_map_zoom(double a,double b,uint8_t z){(void)a;(void)b;(void)z;return ESP_OK;}
bool pota_service_copy_map(pota_map_result_t *out){*out=fixture_map;return true;}
void pota_service_release_map(pota_map_lease_t *p){map_tile_owner_release(p);}
void aprs_map_style_feedback(char *out,size_t n){snprintf(out,n,"STYLING REGIONAL MAP...");}
bool aprs_map_style_acquire(uint32_t gen,pota_map_result_t *out,pota_map_lease_t **p){assert(gen==fixture_map.generation);*out=fixture_map;*p=map_tile_owner_create();return true;}
#include "aprs_map_decode.inc"
#include "aprs_map.inc"
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){(void)a;(void)p;lv_display_flush_ready(d);}
static void shot(const char *path){lv_draw_buf_t *s=lv_snapshot_take(aprs_trail_plot?lv_layer_top():lv_screen_active(),LV_COLOR_FORMAT_ARGB8888);assert(s);uint8_t *rgba=malloc(1024*600*4);for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++){uint8_t *p=s->data+y*s->header.stride+x*4,*q=rgba+(y*1024+x)*4;q[0]=p[2];q[1]=p[1];q[2]=p[0];q[3]=255;}uint8_t *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));FILE *f=fopen(path,"wb");assert(f);fwrite(png,1,n,f);fclose(f);free(png);free(rgba);lv_draw_buf_destroy(s);}
int main(int argc,char **argv){assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t buf[1024*24];lv_display_set_buffers(d,buf,NULL,sizeof(buf),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);lv_indev_t *input=lv_indev_create();lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(input,pointer_read);
 unsigned z=getenv("MC_APRS_TILE_ROOT")?9:6;double world=256U<<z;double lat=app_state.latitude,lon=app_state.longitude;fixture_map=(pota_map_result_t){.generation=1,.ready=true,.zoom=z,.center_latitude=lat,.center_longitude=lon};fixture_map.center_world_x=(lon+180)/360*world;fixture_map.left_world_pixel=floor(fixture_map.center_world_x-298);fixture_map.top_world_pixel=floor((1-log(tan(lat*M_PI/180)+1/cos(lat*M_PI/180))/M_PI)/2*world-184);fixture_map.miles_per_pixel=24901.46*cos(lat*M_PI/180)/world;
 uint8_t *original[12]={0};size_t original_size[12]={0};
 int fx=floor(fixture_map.left_world_pixel/256),fy=floor(fixture_map.top_world_pixel/256);
 for(int y=fy;y<=floor((fixture_map.top_world_pixel+367)/256);y++)for(int x=fx;x<=floor((fixture_map.left_world_pixel+595)/256);x++){
 char path[256];snprintf(path,sizeof(path),"%s/%u-%d-%d.png",getenv("MC_APRS_TILE_ROOT")?getenv("MC_APRS_TILE_ROOT"):"build/pota-preview-tiles",z,x,y);FILE *f=fopen(path,"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);uint8_t *raw=malloc(n);fread(raw,1,n,f);fclose(f);uint16_t *pixels=malloc(256*256*2);pota_map_tile_t tile={.data=raw,.size=n};uint8_t *before=malloc(n);memcpy(before,raw,n);assert(decode(&tile,pixels));assert(!memcmp(before,raw,n));free(before);
 pota_map_tile_t broken=tile;broken.size=12;assert(!decode(&broken,pixels));assert(decode(&tile,pixels));original[fixture_map.tile_count]=raw;original_size[fixture_map.tile_count]=n;
 unsigned i=fixture_map.tile_count++;fixture_map.tiles[i]=(pota_map_tile_t){.data=(uint8_t*)pixels,.size=256*256*2,.x=x*256-fixture_map.left_world_pixel,.y=y*256-fixture_map.top_world_pixel};}
 fixture.status=APRS_CURRENT;fixture.connected=true;fixture.snapshot.station_count=5;fixture.snapshot.tracked_total=5;fixture.snapshot.packets_received=1247;fixture.last_packet_at_utc=time(NULL)-6;fixture.snapshot.mobile_count=1;fixture.snapshot.fixed_count=1;fixture.snapshot.weather_count=1;fixture.snapshot.infrastructure_count=1;
 for(unsigned i=0;i<5;i++){aprs_station_t *s=&fixture.snapshot.stations[i];s->observation.type=(i+1)%6;s->observation.has_position=true;s->observation.latitude=lat+(i-2.4)*(z==9?.07:.45);s->observation.longitude=lon+(i-2.1)*(z==9?.12:.7);s->observation.heard_at_utc=s->observation.position_at_utc=time(NULL)-10;snprintf(s->observation.identity,APRS_CALLSIGN_LENGTH,"K%uTEST-9",i);double da=(s->observation.latitude-lat)*M_PI/180,db=(s->observation.longitude-lon)*M_PI/180;double hav=sin(da/2)*sin(da/2)+cos(lat*M_PI/180)*cos(s->observation.latitude*M_PI/180)*sin(db/2)*sin(db/2);s->distance_miles=3958.76*2*atan2(sqrt(hav),sqrt(1-hav));}
 ed_connectivity(true,action);create_aprs_dashboard(NULL);lv_obj_update_layout(lv_screen_active());aprs_dashboard_source(&aprs_dashboard_view,"APRS-IS · Connected",UI_MINT);shot(argv[1]);
 /* Native pointer pan translates the retained tiles and all overlays together. */
 pointer_event(input,100,300,true);pointer_event(input,140,320,true);lv_obj_update_layout(lv_screen_active());assert(aprs_map_drag_moved&&lv_obj_get_x(aprs_dashboard_view.content)==40&&lv_obj_get_y(aprs_dashboard_view.content)==20);pointer_event(input,140,320,false);assert(aprs_focus_active&&!aprs_map_dragging);assert(aprs_focus_longitude<lon);lv_obj_send_event(aprs_map_zoom_buttons[1],LV_EVENT_SHORT_CLICKED,NULL);assert(!aprs_focus_active);lv_obj_set_pos(aprs_dashboard_view.content,0,0);
 aprs_dashboard_counts(&aprs_dashboard_view,160,UINT32_MAX);lv_obj_update_layout(lv_screen_active());assert(!strcmp(lv_label_get_text(aprs_dashboard_view.packets),"4,294,967,295"));lv_point_t fitted;lv_text_get_size(&fitted,lv_label_get_text(aprs_dashboard_view.packets),lv_obj_get_style_text_font(aprs_dashboard_view.packets,0),0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);assert(fitted.x<=154);aprs_dashboard_counts(&aprs_dashboard_view,fixture.snapshot.tracked_total,fixture.snapshot.packets_received);
 /* Real filter/zoom callbacks keep source counts and snapshot identity stable. */
 uint32_t packets=aprs_ui_result->snapshot.packets_received;
 for(unsigned f=0;f<6;f++){lv_obj_send_event(aprs_filter_buttons[f],LV_EVENT_SHORT_CLICKED,NULL);assert(aprs_filter_selection==(int)f);for(unsigned r=0;r<APRS_UI_ROWS;r++)if(!lv_obj_has_flag(aprs_station_rows[r],LV_OBJ_FLAG_HIDDEN)){size_t index=aprs_station_row_indices[r];assert(index<5&&aprs_filter_matches(&aprs_ui_result->snapshot.stations[index].observation));}assert(aprs_ui_result->snapshot.packets_received==packets);}
 lv_obj_send_event(aprs_filter_buttons[0],LV_EVENT_SHORT_CLICKED,NULL);
 lv_obj_send_event(aprs_map_zoom_buttons[2],LV_EVENT_SHORT_CLICKED,NULL);assert(aprs_requested_zoom==z+1);lv_obj_send_event(aprs_map_zoom_buttons[1],LV_EVENT_SHORT_CLICKED,NULL);assert(aprs_requested_zoom==z&&!aprs_focus_active);
 for(unsigned i=0;i<fixture_map.tile_count;i++){lv_image_dsc_t *dsc=&aprs_map_descriptors[i];lv_image_cache_drop(dsc);lv_image_header_cache_drop(dsc);dsc->header.cf=LV_COLOR_FORMAT_RAW_ALPHA;dsc->data=original[i];dsc->data_size=original_size[i];lv_image_set_src(aprs_map_tiles[i],dsc);}
 char beforepath[600];snprintf(beforepath,sizeof(beforepath),"%s-before.png",argv[1]);lv_label_set_text(aprs_source_label,"APRS / BASELINE ORIGINAL TILES / PREVIEW FIXTURE");shot(beforepath);
 aprs_map_rendered_generation=0;assert(update_aprs_map_view(&fixture_map));aprs_dashboard_source(&aprs_dashboard_view,"APRS-IS · Connected",UI_MINT);
 pota_map_result_t loading=fixture_map;loading.zoom=z+1;loading.ready=false;loading.loading=true;loading.generation++;aprs_requested_zoom=z+1;strcpy(loading.status,"REQUESTED VIEW LOADING / RETAINING FRAME");assert(!update_aprs_map_view(&loading));assert(aprs_rendered_map.generation==1);aprs_map_feedback=APRS_MAP_LOADING;update_aprs_map_scale();snprintf(beforepath,sizeof(beforepath),"%s-loading-retained.png",argv[1]);shot(beforepath);
 loading.loading=false;aprs_map_feedback=APRS_MAP_RETRY;aprs_map_retry_seconds=29;update_aprs_map_scale();snprintf(beforepath,sizeof(beforepath),"%s-retry-retained.png",argv[1]);shot(beforepath);aprs_requested_zoom=z;aprs_map_feedback=APRS_MAP_READY;update_aprs_map_scale();
 /* Retained rows remain reachable; missing and long fields stay bounded. */
 aprs_ui_result->snapshot.station_count=16;aprs_ui_result->snapshot.tracked_total=16;
 for(unsigned i=5;i<16;i++){aprs_ui_result->snapshot.stations[i]=fixture.snapshot.stations[i%5];snprintf(aprs_ui_result->snapshot.stations[i].observation.identity,APRS_CALLSIGN_LENGTH,"LONGCALLSIGN-%u",i);}
 update_aprs_dashboard_objects();lv_obj_update_layout(lv_screen_active());lv_obj_scroll_to_y(aprs_traffic_scroll,1000,LV_ANIM_OFF);lv_obj_update_layout(lv_screen_active());assert(lv_obj_get_scroll_y(aprs_traffic_scroll)>0&&aprs_station_row_indices[15]==15);
 snprintf(beforepath,sizeof(beforepath),"%s-all-rows.png",argv[1]);shot(beforepath);lv_obj_scroll_to_y(aprs_traffic_scroll,0,LV_ANIM_OFF);
 aprs_ui_result->snapshot.station_count=0;aprs_ui_result->snapshot.tracked_total=0;aprs_ui_result->connected=false;aprs_ui_result->status=APRS_ERROR;aprs_ui_result->last_packet_at_utc=0;update_aprs_dashboard_objects();assert(!lv_obj_has_flag(aprs_dashboard_view.empty,LV_OBJ_FLAG_HIDDEN));snprintf(beforepath,sizeof(beforepath),"%s-empty-error.png",argv[1]);shot(beforepath);
 *aprs_ui_result=fixture;update_aprs_dashboard_objects();
 aprs_selected_station=fixture.snapshot.stations[1];show_aprs_trail(NULL);char trailpath[512];snprintf(trailpath,sizeof(trailpath),"%s-trail.png",argv[1]);shot(trailpath);lv_obj_clean(lv_layer_top());assert(!aprs_trail_lease);lv_obj_clean(lv_screen_active());pota_service_release_map(aprs_tile_lease);for(unsigned i=0;i<fixture_map.tile_count;i++){free((void*)fixture_map.tiles[i].data);free(original[i]);}free(aprs_ui_result);lv_deinit();puts("APRS actual constructor, filters, zoom/Home, native pointer pan, transformed immutable tiles, retained projection and marker rendering PASS");}
