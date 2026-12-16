#include "aprs_dossier.h"
#include "map_tile_owner.h"
#define APRS_UI_ROWS 12U
#include "lvgl.h"
#include "ui_theme.h"
#include "mission_home.h"
#include "ham_page_style.h"
#include "aprs_service.h"
#include "aprs_parser.h"
#include "aprs_map_palette.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static aprs_result_t fixture,*aprs_ui_result=&fixture;static aprs_station_t aprs_selected_station;static size_t aprs_station_row_indices[12];static lv_obj_t *aprs_favorite_button_label;
static void close_aprs_station_detail(lv_event_t *e){lv_obj_delete(lv_obj_get_parent(lv_obj_get_parent(lv_event_get_target_obj(e))));}
static void aprs_favorite_label_deleted(lv_event_t *e){(void)e;aprs_favorite_button_label=NULL;}
static void toggle_aprs_favorite(lv_event_t *e){(void)e;}
static void show_aprs_trail(lv_event_t *e){(void)e;}
static void focus_aprs_station(lv_event_t *e){close_aprs_station_detail(e);}
bool aprs_service_is_favorite(const char *id){(void)id;return true;}
static const char *pota_compass(float degrees){(void)degrees;return "NE";}
static pota_map_lease_t *aprs_tile_lease;static pota_map_result_t aprs_rendered_map;
bool aprs_service_copy_track(const char *id,aprs_track_t *out){(void)id;memset(out,0,sizeof(*out));out->count=5;for(unsigned i=0;i<5;i++){out->points[i].latitude=42.4-.06*(4-i);out->points[i].longitude=-83.2+.08*(4-i);}return true;}
void pota_service_retain_map(pota_map_lease_t *p){map_tile_owner_retain(p);}void pota_service_release_map(pota_map_lease_t *p){map_tile_owner_release(p);}
#include "aprs_detail.inc"
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){(void)a;(void)p;lv_display_flush_ready(d);}
static lv_obj_t *zoom_text(lv_obj_t *root, const char *text) {
 if(lv_obj_check_type(root,&lv_label_class)&&!strcmp(lv_label_get_text(root),text))return root;
 for(unsigned i=0;i<lv_obj_get_child_count(root);i++){lv_obj_t *found=zoom_text(lv_obj_get_child(root,i),text);if(found)return found;}
 return NULL;
}
int main(int argc,char **argv){assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t buffer[1024*24];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);fixture.snapshot.station_count=1;aprs_station_t *s=&fixture.snapshot.stations[0];s->distance_miles=18;s->bearing_degrees=40;aprs_observation_t *o=&s->observation;*o=(aprs_observation_t){.has_position=true,.latitude=42.4,.longitude=-83.2,.source_mask=APRS_SOURCE_IS,.has_weather=true,.temperature_f=63,.humidity_percent=72,.type=APRS_STATION_WEATHER,.heard_at_utc=time(NULL)-120,.position_at_utc=time(NULL)-125,.packet_count=27};strcpy(o->identity,"K1TEST-13");strcpy(o->comment,"PREVIEW WEATHER STATION / receive-only APRS-IS observation");strcpy(o->path,"WIDE1-1,qAR,TESTIGATE");strcpy(o->raw,"K1TEST-13>APRS,WIDE1-1,qAR,TESTIGATE:!4224.00N/08312.00W_...t063h72");

 aprs_tile_lease=map_tile_owner_create();assert(aprs_tile_lease);double scale=256U<<6,wx=(-83.2+180)/360*scale,wy=(1-asinh(tan(42.4*M_PI/180))/M_PI)/2*scale;
 aprs_rendered_map=(pota_map_result_t){.ready=true,.rgb565=true,.zoom=6,.generation=1,.center_latitude=42.4,.center_longitude=-83.2,.center_world_x=wx,.left_world_pixel=floor(wx-298),.top_world_pixel=floor(wy-184)};
 unsigned ti=0;for(int y=22;y<=24;y++)for(int x=15;x<=18;x++) {char path[512];snprintf(path,sizeof(path),"build/pota-preview-tiles/6-%d-%d.png",x,y);unsigned char *rgba;unsigned w,h;FILE *tile=fopen(path,"rb");assert(tile);fseek(tile,0,SEEK_END);size_t bytes=ftell(tile);rewind(tile);uint8_t *encoded=malloc(bytes);assert(fread(encoded,1,bytes,tile)==bytes);fclose(tile);assert(!lodepng_decode32(&rgba,&w,&h,encoded,bytes));free(encoded);lv_draw_buf_t *decoded=(lv_draw_buf_t*)rgba;rgba=decoded->data;assert(w==256&&h==256);uint16_t *pixels=malloc(256*256*2);assert(pixels);for(unsigned j=0;j<256*256;j++)pixels[j]=aprs_map_color(rgba[j*4],rgba[j*4+1],rgba[j*4+2]);lv_draw_buf_destroy(decoded);assert(map_tile_owner_adopt(aprs_tile_lease,ti,pixels));aprs_rendered_map.tiles[ti++]=(pota_map_tile_t){.data=(uint8_t*)pixels,.size=131072,.x=x*256-aprs_rendered_map.left_world_pixel,.y=y*256-aprs_rendered_map.top_world_pixel};}aprs_rendered_map.tile_count=ti;
 for(unsigned i=0;i<20;i++){lv_obj_t *b=lv_button_create(lv_screen_active());lv_obj_add_event_cb(b,show_aprs_station_detail,LV_EVENT_SHORT_CLICKED,0);lv_obj_send_event(b,LV_EVENT_SHORT_CLICKED,NULL);assert(aprs_favorite_button_label);if(!i){lv_obj_update_layout(lv_layer_top());lv_draw_buf_t *shot=lv_snapshot_take(lv_layer_top(),LV_COLOR_FORMAT_ARGB8888);assert(shot);uint8_t *rgba=malloc(1024*600*4);for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++){uint8_t *p=shot->data+y*shot->header.stride+x*4,*q=rgba+(y*1024+x)*4;q[0]=p[2];q[1]=p[1];q[2]=p[0];q[3]=255;}unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));FILE *f=fopen(argv[1],"wb");assert(f);fwrite(png,1,n,f);fclose(f);free(png);free(rgba);lv_draw_buf_destroy(shot);}
 lv_obj_t *plus=zoom_text(lv_layer_top(),"+"),*minus=zoom_text(lv_layer_top(),"−");assert(plus&&minus);
 lv_obj_t *clip=lv_obj_get_parent(lv_obj_get_parent(plus)),*plot=lv_obj_get_child(clip,0);
 assert(lv_obj_get_style_transform_scale_x(plot,0)==246);
 unsigned children=lv_obj_get_child_count(plot);
 lv_obj_send_event(lv_obj_get_parent(plus),LV_EVENT_SHORT_CLICKED,NULL);
 assert(lv_obj_get_style_transform_scale_x(plot,0)==492&&lv_obj_get_child_count(plot)==children);
 lv_obj_send_event(lv_obj_get_parent(minus),LV_EVENT_SHORT_CLICKED,NULL);
 assert(lv_obj_get_style_transform_scale_x(plot,0)==246);
 lv_obj_clean(lv_layer_top());assert(!aprs_favorite_button_label);lv_obj_delete(b);}
 map_tile_owner_release(aprs_tile_lease);lv_deinit();puts("APRS native dossier PASS: actual production construction, weather/position-age fields, copied identity and 20 tear-down cycles. Native georeferenced map, styled tiles and retained lease teardown exercised; hardware touch still pending.");}
