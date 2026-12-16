#include "ham_observatory.h"
#include "editorial_widgets.h"
#include "ui_theme.h"
#include "weather_locked_art.h"
#include "signal_observatory.h"
#include "src/libs/lodepng/lodepng.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "src/misc/cache/instance/lv_image_header_cache.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned actions,metrics[11],saves,refreshes;
static uint8_t saved_mask;
static int64_t radio_spots_rendered_at;
uint8_t radio_spots_service_mode_mask(void){return saved_mask;}
esp_err_t radio_spots_service_set_mode_mask(uint8_t mask){saved_mask=mask;saves++;return ESP_OK;}
static void refresh_radio_spots_dashboard(lv_timer_t *t){(void)t;refreshes++;}
#include "mode_controller.inc"
static void action(lv_event_t *e){(void)e;actions++;}
static void metric(lv_event_t *e){unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);assert(i<11);metrics[i]++;}
static uint32_t framebuffer[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{
    unsigned width=(unsigned)(a->x2-a->x1+1);
    for(int y=a->y1;y<=a->y2;y++)memcpy(framebuffer+y*1024+a->x1,p+(y-a->y1)*width*4,width*4);
    lv_display_flush_ready(d);
}
static unsigned objects(lv_obj_t *o){unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=objects(lv_obj_get_child(o,i));return n;}
static void touchbuttons(lv_obj_t *o)
{
    if(lv_obj_check_type(o,&lv_button_class)&&lv_obj_has_flag(o,LV_OBJ_FLAG_CLICKABLE)&&!lv_obj_has_flag(o,LV_OBJ_FLAG_CHECKABLE)) {
        assert(lv_obj_get_height(o)>=44);unsigned before=actions;lv_obj_send_event(o,LV_EVENT_SHORT_CLICKED,NULL);assert(actions==before+1);
    }
    for(unsigned i=0;i<lv_obj_get_child_count(o);i++)touchbuttons(lv_obj_get_child(o,i));
}
static void bounds(lv_obj_t *o,lv_obj_t *scroll)
{
    if(lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN))return;
    lv_area_t a;lv_obj_get_coords(o,&a);
    if(a.x1<0||a.y1<0||a.x2>=1024||a.y2>=600)fprintf(stderr,"bounds %d,%d..%d,%d %s\n",a.x1,a.y1,a.x2,a.y2,lv_obj_check_type(o,&lv_label_class)?lv_label_get_text(o):"object");
    assert(a.x1>=0&&a.y1>=0&&a.x2<1024&&a.y2<600);
    if(o==scroll)return;
    for(unsigned i=0;i<lv_obj_get_child_count(o);i++)bounds(lv_obj_get_child(o,i),scroll);
}
static void shot(const char *directory,const char *name)
{
    char path[512];snprintf(path,sizeof(path),"%s/%s.png",directory,name);
    lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());
    uint8_t *rgba=malloc(1024*600*4);assert(rgba);
    for(unsigned y=0;y<600;y++)for(unsigned x=0;x<1024;x++){
        const uint8_t *s=(const uint8_t *)(framebuffer+y*1024+x);uint8_t *d=rgba+(y*1024+x)*4;d[0]=s[2];d[1]=s[1];d[2]=s[0];d[3]=255;
    }
    unsigned char *png=NULL;size_t n=0;assert(!lodepng_encode32(&png,&n,rgba,1024,600));FILE *f=fopen(path,"wb");assert(f);assert(fwrite(png,1,n,f)==n);fclose(f);free(png);free(rgba);
}
static bool has_art(lv_obj_t *o,const lv_image_dsc_t *src){if(lv_obj_check_type(o,&lv_image_class)&&lv_image_get_src(o)==src)return true;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)if(has_art(lv_obj_get_child(o,i),src))return true;return false;}
static void check(lv_obj_t *scroll)
{
    lv_obj_update_layout(lv_screen_active());bounds(lv_screen_active(),scroll);assert(objects(lv_screen_active())<230);
    lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());
    unsigned menu=0,wifi=0;
    for(unsigned y=8;y<65;y++)for(unsigned x=20;x<70;x++)if((framebuffer[y*1024+x]&0xFFFFFF)==UI_ICON||(framebuffer[y*1024+x]&0xFFFFFF)==UI_TEXT)menu++;
    for(unsigned y=8;y<65;y++)for(unsigned x=950;x<1018;x++)if((framebuffer[y*1024+x]&0xFFFFFF)==UI_ICON||(framebuffer[y*1024+x]&0xFFFFFF)==UI_TEXT)wifi++;
    if(has_art(lv_screen_active(),&wx_art_menu))assert(has_art(lv_screen_active(),&wx_art_wifi));else assert(menu>=200&&wifi>=100);

}
int main(int argc,char **argv)
{
    assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t buffer[1024*24];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
    const char *values[]={"12","8","1482","6.0","36","720","2202","8","1","247","18"};
    for(unsigned cycle=0;cycle<20;cycle++){
        pota_observatory_t p;pota_observatory_create(&p,"K1TEST","PREVIEW OPERATOR","HUNTER / ACTIVATOR",values,metric,action,action,action);
        assert(lv_obj_check_type(p.values[7],&lv_label_class));assert(!strcmp(lv_label_get_text(p.values[8]),"1"));
        lv_label_set_text(p.values[7],"340");ed_fit(p.values[7]);
        lv_label_set_text(p.source,"POTA PROFILE / PREVIEW FIXTURE");check(NULL);touchbuttons(lv_screen_active());if(!cycle)shot(argv[1],"my-pota-preview");
        for(unsigned i=0;i<11;i++){assert(lv_obj_get_height(p.metrics[i])>=44);assert(!lv_obj_has_flag(p.metrics[i],LV_OBJ_FLAG_EVENT_BUBBLE));lv_obj_send_event(p.metrics[i],LV_EVENT_SHORT_CLICKED,NULL);}
        unsigned count=objects(lv_screen_active());for(unsigned i=0;i<100;i++)lv_label_set_text(p.source,i%2?"POTA PROFILE / LIVE":"POTA PROFILE / CACHED - 2026-11-07 12:34 UTC");assert(objects(lv_screen_active())==count);
        lv_obj_clean(lv_screen_active());const char *missing[11];for(unsigned i=0;i<11;i++)missing[i]="--";
        pota_observatory_create(&p,"LONGCALLSIGN/P","A VERY LONG OPERATOR NAME WITH TWO SURNAMES","POTA HUNTER",missing,metric,action,action,action);lv_label_set_text(p.source,"POTA PROFILE / OFFLINE / PREVIEW FIXTURE");check(NULL);if(!cycle)shot(argv[1],"my-pota-missing-preview");lv_obj_clean(lv_screen_active());
        saved_mask=0x0B;
        band_observatory_t b;band_observatory_create(&b,saved_mask,radio_mode_changed,action,action);lv_label_set_text(b.source,"PSK REPORTER / PREVIEW FIXTURE / LAST HOUR");lv_label_set_text(b.total,"444");lv_label_set_text(b.summary,"444 MATCHING SPOTS / RETURNED LAST-HOUR FEED (MAX 500)");
        const unsigned n[]={1,12,3,75,42,161,58,46,24,18,4};
        for(unsigned i=0;i<11;i++){char text[64];snprintf(text,sizeof(text),"%u",n[i]);lv_label_set_text(b.counts[i],text);snprintf(text,sizeof(text),"%u km K%uTEST",320+i*1480,i);lv_label_set_text(b.farthest[i],text);lv_bar_set_value(b.bars[i],n[i]*100/161,LV_ANIM_OFF);assert(lv_color_eq(lv_obj_get_style_bg_color(b.bars[i],LV_PART_INDICATOR),lv_color_hex(signal_observatory_band_color(i))));}
        lv_obj_update_layout(lv_screen_active());
        for(unsigned i=0;i<8;i++){assert(lv_obj_has_state(b.modes[i],LV_STATE_CHECKED)==((0x0B&(1U<<i))!=0));assert(lv_obj_get_height(b.modes[i])>=44);}
        check(NULL);touchbuttons(lv_screen_active());if(!cycle)shot(argv[1],"band-activity-preview");count=objects(lv_screen_active());
        for(unsigned i=0;i<8;i++) {
            uint8_t before=saved_mask;lv_obj_add_state(b.modes[i],LV_STATE_CHECKED);lv_obj_send_event(b.modes[i],LV_EVENT_VALUE_CHANGED,NULL);assert(saved_mask==(before|(1U<<i)));
        }
        for(unsigned i=1;i<8;i++){lv_obj_remove_state(b.modes[i],LV_STATE_CHECKED);lv_obj_send_event(b.modes[i],LV_EVENT_VALUE_CHANGED,NULL);}
        assert(saved_mask==1);unsigned writes=saves;lv_obj_remove_state(b.modes[0],LV_STATE_CHECKED);lv_obj_send_event(b.modes[0],LV_EVENT_VALUE_CHANGED,NULL);
        assert(saved_mask==1&&saves==writes&&lv_obj_has_state(b.modes[0],LV_STATE_CHECKED));assert(lv_obj_has_flag(lv_obj_get_child(b.modes[0],2),LV_OBJ_FLAG_HIDDEN)==false);
        for(unsigned i=0;i<11;i++){lv_bar_set_value(b.bars[i],0,LV_ANIM_OFF);lv_label_set_text(b.counts[i],"0");lv_label_set_text(b.farthest[i],"--");}lv_label_set_text(b.total,"0");lv_label_set_text(b.summary,"0 MATCHING SPOTS / CACHED DETAIL SAMPLE");check(NULL);assert(objects(lv_screen_active())==count);if(!cycle)shot(argv[1],"band-activity-empty-preview");lv_obj_clean(lv_screen_active());
        contact_observatory_t c;contact_observatory_create(&c,action,action,action,action);lv_label_set_text(c.source,"WSJT-X / PREVIEW FIXTURE / LOCAL MULTICAST");contact_observatory_callsign(c.call,"DL1TEST");lv_label_set_text(c.name,"PREVIEW OPERATOR");lv_label_set_text(c.country,"Germany");lv_label_set_text(c.city,"Berlin");lv_label_set_text(c.activity,"RECEIVING");lv_obj_set_style_text_color(c.activity,lv_color_hex(0x39D98A),0);lv_obj_set_style_bg_color(c.dot,lv_color_hex(0x39D98A),0);lv_label_set_text(c.history,"6 QSOs / 2 confirmed");lv_label_set_text(c.footer,"LOCAL STATION K1TEST / GRID FN42 / LISTENER 239.255.0.0 : 2237");
        const char *radio[]={"FT8","14.074000 MHz","JO62","4246 MI"};for(unsigned i=0;i<4;i++)lv_label_set_text(c.radio[i],radio[i]);
        for(unsigned i=0;i<3;i++){lv_obj_t *stripe=lv_obj_create(c.flag);lv_obj_remove_style_all(stripe);lv_obj_set_pos(stripe,0,i*11);lv_obj_set_size(stripe,64,12);lv_obj_set_style_bg_opa(stripe,LV_OPA_COVER,0);lv_obj_set_style_bg_color(stripe,lv_color_hex(i==0?0x111111:i==1?0xD62828:0xFFCE32),0);}
        lv_obj_t *photo=lv_label_create(c.photo);lv_label_set_text(photo,"PROFILE PHOTO\nNOT AVAILABLE");lv_obj_set_style_text_color(photo,lv_color_hex(0xA3B9CD),0);lv_obj_set_style_text_align(photo,LV_TEXT_ALIGN_CENTER,0);lv_obj_center(photo);
        for(unsigned i=0;i<HAM_CONTACT_RECENT_MAX;i++){char text[64];snprintf(text,sizeof(text),"2026-10-%02u  18:42 UTC",24-i);lv_label_set_text(c.dates[i],text);lv_label_set_text(c.details[i],i%2?"40m / FT8":"20m / FT4");lv_label_set_text(c.confirmed[i],i<2?"CONFIRMED":"LOGGED");lv_obj_remove_flag(c.rows[i],LV_OBJ_FLAG_HIDDEN);}
        check(c.scroll);touchbuttons(lv_screen_active());if(!cycle)shot(argv[1],"contact-lookup-preview");count=objects(lv_screen_active());
        for(unsigned i=0;i<100;i++){lv_label_set_text(c.activity,i%2?"TRANSMITTING":"MONITORING");lv_label_set_text(c.source,i%2?"WSJT-X / LIVE LOCAL MULTICAST":"WSJT-X / LISTENER RETRYING");}assert(objects(lv_screen_active())==count);
        lv_obj_scroll_to_y(c.scroll,150,LV_ANIM_OFF);lv_obj_update_layout(lv_screen_active());assert(lv_obj_get_scroll_y(c.scroll)>0);lv_obj_scroll_to_y(c.scroll,0,LV_ANIM_OFF);
        contact_observatory_callsign(c.call,"VK100VERYLONG/P");lv_label_set_text(c.name,"A VERY LONG MULTI-PART OPERATOR NAME");lv_label_set_text(c.country,"A LONG COUNTRY LABEL");lv_label_set_text(c.city,"A very long city / province / region");lv_label_set_text(c.history,"Local logbook unavailable\nWorked status unknown");
        for(unsigned i=0;i<HAM_CONTACT_RECENT_MAX;i++)lv_obj_add_flag(c.rows[i],LV_OBJ_FLAG_HIDDEN);check(c.scroll);if(!cycle)shot(argv[1],"contact-lookup-missing-preview");lv_obj_clean(lv_screen_active());
    }
    for(unsigned i=0;i<11;i++)assert(metrics[i]==20);assert(saves==refreshes&&saves==300);
    lv_obj_t *missing=pota_observatory_unconfigured(action,action,action,action);assert(missing);check(NULL);touchbuttons(lv_screen_active());printf("Operational actions exercised: %u\n",actions);assert(actions>100);shot(argv[1],"my-pota-unconfigured-preview");lv_obj_clean(lv_screen_active());
    const unsigned dimensions[][2]={{512,256},{256,512},{1200,40},{40,1200},{1200,1200},{10,10}};
    for(unsigned i=0;i<6;i++){uint32_t scale=contact_observatory_image_scale(dimensions[i][0],dimensions[i][1],294,272);assert(scale>0&&scale<=768);assert(dimensions[i][0]*scale/256<=294&&dimensions[i][1]*scale/256<=272);}
    contact_observatory_t c;contact_observatory_create(&c,action,action,action,action);
    FILE *f=fopen(PHOTO_TEST_PATH,"rb");assert(f);fseek(f,0,SEEK_END);long length=ftell(f);rewind(f);uint8_t *png=malloc((size_t)length);assert(png);assert(fread(png,1,(size_t)length,f)==(size_t)length);fclose(f);
    lv_image_dsc_t image={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=512,.h=256},.data_size=(uint32_t)length,.data=png};
    lv_obj_t *photo=lv_image_create(c.photo);lv_image_set_src(photo,&image);
    lv_obj_update_layout(c.photo);assert(lv_obj_get_width(c.photo)==232&&lv_obj_get_height(c.photo)==224);
    lv_image_set_scale(photo,contact_observatory_image_scale(512,256,(unsigned)lv_obj_get_width(c.photo),(unsigned)lv_obj_get_height(c.photo)));lv_obj_center(photo);lv_label_set_text(c.source,"PREVIEW / IMAGE CONTAINMENT TEST / MAP PNG IS A TEST FIXTURE");
    shot(argv[1],"contact-image-containment-preview");lv_obj_clean(lv_screen_active());lv_image_cache_drop(&image);lv_image_header_cache_drop(&image);free(png);
    lv_deinit();puts("Ham Observatory PASS: three native layouts, 11 metric identities, actual main mode multiselect/persistence callback/last-mode guard, palette, missing states, 5-row scroll, PNG containment, bounded object updates, 20 navigation cycles");
}
