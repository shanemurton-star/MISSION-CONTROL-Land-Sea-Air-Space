#include "sharp_map.h"
#include "spotting_panel.h"
#include "spotting_codec.h"
#include "ham_alert_service.h"
#include "ui_theme.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static sp_model_t *model;
static unsigned actions,contacts,books;
static unsigned fixture_unread=2,fixture_state;
static uint64_t fixture_retry_at;
static uint32_t notification_revision; static bool notification_muted;
static uint32_t fb[1024*600];
static lv_image_dsc_t map_image;
const lv_image_dsc_t *world_map_asset(void){return &map_image;}
bool ham_alert_service_summary(unsigned *n){*n=fixture_unread;return true;}
bool ham_alert_service_notification(uint32_t *r,ham_alert_t *e,bool *mute){*r=notification_revision;*e=(ham_alert_t){.id=123,.observed_at=time(NULL),.identity="K8ABC",.band="20m",.mode="CW"};*mute=notification_muted;return true;}
static bool rowmatch(const sp_report_t *p,const sp_filter_t *f){return sp_filter_match(model,p,f,time(NULL),1000000);}
bool spotting_service_revision(uint32_t *r){*r=model->revision;return true;}
bool spotting_service_config(sp_config_t *c){*c=(sp_config_t){.port=7300,.host="fixture.test",.login="K1TEST-12"};return true;}
bool spotting_service_watch_copy(uint32_t id,sp_watch_t *out){for(unsigned i=0;i<model->watch_count;i++)if(model->watches[i].id==id){*out=model->watches[i];return true;}return false;}
bool spotting_service_watch_find(const char *call,bool base,sp_watch_t *out){for(unsigned i=0;i<model->watch_count;i++)if(model->watches[i].base==base&&!strcmp(model->watches[i].call,call)){*out=model->watches[i];return true;}return false;}
esp_err_t spotting_service_watch(const sp_watch_t *w){return sp_watch_save(model,w)?ESP_OK:ESP_ERR_INVALID_ARG;}
esp_err_t spotting_service_delete(uint32_t id){return sp_watch_delete(model,id)?ESP_OK:ESP_ERR_INVALID_ARG;}
bool spotting_service_report(uint64_t id,sp_report_t *out){for(unsigned i=0;i<model->count;i++)if(model->reports[i].id==id){*out=model->reports[i];return true;}return false;}
bool spotting_service_alert(uint32_t id,sp_report_t *out){return sp_evidence_find(model,id,out);}
const char *spotting_source_name(unsigned s){return s==SP_CLUSTER?"Cluster":s==SP_POTA?"POTA":s==SP_PSK_SOURCE?"PSK":"Relay";}
unsigned spotting_service_freeze(const sp_filter_t *f,uint64_t ids[512]){unsigned n=0;for(unsigned j=0;j<model->count;j++){unsigned i=(model->head+512-1-j)%512;if(rowmatch(model->reports+i,f))ids[n++]=model->reports[i].id;}return n;}
unsigned spotting_service_map(const sp_filter_t *f,sp_report_t *out,unsigned cap){unsigned n=0;for(unsigned j=0;j<model->count&&n<cap;j++){unsigned i=(model->head+512-1-j)%512;sp_report_t *p=model->reports+i;if(rowmatch(p,f)&&(p->flags&(SP_GRID|SP_PARK|SP_STATION)))out[n++]=*p;}return n;}
bool spotting_service_view(const sp_filter_t *f,unsigned offset,bool watchlist,const uint64_t *frozen,unsigned count,sp_view_t *out){memset(out,0,sizeof(*out));
 out->wifi_online=true;out->history_available=true;out->sampled_ms=1000000+lv_tick_get();
 for(unsigned i=0;i<3;i++)out->source_enabled[i]=true;
 out->timing[0]=(feed_timing_t){.action=FEED_STREAMING,.sampled_ms=out->sampled_ms};
 out->timing[1]=(feed_timing_t){.action=FEED_REFRESH,.deadline_ms=1060000,.sampled_ms=out->sampled_ms};
 out->timing[2]=(feed_timing_t){.action=FEED_REFRESH,.deadline_ms=1030000,.sampled_ms=out->sampled_ms};
out->revision=model->revision;out->accepted=model->accepted;out->retained=model->count;out->watches=model->watch_count;out->ready=out->history_available=true;snprintf(out->message,128,"HOST FIXTURE / NOT A LIVE CONNECTION");out->sources[0].state=SP_CONNECTED;out->sources[1].state=out->sources[2].state=SP_LIMITED;
 if(fixture_state==1){out->sources[0].state=SP_ERROR;out->timing[0].action=FEED_RETRY;out->timing[0].deadline_ms=fixture_retry_at;}
 if(fixture_state==2){out->save_error=ESP_ERR_INVALID_ARG;out->sources[0].state=SP_ERROR;out->timing[0].action=FEED_RETRY;out->timing[0].deadline_ms=fixture_retry_at;}
 if(fixture_state==3)out->wifi_online=false;
 if(fixture_state==4){out->sources[0].state=SP_ERROR;out->sources[0].problem=SP_PROBLEM_DNS;out->timing[0].action=FEED_RETRY;out->timing[0].deadline_ms=fixture_retry_at;snprintf(out->sources[0].scope,96,"example.invalid:7600 / host fixture");}

 sp_filter_t strip=*f;strip.bands=SP_ALL_BANDS;for(unsigned i=0;i<model->count;i++)if(rowmatch(model->reports+i,&strip))out->band_counts[model->reports[i].band]++;
 if(watchlist){out->matched=model->watch_count;for(unsigned i=offset;i<model->watch_count&&out->rows<6;i++){unsigned at=out->rows++;out->watch_rows[at]=model->watches[i];out->last_valid[at]=sp_latest_match(model,model->watches[i].id,out->last+at);}}
 else{uint64_t ids[512];if(!frozen){count=spotting_service_freeze(f,ids);frozen=ids;}out->matched=count;for(unsigned i=offset;i<count&&out->rows<6;i++){unsigned at=out->rows++;spotting_service_report(frozen[i],out->reports+at);const sp_watch_t *w=sp_watch_for(model,out->reports[at].call);out->saved[at]=w?(w->enabled&&w->notify?2:1):0;}}
 return true;}
static lv_point_t pointer;static lv_indev_state_t pointer_state;
static void read_pointer(lv_indev_t *i,lv_indev_data_t *d){(void)i;d->point=pointer;d->state=pointer_state;}
static void point(int x,int y,lv_indev_state_t state){pointer=(lv_point_t){x,y};pointer_state=state;lv_tick_inc(40);lv_timer_handler();}
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){for(int y=a->y1;y<=a->y2;y++)memcpy(fb+y*1024+a->x1,p+(y-a->y1)*(a->x2-a->x1+1)*4,(a->x2-a->x1+1)*4);lv_display_flush_ready(d);}
static void shot(const char *dir,const char *name){if(getenv("MC_SHARP_MAP_ROOT"))sharp_map_host_settle(12000);lv_tick_inc(250);lv_timer_handler();lv_obj_update_layout(lv_screen_active());lv_obj_invalidate(lv_screen_active());lv_obj_invalidate(lv_layer_top());lv_refr_now(lv_display_get_default());uint8_t *rgba=malloc(sizeof(fb));for(unsigned i=0;i<1024*600;i++){uint8_t *p=(uint8_t *)(fb+i);rgba[i*4]=p[2];rgba[i*4+1]=p[1];rgba[i*4+2]=p[0];rgba[i*4+3]=255;}unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f);fwrite(png,1,n,f);fclose(f);free(png);free(rgba);}
static lv_obj_t *find(lv_obj_t *p,const char *s){if(lv_obj_check_type(p,&lv_label_class)&&!strcmp(lv_label_get_text(p),s))return p;for(unsigned i=0;i<lv_obj_get_child_count(p);i++){lv_obj_t *found=find(lv_obj_get_child(p,i),s);if(found)return found;}return NULL;}
static void only_mode(lv_obj_t *p,const char *mode){
 if(lv_obj_check_type(p,&lv_checkbox_class)){if(!strcmp(lv_checkbox_get_text(p),mode))lv_obj_add_state(p,LV_STATE_CHECKED);else lv_obj_remove_state(p,LV_STATE_CHECKED);lv_obj_send_event(p,LV_EVENT_VALUE_CHANGED,NULL);}
 for(unsigned i=0;i<lv_obj_get_child_count(p);i++)only_mode(lv_obj_get_child(p,i),mode);
}
static void tap(const char *s){lv_obj_t *l=find(lv_layer_top(),s);if(!l)l=find(lv_screen_active(),s);assert(l);lv_obj_t *b=lv_obj_get_parent(l);assert(lv_obj_check_type(b,&lv_button_class));lv_obj_send_event(b,LV_EVENT_SHORT_CLICKED,NULL);}
static void action(lv_event_t *e){(void)e;actions++;}
static void contact(const sp_report_t *p){assert(p->call[0]);contacts++;}
static void book(const sp_report_t *p){assert(p->call[0]);books++;}
static lv_obj_t *textarea(lv_obj_t *p){if(lv_obj_check_type(p,&lv_textarea_class))return p;for(unsigned i=0;i<lv_obj_get_child_count(p);i++){lv_obj_t *o=textarea(lv_obj_get_child(p,i));if(o)return o;}return NULL;}
static lv_obj_t *button_at(lv_obj_t *p,int x,int y,int w){
 if(lv_obj_check_type(p,&lv_button_class)&&lv_obj_get_x(p)==x&&lv_obj_get_y(p)==y&&lv_obj_get_width(p)==w)return p;
 for(unsigned i=0;i<lv_obj_get_child_count(p);i++){lv_obj_t *o=button_at(lv_obj_get_child(p,i),x,y,w);if(o)return o;}return NULL;}
static void tick(void){lv_tick_inc(600);lv_timer_handler();}
int main(int argc,char **argv){assert(argc==3);model=calloc(1,sizeof(*model));assert(model);time_t now=time(NULL);const char *calls[]={"G3XYZ","VE3ABC","W4XYZ","JA1ABC","DL2XYZ","K8ABC"};uint8_t modes[]={SP_SSB,SP_CW,SP_SSB,SP_FT8,SP_SSB,SP_CW};uint64_t hz[]={28460000,21032000,7185000,18100000,14210000,14024000};for(unsigned i=0;i<6;i++){sp_report_t p={.source=i==2?SP_POTA:i==3?SP_PSK_SOURCE:SP_CLUSTER,.mode=modes[i],.hz=hz[i],.event_utc=now-180+i*30,.received_utc=now-180+i*30,.flags=SP_EVENT,.snr=18,.wpm=24};p.band=sp_band(p.hz);snprintf(p.call,20,"%s",calls[i]);snprintf(p.reporter,20,"W3LPL");snprintf(p.comment,sizeof(p.comment),"Deterministic preview report, not live data");if(i==2){p.flags|=SP_PARK;p.latitude=42.5;p.longitude=-83.4;snprintf(p.park,20,"US-1234");}if(i==3){p.flags|=SP_GRID;snprintf(p.grid,9,"PM95");sp_grid(p.grid,&p.latitude,&p.longitude);}sp_ingest(model,&p,now,1000000-180000+i*30000,NULL,NULL);}
 sp_watch_t rule={.bands=SP_ALL_BANDS,.modes=SP_ALL_MODES,.sources=SP_ALL_SOURCES,.enabled=true,.notify=true,.cooldown=600,.call="K8ABC"};assert(sp_watch_save(model,&rule));snprintf(rule.call,20,"W4XYZ");rule.enabled=false;assert(sp_watch_save(model,&rule));
 FILE *f=fopen(argv[2],"rb");assert(f);fseek(f,0,SEEK_END);long bytes=ftell(f);rewind(f);uint8_t *image=malloc(bytes);fread(image,1,bytes,f);fclose(f);map_image=(lv_image_dsc_t){.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=512,.h=256},.data_size=bytes,.data=image};
 lv_init();lv_display_t *display=lv_display_create(1024,600);static uint32_t pixels[1024*600];lv_display_set_buffers(display,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(display,flush);lv_display_set_color_format(display,LV_COLOR_FORMAT_XRGB8888);ui_theme_install(display);lv_indev_t *input=lv_indev_create();lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(input,read_pointer);
 spotting_panel_create(action,action,action,contact,book);
 ui_text(lv_screen_active(),"HOST FIXTURE / NOT LIVE",UI_TYPE_SMALL,UI_MUTED,530,18,340,20);
 assert(find(lv_screen_active(),"Select a spot"));
 assert(!find(lv_screen_active(),"SAVE CALLSIGN WATCH"));
 lv_obj_t *context_button=lv_obj_get_parent(find(lv_screen_active(),"Contact Lookup"));assert(lv_obj_has_state(context_button,LV_STATE_DISABLED));
 lv_obj_update_layout(lv_screen_active());
 const char *centered_buttons[]={"Contact Lookup","Logbook","+ WATCH","SPOTS","WATCHLIST","MAP","Bands: All","Modes: All","Sources: All","Age: 15 min"};
 for(unsigned i=0;i<sizeof(centered_buttons)/sizeof(*centered_buttons);i++) {
  lv_obj_t *label=find(lv_screen_active(),centered_buttons[i]);assert(label);
  lv_obj_t *b=lv_obj_get_parent(label);
  assert(abs(2*lv_obj_get_y(label)+lv_obj_get_height(label)-lv_obj_get_height(b))<=1);
  assert(lv_obj_get_height(label)<=lv_obj_get_height(b));
 }
 tap("Contact Lookup");tap("Logbook");assert(!contacts&&!books);
 lv_obj_update_layout(lv_screen_active());
 for(unsigned i=0;i<11;i++){
  lv_obj_t *caption=find(lv_screen_active(),sp_band_name(i));assert(caption);
  lv_obj_t *b=lv_obj_get_parent(caption);assert(lv_obj_get_width(b)==90);
  assert(lv_obj_get_style_text_align(caption,0)==LV_TEXT_ALIGN_CENTER);
  lv_obj_t *count=lv_obj_get_child(b,2),*bar=lv_obj_get_child(b,3);
  assert(lv_obj_get_style_text_align(count,0)==LV_TEXT_ALIGN_CENTER);
  assert(lv_obj_get_x(caption)*2+lv_obj_get_width(caption)==90);
  assert(lv_obj_get_x(count)*2+lv_obj_get_width(count)==90);
  assert(lv_obj_get_x(bar)*2+lv_obj_get_width(bar)==90);
  if(i==0)assert(lv_bar_get_value(bar)==0);
 }
 shot(argv[1],"v2-unselected");tap("+ WATCH");assert(find(lv_layer_top(),"ADD CALLSIGN WATCH"));tap("CANCEL");
 fixture_unread=0;tick();lv_obj_t *bell=button_at(lv_screen_active(),896,4,54);assert(bell);
 lv_obj_t *badge=lv_obj_get_child(bell,2);assert(lv_obj_has_flag(badge,LV_OBJ_FLAG_HIDDEN));
 fixture_unread=1;tick();assert(find(lv_screen_active(),"1"));
 fixture_unread=150;tick();assert(find(lv_screen_active(),"99+"));
 lv_obj_update_layout(lv_screen_active());assert(lv_obj_get_x(badge)+lv_obj_get_width(badge)<=lv_obj_get_width(bell));shot(argv[1],"v2-many-alerts");
 fixture_unread=2;tick();
 for(unsigned i=0;i<3;i++){lv_obj_t *b=button_at(lv_screen_active(),i==0?12:i==1?962:896,i==2?4:5,i==0?58:i==1?48:54);assert(b);lv_obj_send_event(b,LV_EVENT_SHORT_CLICKED,NULL);lv_obj_send_event(b,LV_EVENT_RELEASED,NULL);lv_obj_remove_state(b,LV_STATE_PRESSED|LV_STATE_FOCUSED);}assert(actions==3);

 sp_report_t selected=model->reports[5];spotting_panel_focus(&selected);shot(argv[1],"spots");shot(argv[1],"v2-selected");
 point(35,247,LV_INDEV_STATE_PRESSED);point(35,247,LV_INDEV_STATE_RELEASED);assert(find(lv_layer_top(),"EDIT SAVED WATCH"));tap("SAVE WATCH");tick();assert(model->watch_count==2);
 point(35,287,LV_INDEV_STATE_PRESSED);point(35,287,LV_INDEV_STATE_RELEASED);assert(find(lv_layer_top(),"ADD CALLSIGN WATCH"));tap("CANCEL");assert(model->watch_count==2);
 assert(find(lv_screen_active(),"COUNTRY*"));assert(find(lv_screen_active(),"Germany"));assert(find(lv_screen_active(),"Japan"));assert(find(lv_screen_active(),"United States / callsign estimate"));
 lv_obj_t *help=button_at(lv_screen_active(),164,36,142);assert(help);point(220,211,LV_INDEV_STATE_PRESSED);point(220,211,LV_INDEV_STATE_RELEASED);assert(find(lv_layer_top(),"COUNTRY / CALLSIGN ESTIMATE"));shot(argv[1],"country-explanation");tap("CLOSE");lv_obj_remove_state(help,LV_STATE_FOCUSED|LV_STATE_FOCUS_KEY);
 lv_obj_t *expand=button_at(lv_screen_active(),14,36,310);assert(expand);lv_obj_send_event(expand,LV_EVENT_SHORT_CLICKED,NULL);assert(lv_obj_get_style_bg_opa(lv_obj_get_child(lv_layer_top(),0),0)==LV_OPA_COVER);shot(argv[1],"selected-detail");tap("CLOSE");
 lv_obj_t *source=find(lv_screen_active(),"Sources: All");assert(source);lv_obj_send_event(lv_obj_get_parent(source),LV_EVENT_LONG_PRESSED,NULL);shot(argv[1],"source-diagnostics");tap("CLOSE");tap("Contact Lookup");tap("Logbook");assert(contacts==1&&books==1);
 fixture_state=1;fixture_retry_at=1000000+lv_tick_get()+12000;model->revision++;tick();assert(find(lv_screen_active(),"Cluster connection/update failed"));shot(argv[1],"v2-error-retry");
 lv_obj_t *footer=button_at(lv_screen_active(),12,568,1000);assert(footer);lv_obj_send_event(footer,LV_EVENT_SHORT_CLICKED,NULL);assert(find(lv_layer_top(),"SOURCE STATUS / OWNER SCHEDULES"));shot(argv[1],"v2-source-details");tap("CLOSE");
 fixture_state=2;fixture_retry_at=1000000+lv_tick_get()+12000;model->revision++;tick();assert(find(lv_screen_active(),"Watch/settings save failed"));shot(argv[1],"v2-save-failed");
 fixture_state=3;model->revision++;tick();assert(find(lv_screen_active(),"Wi-Fi offline"));shot(argv[1],"v2-wifi-offline");
 fixture_state=4;fixture_retry_at=1000000+lv_tick_get()+12000;model->revision++;tick();assert(find(lv_screen_active(),"Cluster host lookup failed / check saved host"));shot(argv[1],"source-dns-error");
 lv_obj_send_event(footer,LV_EVENT_SHORT_CLICKED,NULL);assert(find(lv_layer_top(),"example.invalid:7600 / host fixture"));shot(argv[1],"source-dns-details");tap("CLOSE");
 fixture_state=0;model->revision++;tick();
tap("PAUSE");assert(find(lv_screen_active(),"RESUME +0"));shot(argv[1],"paused");tap("RESUME +0");tap("Modes: All");shot(argv[1],"mode-filter");only_mode(lv_layer_top(),"SSB");tap("APPLY");assert(find(lv_screen_active(),"Recent spots / 3"));shot(argv[1],"ssb-filtered");tap("Modes: Selected");tap("ALL");tap("APPLY");assert(find(lv_screen_active(),"Recent spots / 6"));tap("40m");assert(find(lv_screen_active(),"Recent spots / 1"));tap("40m");assert(find(lv_screen_active(),"Recent spots / 6"));
 tap("WATCHLIST");shot(argv[1],"watchlist");tap("K8ABC");assert(find(lv_layer_top(),"EDIT SAVED WATCH"));sp_watch_t before=model->watches[0];tap("SAVE WATCH");tick();assert(model->watches[0].revision>before.revision&&model->watch_count==2);tap("+ WATCH");lv_obj_t *call=textarea(lv_layer_top());assert(call);lv_textarea_set_text(call,"W9ABSENT");lv_obj_send_event(call,LV_EVENT_FOCUSED,NULL);shot(argv[1],"watch-keyboard");notification_revision=1;spotting_notice_tick(false,NULL);assert(!find(lv_layer_top(),"WATCH MATCH  K8ABC / 20m CW"));tap("SAVE WATCH");tick();assert(model->watch_count==3);if(find(lv_layer_top(),"CANCEL"))tap("CANCEL");
 spotting_notice_tick(false,NULL);assert(find(lv_layer_top(),"WATCH MATCH  K8ABC / 20m CW"));lv_tick_inc(5100);spotting_notice_tick(false,NULL);
 tap("MAP");shot(argv[1],"map");point(192,239,LV_INDEV_STATE_PRESSED);point(192,239,LV_INDEV_STATE_RELEASED);expand=button_at(lv_screen_active(),14,36,310);assert(expand&&find(lv_obj_get_parent(expand),"W4XYZ"));assert(find(lv_screen_active(),"Saved / Alerts paused"));shot(argv[1],"map-selected");tap("WATCHLIST");tap("W9ABSENT");assert(find(lv_layer_top(),"EDIT SAVED WATCH"));tap("DELETE WATCH");assert(model->watch_count==3);tap("CONFIRM DELETE");assert(model->watch_count==2);tap("SPOTS");lv_obj_t *search=textarea(lv_screen_active());assert(search);lv_textarea_set_text(search,"N0MISSING");shot(argv[1],"search-empty");lv_textarea_set_text(search,"");
 for(unsigned i=0;i<model->count;i++)model->reports[i].flags&=~(SP_STATION|SP_PARK|SP_GRID|SP_REPORTER);model->revision++;tap("MAP");shot(argv[1],"map-unknown");
 tap("SPOTS");for(unsigned i=0;i<10;i++){sp_report_t p={.source=SP_CLUSTER,.mode=SP_CW,.hz=14024000,.band=5,.flags=SP_EVENT,.event_utc=time(NULL),.received_utc=time(NULL)};snprintf(p.call,20,"W2A%03u",i);sp_ingest(model,&p,time(NULL),1000000,NULL,NULL);}tick();assert(find(lv_screen_active(),"W2A009"));point(300,440,LV_INDEV_STATE_PRESSED);point(300,300,LV_INDEV_STATE_PRESSED);point(300,220,LV_INDEV_STATE_PRESSED);point(300,220,LV_INDEV_STATE_RELEASED);assert(find(lv_screen_active(),"W2A003"));shot(argv[1],"list-scrolled");
 lv_obj_t *old=lv_screen_active(),*next=lv_obj_create(NULL);lv_screen_load(next);lv_obj_delete(old);lv_obj_clean(lv_layer_top());
 for(unsigned cycle=0;cycle<5;cycle++){
  spotting_panel_create(action,action,action,contact,book);tap("WATCHLIST");tap("SPOTS");lv_obj_update_layout(lv_screen_active());
  lv_obj_t *foot=button_at(lv_screen_active(),12,568,1000);assert(foot);lv_obj_send_event(foot,LV_EVENT_SHORT_CLICKED,NULL);tap("CLOSE");
  old=lv_screen_active();next=lv_obj_create(NULL);lv_screen_load(next);lv_obj_delete(old);tick();
 }
 sharp_map_host_stop();lv_deinit();free(image);free(model);puts("Spotting native UI PASS: tabs, selection/context, pause, filters, absent watch/keyboard/save, map known/unknown, and teardown.");return 0;}
