#include "ham_observatory.h"
#include "radio_band_activity.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static bool radio_spots_started=true,heavy=true,reject_save;static unsigned writes,requests;static uint8_t mask=1;
static struct {double latitude,longitude;} app_state;
static radio_spots_result_t fixture,result,*radio_spots_ui_result=&result;
static int64_t radio_spots_rendered_at;
static lv_obj_t *radio_spots_source_label,*radio_spots_summary_label,*radio_matching_total,*radio_mode_counts[8],*radio_band_counts[11],*radio_band_farthest[11],*radio_band_bars[11];
uint8_t radio_spots_service_mode_mask(void){return mask;}
esp_err_t radio_spots_service_set_mode_mask(uint8_t m){if(reject_save)return ESP_ERR_INVALID_ARG;mask=m;writes++;return ESP_OK;}
esp_err_t radio_spots_service_start(double a,double b){(void)a;(void)b;requests++;return ESP_OK;}
bool radio_spots_service_copy_latest(radio_spots_result_t *r){*r=fixture;return true;}
static bool ui_heavy_refresh_allowed(void){return heavy;}
static void label_update_if_changed(lv_obj_t *o,const char *s){if(strcmp(lv_label_get_text(o),s))lv_label_set_text(o,s);}
static void format_cached_source(const char *s,int64_t at,char *out,size_t n){snprintf(out,n,"%s / CACHED %lld",s,(long long)at);}
static void refresh_radio_spots_dashboard(lv_timer_t *t);
#include "band_refresh.inc"
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){(void)a;(void)p;lv_display_flush_ready(d);}
static void shot(const char *dir,const char *name){lv_obj_update_layout(lv_screen_active());lv_draw_buf_t *b=lv_snapshot_take(lv_screen_active(),LV_COLOR_FORMAT_ARGB8888);assert(b);uint8_t *rgba=malloc(1024*600*4);for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++){uint8_t *s=b->data+y*b->header.stride+x*4,*d=rgba+(y*1024+x)*4;d[0]=s[2];d[1]=s[1];d[2]=s[0];d[3]=255;}unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f);fwrite(png,1,n,f);fclose(f);free(png);free(rgba);lv_draw_buf_destroy(b);}
int main(int argc,char **argv){assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t buffer[1024*24];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);fixture.status=RADIO_SPOTS_CURRENT;fixture.snapshot.schema_version=1;fixture.snapshot.fetched_at_utc=1794009600;fixture.snapshot.activity_complete=true;
 const char *calls[]={"FT8CALL","FT4CALL","CWCALL"};const unsigned bits[]={1,2,64},counts[]={8,3,2};for(unsigned m=0;m<3;m++)for(unsigned i=0;i<counts[m];i++){radio_spot_t s={.mode_bit=bits[m],.distance_miles=1000+m*2000};snprintf(s.sender,20,"%s",calls[m]);strcpy(s.sender_grid,"FN42");radio_band_activity_add(&fixture.snapshot,&s,5);fixture.snapshot.mode_counts[__builtin_ctz(bits[m])]++;}
 band_observatory_t v;band_observatory_create(&v,mask,radio_mode_changed,NULL,NULL);radio_spots_source_label=v.source;radio_spots_summary_label=v.summary;radio_matching_total=v.total;for(unsigned i=0;i<11;i++){radio_band_counts[i]=v.counts[i];radio_band_farthest[i]=v.farthest[i];radio_band_bars[i]=v.bars[i];}for(unsigned i=0;i<8;i++)radio_mode_counts[i]=v.mode_counts[i];refresh_radio_spots_dashboard(NULL);assert(!strcmp(lv_label_get_text(v.total),"8"));assert(strstr(lv_label_get_text(v.farthest[5]),"FT8CALL"));shot(argv[1],"band-ft8-actual");
 heavy=false;lv_obj_add_state(v.modes[1],LV_STATE_CHECKED);lv_obj_send_event(v.modes[1],LV_EVENT_VALUE_CHANGED,NULL);assert(mask==3&&writes==1&&radio_spots_rendered_at==0);assert(!strcmp(lv_label_get_text(v.total),"8"));heavy=true;refresh_radio_spots_dashboard(NULL);assert(!strcmp(lv_label_get_text(v.total),"11"));assert(strstr(lv_label_get_text(v.farthest[5]),"FT4CALL"));shot(argv[1],"band-ft8-ft4-actual");
 lv_obj_add_state(v.modes[6],LV_STATE_CHECKED);lv_obj_send_event(v.modes[6],LV_EVENT_VALUE_CHANGED,NULL);assert(!strcmp(lv_label_get_text(v.total),"13"));assert(strstr(lv_label_get_text(v.farthest[5]),"CWCALL"));for(unsigned i=0;i<2;i++){lv_obj_remove_state(v.modes[i],LV_STATE_CHECKED);lv_obj_send_event(v.modes[i],LV_EVENT_VALUE_CHANGED,NULL);}assert(mask==64&&!strcmp(lv_label_get_text(v.total),"2"));unsigned before=writes;lv_obj_remove_state(v.modes[6],LV_STATE_CHECKED);lv_obj_send_event(v.modes[6],LV_EVENT_VALUE_CHANGED,NULL);assert(mask==64&&writes==before&&lv_obj_has_state(v.modes[6],LV_STATE_CHECKED));lv_obj_add_state(v.modes[2],LV_STATE_CHECKED);lv_obj_send_event(v.modes[2],LV_EVENT_VALUE_CHANGED,NULL);lv_obj_remove_state(v.modes[6],LV_STATE_CHECKED);lv_obj_send_event(v.modes[6],LV_EVENT_VALUE_CHANGED,NULL);assert(mask==4&&!strcmp(lv_label_get_text(v.total),"0")&&!strcmp(lv_label_get_text(v.farthest[5]),"--"));fixture.snapshot.fetched_at_utc++;fixture.snapshot.activity[5][2].reports=7;refresh_radio_spots_dashboard(NULL);assert(!strcmp(lv_label_get_text(v.total),"7"));reject_save=true;unsigned old_mask=mask;lv_obj_add_state(v.modes[1],LV_STATE_CHECKED);lv_obj_send_event(v.modes[1],LV_EVENT_VALUE_CHANGED,NULL);assert(mask==old_mask&&!lv_obj_has_state(v.modes[1],LV_STATE_CHECKED));assert(!requests);lv_obj_clean(lv_screen_active());lv_deinit();puts("Actual Band controller/refresh PASS: mixed FT8/FT4/CW, counts/farthest/total, persistence callback, final-mode guard, zero mode, new source generation, touch-deferred dirty refresh, no new request.");}
