#include "sharp_map.h"
#include "signal_observatory.h"
#include "reach_dot_draw.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static lv_point_t pointer_point;
static lv_indev_state_t pointer_state=LV_INDEV_STATE_RELEASED;
static void pointer_read(lv_indev_t *in,lv_indev_data_t *data){(void)in;data->point=pointer_point;data->state=pointer_state;}
static void pointer_event(lv_indev_t *in,int x,int y,bool pressed){pointer_point=(lv_point_t){x,y};pointer_state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;lv_tick_inc(25);lv_indev_read(in);}
static unsigned clicks,draws;
static void action(lv_event_t *e){(void)e;clicks++;}
static void drawn(lv_event_t *e){(void)e;draws++;}
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{(void)a;(void)p;lv_display_flush_ready(d);}
static unsigned objects(lv_obj_t *o)
{unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=objects(lv_obj_get_child(o,i));return n;}
static void bounds(lv_obj_t *o,lv_obj_t *scroller)
{
    if(lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return;
    lv_area_t a;lv_obj_get_coords(o,&a);
    if(a.x1<0||a.x2>=1024||a.y1<0||a.y2>=600)fprintf(stderr,"Bounds %d,%d..%d,%d %s\n",a.x1,a.y1,a.x2,a.y2,lv_obj_check_type(o,&lv_label_class)?lv_label_get_text(o):"object");
    assert(a.x1>=0&&a.x2<1024&&a.y1>=0&&a.y2<600);
    if(o==scroller)return; /* Pooled offscreen rows intentionally extend below viewport. */
    for(unsigned i=0;i<lv_obj_get_child_count(o);i++)bounds(lv_obj_get_child(o,i),scroller);
}
static void screenshot(lv_obj_t *screen,const char *filename)
{
    if(getenv("MC_SHARP_MAP_ROOT"))sharp_map_host_settle(12000);
    lv_draw_buf_t *shot=lv_snapshot_take(screen,LV_COLOR_FORMAT_ARGB8888);assert(shot);
    uint8_t *rgba=malloc(1024*600*4);assert(rgba);
    for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++) {
        const uint8_t *p=shot->data+y*shot->header.stride+x*4;uint8_t *out=rgba+(y*1024+x)*4;
        out[0]=p[2];out[1]=p[1];out[2]=p[0];out[3]=255;
    }
    unsigned char *png=NULL;size_t size=0;assert(lodepng_encode32(&png,&size,rgba,1024,600)==0);
    FILE *f=fopen(filename,"wb");assert(f);assert(fwrite(png,1,size,f)==size);assert(fclose(f)==0);
    free(png);free(rgba);lv_draw_buf_destroy(shot);
}
int main(int argc,char **argv)
{
    lv_init();lv_display_t *display=lv_display_create(1024,600);static uint32_t pixels[1024*24];
    lv_display_set_buffers(display,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(display,flush);
    lv_indev_t *input=lv_indev_create();lv_indev_set_type(input,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(input,pointer_read);
    FILE *f=fopen(SIGNAL_TEST_MAP_PATH,"rb");assert(f);assert(fseek(f,0,SEEK_END)==0);long length=ftell(f);assert(length>0&&length<512*1024);rewind(f);
    uint8_t *map_data=malloc((size_t)length);assert(map_data);assert(fread(map_data,1,(size_t)length,f)==(size_t)length);assert(fclose(f)==0);
    lv_image_dsc_t map={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=512,.h=256},.data_size=(uint32_t)length,.data=map_data};
    static signal_reach_snapshot_t snapshot;
    const char *calls[]={"VK3TEST","ZL1TEST","JA1TEST","PY2TEST","DL1TEST","W1TEST","VE3TEST","G4TEST","ZS1TEST","VU2TEST","EA3TEST","K7TEST"};
    const char *countries[]={"Australia","NZ","Japan","Brazil","Germany","USA","Canada","UK","S Africa","India","Spain","USA"};
    const float lat[]={-37,-41,35,-23,51,42,50,55,-30,20,41,46};
    const float lon[]={144,174,139,-46,10,-83,-110,-3,25,78,2,-122};
    const unsigned band[]={5,5,6,7,5,3,3,1,9,5,4,10};
    const unsigned counts[]={0,1,0,2,1,4,1,1,0,1,1};
    const unsigned regions[]={3,1,3,2,1,2};
    const char *bands[]={"160m","80m","60m","40m","30m","20m","17m","15m","12m","10m","6m"};
    for(unsigned cycle=0;cycle<20;cycle++) {
        memset(&snapshot,0,sizeof(snapshot));snapshot.schema_version=1;snapshot.receiver_count=12;snapshot.total_reports=27;
        strcpy(snapshot.callsign,"KF8EFV");
        for(unsigned i=0;i<12;i++) {
            signal_reach_spot_t *spot=&snapshot.spots[i];snprintf(spot->receiver,sizeof(spot->receiver),"%s",calls[i]);
            spot->latitude=lat[i];spot->longitude=lon[i];spot->band_index=band[i];spot->snr=(int16_t)(-5-(int)i*2);
        }
        signal_observatory_t view;signal_observatory_create(&view,"KF8EFV",true,&map,&snapshot,action,action,action);
        lv_obj_t *screen=lv_screen_active();lv_label_set_text(view.source,"PSK REPORTER / PREVIEW FIXTURE / LAST 30 MIN");
        lv_label_set_text(view.receivers,"12");lv_label_set_text(view.refresh,"NEXT REFRESH  02:18");
        signal_observatory_histogram(&view,counts,4,27);
        for(unsigned i=0;i<6;i++){char s[8];snprintf(s,sizeof(s),"%u",regions[i]);lv_label_set_text(view.regions[i],s);}
        lv_obj_add_flag(view.list_message,LV_OBJ_FLAG_HIDDEN);lv_label_set_text(view.empty,"");
        for(unsigned i=0;i<12;i++) {
            char name[32];snprintf(name,sizeof(name),"%02u  %s",i+1,calls[i]);
            signal_observatory_row(&view,i,name,countries[i],bands[band[i]],i==3?"FT4":"FT8",9912-i*481,-18+(int)i,band[i]);
        }
        lv_obj_update_layout(screen);bounds(screen,view.list_scroll);
        assert(lv_obj_get_width(view.map_overlay)==SIGNAL_MAP_WIDTH&&lv_obj_get_height(view.map_overlay)==SIGNAL_MAP_HEIGHT);
        assert(lv_obj_get_parent(view.map_image)==view.map_clip);
        assert(lv_image_get_scale_x(view.map_image)>256&&abs(lv_image_get_scale_x(view.map_image)-lv_image_get_scale_y(view.map_image))<=1);
        for(unsigned i=0;i<11;i++)assert(lv_color_eq(lv_obj_get_style_bg_color(view.bars[i],0),lv_color_hex(signal_observatory_band_color(i))));
        for(unsigned i=0;i<12;i++)assert(lv_color_eq(lv_obj_get_style_bg_color(view.rows[i].dot,0),lv_color_hex(signal_observatory_band_color(band[i]))));
        lv_obj_t *buttons[]={view.menu,view.settings};
        assert(!view.station);assert(lv_obj_has_flag(view.settings,LV_OBJ_FLAG_CLICKABLE));
        for(unsigned i=0;i<2;i++){assert(lv_obj_get_height(buttons[i])>=44);lv_obj_send_event(buttons[i],LV_EVENT_SHORT_CLICKED,NULL);}
        const float distances[]={0,123,999,1000,9056,12500,NAN};
        for(unsigned q=0;q<7;q++){signal_observatory_farthest(&view,distances[q]);lv_obj_update_layout(screen);assert(lv_obj_get_x(view.farthest)>=0&&lv_obj_get_x(view.farthest_unit)+lv_obj_get_width(view.farthest_unit)<=210);assert(!strcmp(lv_label_get_text(view.farthest_unit),"mi"));lv_font_glyph_dsc_t glyph;assert(lv_font_get_glyph_dsc(lv_obj_get_style_text_font(view.farthest_unit,0),&glyph,'m','i')&&!glyph.is_placeholder);}
        const radio_spots_status_t states[]={RADIO_SPOTS_CURRENT,RADIO_SPOTS_LOADING,RADIO_SPOTS_RATE_LIMITED,RADIO_SPOTS_ERROR,RADIO_SPOTS_CACHED,RADIO_SPOTS_IDLE};
        signal_observatory_identity(&view,"LONGCALLSIGN/P");
        for(unsigned q=0;q<6;q++){signal_observatory_freshness(&view,states[q],q!=5,1770000000,1770000300,1770000050,true);lv_obj_update_layout(screen);lv_area_t a,b;lv_obj_get_coords(view.call_label,&a);lv_obj_get_coords(view.source,&b);assert(a.x2<b.x1&&b.x2<962);}
        signal_observatory_row(&view,11,"VERY-LONG-RECEIVER/P","United States of America","160m","FT8",12500,-123,0);
        signal_observatory_identity(&view,"KF8EFV");
        signal_observatory_farthest(&view,9056);
        unsigned n=objects(screen);assert(n<280);
        lv_obj_add_event_cb(view.map_overlay,drawn,LV_EVENT_DRAW_MAIN,NULL);lv_refr_now(display);unsigned before=draws;
        lv_label_set_text(view.refresh,"NEXT REFRESH  02:17");lv_refr_now(display);assert(draws==before);
        lv_obj_scroll_to_y(view.list_scroll,136,LV_ANIM_OFF);lv_refr_now(display);lv_obj_scroll_to_y(view.list_scroll,0,LV_ANIM_OFF);
        if(cycle==0&&argc>1)screenshot(screen,argv[1]);
        for(unsigned i=0;i<100;i++)signal_observatory_histogram(&view,counts,4,27);
        assert(objects(screen)==n);
        lv_label_set_text(view.source,"PSK REPORTER / CACHED - 2026-11-07 12:34 UTC");
        if(cycle==0&&argc>3)screenshot(screen,argv[3]);
        lv_label_set_text(view.receivers,"512+");
        unsigned dense[11]={512};signal_observatory_histogram(&view,dense,512,65535);
        for(unsigned i=0;i<6;i++){lv_obj_set_style_text_font(view.regions[i],&lv_font_montserrat_20,0);lv_label_set_text(view.regions[i],"512");}
        lv_obj_update_layout(screen);bounds(screen,view.list_scroll);
        snapshot.receiver_count=SIGNAL_REACH_MAX; /* renderer stays bounded even at service limit */
        for(unsigned i=12;i<SIGNAL_REACH_MAX;i++){snapshot.spots[i]=snapshot.spots[i%12];snapshot.spots[i].longitude+=(float)(i%10)*.1f;}
        unsigned dense_counts[11]={0};for(unsigned i=0;i<SIGNAL_REACH_MAX;i++) {
            signal_reach_spot_t *p=&snapshot.spots[i];p->band_index=i%11;p->snr=i%2?INT16_MIN:INT16_MAX;
            p->latitude=i<256?30+(i%16)*1.6f:40+(i%16)*.8f;
            p->longitude=i<256?-124+(i/16)*2.8f:-12+((i-256)/16)*2.2f;dense_counts[p->band_index]++;
        }
        signal_observatory_histogram(&view,dense_counts,47,1024);lv_label_set_text(view.receivers,"512");
        const char *regional[]={"256","0","256","0","0","0"};for(unsigned i=0;i<6;i++)lv_label_set_text(view.regions[i],regional[i]);
        lv_label_set_text(view.source,"PSK REPORTER / DENSE PREVIEW FIXTURE / 512 RECEIVERS");
        if(!cycle&&argc>1){char path[600];snprintf(path,sizeof(path),"%s-dense.png",argv[1]);screenshot(screen,path);}
        if(!cycle&&argc>1){unsigned reports=snapshot.total_reports,receivers=snapshot.receiver_count;
            lv_obj_send_event(view.zoom_in,LV_EVENT_SHORT_CLICKED,NULL);assert(view.viewport.zoom==2);
            char path[600];snprintf(path,sizeof(path),"%s-2x.png",argv[1]);screenshot(screen,path);
            lv_obj_send_event(view.zoom_in,LV_EVENT_SHORT_CLICKED,NULL);assert(view.viewport.zoom==4);
            snprintf(path,sizeof(path),"%s-4x.png",argv[1]);screenshot(screen,path);
            clock_t render_start=clock();for(unsigned f=0;f<30;f++){lv_obj_invalidate(view.map_clip);lv_refr_now(display);}
            printf("4x host native render average %.3f ms / 512 reports\n",(double)(clock()-render_start)*1000/CLOCKS_PER_SEC/30);
            float before_x=view.viewport.x;
            pointer_event(input,340,400,true);assert(view.dragging);
            pointer_event(input,384,390,true);assert(view.viewport.x<before_x);
            pointer_event(input,384,390,false);assert(!view.dragging);
            pointer_event(input,160,280,true);pointer_event(input,560,480,true);pointer_event(input,560,480,false);
            pointer_event(input,160,280,true);pointer_event(input,360,330,true);pointer_event(input,360,330,false);
            snprintf(path,sizeof(path),"%s-4x-pan.png",argv[1]);screenshot(screen,path);
            reach_viewport_pan(&view.viewport,500,100);lv_obj_send_event(view.zoom_out,LV_EVENT_SHORT_CLICKED,NULL);
            assert(view.viewport.zoom==2&&reports==snapshot.total_reports&&receivers==snapshot.receiver_count);
            lv_obj_send_event(view.zoom_out,LV_EVENT_SHORT_CLICKED,NULL);assert(view.viewport.zoom==1);lv_obj_send_event(view.world_reset,LV_EVENT_SHORT_CLICKED,NULL);
            if(getenv("MC_SHARP_MAP_ROOT"))for(unsigned region=0;region<2;region++)for(unsigned z=1;z<=4;z*=2){
                view.viewport.x=((region?10:-95)+180)/360.*575;view.viewport.y=(90-(region?52:43))/180.*287;
                view.viewport.zoom=z==1?2:z/2;lv_obj_send_event(z==1?view.zoom_out:view.zoom_in,LV_EVENT_SHORT_CLICKED,NULL);
                assert(view.viewport.zoom==z);snprintf(path,sizeof(path),"%s-%s-%ux.png",argv[1],region?"europe":"na",z);screenshot(screen,path);
                assert(reports==snapshot.total_reports&&receivers==snapshot.receiver_count);
            }
            lv_obj_send_event(view.world_reset,LV_EVENT_SHORT_CLICKED,NULL);

        }
        snapshot.spots[30].latitude=NAN;lv_obj_invalidate(view.map_overlay);lv_refr_now(display);assert(objects(screen)==n);
        snapshot.schema_version=0;lv_label_set_text(view.empty,"NO SAVED RECEPTION DATA\nPSK REPORTER IS RATE LIMITED\nTHE PANEL WILL RETRY AUTOMATICALLY");
        for(unsigned i=0;i<12;i++)lv_obj_add_flag(view.rows[i].box,LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(view.list_message,LV_OBJ_FLAG_HIDDEN);lv_obj_update_layout(screen);bounds(screen,view.list_scroll);
        if(cycle==0&&argc>2) {
            /* A fresh no-cache view, not a fabricated loss of valid cached data. */
            lv_obj_clean(screen);
            signal_observatory_create(&view,"KF8EFV",true,&map,&snapshot,action,action,action);
            lv_label_set_text(view.source,"PSK REPORTER / RATE LIMITED / PREVIEW FIXTURE");
            lv_label_set_text(view.empty,"NO SAVED RECEPTION DATA\nPSK REPORTER IS RATE LIMITED\nTHE PANEL WILL RETRY AUTOMATICALLY");
            lv_label_set_text(view.list_message,"Receiver records will appear here after the first successful update.");
            screenshot(screen,argv[2]);
        }
        lv_obj_clean(screen);
    }
    assert(clicks==40);sharp_map_host_stop();lv_deinit();free(map_data);
    puts("Signal Observatory PASS: native bounds, shared band colors, 634x336 map, clipped draw, countdown isolation, 512 points, pooled rows, controls, cache/empty and 20 lifecycle cycles");
}
