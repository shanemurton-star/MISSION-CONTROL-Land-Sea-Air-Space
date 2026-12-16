#include "ham_observatory.h"
#include "ham_page_style.h"
#include "instrument_style.h"
#include "solar_service.h"
#include "solar_detail.h"
#include "pota_service.h"
#include "map_tile_owner.h"
#include "aprs_map_palette.h"
#include "src/libs/lodepng/lodepng.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/cache/instance/lv_image_header_cache.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
static solar_observatory_t solar_view;
static parks_observatory_t parks_view;
static lv_obj_t *solar_source_label,*solar_propagation_label,*solar_metrics_label,*solar_local_clock_label,*solar_utc_clock_label,*solar_date_label;
static lv_obj_t *solar_metric_value_labels[6],*solar_scale_value_labels[3],*solar_scale_detail_labels[3],*solar_band_day_labels[10],*solar_band_night_labels[10];
static bool solar_started;
static int64_t solar_rendered_at;
static solar_result_t solar_provider;
static unsigned solar_starts;
static void show_ham_menu(lv_event_t*e){(void)e;}
static void create_settings_screen(lv_event_t*e){(void)e;}
esp_err_t solar_service_start(void){solar_starts++;return ESP_OK;}
bool solar_service_copy_latest(solar_result_t *out){*out=solar_provider;return true;}
static bool heavy_allowed=true;
static lv_obj_t *navigation_drawer;
static bool ui_heavy_refresh_allowed(void){return heavy_allowed;}
static time_t fake_now;
static time_t fixture_time(time_t *out){if(out)*out=fake_now;return fake_now;}

static struct {double latitude,longitude;} app_state={42.79,-83.63};
static pota_result_t pota_ui_data,*pota_ui_result=&pota_ui_data,pota_provider;
static pota_map_result_t pota_rendered_map,provider_map;
static pota_map_lease_t *pota_tile_lease,*publisher;
static lv_obj_t *pota_plot,*pota_map_layer,*pota_map_loading_label,*pota_attribution,*pota_park_list,*pota_empty_label,*pota_source_label;
static lv_obj_t *pota_map_tiles[POTA_MAP_MAX_TILES],*pota_range_rings[3],*pota_range_labels[3],*pota_stat_values[3],*pota_park_rows[5],*pota_park_row_labels[5];
static lv_obj_t *pota_markers[POTA_MAX_SPOTS],*pota_marker_dots[POTA_MAX_SPOTS],*pota_marker_labels[6];
static lv_image_dsc_t pota_map_descriptors[POTA_MAP_MAX_TILES];
static pota_spot_t pota_selected_spot;
static bool pota_detail_open,pota_map_ready,pota_started,stale_acquire;
static bool pota_map_styled;
static uint32_t pota_map_rendered_generation,pota_rendered_revision,pota_map_request_tick;
static unsigned map_installs,map_requests;
static uint8_t pota_requested_zoom=POTA_MAP_ZOOM;
esp_err_t pota_service_request_map_zoom(double lat,double lon,uint8_t zoom){(void)lat;(void)lon;(void)zoom;map_requests++;return ESP_OK;}
static void stability_diagnostics_mark_map_install(void){map_installs++;}
esp_err_t pota_service_start(double lat,double lon){(void)lat;(void)lon;return ESP_OK;}
bool pota_service_peek(pota_status_t *s,int64_t *at,uint32_t *rev){*s=pota_provider.status;*at=pota_provider.snapshot.fetched_at_utc;*rev=pota_provider.snapshot_revision;return true;}
bool pota_service_copy_latest(pota_result_t *out){*out=pota_provider;return true;}
bool pota_service_copy_map(pota_map_result_t *out){*out=provider_map;return true;}
esp_err_t pota_service_request_map(double lat,double lon){(void)lat;(void)lon;map_requests++;return ESP_OK;}
void aprs_map_style_maintenance(void){}
void aprs_map_style_feedback(char*s,size_t n){snprintf(s,n,"Preparing map");}
static void prepare_styled_fixture(void);
static pota_map_result_t styled_fixture;static pota_map_lease_t *styled_owner;
bool aprs_map_style_acquire(uint32_t gen,pota_map_result_t *out,pota_map_lease_t **lease){if(!styled_owner||styled_fixture.generation!=gen)prepare_styled_fixture();*out=styled_fixture;if(stale_acquire)out->center_latitude+=1;*lease=styled_owner;map_tile_owner_retain(*lease);return true;}
static void prepare_styled_fixture(void) {
 map_tile_owner_release(styled_owner);styled_owner=NULL;styled_fixture=provider_map;styled_fixture.rgb565=true;styled_owner=map_tile_owner_create();assert(styled_owner);
 for(unsigned i=0;i<provider_map.tile_count;i++){unsigned char *decoded;unsigned w,h;assert(!lodepng_decode32(&decoded,&w,&h,provider_map.tiles[i].data,provider_map.tiles[i].size));lv_draw_buf_t *buf=(lv_draw_buf_t*)decoded;assert(w==256&&h==256);uint16_t *data=malloc(131072);assert(data);for(unsigned y=0;y<256;y++)for(unsigned x=0;x<256;x++){uint8_t *v=buf->data+y*buf->header.stride+x*4;data[y*256+x]=aprs_map_color(v[0],v[1],v[2]);}lv_draw_buf_destroy(buf);assert(map_tile_owner_adopt(styled_owner,i,data));styled_fixture.tiles[i].data=(uint8_t*)data;styled_fixture.tiles[i].size=131072;}
}
bool pota_service_acquire_map(pota_map_result_t *out,pota_map_lease_t **lease)
{if(!publisher)return false;*out=provider_map;if(stale_acquire)out->center_latitude+=1;*lease=publisher;map_tile_owner_retain(publisher);return true;}
void pota_service_release_map(pota_map_lease_t *lease){map_tile_owner_release(lease);}
#define time fixture_time
#include "observatory_controllers.inc"
#undef time

static unsigned actions,metric_hits[5],region_hits[7];
static void action(lv_event_t *e){(void)e;actions++;}
static void metric(lv_event_t *e){unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);assert(i<5);metric_hits[i]++;}
static void region(lv_event_t *e){unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);assert(i<7);region_hits[i]++;}
static uint32_t framebuffer[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{
#ifdef MC_HOST_DIRECT
    (void)a;if(lv_display_flush_is_last(d))memcpy(framebuffer,p,sizeof(framebuffer));
#else
    unsigned w=(unsigned)(a->x2-a->x1+1);for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*w*4,w*4);
#endif
    lv_display_flush_ready(d);
}
static unsigned objects(lv_obj_t *o){unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=objects(lv_obj_get_child(o,i));return n;}
static void bounds(lv_obj_t *o,lv_obj_t *skip)
{
    if(lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return;lv_area_t a;lv_obj_get_coords(o,&a);
    if(a.x1<0||a.y1<0||a.x2>=1024||a.y2>=600)fprintf(stderr,"Bounds %d,%d..%d,%d %s\n",a.x1,a.y1,a.x2,a.y2,lv_obj_check_type(o,&lv_label_class)?lv_label_get_text(o):"object");
    assert(a.x1>=0&&a.y1>=0&&a.x2<1024&&a.y2<600);if(o==skip || (o!=lv_screen_active()&&lv_obj_has_flag(o,LV_OBJ_FLAG_SCROLLABLE)))return;
    for(unsigned i=0;i<lv_obj_get_child_count(o);i++)bounds(lv_obj_get_child(o,i),skip);
}
static void check(lv_obj_t *skip)
{lv_obj_update_layout(lv_screen_active());bounds(lv_screen_active(),skip);lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());}
static void navigation(unsigned expected)
{
    unsigned before=actions;
    for(unsigned i=0;i<lv_obj_get_child_count(lv_screen_active());i++) {
        lv_obj_t *o=lv_obj_get_child(lv_screen_active(),i);
        if(lv_obj_check_type(o,&lv_button_class)){assert(lv_obj_get_height(o)>=44);lv_obj_send_event(o,LV_EVENT_SHORT_CLICKED,NULL);}
    }
    assert(actions-before==expected);
}
static void shot(const char *dir,const char *name,lv_obj_t *skip)
{
    check(skip);uint8_t *rgba=malloc(1024*600*4);assert(rgba);
    for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++){const uint8_t *s=(const uint8_t *)&framebuffer[y*1024+x];uint8_t *d=rgba+(y*1024+x)*4;d[0]=s[2];d[1]=s[1];d[2]=s[0];d[3]=255;}
    unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f);assert(fwrite(png,1,n,f)==n);fclose(f);free(png);free(rgba);
}
static lv_obj_t *find_close(lv_obj_t *o)
{if(lv_obj_check_type(o,&lv_button_class)&&lv_obj_get_x(o)>=960)return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=find_close(lv_obj_get_child(o,i));if(r)return r;}return NULL;}
static lv_obj_t *first_button(lv_obj_t*o){if(lv_obj_check_type(o,&lv_button_class))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t*b=first_button(lv_obj_get_child(o,i));if(b)return b;}return NULL;}
static void close_modal(void)
{lv_obj_update_layout(lv_layer_top());lv_obj_t *b=find_close(lv_layer_top());bool native=b!=NULL;if(!b)b=first_button(lv_layer_top());assert(b&&lv_obj_get_height(b)>=44);lv_obj_send_event(b,native?LV_EVENT_SHORT_CLICKED:LV_EVENT_PRESSED,NULL);lv_timer_handler();assert(lv_obj_get_child_count(lv_layer_top())==0);}
static void solar_bind(void)
{
    solar_source_label=solar_view.source;solar_propagation_label=solar_view.condition;solar_metrics_label=solar_view.refresh;solar_local_clock_label=solar_view.local;solar_utc_clock_label=solar_view.utc;solar_date_label=solar_view.date;
    for(unsigned i=0;i<6;i++)solar_metric_value_labels[i]=solar_view.metrics[i];
    for(unsigned i=0;i<3;i++){solar_scale_value_labels[i]=solar_view.scale_values[i];solar_scale_detail_labels[i]=solar_view.scale_details[i];}
    for(unsigned i=0;i<10;i++){solar_band_day_labels[i]=solar_view.day[i];solar_band_night_labels[i]=solar_view.night[i];}
}
static void solar_tests(const char *dir)
{
    for(unsigned cycle=0;cycle<10;cycle++) {
        solar_started=false;solar_rendered_at=0;solar_starts=0;solar_observatory_create(&solar_view,"K1TEST / RF ENVIRONMENT",action,action,show_solar_explanation);solar_bind();
        solar_provider=(solar_result_t){.status=SOLAR_CURRENT,.snapshot={.schema_version=1,.fetched_at_utc=fake_now-676,.solar_flux=156,.kp_index=2.3,.a_index=8,.solar_wind_speed=410,.magnetic_field=5.2}};
        strcpy(solar_provider.snapshot.xray_class,"C1.2");strcpy(solar_provider.snapshot.flare_peak_class,"C3.1");refresh_solar_dashboard(NULL);
        assert(solar_starts==1&&!strcmp(lv_label_get_text(solar_view.metrics[0]),"156"));assert(!strcmp(lv_label_get_text(solar_view.scale_values[0]),"R0"));
        for(unsigned i=0;i<10;i++){assert(!strcmp(lv_label_get_text(solar_view.day[i]),solar_band_grade(&solar_provider.snapshot,i,false)));assert(!strcmp(lv_label_get_text(solar_view.night[i]),solar_band_grade(&solar_provider.snapshot,i,true)));}
        check(NULL);navigation(2);assert(objects(lv_screen_active())<240);if(!cycle){lv_label_set_text(solar_view.source,"NOAA SWPC / PREVIEW FIXTURE / LIVE");shot(dir,"solar-observatory-preview",NULL);}
        unsigned n=objects(lv_screen_active());
        for(unsigned i=0;i<9;i++){lv_obj_t *tile=i<6?solar_view.metric_tiles[i]:solar_view.scale_tiles[i-6];assert(lv_obj_get_height(tile)>=44);lv_obj_send_event(tile,LV_EVENT_SHORT_CLICKED,NULL);assert(lv_obj_get_child_count(lv_layer_top())==1);if(!cycle&&!i){check(NULL);lv_obj_update_layout(lv_layer_top());bounds(lv_layer_top(),NULL);}close_modal();}
        assert(objects(lv_screen_active())==n);
        solar_provider.status=SOLAR_CACHED;refresh_solar_dashboard(NULL);assert(strstr(lv_label_get_text(solar_view.source),"CACHED"));
        for(unsigned i=0;i<100;i++){fake_now++;refresh_solar_dashboard(NULL);}assert(objects(lv_screen_active())==n&&solar_starts==1);
        solar_provider.status=SOLAR_LOADING;refresh_solar_dashboard(NULL);assert(strstr(lv_label_get_text(solar_view.source),"UPDATING"));solar_provider.status=SOLAR_ERROR;refresh_solar_dashboard(NULL);assert(strstr(lv_label_get_text(solar_view.source),"OFFLINE"));
        solar_provider.status=SOLAR_CURRENT;solar_provider.snapshot.fetched_at_utc++;solar_provider.snapshot.kp_index=9;solar_provider.snapshot.radio_blackout=solar_provider.snapshot.radiation_storm=solar_provider.snapshot.geomagnetic_storm=5;refresh_solar_dashboard(NULL);
        assert(!strcmp(lv_label_get_text(solar_view.condition),"POOR / DISTURBED"));assert(!strcmp(lv_label_get_text(solar_view.scale_details[0]),"EXTREME"));
        for(unsigned i=0;i<3;i++)assert(lv_color_eq(lv_obj_get_style_bg_color(solar_view.rails[i][5],0),lv_color_hex(solar_scale_color(5))));
        if(!cycle){lv_label_set_text(solar_view.source,"NOAA SWPC / PREVIEW FIXTURE / DISTURBED");shot(dir,"solar-disturbed-preview",NULL);}check(NULL);
        solar_provider.snapshot.fetched_at_utc=fake_now-1801;refresh_solar_dashboard(NULL);assert(strstr(lv_label_get_text(solar_view.refresh),"DUE"));
        lv_obj_clean(lv_screen_active());solar_source_label=NULL;
    }
    solar_observatory_create(&solar_view,"MISSION CONTROL / RF ENVIRONMENT",action,action,show_solar_explanation);solar_bind();solar_provider=(solar_result_t){.status=SOLAR_IDLE};solar_rendered_at=0;refresh_solar_dashboard(NULL);assert(strstr(lv_label_get_text(solar_view.source),"WAITING"));
    solar_provider.status=SOLAR_ERROR;refresh_solar_dashboard(NULL);assert(!strcmp(lv_label_get_text(solar_view.metrics[0]),"--"));lv_label_set_text(solar_view.source,"NOAA SWPC / PREVIEW FIXTURE / OFFLINE");shot(dir,"solar-unavailable-preview",NULL);lv_obj_clean(lv_screen_active());solar_source_label=NULL;
}
static void parks_bind(void)
{
    lv_obj_add_event_cb(parks_view.zoom_minus,pota_zoom_changed,LV_EVENT_SHORT_CLICKED,(void*)(intptr_t)-1);lv_obj_add_event_cb(parks_view.zoom_plus,pota_zoom_changed,LV_EVENT_SHORT_CLICKED,(void*)(intptr_t)1);
    pota_source_label=parks_view.source;pota_plot=parks_view.plot;pota_map_layer=parks_view.layer;pota_map_loading_label=parks_view.loading;pota_attribution=parks_view.attribution;pota_park_list=parks_view.list;pota_empty_label=parks_view.empty;
    for(unsigned i=0;i<3;i++)pota_stat_values[i]=parks_view.stats[i];for(unsigned i=0;i<5;i++){pota_park_rows[i]=parks_view.rows[i];pota_park_row_labels[i]=parks_view.names[i];}
}
static void publish_map(unsigned generation)
{
    map_tile_owner_release(publisher);publisher=map_tile_owner_create();assert(publisher);
    double scale=256U<<POTA_MAP_ZOOM,wx=(app_state.longitude+180)/360*scale,wy=(1-asinh(tan(app_state.latitude*M_PI/180))/M_PI)/2*scale;
    provider_map=(pota_map_result_t){.generation=generation,.ready=true,.zoom=POTA_MAP_ZOOM,.center_latitude=app_state.latitude,.center_longitude=app_state.longitude,.center_world_x=wx,.left_world_pixel=floor(wx-298),.top_world_pixel=floor(wy-184),.miles_per_pixel=(float)(40030.173592*cos(app_state.latitude*M_PI/180)/scale/1.609344)};
    /* Test geometry may change home; PNGs are fixture tiles for the primary MI frame only. */
    unsigned index=0;for(int y=22;y<=24;y++)for(int x=15;x<=18;x++) {
        char path[512];snprintf(path,sizeof(path),"%s/6-%d-%d.png",POTA_TEST_TILE_DIR,x,y);FILE *f=fopen(path,"rb");assert(f);fseek(f,0,SEEK_END);long length=ftell(f);rewind(f);uint8_t *bytes=malloc((size_t)length);assert(bytes&&fread(bytes,1,(size_t)length,f)==(size_t)length);fclose(f);
        assert(map_tile_owner_adopt(publisher,index,bytes));provider_map.tiles[index]=(pota_map_tile_t){.data=bytes,.size=(size_t)length,.x=(int16_t)(x*256-provider_map.left_world_pixel),.y=(int16_t)(y*256-provider_map.top_world_pixel)};index++;
    }provider_map.tile_count=(uint8_t)index;
}
static void fixture_spots(unsigned count)
{
    pota_provider.status=POTA_CURRENT;pota_provider.snapshot_revision++;pota_provider.snapshot.schema_version=1;pota_provider.snapshot.fetched_at_utc=fake_now;pota_provider.snapshot.spot_count=(uint8_t)count;pota_provider.snapshot.total_active=142;
    const char *modes[]={"CW","SSB","FT8","OTHER","LSB"};
    double scale=256U<<POTA_MAP_ZOOM;
    for(unsigned i=0;i<count;i++) {
        pota_spot_t *p=&pota_provider.snapshot.spots[i];memset(p,0,sizeof(*p));
        snprintf(p->reference,sizeof(p->reference),"US-%04u",i+1);snprintf(p->activator,sizeof(p->activator),"K%uTEST",i+1);strcpy(p->park_name,"Preview fixture park");strcpy(p->location,"MI");strcpy(p->mode,modes[i%5]);strcpy(p->frequency,i%2?"14250":"14.062");p->distance_miles=24+i*14;p->bearing_degrees=(float)(i*45%360);
        double x=i==31?5:250+(i%5)*24,y=105+(i%7)*19;
        p->longitude=(float)((provider_map.left_world_pixel+x)/scale*360-180);p->latitude=(float)(atan(sinh(M_PI*(1-2*(provider_map.top_world_pixel+y)/scale)))*180/M_PI);
    }
}
static void parks_cleanup(void)
{
    if(pota_detail_open)close_modal();
    for(unsigned i=0;i<POTA_MAP_MAX_TILES;i++){lv_image_cache_drop(&pota_map_descriptors[i]);lv_image_header_cache_drop(&pota_map_descriptors[i]);}
    lv_obj_clean(lv_screen_active());map_tile_owner_release(pota_tile_lease);pota_tile_lease=NULL;map_tile_owner_release(publisher);publisher=NULL;
    map_tile_owner_release(styled_owner);styled_owner=NULL;
    memset(pota_map_tiles,0,sizeof(pota_map_tiles));memset(pota_range_rings,0,sizeof(pota_range_rings));memset(pota_range_labels,0,sizeof(pota_range_labels));memset(pota_markers,0,sizeof(pota_markers));memset(pota_marker_dots,0,sizeof(pota_marker_dots));memset(pota_marker_labels,0,sizeof(pota_marker_labels));memset(pota_map_descriptors,0,sizeof(pota_map_descriptors));pota_map_ready=false;pota_rendered_revision=0;pota_map_rendered_generation=0;pota_map_request_tick=0;
}
static lv_obj_t *zoom_text(lv_obj_t *root, const char *text) {
 if(lv_obj_check_type(root,&lv_label_class)&&!strcmp(lv_label_get_text(root),text))return root;
 for(unsigned i=0;i<lv_obj_get_child_count(root);i++){lv_obj_t *found=zoom_text(lv_obj_get_child(root,i),text);if(found)return found;}
 return NULL;
}
static void parks_tests(const char *dir)
{
    for(unsigned cycle=0;cycle<10;cycle++) {
        app_state.latitude=42.79;app_state.longitude=-83.63;heavy_allowed=true;
        parks_observatory_create(&parks_view,action,action,action,show_pota_detail);parks_bind();publish_map(1);fixture_spots(5);refresh_pota_dashboard(NULL);
        check(pota_plot);navigation(3);assert(lv_obj_get_width(pota_plot)==596&&lv_obj_get_height(pota_plot)==368);assert(pota_map_ready&&pota_tile_lease);
        assert(lv_obj_get_child(pota_plot,-1)==pota_attribution);for(unsigned i=0;i<5;i++){assert(lv_obj_get_height(pota_park_rows[i])>=44);assert(lv_color_eq(lv_obj_get_style_bg_color(parks_view.dots[i],0),lv_color_hex(pota_mode_color(pota_ui_result->snapshot.spots[i].mode))));}
        if(!cycle){lv_label_set_text(pota_source_label,"POTA / PREVIEW FIXTURE / LIVE");assert(pota_map_styled);assert(pota_map_descriptors[0].header.cf==LV_COLOR_FORMAT_RGB565);shot(dir,"parks-observatory-preview",pota_plot);map_tile_owner_release(styled_owner);styled_owner=NULL;}
        lv_obj_t *zoom_plus=zoom_text(lv_screen_active(),"+"), *zoom_minus=zoom_text(lv_screen_active(),"−");assert(zoom_plus&&zoom_minus);
        assert(lv_obj_get_style_transform_scale_x(pota_plot,0)==256);
        lv_obj_send_event(lv_obj_get_parent(zoom_plus),LV_EVENT_SHORT_CLICKED,NULL);
        assert(pota_requested_zoom==7&&lv_obj_get_style_transform_scale_x(pota_plot,0)==256);
        for(unsigned i=0;i<5;i++)assert(lv_obj_get_parent(pota_markers[i])==pota_plot);
        assert(lv_obj_get_parent(pota_map_tiles[0])==pota_map_layer&&lv_obj_get_parent(pota_map_layer)==pota_plot);
        lv_obj_send_event(lv_obj_get_parent(zoom_minus),LV_EVENT_SHORT_CLICKED,NULL);
        assert(pota_requested_zoom==6&&lv_obj_get_style_transform_scale_x(pota_plot,0)==256);
        pota_map_result_t loading=provider_map;loading.ready=false;loading.loading=true;unsigned installed=map_installs;assert(!update_pota_map_view(&loading)&&map_installs==installed&&pota_map_ready);assert(lv_obj_has_flag(pota_map_loading_label,LV_OBJ_FLAG_HIDDEN));
        uint8_t oldbyte=pota_map_descriptors[0].data[0];const uint8_t *olddata=pota_map_descriptors[0].data;publish_map(2);assert(olddata[0]==oldbyte);stale_acquire=true;assert(!update_pota_map_view(&provider_map)&&pota_map_rendered_generation==1);stale_acquire=false;assert(update_pota_map_view(&provider_map));
        /* No status, snapshot or map install may disturb a resting drawer. */
        navigation_drawer=lv_obj_create(lv_layer_top());
        publish_map(3);
        pota_provider.status=POTA_ERROR;
        lv_label_set_text(pota_source_label,"DRAWER RETAINS STATUS");
        uint32_t retained_revision=pota_rendered_revision;
        pota_provider.snapshot_revision++;
        for(unsigned j=0;j<35;j++){lv_tick_inc(1000);refresh_pota_dashboard(NULL);}
        assert(!strcmp(lv_label_get_text(pota_source_label),"DRAWER RETAINS STATUS"));
        assert(pota_rendered_revision==retained_revision&&pota_map_rendered_generation==2);
        lv_obj_delete(navigation_drawer);navigation_drawer=NULL;
        pota_provider.status=POTA_CURRENT;refresh_pota_dashboard(NULL);
        assert(pota_rendered_revision==pota_provider.snapshot_revision);
        assert(pota_map_rendered_generation==3);
        /* Press and open dossiers retain the displayed hit-test snapshot. */
        char selected[20];snprintf(selected,sizeof(selected),"%s",pota_ui_result->snapshot.spots[0].reference);heavy_allowed=false;fixture_spots(32);strcpy(pota_provider.snapshot.spots[0].reference,"US-CHANGED");refresh_pota_dashboard(NULL);assert(!strcmp(pota_ui_result->snapshot.spots[0].reference,selected));
        lv_obj_send_event(pota_park_rows[0],LV_EVENT_SHORT_CLICKED,NULL);assert(pota_detail_open&&!strcmp(pota_selected_spot.reference,selected));heavy_allowed=true;refresh_pota_dashboard(NULL);assert(!strcmp(pota_selected_spot.reference,selected)&&pota_ui_result->snapshot.spot_count==5);close_modal();refresh_pota_dashboard(NULL);assert(pota_ui_result->snapshot.spot_count==32);
        assert(!strcmp(lv_label_get_text(pota_stat_values[2]),"32"));assert(!pota_markers[31]||lv_obj_has_flag(pota_markers[31],LV_OBJ_FLAG_HIDDEN));assert(lv_obj_get_child(pota_plot,-1)==pota_attribution);
        unsigned n=objects(lv_screen_active());assert(n<300);for(unsigned j=0;j<40;j++){update_pota_dashboard_view();assert(objects(lv_screen_active())==n);}
        for(unsigned i=0;i<5;i++){lv_obj_send_event(pota_park_rows[i],LV_EVENT_SHORT_CLICKED,NULL);assert(!strcmp(pota_selected_spot.reference,pota_ui_result->snapshot.spots[i].reference));close_modal();}
        for(unsigned g=4;g<9;g++){publish_map(g);assert(update_pota_map_view(&provider_map));lv_refr_now(lv_display_get_default());assert(objects(lv_screen_active())==n);}
        app_state.latitude=43.79;assert(!update_pota_map_view(&provider_map));app_state.latitude=42.79;
        pota_provider.status=POTA_CACHED;refresh_pota_dashboard(NULL);assert(strstr(lv_label_get_text(pota_source_label),"CACHED"));pota_provider.status=POTA_ERROR;refresh_pota_dashboard(NULL);assert(strstr(lv_label_get_text(pota_source_label),"OFFLINE"));
        strcpy(pota_provider.snapshot.spots[0].reference,"US-VERY-LONG-REF");strcpy(pota_provider.snapshot.spots[0].activator,"VE123LONGCALL/P");strcpy(pota_provider.snapshot.spots[0].mode,"DATA LONG");pota_provider.snapshot_revision++;refresh_pota_dashboard(NULL);check(pota_plot);lv_obj_send_event(pota_park_rows[0],LV_EVENT_SHORT_CLICKED,NULL);assert(!strcmp(pota_selected_spot.reference,"US-VERY-LONG-REF"));close_modal();
        fixture_spots(0);pota_provider.snapshot.total_active=0;refresh_pota_dashboard(NULL);assert(!lv_obj_has_flag(pota_empty_label,LV_OBJ_FLAG_HIDDEN));if(!cycle){lv_label_set_text(pota_source_label,"POTA / PREVIEW FIXTURE / EMPTY");shot(dir,"parks-empty-preview",pota_plot);}parks_cleanup();
    }
    parks_observatory_create(&parks_view,action,action,action,show_pota_detail);parks_bind();publish_map(1);provider_map.ready=false;provider_map.loading=false;strcpy(provider_map.status,"REGIONAL MAP UNAVAILABLE");fixture_spots(5);refresh_pota_dashboard(NULL);assert(!pota_map_ready&&!strcmp(lv_label_get_text(pota_stat_values[2]),"0"));lv_label_set_text(pota_source_label,"POTA / PREVIEW FIXTURE / SPOTS AVAILABLE");shot(dir,"parks-missing-map-preview",pota_plot);parks_cleanup();
}
static void book_tests(const char *dir)
{
    static logbook_stats_t stats;
    for(unsigned cycle=0;cycle<10;cycle++) {
        logbook_observatory_t v;logbook_observatory_create(&v,action,action,action,action,metric,region);logbook_observatory_update(&v,NULL);assert(!strcmp(lv_label_get_text(v.metrics[0]),"--"));
        memset(&stats,0,sizeof(stats));stats.schema_version=LOGBOOK_STATS_SCHEMA;stats.total_qsos=2400;stats.unique_dxcc=86;stats.unique_states=42;stats.unique_grids=318;stats.qsos_today=24;unsigned regions[]={1440,120,600,120,24,96,0};memcpy(stats.continent_counts,regions,sizeof(regions));
        const char *bands[]={"20m","40m","15m","10m","17m","30m","80m","6m"};unsigned counts[]={1000,600,300,200,150,100,40,10};stats.band_count=8;
        for(unsigned i=0;i<8;i++){strcpy(stats.bands[i].name,bands[i]);stats.bands[i].count=counts[i];}
        const char *modes[]={"FT8","SSB","CW","FT4"};unsigned modes_n[]={1600,500,200,100};stats.mode_count=4;
        for(unsigned i=0;i<4;i++){strcpy(stats.modes[i].name,modes[i]);stats.modes[i].count=modes_n[i];}
        stats.recent_count=8;for(unsigned i=0;i<8;i++){snprintf(stats.recent[i].call,sizeof(stats.recent[i].call),"K%uTEST",i);strcpy(stats.recent[i].band,bands[i]);strcpy(stats.recent[i].mode,modes[i%4]);stats.recent[i].qso_date=i<4?20261107:20261106;}
        logbook_observatory_update(&v,&stats);lv_label_set_text(v.source,"PREVIEW FIXTURE / SD ONLINE / SYNC Nov 07 02:30 PM / +24 QSOs / NEXT 04:42");check(NULL);navigation(2);assert(objects(lv_screen_active())<240);assert(!strcmp(lv_label_get_text(v.metrics[2]),"42 / 50"));assert(!strcmp(lv_label_get_text(v.percent[0]),"60%"));if(!cycle)shot(dir,"logbook-observatory-preview",NULL);
        for(unsigned i=0;i<5;i++){assert(lv_obj_get_height(v.metric_tiles[i])>=44);lv_obj_send_event(v.metric_tiles[i],LV_EVENT_SHORT_CLICKED,NULL);}for(unsigned i=0;i<7;i++){assert(lv_obj_get_height(v.regions[i])>=26);lv_obj_send_event(v.regions[i],LV_EVENT_SHORT_CLICKED,NULL);}
        assert(lv_obj_has_flag(v.middle,LV_OBJ_FLAG_CLICKABLE)&&lv_obj_has_flag(v.right,LV_OBJ_FLAG_CLICKABLE));lv_obj_scroll_to_y(v.middle,120,LV_ANIM_OFF);lv_obj_scroll_to_y(v.right,130,LV_ANIM_OFF);lv_obj_update_layout(lv_screen_active());assert(lv_obj_get_scroll_y(v.middle)>0&&lv_obj_get_scroll_y(v.right)>0);
        unsigned n=objects(lv_screen_active());for(unsigned i=0;i<100;i++)logbook_observatory_update(&v,&stats);assert(objects(lv_screen_active())==n);
        stats.total_qsos=3000;logbook_observatory_update(&v,&stats);assert(!strcmp(lv_label_get_text(v.percent[0]),"48%")); /* unknown continents are not rescaled away */
        stats.total_qsos=UINT32_MAX;stats.unique_grids=UINT32_MAX;for(unsigned i=0;i<7;i++)stats.continent_counts[i]=UINT32_MAX;stats.band_count=stats.mode_count=8;
        for(unsigned i=0;i<8;i++){stats.bands[i].count=stats.modes[i].count=UINT32_MAX;strcpy(stats.modes[i].name,"VERYLONGMODE");}strcpy(stats.recent[0].call,"VERY-LONG-CALL/P");logbook_observatory_update(&v,&stats);check(NULL);assert(lv_bar_get_value(v.bars[0][0])==100);
        lv_label_set_text(v.source,"PREVIEW FIXTURE / SD ONLINE / LAST SYNC Nov 07 02:30 PM / QRZ RETRY PENDING / retained local data");check(NULL);if(!cycle)shot(dir,"logbook-large-preview",NULL);
        memset(&stats,0,sizeof(stats));logbook_observatory_update(&v,&stats);assert(!strcmp(lv_label_get_text(v.percent[0]),"0%"));assert(strstr(lv_label_get_text(v.recent_message),"NO CONTACTS AVAILABLE"));check(NULL);if(!cycle){lv_label_set_text(v.source,"PREVIEW FIXTURE / SD ONLINE / EMPTY LOGBOOK");shot(dir,"logbook-empty-preview",NULL);}lv_obj_clean(lv_screen_active());
    }
    for(unsigned i=0;i<5;i++)assert(metric_hits[i]==10);for(unsigned i=0;i<7;i++)assert(region_hits[i]==10);
}
int main(int argc,char **argv)
{
    assert(argc==2);setenv("TZ","America/Detroit",1);tzset();struct tm t={.tm_year=126,.tm_mon=10,.tm_mday=7,.tm_hour=14,.tm_min=35,.tm_sec=18,.tm_isdst=-1};fake_now=mktime(&t);
    lv_init();lv_display_t *d=lv_display_create(1024,600);
#ifdef MC_HOST_DIRECT
    static uint32_t pixels[1024*600],second[1024*600];lv_display_set_buffers(d,pixels,second,sizeof(pixels),LV_DISPLAY_RENDER_MODE_DIRECT);
#else
    static uint32_t pixels[1024*24];lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);
#endif
    lv_display_set_flush_cb(d,flush);
    solar_tests(argv[1]);parks_tests(argv[1]);book_tests(argv[1]);lv_deinit();puts("Solar/Parks/Logbook PASS: actual Solar+POTA controllers, 9 explanations, 10 bands, category0/5, states/clocks, real OSM tiles, preserved 596x368 geometry, leased map generations and snapshot/dossier identity, 32/edge spots, 5 rows, 5 metrics/7 continents/8 buckets/6 recent, zero/large values, bounded repeated refresh/navigation");
}
