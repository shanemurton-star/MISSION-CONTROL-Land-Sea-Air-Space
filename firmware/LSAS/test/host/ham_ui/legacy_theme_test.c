#include "lvgl.h"
#include "ui_theme.h"
#include "ham_page_style.h"
#include "ham_overview.h"
#include "aprs_service.h"
#include "pota_service.h"
#include "voacap_settings.h"
#include "hf_cell_probe.h"
#include "hf_grid_layout.h"
#include "hf_mode_policy.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MC_HF_STATION_PROBE 1
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_8BIT 0
#define heap_caps_calloc(n,s,c) calloc(n,s)
#define ESP_LOGW(...) ((void)0)
#define UI_PAGE_HF_FORECAST 1
#define UI_PAGE_APRS 2
#define APRS_UI_MARKERS 40U
#define APRS_UI_ROWS APRS_FAVORITES_MAX
static struct { double latitude,longitude;char postal_code[8],location_name[64];bool use_fahrenheit,maritime_alerts_enabled,maritime_horn_enabled;} app_state={42.79,-83.63,"48442","Holly, MI",true,true,false};
static unsigned actions;
static void action(lv_event_t *e){(void)e;actions++;}
#define create_mission_dashboard action
#define create_radio_spots_dashboard action
#define show_ham_menu action
#define show_hf_cell_probe action
#define show_hf_cell_inputs action
#define show_aprs_settings action
#define show_location_info action
#define show_firmware_info action
#define show_storage_settings action
#define show_maritime_alert_settings action
#define show_ais_provider_settings action
#define show_contact_lookup_settings action
#define change_wifi action
#define ham_callsign_focus action
#define save_ham_station action
#define ham_keyboard_done action
#define save_voacap_settings action
#define voacap_field_focus action
#define voacap_keyboard_done action
#define save_hf_model_settings action
#define verify_hf_data_clicked action
#define test_hf_antenna_clicked action
#define show_hf_antenna_preview action
#define show_hf_azimuth_preview action
#define show_hf_antenna_coverage action
#define show_hf_antenna_inputs action
#define show_hf_pilot_check action
#define check_hf_snapshot_clicked action
#define hf_forecast_action action
#define aprs_filter_changed action
#define show_aprs_station_detail action
#define aprs_map_zoom_changed action
static lv_obj_t *ham_callsign_field,*ham_grid_field,*ham_callsign_status,*ham_callsign_keyboard;
static lv_obj_t *voacap_settings_scroll,*voacap_settings_status,*voacap_fields[5],*voacap_choices[4],*voacap_keyboard;
static lv_obj_t *hf_ssn_field,*hf_noise_choice,*hf_model_status_label,*hf_data_button_label,*hf_data_status_label;
static lv_obj_t *hf_day_chart,*hf_day_detail,*hf_day_status,*hf_day_action,*hf_day_action_label;
static lv_chart_series_t *hf_day_series;static lv_chart_cursor_t *hf_day_cursor;
static bool hf_day_main;static unsigned hf_day_hour,hf_day_cursor_hour;static uint64_t hf_day_generation;
static lv_obj_t *voacap_plot;static int voacap_rendered_hour;
static char hf_probe_action_message[160];
static const char *const voacap_mode_names[]={"SSB","CW","FT8","FT4","RTTY","WSPR"};
static aprs_result_t *aprs_ui_result;static bool aprs_started,aprs_map_request_failed;
static uint8_t aprs_fitted_zoom,aprs_requested_zoom;static uint32_t aprs_map_rendered_generation;
static int aprs_filter_selection;
static lv_obj_t *aprs_source_label,*aprs_filter_buttons[6],*aprs_map_layer,*aprs_map_loading_label,*aprs_map_scale_label,*aprs_map_coverage_label,*aprs_map_zoom_buttons[3],*aprs_traffic_scroll;
static lv_obj_t *aprs_map_markers[APRS_UI_MARKERS],*aprs_map_marker_dots[APRS_UI_MARKERS],*aprs_map_marker_labels[APRS_UI_MARKERS];
static lv_obj_t *aprs_summary_values[6],*aprs_station_rows[APRS_UI_ROWS],*aprs_station_row_labels[APRS_UI_ROWS];
static bool radio_spots_service_get_station_callsign(char *s,size_t n){snprintf(s,n,"K1TEST");return true;}
static bool radio_spots_service_get_station_grid(char *s,size_t n){snprintf(s,n,"EN82FS");return true;}
static bool maritime_service_has_api_key(void){return false;}
static void stability_diagnostics_set_ui_page(int p){(void)p;}
static void prepare_screen(void){lv_obj_clean(lv_screen_active());lv_obj_clean(lv_layer_top());ui_theme_page(lv_screen_active());lv_obj_set_style_pad_all(lv_screen_active(),28,0);lv_obj_clear_flag(lv_screen_active(),LV_OBJ_FLAG_SCROLLABLE);}
esp_err_t voacap_settings_load(voacap_settings_t *s){voacap_settings_defaults(s);snprintf(s->destination,sizeof(s->destination),"Europe / HOST FIXTURE");snprintf(s->grid,sizeof(s->grid),"JO62");return ESP_OK;}
esp_err_t hf_model_settings_load(hf_model_settings_t *s){memset(s,0,sizeof(*s));return ESP_OK;}
esp_err_t hf_antenna_settings_load(hf_antenna_settings_t *s){memset(s,0,sizeof(*s));return ESP_OK;}
static void refresh_radio_spots_dashboard(lv_timer_t *t){(void)t;}
static void refresh_hf_data_status(void){lv_label_set_text(hf_data_status_label,"HOST FIXTURE / NO SD ACCESS");}
static hf_probe_result_t probe;
void hf_cell_probe_copy(hf_probe_result_t *s){*s=probe;}
hf_cell_status_t hf_cell_validate(const hf_request_t *r){(void)r;return HF_CELL_READY;}
const char *hf_cell_status_text(hf_cell_status_t s){(void)s;return "HOST FIXTURE / WORKER NOT RUN";}
bool hf_cell_inputs_equal(const hf_request_t *a,const hf_request_t *b){return a->hour==b->hour;}
static bool load_hf_cell_inputs(unsigned h,hf_request_t *s){*s=probe.request;s->hour=h;return true;}
static bool label_update_if_changed(lv_obj_t *o,const char *s){if(!strcmp(lv_label_get_text(o),s))return false;lv_label_set_text(o,s);return true;}
static uint8_t aprs_home_zoom(void){return 7;}
esp_err_t aprs_service_start(const char *s,double a,double b){(void)s;(void)a;(void)b;return ESP_OK;}
bool aprs_service_copy_latest(aprs_result_t *r){memset(r,0,sizeof(*r));return true;}
esp_err_t pota_service_request_map_zoom(double a,double b,uint8_t z){(void)a;(void)b;(void)z;return ESP_OK;}
bool pota_service_copy_map(pota_map_result_t *r){memset(r,0,sizeof(*r));return false;}
static void update_aprs_map_view(const pota_map_result_t *r){(void)r;}
static void update_aprs_map_scale(void){lv_label_set_text(aprs_map_scale_label,"ZOOM 7 / HOST FIXTURE");}
static void update_aprs_dashboard_objects(void){lv_label_set_text(aprs_source_label,"APRS-IS / HOST FIXTURE / NO NETWORK OR MAP TILES");}
#include "legacy_theme_controller.inc"
static uint32_t framebuffer[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*(a->x2-a->x1+1)*4,(a->x2-a->x1+1)*4);lv_display_flush_ready(d);}
static unsigned count(lv_obj_t *o){unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=count(lv_obj_get_child(o,i));return n;}
static void audit(lv_obj_t *o){if(ui_theme_is_panel(o))assert(lv_obj_get_style_border_width(o,0)==UI_PANEL_BORDER_PX);if(lv_obj_has_flag(o,LV_OBJ_FLAG_USER_2))assert(lv_obj_get_style_border_width(o,0)==0);for(unsigned i=0;i<lv_obj_get_child_count(o);i++)audit(lv_obj_get_child(o,i));}
static void shot(const char *dir,const char *name){audit(lv_screen_active());lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());uint8_t *rgba=malloc(sizeof(framebuffer));assert(rgba);for(unsigned i=0;i<1024*600;i++){uint8_t *s=(uint8_t *)(framebuffer+i),*d=rgba+i*4;d[0]=s[2];d[1]=s[1];d[2]=s[0];d[3]=255;}unsigned char *png;size_t len;assert(!lodepng_encode32(&png,&len,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f);assert(fwrite(png,1,len,f)==len);fclose(f);free(png);free(rgba);}
int main(int argc,char **argv){assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t buffer[1024*32];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);lv_display_set_color_format(d,LV_COLOR_FORMAT_XRGB8888);ui_theme_page(lv_screen_active());
 for(unsigned cycle=0;cycle<5;cycle++){
 create_settings_screen(NULL);if(!cycle)shot(argv[1],"settings-center");audit(lv_screen_active());
 show_ham_station_settings(NULL);assert(!strcmp(lv_textarea_get_text(ham_callsign_field),"K1TEST"));if(!cycle)shot(argv[1],"station-settings");lv_obj_remove_flag(ham_callsign_keyboard,LV_OBJ_FLAG_HIDDEN);if(!cycle)shot(argv[1],"station-keyboard");
 show_voacap_settings(NULL);if(!cycle)shot(argv[1],"hf-settings");unsigned objects=count(lv_screen_active());lv_obj_scroll_to_y(voacap_settings_scroll,1000,LV_ANIM_OFF);if(!cycle)shot(argv[1],"hf-settings-scrolled");assert(count(lv_screen_active())==objects&&lv_obj_get_scroll_y(voacap_settings_scroll)>0);lv_obj_scroll_to_y(voacap_settings_scroll,300,LV_ANIM_OFF);lv_obj_update_layout(lv_screen_active());lv_dropdown_open(voacap_choices[2]);lv_obj_update_layout(lv_screen_active());assert(lv_color_eq(lv_obj_get_style_text_color(lv_dropdown_get_list(voacap_choices[2]),0),lv_color_hex(UI_TEXT)));if(!cycle)shot(argv[1],"hf-dropdown");lv_dropdown_close(voacap_choices[2]);
 create_hf_forecast_dashboard(NULL);if(!cycle)shot(argv[1],"hf-input-matrix");
 memset(&probe,0,sizeof(probe));build_hf_day(true);if(!cycle)shot(argv[1],"hf-day-empty");
 probe=(hf_probe_result_t){.phase=HF_PROBE_PASSED,.batch=true,.sample_count=24,.generation=1};voacap_settings_load(&probe.request.settings);probe.request.year=2026;probe.request.month=11;for(unsigned i=0;i<24;i++)probe.samples[i]=(hf_probe_sample_t){.hour=i,.bcr_percent=50+40*sin(i*6.28/24),.bmuf_mhz=18,.snr_db=12,.power_dbw=-120,.distance_km=6500};build_hf_day(true);if(!cycle)shot(argv[1],"hf-day-fixture");objects=count(lv_screen_active());for(unsigned i=0;i<100;i++)refresh_hf_day();assert(count(lv_screen_active())==objects);
 create_aprs_dashboard(NULL);if(!cycle)shot(argv[1],"aprs-loading");audit(lv_screen_active());assert(lv_obj_get_style_border_width(lv_obj_get_child(lv_obj_get_parent(aprs_map_layer),2),0)==2);assert(lv_obj_has_state(aprs_filter_buttons[0],LV_STATE_CHECKED));
 }
 free(aprs_ui_result);lv_deinit();puts("Legacy theme PASS: actual settings/station keyboard/dropdown/HF scroll/24-hour chart/APRS constructors, preserved markers, bounded refresh/navigation; service and worker fixtures only");return 0;}
