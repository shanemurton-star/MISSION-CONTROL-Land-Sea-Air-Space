#include "ham_observatory.h"
#include "mission_home.h"
#include "mission_editorial_fonts.h"
#include "ui_theme.h"
#include "wsjtx_service.h"
#include "logbook_service.h"
#include "contact_history_index.h"
#include "spotting_service.h"
#include "radio_spots_service.h"
#include "src/libs/lodepng/lodepng.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/cache/instance/lv_image_header_cache.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#define ESP_ERR_INVALID_STATE 0x103
#define WIFI_CONNECTED_BIT 1
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
static void *heap_caps_malloc(size_t n,unsigned caps){(void)caps;return malloc(n);}
static void *wifi_events=(void*)1;static bool wifi=true,heavy=true;
static int xEventGroupGetBits(void *p){(void)p;return wifi;}
static bool ui_heavy_refresh_allowed(void){return heavy;}
static int64_t clock_us=1000000;static int64_t esp_timer_get_time(void){return clock_us;}
static contact_observatory_t contact_editorial_view;
static lv_obj_t *wsjtx_listener_label,*wsjtx_call_label,*wsjtx_state_label,*contact_state_dot,*wsjtx_station_label,*contact_name_label,*contact_country_label,*contact_city_label,*contact_country_flag_panel,*contact_radio_values[4],*contact_history_label,*contact_logged_total,*contact_confirmed_total,*contact_qso_list_label,*contact_qso_scroll;
static lv_obj_t *contact_qso_rows[HAM_CONTACT_RECENT_MAX],*contact_qso_dates[HAM_CONTACT_RECENT_MAX],*contact_qso_details[HAM_CONTACT_RECENT_MAX],*contact_qso_reports[HAM_CONTACT_RECENT_MAX];
static lv_obj_t *wsjtx_flag_panel,*wsjtx_flag_caption;
static uint8_t *wsjtx_profile_buffer;static lv_image_dsc_t wsjtx_profile_descriptor;
static uint32_t wsjtx_profile_rendered_revision,wsjtx_rendered_revision;
static char wsjtx_profile_rendered_call[20],contact_history_displayed_call[20];
static int32_t contact_history_saved_scroll;static bool contact_history_restore_scroll;
static ham_contact_query_t contact_requested;static uint32_t contact_requested_generation;
static int64_t contact_request_retry,contact_request_started;static esp_err_t contact_request_error;
static bool spotting_contact_active;static sp_report_t spotting_contact_report;static esp_err_t spotting_contact_error;
static wsjtx_result_t live,requested;static bool result_available=true,info_available=false,image_copy_ok=true,history_copy_ok=true;static wsjtx_profile_image_info_t image_info;static uint8_t *photo_bytes;static size_t photo_size;static unsigned requests,photo_copies,searches;
static ham_contact_result_t history_result;static uint32_t generation=1;
static logbook_query_t logbook_browser_scope,submitted;static char logbook_browser_title[80];static uint32_t logbook_browser_initial_date;static lv_obj_t *logbook_search_field;
bool radio_spots_service_get_station_callsign(char *s,size_t n){snprintf(s,n,"KF8EFV");return true;}
bool radio_spots_service_get_station_grid(char *s,size_t n){snprintf(s,n,"EN82FS");return true;}
bool wsjtx_service_copy_latest(wsjtx_result_t *o){*o=live;return result_available;}
bool wsjtx_service_copy_requested_profile(wsjtx_result_t *o){*o=requested;return result_available;}
bool wsjtx_service_get_listener(char *s,size_t n,uint16_t *p){snprintf(s,n,"239.255.0.0");*p=2237;return true;}
bool wsjtx_service_get_profile_image_info(wsjtx_profile_image_info_t *o){*o=image_info;return info_available;}
esp_err_t wsjtx_service_copy_profile_image(uint32_t r,void *data,size_t n){photo_copies++;if(!image_copy_ok||r!=image_info.revision||n!=photo_size)return ESP_ERR_INVALID_STATE;memcpy(data,photo_bytes,n);return ESP_OK;}
bool logbook_service_copy_state(logbook_state_t *o){o->status=LOGBOOK_READY;return true;}
bool logbook_service_peek_stats(uint32_t *g){*g=generation;return true;}
bool logbook_service_copy_contact(ham_contact_result_t *o){if(!history_copy_ok)return false;*o=history_result;return true;}
esp_err_t logbook_service_request_contact(const ham_contact_query_t *q){requests++;if(history_result.valid&&history_result.generation==generation&&ham_contact_query_equal(&history_result.query,q))return ESP_OK;history_result=(ham_contact_result_t){.query=*q,.generation=generation,.busy=true};return ESP_OK;}
static lv_obj_t *add_label(lv_obj_t *p,const char *s,const lv_font_t *f,uint32_t c){lv_obj_t *o=lv_label_create(p);lv_label_set_text(o,s);lv_obj_set_style_text_font(o,f,0);lv_obj_set_style_text_color(o,lv_color_hex(c),0);return o;}
static void set_status_lamp(lv_obj_t *o,uint32_t c){lv_obj_set_style_bg_color(o,lv_color_hex(c),0);}
static void create_logbook_search(lv_event_t *e){(void)e;searches++;submitted=logbook_browser_scope;logbook_search_field=lv_textarea_create(lv_layer_top());lv_textarea_set_text(logbook_search_field,logbook_browser_scope.callsign);}
static void submit_logbook_query(logbook_query_t q){submitted=q;}
#include "contact_editorial_controller.inc"
static uint32_t framebuffer[1024*600],buffer[1024*24];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){unsigned w=a->x2-a->x1+1;for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*lv_display_get_buf_active(d)->header.stride,w*4);lv_display_flush_ready(d);}
static void shot(const char *dir,const char *name){lv_obj_update_layout(lv_screen_active());lv_obj_invalidate(lv_screen_active());lv_refr_now(NULL);uint8_t *rgba=malloc(sizeof(framebuffer));for(unsigned i=0;i<1024*600;i++){uint8_t *s=(uint8_t*)&framebuffer[i];rgba[4*i]=s[2];rgba[4*i+1]=s[1];rgba[4*i+2]=s[0];rgba[4*i+3]=255;}unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[600];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f&&fwrite(png,1,n,f)==n);fclose(f);free(png);free(rgba);}
static void noop(lv_event_t *e){(void)e;}
static void tick(void){clock_us+=1000000;refresh_contact_lookup(NULL);}
int main(int argc,char **argv){
 assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);lv_display_set_color_format(d,LV_COLOR_FORMAT_ARGB8888);lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);lv_lodepng_init();
 contact_observatory_create(&contact_editorial_view,noop,noop,noop,contact_history_open);contact_observatory_t *v=&contact_editorial_view;wsjtx_listener_label=v->source;wsjtx_call_label=v->call;wsjtx_state_label=v->activity;contact_state_dot=v->dot;wsjtx_station_label=v->footer;contact_name_label=v->name;contact_country_label=v->country;contact_city_label=v->city;contact_country_flag_panel=v->flag;wsjtx_flag_panel=v->photo;contact_history_label=v->history;contact_logged_total=v->logged;contact_confirmed_total=v->confirmed_total;contact_qso_list_label=v->message;contact_qso_scroll=v->scroll;for(unsigned i=0;i<4;i++)contact_radio_values[i]=v->radio[i];for(unsigned i=0;i<HAM_CONTACT_RECENT_MAX;i++){contact_qso_rows[i]=v->rows[i];contact_qso_dates[i]=v->dates[i];contact_qso_details[i]=v->details[i];contact_qso_reports[i]=v->confirmed[i];}
 live=(wsjtx_result_t){.status=WSJTX_LIVE,.revision=1,.decoding=true,.callbook_valid=true,.dial_frequency_hz=14074000,.distance_miles=4180};snprintf(live.callsign,20,"DL2XYZ");snprintf(live.callbook_name,64,"Alex Example");snprintf(live.callbook_country,48,"Germany");snprintf(live.callbook_location,64,"Berlin");snprintf(live.callbook_provider,12,"QRZ");snprintf(live.callbook_grid,9,"JO62");snprintf(live.mode,16,"FT8");snprintf(live.station_callsign,20,"KF8EFV");snprintf(live.station_grid,9,"EN82FS");
 history_result=(ham_contact_result_t){.generation=1,.valid=true,.qsos=12,.confirmed=8,.recent_count=5};snprintf(history_result.query.call,20,"DL2XYZ");uint32_t dates[]={20261204,20261129,20261112,20261028,20260915};for(unsigned i=0;i<5;i++){history_result.recent[i].date=dates[i];history_result.recent[i].time=i?161800:184200;history_result.recent[i].confirmed=i%2==0;snprintf(history_result.recent[i].band,12,"%s",i%2?"17m":"20m");snprintf(history_result.recent[i].mode,12,"FT8");}
 tick();assert(!strcmp(lv_label_get_text(v->logged),"12")&&!strcmp(lv_label_get_text(v->confirmed_total),"8 confirmed"));assert(!strcmp(lv_label_get_text(v->call),"DL2XYZ"));assert(lv_obj_get_style_text_font(v->call,0)==&contact_call);shot(argv[1],"contact-reference-actual");
 lv_obj_scroll_to_y(v->scroll,55,LV_ANIM_OFF);unsigned before=requests;for(unsigned i=0;i<50;i++){live.transmitting=!live.transmitting;live.revision++;tick();}assert(requests==before&&lv_obj_get_scroll_y(v->scroll)>0);history_copy_ok=false;tick();assert(!strcmp(lv_label_get_text(v->logged),"12"));history_copy_ok=true;
 FILE *f=fopen(PHOTO_TEST_PATH,"rb");assert(f);fseek(f,0,SEEK_END);photo_size=ftell(f);rewind(f);photo_bytes=malloc(photo_size);assert(fread(photo_bytes,1,photo_size,f)==photo_size);fclose(f);image_info=(wsjtx_profile_image_info_t){.revision=100,.data_size=photo_size,.width=200,.height=160};snprintf(image_info.callsign,20,"DL2XYZ");info_available=true;tick();assert(wsjtx_profile_buffer&&!strcmp(wsjtx_profile_rendered_call,"DL2XYZ"));uint8_t *owned=wsjtx_profile_buffer;info_available=false;live.revision++;tick();assert(wsjtx_profile_buffer==owned);info_available=true;
 lv_label_set_text(v->provenance,"TEST ARTWORK / image containment fixture, not a portrait");shot(argv[1],"contact-photo-ownership-fixture");
 live=(wsjtx_result_t){.status=WSJTX_LIVE,.revision=2,.distance_miles=-1};snprintf(live.callsign,20,"N7JFB");snprintf(image_info.callsign,20,"N7JFB");image_info.revision=101;image_copy_ok=false;tick();assert(!wsjtx_profile_buffer&&!strcmp(lv_label_get_text(v->call),"N7JFB")&&!strcmp(lv_label_get_text(v->radio[1]),"--")&&!strcmp(lv_label_get_text(v->logged),"--"));snprintf(image_info.callsign,20,"DL2XYZ");image_copy_ok=true;live.revision++;tick();assert(!wsjtx_profile_buffer);shot(argv[1],"contact-late-result-actual");
 spotting_contact_active=true;snprintf(spotting_contact_report.call,20,"W8ABC");spotting_contact_report.hz=7074000;spotting_contact_report.mode=SP_FT8;requested=(wsjtx_result_t){.distance_miles=-1};snprintf(requested.callsign,20,"W8ABC");tick();assert(!strcmp(lv_label_get_text(v->call),"W8ABC")&&!strcmp(lv_label_get_text(v->radio[1]),"7.074000 MHz"));lv_obj_send_event(v->history_action,LV_EVENT_SHORT_CLICKED,NULL);assert(searches==1&&!strcmp(submitted.callsign,"W8ABC"));lv_obj_clean(lv_layer_top());shot(argv[1],"contact-spot-context-actual");
 spotting_contact_active=false;live=(wsjtx_result_t){.status=WSJTX_LISTENING,.revision=9,.distance_miles=-1};tick();assert(lv_obj_has_state(v->history_action,LV_STATE_DISABLED));assert(!strcmp(lv_label_get_text(v->logged),"--"));shot(argv[1],"contact-waiting-actual");
 clear_contact_profile_image();lv_obj_clean(lv_screen_active());free(photo_bytes);lv_deinit();puts("Contact editorial PASS: actual refresh/history/context/photo functions, unknown totals, five UTC rows and scroll preservation, same-call lock miss, failed new-call photo copy clears old identity, late foreign photo rejected, external radio separation and exact-call full-history route.");
}
