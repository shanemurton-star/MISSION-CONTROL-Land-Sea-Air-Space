#include "signal_observatory.h"
#include "mission_home.h"
#include "ui_theme.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <math.h>
#define SIGNAL_REACH_LIST_ROWS SIGNAL_OBSERVATORY_ROWS
#define WIFI_CONNECTED_BIT 1
static void *wifi_events=(void*)1;static bool wifi=true;
static int xEventGroupGetBits(void *p){(void)p;return wifi;}
static signal_observatory_t signal_reach_view;
static signal_reach_result_t provider,ui_result,*signal_reach_ui_result=&ui_result;
static lv_obj_t *signal_reach_source_label,*signal_reach_refresh_label,*signal_reach_empty_label,*signal_reach_list_label,*signal_reach_list_scroll,*signal_reach_receiver_label,*signal_reach_map_overlay,*signal_reach_region_values[6],*signal_reach_list_rows[12];
static int64_t signal_reach_rendered_at;
static bool has=true,copy=true,heavy=true;static unsigned copies;static time_t fake_now=1796660000;
static time_t fixture_time(time_t *t){if(t)*t=fake_now;return fake_now;}
static bool ui_heavy_refresh_allowed(void){return heavy;}
bool radio_spots_service_get_station_callsign(char *s,size_t n){snprintf(s,n,"%s",provider.snapshot.callsign);return provider.snapshot.callsign[0]!=0;}
bool radio_spots_service_peek_signal_reach(radio_spots_status_t *s,int64_t *f,int64_t *n,bool *h){*s=provider.status;*f=provider.snapshot.fetched_at_utc;*n=provider.next_refresh_utc;*h=has;return true;}
bool radio_spots_service_copy_signal_reach(signal_reach_result_t *r){copies++;if(copy)*r=provider;return copy;}
#define time fixture_time
#include "signal_refresh.inc"
#undef time
static uint32_t framebuffer[1024*600],buffer[1024*24];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){unsigned w=a->x2-a->x1+1;for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*lv_display_get_buf_active(d)->header.stride,w*4);lv_display_flush_ready(d);}
static void shot(const char *dir,const char *name){sharp_map_host_settle(12000);lv_obj_invalidate(lv_screen_active());lv_refr_now(NULL);uint8_t *rgba=malloc(sizeof(framebuffer));for(unsigned i=0;i<1024*600;i++){uint8_t *s=(uint8_t*)&framebuffer[i];rgba[4*i]=s[2];rgba[4*i+1]=s[1];rgba[4*i+2]=s[0];rgba[4*i+3]=255;}unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[600];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f&&fwrite(png,1,n,f)==n);fclose(f);free(png);free(rgba);}
static void noop(lv_event_t *e){(void)e;}
int main(int argc,char **argv){
 assert(argc==3);lv_init();lv_display_t *d=lv_display_create(1024,600);lv_display_set_color_format(d,LV_COLOR_FORMAT_ARGB8888);lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);lv_lodepng_init();sharp_map_host_root(argv[2]);
 FILE *f=fopen(SIGNAL_TEST_MAP_PATH,"rb");assert(f);fseek(f,0,SEEK_END);size_t n=ftell(f);rewind(f);uint8_t *bytes=malloc(n);assert(fread(bytes,1,n,f)==n);fclose(f);lv_image_dsc_t map={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=512,.h=256},.data_size=n,.data=bytes};
 provider.status=RADIO_SPOTS_CURRENT;provider.next_refresh_utc=fake_now+134;signal_reach_snapshot_t *s=&provider.snapshot;s->schema_version=1;s->fetched_at_utc=fake_now-42;s->receiver_count=128;s->total_reports=224;snprintf(s->callsign,20,"KF8EFV");unsigned bins[]={2,6,0,22,3,52,9,16,2,15,1};unsigned pos=0;for(unsigned b=0;b<11;b++)for(unsigned j=0;j<bins[b];j++)s->spots[pos++].band_index=b;
 const char *bands[]={"160m","80m","60m","40m","30m","20m","17m","15m","12m","10m","6m"};
 for(unsigned i=0;i<128;i++){signal_reach_spot_t *p=&s->spots[i];bool oc=i<2,as=i>=2&&i<7,eu=i>=7&&i<41,na=i>=41&&i<123,sa=i>=123&&i<125;p->latitude=oc?-34:as?36:eu?49:na?37:sa?-20:5;p->longitude=oc?150:as?139:eu?8:na?-99:sa?-50:20;p->latitude+=(i%7)*.8f;p->longitude+=(i%13)*.7f;snprintf(p->receiver,20,"%s%uABC",oc?"VK":as?"JA":eu?"DL":na?"K":sa?"PY":"ZS",i);snprintf(p->band,8,"%s",bands[p->band_index]);snprintf(p->mode,12,"FT8");p->distance_miles=1000+i*8;p->snr=-14;}
 snprintf(s->spots[0].receiver,20,"VK2ABC");s->spots[0].distance_miles=9170;snprintf(s->spots[2].receiver,20,"JA1ABC");s->spots[2].distance_miles=6240;snprintf(s->spots[7].receiver,20,"DL2XYZ");s->spots[7].distance_miles=4180;snprintf(s->spots[8].receiver,20,"G3XYZ");s->spots[8].distance_miles=3670;
 signal_observatory_create(&signal_reach_view,"KF8EFV",true,&map,&ui_result.snapshot,noop,noop,noop);signal_reach_source_label=signal_reach_view.source;signal_reach_refresh_label=signal_reach_view.refresh;signal_reach_empty_label=signal_reach_view.empty;signal_reach_list_label=signal_reach_view.list_message;signal_reach_list_scroll=signal_reach_view.list_scroll;signal_reach_receiver_label=signal_reach_view.receivers;signal_reach_map_overlay=signal_reach_view.map_overlay;for(unsigned i=0;i<6;i++)signal_reach_region_values[i]=signal_reach_view.regions[i];for(unsigned i=0;i<12;i++)signal_reach_list_rows[i]=signal_reach_view.rows[i].box;
 refresh_signal_reach_dashboard(NULL);assert(!strcmp(lv_label_get_text(signal_reach_view.receivers),"128")&&!strcmp(lv_label_get_text(signal_reach_view.reports),"224"));assert(!strcmp(lv_label_get_text(signal_reach_view.rows[0].name),"VK2ABC"));assert(lv_obj_has_flag(signal_reach_view.bars[2],LV_OBJ_FLAG_HIDDEN));shot(argv[1],"signal-reference-actual");
 unsigned before=copies;for(unsigned i=0;i<60;i++){fake_now++;refresh_signal_reach_dashboard(NULL);}assert(copies==before);
 lv_obj_scroll_to_y(signal_reach_list_scroll,118,LV_ANIM_OFF);lv_obj_update_layout(lv_screen_active());int scroll=lv_obj_get_scroll_y(signal_reach_list_scroll);provider.snapshot.fetched_at_utc++;refresh_signal_reach_dashboard(NULL);assert(lv_obj_get_scroll_y(signal_reach_list_scroll)==scroll);
 provider.status=RADIO_SPOTS_RATE_LIMITED;refresh_signal_reach_dashboard(NULL);assert(strstr(lv_label_get_text(signal_reach_view.source),"Rate"));shot(argv[1],"signal-rate-limited-actual");
 has=false;refresh_signal_reach_dashboard(NULL);assert(!ui_result.snapshot.schema_version&&!strcmp(lv_label_get_text(signal_reach_view.receivers),"--"));shot(argv[1],"signal-no-data-actual");
 has=true;provider.snapshot.receiver_count=0;provider.snapshot.fetched_at_utc++;refresh_signal_reach_dashboard(NULL);assert(!strcmp(lv_label_get_text(signal_reach_view.receivers),"0"));shot(argv[1],"signal-empty-actual");
 sharp_map_host_stop();lv_obj_clean(lv_screen_active());lv_deinit();free(bytes);puts("Signal controller PASS: production counts/bands/regions/farthest/rows, coherent128-record fixture, real scheduler status, cached/rate-limited/empty/no-data, preserved scroll and no recopy on clock redraws.");
}
