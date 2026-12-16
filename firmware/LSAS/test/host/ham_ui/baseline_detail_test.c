#define main existing_fixture_main
#include "aircraft_test.c"
#undef main
#include "ham_observatory.h"
#include "ham_page_style.h"
static bool aircraft_selected_valid;
static aircraft_target_t aircraft_selected_target;
static size_t aircraft_selected_index;
static unsigned aircraft_track_zoom_nm;
static aircraft_track_point_t baseline_points[19];
size_t aircraft_service_copy_track(const char*h,aircraft_track_point_t*p,size_t n){(void)h;if(n>19)n=19;memcpy(p,baseline_points,n*sizeof(*p));return n;}
static void create_aircraft_dashboard(lv_event_t*e){(void)e;}
static void prepare_screen(void){lv_obj_t*s=lv_obj_create(NULL);ui_theme_page(s);lv_obj_set_style_bg_opa(s,LV_OPA_COVER,0);lv_obj_set_style_pad_all(s,28,0);lv_obj_clear_flag(s,LV_OBJ_FLAG_SCROLLABLE);lv_screen_load_anim(s,LV_SCREEN_LOAD_ANIM_NONE,0,0,true);}
#include "detail_baseline.inc"
int main(int argc,char**argv){assert(argc==2);lv_init();lv_display_t*d=lv_display_create(1024,600);lv_display_set_color_format(d,LV_COLOR_FORMAT_ARGB8888);static uint32_t buffer[1024*80];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);aircraft_selected_valid=true;aircraft_selected_target=(aircraft_target_t){.hex="ABC123",.callsign="DAL1427",.registration="N123AB",.type="A320",.category="A3",.latitude=42.808,.longitude=-83.438,.altitude_feet=7200,.ground_speed_knots=248,.track_degrees=70,.vertical_rate_fpm=640,.position_valid=true,.altitude_valid=true,.speed_valid=true,.course_valid=true,.vertical_rate_valid=true};app_state.latitude=42.72;app_state.longitude=-83.45;for(unsigned i=0;i<19;i++)baseline_points[i]=(aircraft_track_point_t){.latitude=42.70+i*.006,.longitude=-83.60+i*.009,.altitude_feet=1000+i*350,.speed_knots=220+i,.timestamp_utc=1796831000+i*60+(i>=10?300:0)};create_aircraft_track_page(NULL);shot(argv[1],"aircraft-track-before",lv_screen_active());lv_obj_clean(lv_screen_active());solar_observatory_t solar;solar_observatory_create(&solar,"KF8EFV / RF ENVIRONMENT",action,action,show_solar_explanation);lv_obj_send_event(solar.metric_tiles[1],LV_EVENT_SHORT_CLICKED,NULL);lv_obj_update_layout(lv_screen_active());lv_refr_now(NULL);shot(argv[1],"solar-detail-before",lv_screen_active());lv_obj_clean(lv_layer_top());lv_obj_clean(lv_screen_active());puts("Actual LVGL baseline captures from retained production renderer functions; shared current typography/theme. Host fixtures; no panel access.");return 0;}
