#include "ham_overview.h"
#include "instrument_style.h"
#include "mission_home.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned clicked;
static unsigned object_count(lv_obj_t *parent)
{ unsigned count=1;for(unsigned i=0;i<lv_obj_get_child_count(parent);i++)count+=object_count(lv_obj_get_child(parent,i));return count; }
static void action(lv_event_t *event) { (void)event;clicked++; }
static uint32_t framebuffer[1024*600];
static void flush(lv_display_t *display,const lv_area_t *area,uint8_t *pixels)
{unsigned w=area->x2-area->x1+1;for(int y=area->y1;y<=area->y2;y++)memcpy(framebuffer+y*1024+area->x1,pixels+(y-area->y1)*w*4,w*4);lv_display_flush_ready(display);}
static lv_obj_t *tile_at(lv_obj_t *screen,unsigned index)
{for(unsigned i=0;i<lv_obj_get_child_count(screen);i++){lv_obj_t *o=lv_obj_get_child(screen,i);if(ui_theme_is_panel(o)&&lv_obj_check_type(o,&lv_button_class)){if(!index--)return o;}}assert(false);return NULL;}
static void assert_bounds(lv_obj_t *object)
{
    lv_area_t a;lv_obj_get_coords(object,&a);
    if(a.x1<0||a.x2>=1024||a.y1<0||a.y2>=600)fprintf(stderr,"Out of bounds: %d,%d..%d,%d label=%s\n",a.x1,a.y1,a.x2,a.y2,lv_obj_check_type(object,&lv_label_class)?lv_label_get_text(object):"container");
    assert(a.x1>=0 && a.x2<1024 && a.y1>=0 && a.y2<600);
    for(unsigned i=0;i<lv_obj_get_child_count(object);i++)assert_bounds(lv_obj_get_child(object,i));
}
static void assert_footer(lv_obj_t *screen)
{
    lv_obj_t *group=lv_obj_get_child(screen,-3);assert(lv_obj_get_child_count(group)==5);
    lv_obj_t *tower=lv_obj_get_child(group,0),*call=lv_obj_get_child(group,1),*divider=lv_obj_get_child(group,2),*pin=lv_obj_get_child(group,3),*grid=lv_obj_get_child(group,4);
    assert(lv_obj_get_x(call)-(lv_obj_get_x(tower)+lv_obj_get_width(tower))==10);
    assert(lv_obj_get_x(divider)-(lv_obj_get_x(call)+lv_obj_get_width(call))==20);
    assert(lv_obj_get_x(pin)-(lv_obj_get_x(divider)+lv_obj_get_width(divider))==20);
    assert(lv_obj_get_x(grid)-(lv_obj_get_x(pin)+lv_obj_get_width(pin))==10);
    assert(lv_obj_get_x(group)==((mission_overview_active()?1000:992)-lv_obj_get_width(group))/2);
    assert(lv_obj_get_x(grid)+lv_obj_get_width(grid)==lv_obj_get_width(group));
}
static void assert_header(lv_obj_t *screen)
{
    lv_obj_t *local=lv_obj_get_child(screen,0),*utc=lv_obj_get_child(screen,1);
    lv_obj_t *menu=lv_obj_get_child(screen,-2),*wifi=lv_obj_get_child(screen,-1);
    assert(lv_obj_get_style_border_width(local,0)==0&&lv_obj_get_style_border_width(utc,0)==0);
    assert(lv_obj_get_style_bg_opa(local,0)==LV_OPA_TRANSP&&lv_obj_get_style_bg_opa(utc,0)==LV_OPA_TRANSP);
    assert(lv_obj_get_x(local)==(mission_overview_active()?72:58)&&lv_obj_get_x(utc)==(mission_overview_active()?748:754));
    assert(lv_obj_get_width(menu)==58&&lv_obj_get_height(menu)==52&&lv_obj_get_width(wifi)==58&&lv_obj_get_height(wifi)==52);
    assert(lv_obj_get_x(menu)+lv_obj_get_width(menu)<=lv_obj_get_x(local));
    assert(lv_obj_get_x(utc)+lv_obj_get_width(utc)<=lv_obj_get_x(wifi));
    assert(lv_obj_get_style_text_font(lv_obj_get_child(menu,0),0)==&lv_font_montserrat_28);
    assert(lv_obj_get_style_text_font(lv_obj_get_child(wifi,0),0)==&lv_font_montserrat_28);
}
static void snapshot(lv_obj_t *screen,const char *filename)
{
        (void)screen;lv_obj_invalidate(lv_screen_active());lv_refr_now(lv_display_get_default());
        unsigned char *rgba=malloc(1024*600*4);assert(rgba);
        for(unsigned i=0;i<1024*600;i++){const uint8_t *p=(const uint8_t*)&framebuffer[i];rgba[4*i]=p[2];rgba[4*i+1]=p[1];rgba[4*i+2]=p[0];rgba[4*i+3]=255;}
        unsigned char *png=NULL;size_t length=0;assert(lodepng_encode32(&png,&length,rgba,1024,600)==0);
        FILE *file=fopen(filename,"wb");assert(file);assert(fwrite(png,1,length,file)==length);assert(fclose(file)==0);free(png);free(rgba);
    }
int main(int argc,char **argv)
{
    lv_init();lv_display_t *d=lv_display_create(1024,600);assert(d);
    static uint32_t pixels[1024*20];lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
    lv_obj_t *screen=lv_screen_active();
    lv_obj_clear_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
    const lv_event_cb_t actions[8]={action,action,action,action,action,action,action,action};
    ham_overview_create(actions,"KF8EFV","EN82FS",action,action);
    assert(ham_overview_active());
    ham_overview_clock("14:27:35","Wed, Oct 14, 2026","18:27:35","Wed, Oct 14, 2026");
    const char *captions[8][4]={{"SFI:","A-index:","Kp-index:","Outlook:"},{"20m reports:","40m reports:","80m reports:","All reports:"},{"Active spots:","Listed:","Nearest:","Distance:"},{"Total QSOs:","Callsigns:","DXCC:","Last QSO:"},{"Receivers:","Reports:","Farthest:","Bands heard:"},{"Model:","Pilot band:","Plan month:","Day chart:"},{"Callsign:","Name:","Grid:","Lookup:"},{"Stations:","Mobile:","Last heard:","Source:"}};
    const char *values[8][4]={{"162","8","2.0","GOOD"},{"56","82","15","342"},{"18","18","US-1234","12 mi"},{"7,311","5,214","93","N7JFB"},{"86","118","4,826 mi","6"},{"MONTHLY","20m","2026-10","READY"},{"K9XYZ","John Smith","EN50","FOUND"},{"12","5","N9ABC-9","APRS-IS"}};
    const uint32_t colors[]={0xFFB900,0x00BFFF,0x14EF70,0xBE55FF,0xFF493C,0x00E1EC,0xFFE119,0x00C5FF};
    for(unsigned i=0;i<8;i++){ham_overview_status(i,i==3?"LOCAL":i==5?"LAST PLAN":"LIVE");for(unsigned r=0;r<4;r++)ham_overview_row(i,r,captions[i][r],values[i][r],colors[i]);}
    lv_obj_update_layout(screen);assert_bounds(screen);assert_footer(screen);assert_header(screen);
    const char *titles[]={"SOLAR CONDITIONS","BAND ACTIVITY","POTA","LOGBOOK","MY SIGNAL REACH","HF FORECAST","CONTACT LOOKUP","APRS"};
    for(unsigned i=0;i<8;i++) {
        lv_point_t size;lv_text_get_size(&size,titles[i],&ham_title_font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);assert(size.x<=190);
        lv_obj_t *tile=tile_at(screen,i);assert(lv_obj_get_x(tile)==(int)(i%4)*251 && lv_obj_get_y(tile)==96+(int)(i/4)*220);
        assert(lv_obj_get_width(tile)==239 && lv_obj_get_height(tile)==208);
        assert(lv_obj_get_style_border_width(tile,0)==UI_PANEL_BORDER_PX);
        assert(lv_color_eq(lv_obj_get_style_border_color(tile,0),lv_color_hex(HAM_PANEL_BORDER_COLOR)));
        assert(lv_obj_get_style_pad_left(tile,0)+lv_obj_get_style_border_width(tile,0)==2);
        lv_obj_send_event(tile,LV_EVENT_SHORT_CLICKED,NULL);
    }
    assert(clicked==8);
    unsigned objects=object_count(screen);
    for(unsigned i=0;i<500;i++)for(unsigned tile=0;tile<8;tile++) {
        ham_overview_status(tile,tile==3?"LOCAL":tile==5?"LAST PLAN":"LIVE");
        for(unsigned row=0;row<4;row++)ham_overview_row(tile,row,captions[tile][row],values[tile][row],colors[tile]);
    }
    assert(object_count(screen)==objects);
    if(argc>=2)snapshot(screen,argv[1]);
    lv_obj_send_event(lv_obj_get_child(screen,-1),LV_EVENT_SHORT_CLICKED,NULL);
    lv_obj_send_event(lv_obj_get_child(screen,-2),LV_EVENT_SHORT_CLICKED,NULL);assert(clicked==10);
    ham_overview_reset();assert(!ham_overview_active());
    ham_overview_row(0,0,"ignored","ignored",0);ham_overview_status(0,"ignored");
    lv_obj_clean(screen);ham_overview_create(actions,"LONGCALLSIGN/P","AA00AA",action,action);lv_obj_update_layout(screen);assert_bounds(screen);assert_footer(screen);assert_header(screen);
    ham_overview_reset();lv_obj_clean(screen);
    mission_overview_create(actions,"KF8EFV","EN82FS",action,action);
    assert(mission_overview_active()&&!ham_overview_active());
    ham_overview_clock("09:27:35","Thu, Oct 15, 2026","13:27:35","Thu, Oct 15, 2026");
    const char *mission_captions[5][4]={{"Temperature:","Conditions:","Wind:","Alerts:"},{"Vessels:","Moving:","Passages/24h:","Region:"},{"In range:","Listed:","Nearest:","Distance:"},{"Overhead:","Tracking:","In pass:","Next UTC:"},{"HF outlook:","Solar flux:","Kp-index:","A-index:"}};
    const char *mission_values[5][4]={{"68°F","Partly Sunny","8 mph WSW","NONE"},{"87","21","437","Great Lakes"},{"123","24","N123AB","6.4 NM"},{"1","8","AO-7","Oct 15 14:28"},{"GOOD","162 SFU","2.0","8"}};
    const uint32_t mission_colors[]={0xFFB900,0x00BFFF,0x14EF70,0xBE55FF,0x00E1EC};
    for(unsigned i=0;i<5;i++) {
        ham_overview_status(i,"LIVE");
        for(unsigned row=0;row<4;row++) {
            uint32_t color=mission_colors[i];
            if(i==MISSION_WEATHER&&row==1)color=0xD7E5ED;
            if((i==MISSION_WEATHER&&row==3)||(i==MISSION_SATELLITES&&row==2)||(i==MISSION_HAM&&row==0))color=0x14EF70;
            ham_overview_row(i,row,mission_captions[i][row],mission_values[i][row],color);
        }
    }
    lv_obj_update_layout(screen);assert_bounds(screen);assert_footer(screen);assert_header(screen);
    for(unsigned i=0;i<5;i++) {
        lv_obj_t *tile=tile_at(screen,i);
        assert(lv_obj_get_x(tile)==(i<3?(int)i*337:((int)i-3)*506));
        assert(lv_obj_get_y(tile)==(i<3?71:314));assert(lv_obj_get_width(tile)==(i<3?(i==2?326:325):494));
        assert(lv_obj_get_style_border_width(tile,0)==UI_PANEL_BORDER_PX);
        assert(lv_obj_get_style_pad_left(tile,0)+lv_obj_get_style_border_width(tile,0)==1);
        lv_obj_send_event(tile,LV_EVENT_SHORT_CLICKED,NULL);
    }
    assert(clicked==15);
    lv_point_t heading;lv_text_get_size(&heading,"MISSION CONTROL",&mission_header_font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);assert(heading.x<=508);
    objects=object_count(screen);
    for(unsigned i=0;i<500;i++)for(unsigned tile=0;tile<5;tile++)for(unsigned row=0;row<4;row++)ham_overview_row(tile,row,mission_captions[tile][row],mission_values[tile][row],mission_colors[tile]);
    assert(object_count(screen)==objects);
    /* Restore the production semantic accents after the reuse stress loop. */
    ham_overview_row(MISSION_WEATHER,1,"Conditions:",mission_values[0][1],0xD7E5ED);
    ham_overview_row(MISSION_WEATHER,3,"Alerts:","NONE",0x14EF70);
    ham_overview_row(MISSION_SATELLITES,2,"In pass:","AO-7",0x14EF70);
    ham_overview_row(MISSION_HAM,0,"HF outlook:","GOOD",0x14EF70);
    if(argc>=3)snapshot(screen,argv[2]);
    ham_overview_row(0,1,"Conditions:","Extremely long conditions should not wrap into the next reading",0xFFFFFF);lv_obj_update_layout(screen);assert_bounds(screen);
    ham_overview_reset();assert(!mission_overview_active());lv_obj_clean(screen);
    mission_overview_create(actions,"","",action,action);lv_obj_update_layout(screen);assert_bounds(screen);assert_footer(screen);assert_header(screen);
    ham_overview_reset();lv_deinit();
    puts("RF + Mission overview bounds, title fit, tile order, callbacks, refresh reuse, teardown and screenshots PASS");
}
