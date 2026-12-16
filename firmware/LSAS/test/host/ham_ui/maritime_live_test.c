#include "sharp_map.h"
#include "maritime_live.h"
#include "maritime_profile.h"
#include "recovery_art.h"
#include "waterway_detail.h"
#include "waterway_geography.h"
#include "mission_home.h"
#include "maritime_viewport.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "vessel_art.h"
#include "app_graphics.h"
#include "editorial_widgets.h"
#include "waterway_maps.h"
#include "waterway_preview_points.h"
extern const lv_image_dsc_t maritime_overview_cargo;
static maritime_result_t provider;static bool provider_ready;
bool maritime_service_copy_latest(maritime_result_t *out){if(!provider_ready)return false;*out=provider;return true;}
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{(void)a;(void)p;lv_display_flush_ready(d);}
static unsigned objects(lv_obj_t *o)
{unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=objects(lv_obj_get_child(o,i));return n;}
static bool contains(lv_obj_t *o,const char *s)
{
 if(lv_obj_check_type(o,&lv_label_class)&&strstr(lv_label_get_text(o),s))return true;
 for(unsigned i=0;i<lv_obj_get_child_count(o);i++)if(contains(lv_obj_get_child(o,i),s))return true;
 return false;
}
static lv_obj_t *find(lv_obj_t *o,const char *text){if(lv_obj_check_type(o,&lv_label_class)&&!strcmp(lv_label_get_text(o),text))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *f=find(lv_obj_get_child(o,i),text);if(f)return f;}return NULL;}
static lv_obj_t *close_button(lv_obj_t *o){lv_obj_update_layout(o);if(lv_obj_check_type(o,&lv_button_class)&&lv_obj_get_width(o)==48&&lv_obj_get_height(o)==48&&lv_obj_get_x(o)>=950)return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=close_button(lv_obj_get_child(o,i));if(r)return r;}return NULL;}
static lv_point_t pointer;static lv_indev_state_t pointer_state=LV_INDEV_STATE_RELEASED;
static void pointer_read(lv_indev_t *i,lv_indev_data_t *data){(void)i;data->point=pointer;data->state=pointer_state;}
static void input_step(int x,int y,lv_indev_state_t state){pointer=(lv_point_t){x,y};pointer_state=state;lv_tick_inc(40);lv_timer_handler();}
static lv_obj_t *find_detail_map(lv_obj_t *o){if((lv_obj_get_width(o)==596&&lv_obj_get_height(o)==250)||(lv_obj_get_width(o)==584&&lv_obj_get_height(o)==360))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *f=find_detail_map(lv_obj_get_child(o,i));if(f)return f;}return NULL;}
static lv_obj_t *find_map(lv_obj_t *o){if(lv_obj_get_width(o)==638&&lv_obj_get_height(o)==265)return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *f=find_map(lv_obj_get_child(o,i));if(f)return f;}return NULL;}
static void bounds(lv_obj_t *o)
{
 lv_area_t a;lv_obj_get_coords(o,&a);if(lv_obj_check_type(o,&lv_image_class)){a.x2=a.x1+lv_obj_get_width(o)*lv_image_get_scale_x(o)/256-1;a.y2=a.y1+lv_obj_get_height(o)*lv_image_get_scale_y(o)/256-1;}if(!(a.x1>=0&&a.x2<1024&&a.y1>=0&&a.y2<600)){fprintf(stderr,"Bounds %d,%d-%d,%d text=%s\n",a.x1,a.y1,a.x2,a.y2,lv_obj_check_type(o,&lv_label_class)?lv_label_get_text(o):"object");abort();}
 for(unsigned i=0;i<lv_obj_get_child_count(o);i++)if(!lv_obj_has_flag(lv_obj_get_child(o,i),LV_OBJ_FLAG_HIDDEN))bounds(lv_obj_get_child(o,i));
}
static unsigned image_uses(lv_obj_t *o,const void *src){unsigned n=lv_obj_check_type(o,&lv_image_class)&&lv_image_get_src(o)==src;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=image_uses(lv_obj_get_child(o,i),src);return n;}
static void snapshot(lv_obj_t *screen,const char *filename)
{
        if(getenv("MC_SHARP_MAP_ROOT"))sharp_map_host_settle(12000);
        lv_draw_buf_t *snapshot=lv_snapshot_take(screen,LV_COLOR_FORMAT_ARGB8888);assert(snapshot);
        unsigned char *rgba=malloc(1024*600*4);assert(rgba);
        for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++){
            const uint8_t *p=snapshot->data+y*snapshot->header.stride+x*4;uint8_t *o=rgba+(y*1024+x)*4;
            o[0]=p[2];o[1]=p[1];o[2]=p[0];o[3]=255;
        }
        unsigned char *png=NULL;size_t length=0;assert(lodepng_encode32(&png,&length,rgba,1024,600)==0);
        FILE *file=fopen(filename,"wb");assert(file);assert(fwrite(png,1,length,file)==length);assert(fclose(file)==0);
        free(png);free(rgba);lv_draw_buf_destroy(snapshot);

    }
int main(int argc,char **argv)
{
 for(unsigned i=0;i<=VESSEL_ART_UNKNOWN;i++){app_graphic_t a=app_graphic_vessel(i);assert(a.image&&a.width==540&&a.height==176&&a.decoded_limit==380160);}assert(app_graphic_vessel((vessel_art_class_t)255).image);
 lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t pixels[1024*20];
 lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);ui_theme_install(d);lv_indev_t *input=lv_indev_create();lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(input,pointer_read);
 static maritime_result_t r;int64_t now=1794009600;
 // Exercise late static metadata and family changes without accumulating widgets.
 lv_obj_t *test_screen=lv_screen_active();lv_obj_set_style_pad_all(test_screen,12,0);lv_obj_clear_flag(test_screen,LV_OBJ_FLAG_SCROLLABLE);
 maritime_live_create(test_screen,NULL,NULL);r=(maritime_result_t){.status=MARITIME_CURRENT};r.snapshot.provider_connected=true;r.snapshot.vessel_count=1;
 r.snapshot.vessels[0]=(maritime_vessel_t){.mmsi=316123456,.latitude=46.5,.longitude=-84.3};
 const unsigned types[]={0,30,70,80,31,60,36,99,0};unsigned stable_count=0;
 for(unsigned repeat=0;repeat<3;repeat++)for(unsigned k=0;k<sizeof(types)/sizeof(types[0]);k++){
  int64_t t=now+(repeat*9+k)*5;r.snapshot.generated_at_utc=t;r.snapshot.vessels[0].position_received_at_utc=t;r.snapshot.vessels[0].ship_type=types[k];maritime_live_update(&r,t);
  app_graphic_t graphic=app_graphic_vessel(vessel_art_classify(types[k],0));assert(image_uses(test_screen,vessel_art_classify(types[k],0)==VESSEL_ART_CARGO?&maritime_overview_cargo:graphic.image)==1);
  if(!stable_count)stable_count=objects(test_screen);assert(objects(test_screen)==stable_count);
 }
 lv_obj_clean(test_screen);
 for(unsigned cycle=0;cycle<20;cycle++) {
  lv_obj_t *screen=lv_screen_active();lv_obj_set_style_pad_all(screen,12,0);lv_obj_set_style_bg_color(screen,lv_color_hex(0x081321),0);lv_obj_clear_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *banner=maritime_live_header(screen,NULL,true);maritime_live_create(screen,banner,NULL);assert(maritime_live_active());
  memset(&r,0,sizeof(r));r.status=MARITIME_CURRENT;r.snapshot.provider_connected=true;r.snapshot.generated_at_utc=now;
  r.snapshot.waterways[0].valid=true;r.snapshot.waterways[0].level_observed_at_utc=now-60;
  r.snapshot.waterways[0].level_m_igld85=183.2f;strcpy(r.snapshot.waterways[0].station_name,"TEST NOAA GAUGE");
  r.snapshot.vessel_count=3;
  for(unsigned i=0;i<3;i++){
   maritime_vessel_t *v=&r.snapshot.vessels[i];v->mmsi=100000001+i;strcpy(v->name,"TEST AIS CONTACT");v->latitude=47.5;v->longitude=-88.3+i*.5;v->speed_knots=10;v->heading=45;v->position_received_at_utc=now-30;
  }
  r.snapshot.vessels[1].position_received_at_utc=now-1900; // stale excluded
  r.snapshot.vessels[2].position_received_at_utc=0; // static-only contact excluded
  maritime_live_update(&r,now);lv_obj_update_layout(screen);bounds(screen);
  assert(contains(screen,"RECEIVED AIS SAMPLE"));assert(!contains(screen,"SIMULATED"));
  assert(contains(screen,"1 / 5 current stations"));assert(contains(screen,"Waterway details"));
  unsigned count=objects(screen);
  for(unsigned n=1;n<100;n++)maritime_live_update(&r,now+n*5);
  assert(objects(screen)==count);assert(contains(screen,"NO FRESH AIS / CHECK AGE"));
  // All contact positions expire even if the provider socket stays connected.
  maritime_live_update(&r,now+2000);assert(contains(screen,"NO FRESH AIS / CHECK AGE"));assert(contains(screen,"0 / 5 current stations"));
  r.snapshot.generated_at_utc=now+2010;r.snapshot.vessels[0].position_received_at_utc=now+2009;
  maritime_live_update(&r,now+2010);assert(contains(screen,"RECEIVED AIS SAMPLE"));
  r.status=MARITIME_CACHED;maritime_live_update(&r,now+2020);assert(contains(screen,"NO FRESH AIS / CHECK AGE"));
  r.status=MARITIME_CURRENT;r.snapshot.generated_at_utc=now+2030;r.snapshot.vessels[0].speed_knots=102.3f;r.snapshot.vessels[0].heading=511;
  maritime_live_update(&r,now+2030);
  lv_obj_t *root=lv_obj_get_child(screen,0);(void)root;
  // Position and sentinel rendering are checked from the actual featured contact;
  // map picking geometry is covered by the pure viewport/tie-break tests.
  assert(contains(screen,"SOG --"));
  maritime_live_update(&r,0);assert(contains(screen,"NO FRESH AIS / CHECK AGE")); // unset clock never produces live
  maritime_live_update(&r,now+2040);lv_obj_update_layout(screen);bounds(screen);
  if(cycle==0&&argc>1){
   // Forty real-renderer test observations, including overlapping contacts.
   r.snapshot.vessel_count=40;r.snapshot.generated_at_utc=now+2050;
   for(unsigned i=0;i<40;i++){maritime_vessel_t *v=&r.snapshot.vessels[i];*v=(maritime_vessel_t){.mmsi=100000001+i,.latitude=42.4+(i%8)*.75,.longitude=-90.0+(i/8)*2,.speed_knots=i%4==3?102.3f:10,.course=i*9,.heading=i*9,.navigation_status=i%4==1?1:i%4==2?5:0,.position_received_at_utc=now+2049};snprintf(v->name,sizeof(v->name),"TEST AIS CONTACT %u",i);}
   r.snapshot.waterways[0].level_observed_at_utc=now+2040;maritime_live_update(&r,now+2050);assert(contains(screen,"40 DISPLAYED"));lv_obj_update_layout(screen);bounds(screen);snapshot(screen,argv[1]);
   lv_obj_t *plus=find(screen,"+");assert(plus);char path[512];
   for(unsigned z=2;z<=4;z*=2){lv_obj_send_event(lv_obj_get_parent(plus),LV_EVENT_SHORT_CLICKED,NULL);char label[32];snprintf(label,sizeof(label),"%ux / drag to pan",z);assert(find(screen,label));snprintf(path,sizeof(path),"%s-%ux.png",argv[1],z);snapshot(screen,path);}
   lv_obj_send_event(lv_obj_get_parent(find(screen,"Reset")),LV_EVENT_SHORT_CLICKED,NULL);assert(find(screen,"1x / drag to pan"));
   // A map drag must pan without opening a contact; then test an overlapping tap.
   lv_obj_t *map=find_map(screen);assert(map);lv_area_t map_area;lv_obj_get_coords(map,&map_area);unsigned before_objects=objects(screen);
   lv_obj_t *image=lv_obj_get_child(map,0);int old_x=lv_obj_get_style_x(image,0);lv_obj_send_event(lv_obj_get_parent(plus),LV_EVENT_SHORT_CLICKED,NULL);input_step(map_area.x1+250,map_area.y1+115,LV_INDEV_STATE_PRESSED);input_step(map_area.x1+300,map_area.y1+115,LV_INDEV_STATE_PRESSED);input_step(map_area.x1+300,map_area.y1+115,LV_INDEV_STATE_RELEASED);assert(objects(screen)==before_objects);assert(lv_obj_get_style_x(image,0)!=old_x);lv_obj_send_event(lv_obj_get_parent(find(screen,"Reset")),LV_EVENT_SHORT_CLICKED,NULL);
   r.snapshot.vessels[1].latitude=r.snapshot.vessels[0].latitude;r.snapshot.vessels[1].longitude=r.snapshot.vessels[0].longitude;maritime_live_update(&r,now+2060);
   maritime_viewport_t view;maritime_viewport_init(&view,638,265);view.scale256=(int)lround(view.scale256*1.20);int mx,my;assert(maritime_viewport_project(&view,r.snapshot.vessels[0].latitude,r.snapshot.vessels[0].longitude,&mx,&my));input_step(map_area.x1+mx,map_area.y1+my,LV_INDEV_STATE_PRESSED);input_step(map_area.x1+mx,map_area.y1+my,LV_INDEV_STATE_RELEASED);assert(contains(screen,"NEARBY AIS CONTACTS / CHOOSE A VESSEL"));
   lv_obj_t *row=find(screen,"TEST AIS CONTACT 1 / MMSI 100000002");assert(row);lv_obj_send_event(lv_obj_get_parent(row),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),"100000002"));
   snprintf(path,sizeof(path),"%s-profile.png",argv[1]);snapshot(lv_layer_top(),path);lv_obj_clean(lv_layer_top());

  }
  lv_obj_clean(screen);assert(!maritime_live_active());maritime_live_update(&r,now); // deleted view ignored
 }
 lv_obj_t *screen=lv_screen_active();lv_obj_t *source=lv_label_create(screen);
 maritime_live_create(screen,source,NULL);memset(&r,0,sizeof(r));r.status=MARITIME_CURRENT;
 r.snapshot.ais_key_required=true;r.snapshot.generated_at_utc=now;
 r.snapshot.waterways[0].valid=true;r.snapshot.waterways[0].level_observed_at_utc=now-60;r.snapshot.waterways[0].level_m_igld85=183.2f;
 maritime_live_update(&r,now);
 assert(contains(screen,"AIS KEY REQUIRED / SETTINGS"));assert(contains(screen,"1 / 5 current stations"));
 lv_obj_clean(screen);
 if(argc>1){char path[512];maritime_vessel_t v={.mmsi=316123456,.imo=9876543,.ship_type=70,.length_m=225,.beam_m=23,.draft_m=8.2,.latitude=46.50,.longitude=-84.30,.speed_knots=7.4,.course=152,.heading=149,.navigation_status=0,.position_received_at_utc=now-90};strcpy(v.name,"PREVIEW CARGO / FIXTURE");strcpy(v.call_sign,"VATEST");strcpy(v.destination,"AIS-REPORTED DESTINATION");
  maritime_profile_open(&v,now);snprintf(path,sizeof(path),"%s-cargo-profile.png",argv[1]);snapshot(lv_layer_top(),path);lv_obj_clean(lv_layer_top());
  if(getenv("MC_RECOVERY_ART_ROOT")) {
   const uint8_t family_types[]={70,80,31,60,36,0};
   for(unsigned f=0;f<6;f++){
    v.ship_type=family_types[f];assert(vessel_art_classify(v.ship_type,v.length_m)==f+1);
    maritime_profile_open(&v,now);assert(recovery_art_live_bytes()>0);
    snprintf(path,sizeof(path),"%s-family-%u-artwork.png",argv[1],f+1);snapshot(lv_layer_top(),path);lv_obj_clean(lv_layer_top());assert(recovery_art_live_bytes()==0);
   }
  }
  v.ship_type=80;v.heading=511;v.course=360;v.speed_knots=102.3f;v.position_received_at_utc=now-4000;v.length_m=v.beam_m=0;v.draft_m=0;strcpy(v.name,"LONG VESSEL NAME WITH MISSING PARTICULARS");maritime_profile_open(&v,now);snprintf(path,sizeof(path),"%s-missing-profile.png",argv[1]);snapshot(lv_layer_top(),path);lv_obj_clean(lv_layer_top());
  for(unsigned w=0;w<5;w++){memset(&r,0,sizeof(r));r.snapshot.vessel_count=3;const waterway_geography_t *g=&waterway_geography[w];for(unsigned n=0;n<3;n++){v.latitude=(g->south+g->north)/2+(g->north-g->south)*.1*n;v.longitude=(g->west+g->east)/2;v.mmsi=316123456+n;v.ship_type=70;v.position_received_at_utc=now-60;v.speed_knots=7;v.navigation_status=n==1?1:n==2?5:0;snprintf(v.name,sizeof(v.name),"TEST REGIONAL VESSEL %u",n);r.snapshot.vessels[n]=v;}
   if(!w){r.snapshot.vessels[1].latitude=r.snapshot.vessels[0].latitude;r.snapshot.vessels[1].longitude=r.snapshot.vessels[0].longitude;}
   waterway_detail_open(w,&r.snapshot,now);assert(contains(lv_layer_top(),g->name));snprintf(path,sizeof(path),"%s-waterway-%u.png",argv[1],w);snapshot(lv_layer_top(),path);
   if(!w){lv_obj_t *detail=lv_obj_get_child(lv_layer_top(),-1);lv_obj_t *map=find_detail_map(detail);assert(map);lv_area_t area;lv_obj_get_coords(map,&area);int hx=(int)lround((r.snapshot.vessels[0].longitude+84.405)/.105*583);double my0=log(tan(3.141592653589793/4+46.526*3.141592653589793/360)),my1=log(tan(3.141592653589793/4+46.481*3.141592653589793/360)),my=log(tan(3.141592653589793/4+r.snapshot.vessels[0].latitude*3.141592653589793/360));int hy=(int)lround((my0-my)/(my0-my1)*359);input_step(area.x1+hx,area.y1+hy,LV_INDEV_STATE_PRESSED);input_step(area.x1+hx,area.y1+hy,LV_INDEV_STATE_RELEASED);assert(contains(detail,"CHOOSE AIS CONTACT"));lv_obj_t *choice=lv_obj_get_child(detail,-1);snprintf(path,sizeof(path),"%s-overlap-chooser.png",argv[1]);snapshot(lv_layer_top(),path);lv_obj_t *entry=find(choice,"TEST REGIONAL VESSEL 1 / MMSI 316123457");assert(entry);lv_obj_send_event(lv_obj_get_parent(entry),LV_EVENT_SHORT_CLICKED,NULL);lv_obj_t *profile=lv_obj_get_child(lv_layer_top(),-1);assert(contains(profile,"316123457"));lv_obj_t *close=close_button(profile);assert(close);lv_obj_send_event(close,LV_EVENT_SHORT_CLICKED,NULL);lv_obj_t *back=find(choice,"CLOSE");assert(back);lv_obj_send_event(lv_obj_get_parent(back),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(detail,g->name));}
   lv_obj_t *conditions=find(lv_layer_top(),"Conditions");assert(conditions);lv_obj_send_event(lv_obj_get_parent(conditions),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),"unavailable")||contains(lv_layer_top(),"No configured"));if(w==0){snprintf(path,sizeof(path),"%s-conditions.png",argv[1]);snapshot(lv_layer_top(),path);}lv_obj_t *notices=find(lv_layer_top(),"Notices");lv_obj_send_event(lv_obj_get_parent(notices),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),"NOT CONNECTED"));if(w==0){snprintf(path,sizeof(path),"%s-notices.png",argv[1]);snapshot(lv_layer_top(),path);}lv_obj_t *traffic=find(lv_layer_top(),"Traffic");lv_obj_send_event(lv_obj_get_parent(traffic),LV_EVENT_SHORT_CLICKED,NULL);lv_obj_t *row=find(lv_layer_top(),"TEST REGIONAL VESSEL 0");assert(row);lv_obj_send_event(lv_obj_get_parent(row),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),"316123456"));lv_obj_t *profile=lv_obj_get_child(lv_layer_top(),-1);lv_obj_t *close=close_button(profile);assert(close);lv_obj_send_event(close,LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),g->name));
   provider=r;provider.snapshot.vessel_count=2;for(unsigned n=0;n<2;n++)provider.snapshot.vessels[n].position_received_at_utc=time(NULL)-60;provider_ready=true;lv_obj_t *refresh=find(lv_layer_top(),"Refresh");assert(refresh);lv_obj_send_event(lv_obj_get_parent(refresh),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),"Nearby vessels"));assert(!strcmp(lv_label_get_text(lv_obj_get_child(lv_obj_get_child(lv_obj_get_parent(find(lv_layer_top(),"NEARBY")),1),0)),"2"));provider_ready=false;lv_obj_clean(lv_layer_top());
  }
 }
 if(argc>1){
  maritime_snapshot_t demo={0};demo.vessel_count=4;int64_t t=time(NULL);
  const double lat[]={46.504,46.501,46.5029555,46.505};const double lon[]={-84.378,-84.325,-84.35210155,-84.31};
  const char *names[]={"PREVIEW LAKER A","PREVIEW CARGO B","PREVIEW VESSEL C","PREVIEW TUG D"};
  for(unsigned i=0;i<4;i++){maritime_vessel_t *v=&demo.vessels[i];v->mmsi=316999991+i;snprintf(v->name,sizeof(v->name),"%s",names[i]);v->latitude=lat[i];v->longitude=lon[i];v->ship_type=i==3?31:70;v->heading=i%2?270:90;v->speed_knots=i<2?8.2f:i==2?0:2.1f;v->navigation_status=i==2?5:0;v->position_received_at_utc=t-42-i*16;}
  waterway_detail_open(0,&demo,t);char path[512];snprintf(path,sizeof(path),"%s-soo-pilot.png",argv[1]);snapshot(lv_layer_top(),path);
  lv_obj_t *plus=find(lv_layer_top(),"+");assert(plus);lv_obj_send_event(lv_obj_get_parent(plus),LV_EVENT_SHORT_CLICKED,NULL);snprintf(path,sizeof(path),"%s-soo-2x.png",argv[1]);snapshot(lv_layer_top(),path);lv_obj_t *reset=find(lv_layer_top(),"Reset");assert(reset);lv_obj_send_event(lv_obj_get_parent(reset),LV_EVENT_SHORT_CLICKED,NULL);
  // A real OSM lock centroid is co-registered with the displayed map and AIS.
  lv_obj_t *map=find_detail_map(lv_layer_top());assert(map);lv_area_t a;lv_obj_get_coords(map,&a);int x=(int)lround((-84.35210155+84.405)/.105*583);double north=log(tan(3.141592653589793/4+46.526*3.141592653589793/360)),south=log(tan(3.141592653589793/4+46.481*3.141592653589793/360)),at=log(tan(3.141592653589793/4+46.5029555*3.141592653589793/360));int y=(int)lround((north-at)/(north-south)*359);
  input_step(a.x1+x,a.y1+y,LV_INDEV_STATE_PRESSED);input_step(a.x1+x,a.y1+y,LV_INDEV_STATE_RELEASED);assert(contains(lv_layer_top(),"316999993"));lv_obj_clean(lv_layer_top());
 }
 if(argc>1){
  for(unsigned region=0;region<5;region++){
   maritime_snapshot_t sample={0};sample.vessel_count=4;int64_t t=time(NULL);const waterway_map_t *m=&waterway_maps[region];
   for(unsigned i=0;i<4;i++){maritime_vessel_t *v=&sample.vessels[i];v->mmsi=316888881+i;v->latitude=waterway_preview_points[region][i][0];v->longitude=waterway_preview_points[region][i][1];v->ship_type=i==3?31:70;v->heading=90;v->speed_knots=i<2?8.2f:i==2?0:2.1f;v->navigation_status=i==2?5:0;v->position_received_at_utc=t-42-i*16;snprintf(v->name,sizeof(v->name),"PREVIEW VESSEL %c",'A'+i);}
   waterway_detail_open(region,&sample,t);char path[512];snprintf(path,sizeof(path),"%s-detailed-%u.png",argv[1],region);snapshot(lv_layer_top(),path);
   char initial[64];snprintf(initial,sizeof(initial),"%dx",m->initial_zoom);assert(contains(lv_layer_top(),initial));
   lv_obj_t *map=find_detail_map(lv_layer_top());assert(map);lv_area_t area;lv_obj_get_coords(map,&area);
   // Touch a mapped centerline observation through the actual native input path.
   double n=log(tan(3.141592653589793/4+m->north*3.141592653589793/360)),south=log(tan(3.141592653589793/4+m->south*3.141592653589793/360)),lat=sample.vessels[1].latitude,lon=sample.vessels[1].longitude,at=log(tan(3.141592653589793/4+lat*3.141592653589793/360));
   int fx=(int)lround(((m->focus_lon-m->west)/(m->east-m->west)-.5)*584*m->initial_zoom+292),fy=(int)lround(((n-log(tan(3.141592653589793/4+m->focus_lat*3.141592653589793/360)))/(n-south)-.5)*360*m->initial_zoom+180);
   int px=m->initial_zoom>1?292-fx:0,py=m->initial_zoom>1?180-fy:0;
   int x=(int)lround(((lon-m->west)/(m->east-m->west)-.5)*584*m->initial_zoom+292+px),y=(int)lround(((n-at)/(n-south)-.5)*360*m->initial_zoom+180+py);
   assert(x>=0&&x<584&&y>=0&&y<360);input_step(area.x1+x,area.y1+y,LV_INDEV_STATE_PRESSED);input_step(area.x1+x,area.y1+y,LV_INDEV_STATE_RELEASED);assert(contains(lv_layer_top(),"316888882"));lv_obj_t *profile=lv_obj_get_child(lv_layer_top(),-1);lv_obj_send_event(close_button(profile),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),initial));
   lv_obj_t *minus=find(lv_layer_top(),"−");assert(minus);for(unsigned k=0;k<3;k++)lv_obj_send_event(lv_obj_get_parent(minus),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),"1x"));
   snprintf(path,sizeof(path),"%s-region-%u.png",argv[1],region);snapshot(lv_layer_top(),path);
   lv_obj_t *reset=find(lv_layer_top(),"Reset");assert(reset);lv_obj_send_event(lv_obj_get_parent(reset),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),initial));
   if(getenv("MC_SHARP_MAP_ROOT")){lv_obj_t *plus=find(lv_layer_top(),"+");lv_obj_t *minus=find(lv_layer_top(),"−");for(unsigned k=0;k<3;k++)lv_obj_send_event(lv_obj_get_parent(minus),LV_EVENT_SHORT_CLICKED,NULL);for(unsigned z=1;z<=4;z*=2){if(z>1)lv_obj_send_event(lv_obj_get_parent(plus),LV_EVENT_SHORT_CLICKED,NULL);snprintf(path,sizeof(path),"%s-waterway-%u-%ux.png",argv[1],region,z);snapshot(lv_layer_top(),path);}lv_obj_send_event(lv_obj_get_parent(reset),LV_EVENT_SHORT_CLICKED,NULL);}
   lv_obj_t *notice=find(lv_layer_top(),"Notices");lv_obj_send_event(lv_obj_get_parent(notice),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),"NOT CONNECTED"));lv_obj_t *traffic=find(lv_layer_top(),"Traffic");lv_obj_send_event(lv_obj_get_parent(traffic),LV_EVENT_SHORT_CLICKED,NULL);assert(contains(lv_layer_top(),initial));lv_obj_clean(lv_layer_top());
  }
 }
 if(argc>1){
  lv_obj_clean(lv_screen_active());ed_connectivity(true,NULL);lv_obj_t *screen=lv_screen_active();lv_obj_t *src=maritime_live_header(screen,NULL,true);maritime_live_create(screen,src,NULL);
  int64_t at=1796832000;memset(&r,0,sizeof(r));r.status=MARITIME_CURRENT;r.snapshot.provider_connected=true;r.snapshot.generated_at_utc=at;r.snapshot.vessel_count=40;
  const double lat[]={45.10,47.15,46.8,44.2,43.5,44.65,42.0,42.3,43.65};const double lon[]={-83.0,-88.5,-87.0,-87.05,-87.0,-82.75,-81.25,-80.4,-77.8};
  for(unsigned i=0;i<40;i++){maritime_vessel_t *v=&r.snapshot.vessels[i];*v=(maritime_vessel_t){.mmsi=316123400+i,.latitude=lat[i%9]+(i/9)*.015,.longitude=lon[i%9]+(i/9)*.025,.speed_knots=i<16?10:NAN,.course=123,.heading=123,.navigation_status=i<16?0:i<24?1:i<34?5:15,.ship_type=70,.length_m=220,.position_received_at_utc=at-8};snprintf(v->name,sizeof(v->name),"FIXTURE VESSEL %u",i);}
  strcpy(r.snapshot.vessels[0].name,"ALGOMA COMPASS");r.snapshot.waterways[0].valid=true;r.snapshot.waterways[0].level_m_igld85=183.2;r.snapshot.waterways[0].level_observed_at_utc=at-60;
  maritime_live_update(&r,at);char path[640];snprintf(path,sizeof(path),"%s-reference.png",argv[1]);snapshot(screen,path);
  unsigned stable=objects(screen);maritime_live_update(&r,at+5);assert(stable==objects(screen));snprintf(path,sizeof(path),"%s-refreshed.png",argv[1]);snapshot(screen,path);
  /* All five lake destinations remain available without a second control row. */
  const char *lake_labels[]={"Superior","Michigan","Huron","Erie","Ontario"};
  for(unsigned i=0;i<5;i++){lv_obj_t *l=find(screen,lake_labels[i]);assert(l);lv_obj_send_event(l,LV_EVENT_SHORT_CLICKED,NULL);assert(contains(screen,"REGIONAL AIS SAMPLE"));lv_obj_t *close=find(screen,"CLOSE");assert(close);lv_obj_send_event(lv_obj_get_parent(close),LV_EVENT_SHORT_CLICKED,NULL);}
  r.status=MARITIME_CACHED;maritime_live_update(&r,at+12);snprintf(path,sizeof(path),"%s-cached.png",argv[1]);snapshot(screen,path);
  strcpy(r.snapshot.vessels[0].name,"VERY LONG VESSEL NAME FOR A SMALL REGION");maritime_live_update(&r,at+18);snprintf(path,sizeof(path),"%s-long.png",argv[1]);snapshot(screen,path);
  r.status=MARITIME_ERROR;r.snapshot.vessel_count=0;maritime_live_update(&r,at+25);snprintf(path,sizeof(path),"%s-empty.png",argv[1]);snapshot(screen,path);
  lv_obj_clean(screen);src=maritime_live_header(screen,NULL,true);maritime_live_create(screen,src,NULL);r.status=MARITIME_CURRENT;r.snapshot.vessel_count=40;maritime_live_update(&r,at+30);assert(contains(screen,"40 DISPLAYED"));snprintf(path,sizeof(path),"%s-reopened.png",argv[1]);snapshot(screen,path);
  lv_obj_clean(screen);
 }
 puts("Live Maritime PASS: expiry, static-only rejection, cache/offline, clock, sentinel values, pooled updates and teardown.");
 assert(vessel_art_classify(70,250)==VESSEL_ART_CARGO&&vessel_art_classify(0,250)==VESSEL_ART_UNKNOWN&&vessel_art_classify(80,250)==VESSEL_ART_TANKER&&vessel_art_classify(31,20)==VESSEL_ART_TUG&&vessel_art_classify(60,100)==VESSEL_ART_PASSENGER&&vessel_art_classify(36,12)==VESSEL_ART_SAIL&&vessel_art_classify(30,20)==VESSEL_ART_UNKNOWN);
 sharp_map_host_stop();lv_deinit();return 0;
}
