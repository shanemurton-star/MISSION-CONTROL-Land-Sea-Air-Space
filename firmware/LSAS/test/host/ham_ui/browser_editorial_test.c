#include "editorial_widgets.h"
#include "logbook_service.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define ESP_ERR_INVALID_STATE 0x103
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_8BIT 0
#define heap_caps_calloc(n,s,c) calloc(n,s)
static lv_obj_t *logbook_search_field,*logbook_search_keyboard,*logbook_search_status_label,*logbook_search_summary_label,*logbook_search_history_label,*logbook_search_band,*logbook_search_mode,*logbook_search_date,*logbook_page_buttons[3],*logbook_browser_columns,*logbook_browser_filter_label;
static lv_obj_t *logbook_browser_totals[2];
static logbook_search_result_t *logbook_search_results,fixture;
static logbook_query_t logbook_browser_scope,logbook_browser_active_query,logbook_browser_pending_query,submitted;
static bool logbook_browser_pending,logbook_browser_filters_visible;
static uint32_t logbook_browser_request_serial,logbook_search_rendered_revision;
static char logbook_browser_title[64];static unsigned logbook_browser_initial_date;
static void noop(lv_event_t *e){(void)e;}
#define show_ham_menu noop
#define create_settings_screen noop
#define close_logbook_browser noop
#define change_logbook_page noop
#define show_logbook_contact noop
static void prepare_screen(void){lv_obj_clean(lv_screen_active());}
static void start_logbook_search(lv_event_t *);
static void submit_logbook_query(logbook_query_t);
esp_err_t logbook_service_request_query(const logbook_query_t *q){submitted=*q;return ESP_OK;}
bool logbook_service_copy_search(logbook_search_result_t *r){*r=fixture;return true;}
static lv_obj_t *add_label(lv_obj_t *p,const char *s,const lv_font_t *f,uint32_t c){(void)f;return ed_text(p,s,UI_TYPE_BODY,c,0,0,900,30);}
#include "browser_editorial.inc"
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){(void)a;(void)p;lv_display_flush_ready(d);}
static bool has(lv_obj_t *p,const char *s){if(lv_obj_check_type(p,&lv_label_class)&&!strcmp(lv_label_get_text(p),s))return true;for(unsigned i=0;i<lv_obj_get_child_count(p);i++)if(has(lv_obj_get_child(p,i),s))return true;return false;}
static void shot(const char *path){lv_obj_update_layout(lv_screen_active());lv_draw_buf_t *b=lv_snapshot_take(lv_screen_active(),LV_COLOR_FORMAT_ARGB8888);assert(b);uint8_t *rgba=malloc(1024*600*4);for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++){uint8_t *p=b->data+y*b->header.stride+x*4,*q=rgba+(y*1024+x)*4;q[0]=p[2];q[1]=p[1];q[2]=p[0];q[3]=255;}unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));FILE *f=fopen(path,"wb");assert(f);fwrite(png,1,n,f);fclose(f);free(png);free(rgba);lv_draw_buf_destroy(b);}
int main(int argc,char **argv){assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t buf[1024*24];lv_display_set_buffers(d,buf,NULL,sizeof(buf),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);ed_connectivity(true,noop);
 for(unsigned cycle=0;cycle<10;cycle++){
 strcpy(logbook_browser_scope.callsign,"KC3WHS");strcpy(logbook_browser_scope.continent,"NA");strcpy(logbook_browser_title,"KC3WHS contact history");create_logbook_search(NULL);assert(!strcmp(submitted.continent,"NA")&&!strcmp(submitted.callsign,"KC3WHS"));
 fixture=(logbook_search_result_t){.revision=cycle*10+1,.request_id=submitted.request_id,.found=true,.record_count=10,.qso_count=12,.has_older=true};for(unsigned i=0;i<10;i++){logbook_qso_summary_t *q=&fixture.records[i];strcpy(q->call,"KC3WHS");strcpy(q->band,i%2?"40m":"20m");strcpy(q->mode,i%2?"SSB":"FT8");strcpy(q->country,"United States");q->qso_date=20261207;q->time_on=13700+i*100;fixture.details[i].lotw_received=i%2?'N':'Y';}refresh_browser();assert(has(lv_screen_active(),"2026-12-07  01:37"));assert(has(lv_screen_active(),"Confirmed")&&has(lv_screen_active(),"Logged"));assert(lv_obj_get_child_count(logbook_search_history_label)==10);if(!cycle)shot(argv[1]);
 fixture.request_id++;fixture.revision++;fixture.record_count=0;refresh_browser();assert(lv_obj_get_child_count(logbook_search_history_label)==10);lv_dropdown_set_selected(logbook_search_band,6);clear_logbook_optional_filters(NULL);assert(!strcmp(submitted.continent,"NA")&&!strcmp(submitted.callsign,"KC3WHS")&&!submitted.band[0]);lv_obj_send_event(logbook_search_field,LV_EVENT_PRESSED,NULL);assert(!lv_obj_has_flag(logbook_search_keyboard,LV_OBJ_FLAG_HIDDEN));logbook_search_keyboard_done(NULL);assert(lv_obj_has_flag(logbook_search_keyboard,LV_OBJ_FLAG_HIDDEN));
 }free(logbook_search_results);lv_deinit();puts("Browser editorial PASS: native rows/UTC/confirmation flags, callsign/continent filters, stale result guard, keyboard, 10 rebuilds.");}
