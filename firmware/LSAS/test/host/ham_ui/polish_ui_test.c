#include "lvgl.h"
#include "ui_theme.h"
#include "mission_home.h"
#include "settings_shell.h"
#include "ui_navigation.h"
#include "fleet_watch.h"
#include "spotting_service.h"
#include "ham_overview.h"
#include "ham_observatory.h"
#include "aircraft_history.h"
#include "app_state.h"
#include "qrz_service.h"
#include "pota_account.h"
#include "logbook_service.h"
#include "wsjtx_service.h"
#include "aprs_service.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
typedef struct {struct {unsigned char ssid[32],password[64];} sta;} wifi_config_t;
#define WIFI_IF_STA 0
static bool wifi_initialized=true;
static app_state_t app_state={.postal_code="48442",.location_name="Holly, MI",.latitude=42.79,.longitude=-83.63,.use_fahrenheit=true,.speaker_volume=50};
static esp_err_t esp_wifi_get_config(int i,wifi_config_t *c){(void)i;snprintf((char *)c->sta.ssid,32,"EXAMPLE NETWORK");return ESP_OK;}
static bool radio_spots_service_get_station_callsign(char *s,size_t n){snprintf(s,n,"K1TEST");return true;}
static bool radio_spots_service_get_station_grid(char *s,size_t n){snprintf(s,n,"EN82FS");return true;}
static bool radio_spots_service_grid_alerts_enabled(void){return true;}
bool wsjtx_service_get_listener(char *s,size_t n,uint16_t *p){snprintf(s,n,"224.0.0.73");*p=2237;return true;}
bool wsjtx_service_get_callbook(char *s,size_t n,char *u,size_t un,char *p,size_t pn){snprintf(s,n,"QRZ");snprintf(u,un,"example");snprintf(p,pn,"HOST-SECRET-MUST-NOT-APPEAR");return true;}
bool aprs_service_get_config(aprs_config_t *c){*c=(aprs_config_t){.enabled=true,.server="rotate.aprs2.net",.port=14580,.radius_km=160,.expiration_minutes=120};return true;}
bool aircraft_history_status(aircraft_history_status_t *s){*s=(aircraft_history_status_t){.enabled=true,.budget_mib=128,.used=1048576};snprintf(s->message,sizeof(s->message),"HOST FIXTURE / SD state not measured");return true;}
bool qrz_service_get_config(qrz_service_config_t *c){*c=(qrz_service_config_t){.configured=true,.api_key_saved=true,.api_key_length=32};return true;}
bool qrz_service_copy_state(qrz_sync_state_t *s){*s=(qrz_sync_state_t){0};snprintf(s->message,sizeof(s->message),"HOST FIXTURE / no network requests");return true;}
bool logbook_service_copy_state(logbook_state_t *s){*s=(logbook_state_t){.status=LOGBOOK_READY};snprintf(s->message,sizeof(s->message),"HOST FIXTURE");return true;}
bool pota_account_copy(pota_account_state_t*s){*s=(pota_account_state_t){0};snprintf(s->message,sizeof(s->message),"HOST FIXTURE / not connected / no credentials");return true;}
static bool maritime_service_has_api_key(void){return true;}
static uint32_t maritime_service_api_key_fingerprint(void){return 0x12345678;}
typedef struct {const char *version,*date,*time,*idf_ver;} esp_app_desc_t;
typedef struct {const char *label;} esp_partition_t;
static const esp_app_desc_t *esp_app_get_description(void){static const esp_app_desc_t a={"TEST","Nov 9 2026","14:35","6.1"};return &a;}
static const esp_partition_t *esp_ota_get_running_partition(void){static const esp_partition_t p={"ota_0"};return &p;}
bool spotting_service_config(sp_config_t *c){*c=(sp_config_t){.cluster_enabled=true,.pota_enabled=true,.psk_enabled=true,.port=7300,.host="dxc.hamserve.uk",.login="K1TEST-12"};return true;}
static lv_obj_t *named_navigation(lv_obj_t *o,const char *name){const char *n=lv_obj_get_user_data(o);if(n&&!strcmp(n,name))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *found=named_navigation(lv_obj_get_child(o,i),name);if(found)return found;}return NULL;}
static unsigned ap_count=2;static struct {char ssid[32];int rssi;} ap_records[]={{"EXAMPLE NETWORK",-40},{"OTHER NETWORK",-70}};
static unsigned saves,selected;static void settings_save(settings_shell_t *s){saves++;settings_shell_message(s,s->selected,"HOST save callback / no actual credentials changed",false);}
static settings_shell_t *unified_settings;
#include "polish_settings.inc"
static void noaction(lv_event_t *e){(void)e;selected++;}
static void nav(nav_id_t id){selected=(unsigned)id+1;}
static void action(unsigned id){selected=id;}
static void close_settings(void){selected=999;}
static uint32_t fb[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){for(int y=a->y1;y<=a->y2;y++)memcpy(fb+y*1024+a->x1,p+(y-a->y1)*(a->x2-a->x1+1)*4,(a->x2-a->x1+1)*4);lv_display_flush_ready(d);}
static void screenshot(const char *dir,const char *name){lv_obj_update_layout(lv_screen_active());lv_obj_invalidate(lv_screen_active());lv_obj_invalidate(lv_layer_top());lv_refr_now(lv_display_get_default());uint8_t *rgba=malloc(sizeof(fb));assert(rgba);for(unsigned i=0;i<1024*600;i++){uint8_t *s=(uint8_t *)(fb+i),*d=rgba+i*4;d[0]=s[2];d[1]=s[1];d[2]=s[0];d[3]=255;}unsigned char *png=NULL;size_t size=0;assert(!lodepng_encode32(&png,&size,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f);assert(fwrite(png,1,size,f)==size);fclose(f);free(png);free(rgba);}
static void fresh(void){lv_obj_t *old=lv_screen_active(),*next=lv_obj_create(NULL);lv_screen_load(next);lv_obj_delete(old);lv_obj_clean(lv_layer_top());ui_theme_page(next);}
static lv_obj_t *find(lv_obj_t *o,const char *text){if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),text))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=find(lv_obj_get_child(o,i),text);if(r)return r;}return NULL;}
static unsigned count(lv_obj_t *o){unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=count(lv_obj_get_child(o,i));return n;}
static lv_point_t settings_pointer;
static lv_indev_state_t settings_pointer_state;
static void settings_pointer_read(lv_indev_t *i,lv_indev_data_t *data){(void)i;data->point=settings_pointer;data->state=settings_pointer_state;}
static void settings_input(int x,int y,lv_indev_state_t state){settings_pointer=(lv_point_t){x,y};settings_pointer_state=state;lv_tick_inc(40);lv_timer_handler();}
static void settings_tap(lv_obj_t *obj){lv_obj_update_layout(lv_screen_active());lv_area_t a;lv_obj_get_coords(obj,&a);int x=(a.x1+a.x2)/2,y=(a.y1+a.y2)/2;settings_input(x,y,LV_INDEV_STATE_PRESSED);settings_input(x,y,LV_INDEV_STATE_RELEASED);}
static void verify_settings_input(settings_shell_t *s,const char *dir){
 unsigned edited=0;
 for(unsigned category=0;category<SET_COUNT;category++){
  settings_shell_select(s,category);
  assert(lv_keyboard_get_textarea(s->keyboard)==NULL);
  for(unsigned field=0;field<SETTINGS_FIELDS;field++){
   lv_obj_t *o=s->fields[field];if(!o||!lv_obj_check_type(o,&lv_textarea_class))continue;
   lv_obj_scroll_to_view(o,LV_ANIM_OFF);settings_tap(o);
   assert(!lv_obj_has_flag(s->keyboard,LV_OBJ_FLAG_HIDDEN));
   assert(lv_keyboard_get_textarea(s->keyboard)==o);
   lv_obj_update_layout(lv_screen_active());lv_area_t area,pane,kb,save;
   lv_obj_get_coords(o,&area);lv_obj_get_coords(s->pane,&pane);lv_obj_get_coords(s->keyboard,&kb);lv_obj_get_coords(s->save,&save);
   assert(area.y1>=pane.y1&&area.y2<=pane.y2&&save.y2<kb.y1);
   assert(lv_obj_is_visible(s->keyboard)&&kb.x1>=0&&kb.y1>=0&&kb.x2<1024&&kb.y2<600);
   size_t before=strlen(lv_textarea_get_text(o));lv_textarea_set_cursor_pos(o,LV_TEXTAREA_CURSOR_LAST);
   lv_keyboard_set_mode(s->keyboard,LV_KEYBOARD_MODE_TEXT_LOWER);
   // Tap the rendered Q key through the pointer input path, not a direct
   // textarea mutation or synthetic keyboard value event.
   settings_input(kb.x1+95,kb.y1+32,LV_INDEV_STATE_PRESSED);
   settings_input(kb.x1+95,kb.y1+32,LV_INDEV_STATE_RELEASED);
   assert(!strcmp(lv_buttonmatrix_get_button_text(s->keyboard,lv_buttonmatrix_get_selected_button(s->keyboard)),"q"));
   assert(strlen(lv_textarea_get_text(o))==before+1&&s->drafts[category].dirty);
   assert(!strcmp(s->drafts[category].values[field],lv_textarea_get_text(o)));
   if(category==SET_CONTACT&&field==4)screenshot(dir,"settings-password-keyboard");
   lv_obj_send_event(s->keyboard,LV_EVENT_READY,NULL);
   assert(lv_keyboard_get_textarea(s->keyboard)==NULL&&lv_obj_has_flag(s->keyboard,LV_OBJ_FLAG_HIDDEN));
   // Reopen the same focused field with a deliberate long tap, then cancel.
   lv_obj_scroll_to_view(o,LV_ANIM_OFF);lv_obj_update_layout(lv_screen_active());lv_obj_get_coords(o,&area);
   int x=(area.x1+area.x2)/2,y=(area.y1+area.y2)/2;
   settings_input(x,y,LV_INDEV_STATE_PRESSED);lv_tick_inc(800);lv_timer_handler();settings_input(x,y,LV_INDEV_STATE_RELEASED);
   assert(lv_keyboard_get_textarea(s->keyboard)==o&&!lv_obj_has_flag(s->keyboard,LV_OBJ_FLAG_HIDDEN));
   lv_obj_send_event(s->keyboard,LV_EVENT_CANCEL,NULL);edited++;
  }
 }
 assert(edited==23);
 settings_shell_select(s,SET_POTA);lv_textarea_set_text(s->fields[1],"TEST-ONLY-PASSWORD");lv_textarea_set_text(s->fields[2],"123456");settings_shell_select(s,SET_STATION);assert(!s->drafts[SET_POTA].values[1][0]&&!s->drafts[SET_POTA].values[2][0]);
 // Category changes and successful-save rebuilds must not leave a dead target.
 settings_shell_select(s,SET_STATION);settings_tap(s->fields[0]);
 settings_shell_select(s,SET_CONTACT);assert(lv_keyboard_get_textarea(s->keyboard)==NULL);
 lv_obj_scroll_to_view(s->fields[4],LV_ANIM_OFF);settings_tap(s->fields[4]);
 uint32_t revision=s->drafts[SET_CONTACT].revision;
 settings_shell_complete(s,SET_CONTACT,revision,"Saved",false);
 assert(lv_keyboard_get_textarea(s->keyboard)==NULL);settings_tap(s->fields[0]);
 assert(lv_keyboard_get_textarea(s->keyboard)==s->fields[0]);
 lv_obj_send_event(s->keyboard,LV_EVENT_READY,NULL);
 printf("Settings pointer/keyboard PASS: %u text fields, short/long/repeated taps, key dispatch, masked edits, draft binding, viewport, category and save rebuilds.\n",edited);
}
int main(int argc,char **argv){assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t pixels[1024*600];lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_FULL);lv_display_set_flush_cb(d,flush);lv_display_set_color_format(d,LV_COLOR_FORMAT_XRGB8888);
 ui_theme_install(d);lv_indev_t *input=lv_indev_create();lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(input,settings_pointer_read);
 settings_shell_t *settings=calloc(1,sizeof(*settings));assert(settings);unified_settings=settings;app_state.favorite_vessel_mmsi[0]=123456789;settings_shell_create(settings,settings_categories,SET_STATION,close_settings,action);assert(!strcmp(lv_textarea_get_text(settings->fields[0]),"K1TEST"));settings_tap(settings->fields[0]);assert(!lv_obj_has_flag(settings->keyboard,LV_OBJ_FLAG_HIDDEN));lv_obj_send_event(settings->keyboard,LV_EVENT_READY,NULL);screenshot(argv[1],"settings-station-initial");lv_textarea_set_text(settings->fields[0],"W8NEW/P");unsigned rev=settings->drafts[SET_STATION].revision;settings_shell_select(settings,SET_CONTACT);assert(lv_textarea_get_password_mode(settings->fields[4]));assert(!*lv_textarea_get_text(settings->fields[4]));assert(!find(lv_screen_active(),"HOST-SECRET-MUST-NOT-APPEAR"));settings_shell_complete(settings,SET_STATION,rev,"Saved prior station",false);assert(settings->selected==SET_CONTACT&&!strcmp(lv_textarea_get_text(settings->fields[0]),"224.0.0.73"));
 settings_shell_select(settings,SET_STATION);lv_textarea_set_text(settings->fields[0],"N0NEW");rev=settings->drafts[SET_STATION].revision;lv_textarea_set_text(settings->fields[0],"N0NEW/P");settings_shell_complete(settings,SET_STATION,rev,"saved",false);assert(!strcmp(lv_textarea_get_text(settings->fields[0]),"N0NEW/P")&&settings->drafts[SET_STATION].dirty);settings_shell_select(settings,SET_WIFI);settings_shell_select(settings,SET_STATION);assert(!strcmp(lv_textarea_get_text(settings->fields[0]),"N0NEW/P"));lv_obj_send_event(settings->fields[0],LV_EVENT_CLICKED,NULL);assert(!lv_obj_has_flag(settings->keyboard,LV_OBJ_FLAG_HIDDEN)&&lv_obj_get_style_height(settings->pane,0)==246);screenshot(argv[1],"settings-keyboard");lv_obj_send_event(settings->keyboard,LV_EVENT_READY,NULL);assert(lv_obj_has_flag(settings->keyboard,LV_OBJ_FLAG_HIDDEN));
 settings_shell_select(settings,SET_ALERTS);lv_obj_t *vessel_check=NULL;for(unsigned i=0;i<lv_obj_get_child_count(settings->pane);i++){lv_obj_t *o=lv_obj_get_child(settings->pane,i);if(lv_obj_check_type(o,&lv_checkbox_class)){vessel_check=o;break;}}assert(vessel_check);lv_obj_add_state(vessel_check,LV_STATE_CHECKED);lv_obj_send_event(vessel_check,LV_EVENT_VALUE_CHANGED,NULL);assert(strtoul(settings->drafts[SET_ALERTS].values[4],NULL,10)&1);assert(!app_state.favorite_alert_mask);settings_shell_select(settings,SET_STATION);settings_shell_select(settings,SET_ALERTS);assert(strtoul(settings->drafts[SET_ALERTS].values[4],NULL,10)&1);
 const char *names[]={"wifi","location","alerts","station","ais","contact","logbook","aprs","history","storage","device","spotting","pota-account"};for(unsigned cycle=0;cycle<3;cycle++)for(unsigned i=0;i<SET_COUNT;i++){settings_shell_select(settings,i);assert(settings->selected==i&&settings->pane&&lv_obj_get_child_count(settings->rail)==SET_COUNT);if(!cycle){char path[64];snprintf(path,sizeof(path),"settings-%s",names[i]);screenshot(argv[1],path);if(i==SET_CONTACT||i==SET_APRS||i==SET_POTA){lv_obj_scroll_to_y(settings->pane,450,LV_ANIM_OFF);snprintf(path,sizeof(path),"settings-%s-scrolled",names[i]);screenshot(argv[1],path);}}lv_obj_send_event(settings->save,LV_EVENT_SHORT_CLICKED,NULL);}assert(saves==3*SET_COUNT);verify_settings_input(settings,argv[1]);settings_shell_select(settings,SET_LOCATION);settings_tap(settings->fields[0]);assert(!lv_obj_has_flag(settings->keyboard,LV_OBJ_FLAG_HIDDEN));unsigned location_revision_before_menu=settings->drafts[SET_LOCATION].revision;selected=999;settings_tap(settings->menu);assert(selected==0&&lv_obj_has_flag(settings->keyboard,LV_OBJ_FLAG_HIDDEN)&&settings->drafts[SET_LOCATION].revision==location_revision_before_menu);screenshot(argv[1],"settings-menu-button");assert(station_values_valid("K1TEST","EN82FS")&&!station_values_valid("X","ZZ99")&&!station_values_valid("K1TEST","ZZ99"));assert(number("128",4,512,&(unsigned){0})&&!number("128junk",4,512,&(unsigned){0}));fresh();free(settings);
 lv_event_cb_t home_actions[5]={noaction,noaction,noaction,noaction,noaction};mission_overview_create(home_actions,"K1TEST","EN82FS",noaction,noaction);ham_overview_clock("14:35:18","Nov 9 2026","19:35:18","Nov 9 2026");ui_navigation_create(NAV_HOME,nav);screenshot(argv[1],"navigation-main");assert(find(lv_layer_top(),"Mission Control")&&!find(lv_layer_top(),"MISSION / CONTROL"));lv_obj_t *b=named_navigation(lv_layer_top(),"Band Activity");lv_obj_send_event(b,LV_EVENT_SHORT_CLICKED,NULL);assert(selected==NAV_BANDS+1&&lv_obj_get_child_count(lv_layer_top())==0);for(unsigned i=0;i<20;i++){ui_navigation_create(NAV_RF,nav);lv_obj_t *gear=named_navigation(lv_layer_top(),"Settings");lv_obj_send_event(gear,LV_EVENT_SHORT_CLICKED,NULL);assert(selected==NAV_SETTINGS+1&&lv_obj_get_child_count(lv_layer_top())==0);}ham_overview_reset();fresh();
 lv_event_cb_t actions[8]={noaction,noaction,noaction,noaction,noaction,noaction,noaction,noaction};ham_overview_create(actions,"K1TEST","EN82FS",noaction,noaction);ham_overview_clock("14:35:18","Nov 9 2026","19:35:18","Nov 9 2026");const char *rows[8][4]={{"162","8","2.0","GOOD"},{"161","75","12","444"},{"142","32","US-0001","24 MI"},{"24000","860","86","W8ABC"},{"128","224","9912 MI","8"},{"247","128","6","K8ABC"},{"DL1ABC","EXAMPLE OPERATOR","JO62","READY"},{"26","8","K1TEST-9","APRS-IS"}};for(unsigned i=0;i<8;i++){ham_overview_status(i,i==5?"FIXTURE":i==3?"LOCAL":"LIVE");for(unsigned j=0;j<4;j++)ham_overview_row(i,j,"",rows[i][j],UI_MINT);}ham_overview_alerts(3,true);screenshot(argv[1],"rf-operations");unsigned objects=count(lv_screen_active());for(unsigned n=0;n<50;n++)for(unsigned i=0;i<8;i++)for(unsigned j=0;j<4;j++)ham_overview_row(i,j,"",rows[i][j],UI_MINT);assert(objects==count(lv_screen_active()));ham_overview_reset();fresh();
 fleet_watch_t fleet;aircraft_favorite_t favorites[8]={0};for(unsigned i=0;i<8;i++){snprintf(favorites[i].hex,9,"ABC%03u",i);snprintf(favorites[i].registration,16,"N%uTEST",i);snprintf(favorites[i].friendly_name,28,"CLUB %u",i);snprintf(favorites[i].type,12,"C172");}snprintf(favorites[0].friendly_name,28,"CLUB172");snprintf(favorites[0].registration,16,"N172SP");fleet_watch_create(&fleet,favorites,8,noaction,noaction,action);aircraft_target_t target={.hex="ABC000",.registration="N172SP",.type="C172"};fleet_watch_select(&fleet,0,&target,"CLUB172");aircraft_history_result_t history={.total=123,.count=6,.last={.flags=AH_POSITION|AH_ALTITUDE|AH_SPEED|AH_AGE,.latitude=42.79,.longitude=-83.63,.altitude=2800,.speed=112,.received_utc=1794220918,.observed_utc=1794220916,.position_age=2}};for(unsigned i=0;i<6;i++){history.rows[i]=history.last;history.rows[i].observed_utc-=i*60;}aircraft_history_status_t state={.enabled=true};fleet_watch_history(&fleet,&history,&state);assert(!strcmp(lv_label_get_text(fleet.row_locations[0]),"Michigan, US"));screenshot(argv[1],"fleet-watch-history");lv_obj_send_event(lv_obj_get_parent(fleet.history_mode),LV_EVENT_SHORT_CLICKED,NULL);assert(selected==FLEET_HISTORY_MODE);fleet_watch_history_mode(&fleet,true);history.year_archive=true;fleet_watch_history(&fleet,&history,&state);screenshot(argv[1],"fleet-watch-year");assert(strstr(lv_label_get_text(fleet.history_title),"365 UTC DAYS"));lv_obj_send_event(fleet.favorites[7],LV_EVENT_SHORT_CLICKED,NULL);assert(selected==FLEET_SELECT_BASE+7);history.last.flags=0;history.count=history.total=0;history.error=AH_IO;fleet_watch_select(&fleet,7,&target,"ARCHIVE UNAVAILABLE");fleet_watch_history(&fleet,&history,&state);screenshot(argv[1],"fleet-watch-no-sd");fresh();lv_deinit();puts("Coordinated UI PASS: actual Settings category builders/13 panes, masked credentials, drafts, late-revision guard, scroll/keyboard/save hooks; drawer callbacks; eight RF tiles/field reuse; eight Fleet favorites and history/no-SD UI. Persistence/network are explicit host fixtures.");}
