#include "ham_page_style.h"
#include "ham_overview.h"
#include "instrument_style.h"
#include "air_space_style.h"
#include <assert.h>
#include <stdio.h>

static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p)
{(void)a;(void)p;lv_display_flush_ready(d);}
static unsigned count(lv_obj_t *o)
{unsigned n=1;for(unsigned i=0;i<lv_obj_get_child_count(o);i++)n+=count(lv_obj_get_child(o,i));return n;}
static lv_obj_t *label(lv_obj_t *p,const char *s,int x,int y,const lv_font_t *font)
{lv_obj_t *o=lv_label_create(p);lv_label_set_text(o,s);lv_obj_set_pos(o,x,y);lv_obj_set_style_text_font(o,font,0);return o;}
static lv_obj_t *legacy_card(lv_obj_t *p,int width)
{
    lv_obj_t *o=lv_obj_create(p);lv_obj_set_size(o,width,300);lv_obj_set_pos(o,0,72);
    lv_obj_set_style_bg_color(o,lv_color_hex(0x111F31),0);lv_obj_set_style_border_width(o,2,0);
    lv_obj_set_style_pad_all(o,16,0);lv_obj_set_style_pad_right(o,12,0);
    lv_obj_set_style_shadow_width(o,12,0);lv_obj_set_style_outline_width(o,3,0);ui_theme_adopt_panel(o);return o;
}
int main(void)
{
    lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t pixels[1024*20];
    lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);
    const uint32_t accents[]={0xFFB900,0x00BFFF,0x14EF70,0xBE55FF,0xFF493C,0x00E1EC,0xFFE119,0x00C5FF};
    const char *titles[]={"KF8EFV / SIGNAL REACH","PARKS ON THE AIR","CONTACT LOOKUP","BAND ACTIVITY","APRS OPERATIONS","HF PATH FORECAST / 20m","KF8EFV / RF ENVIRONMENT","STATION LOGBOOK"};
    for(unsigned page=0;page<8;page++) {
        lv_obj_t *s=lv_screen_active();ui_theme_page(s);lv_obj_set_style_pad_all(s,28,0);
        lv_obj_t *brand=NULL;
        if(page%2)brand=label(s,"MISSION / CONTROL",4,0,&lv_font_montserrat_20);
        lv_obj_t *title=label(s,titles[page],0,page%2?3:0,page%2?&lv_font_montserrat_16:&lv_font_montserrat_28);
        if(page!=7)lv_obj_align(title,LV_ALIGN_TOP_MID,page%2?90:0,page==6?-2:0);
        lv_obj_t *source=label(s,"LIVE / CACHED TIME",300,38,&lv_font_montserrat_14);
        const int action_x[]={648,720,770,910};
        lv_obj_t *button=lv_button_create(s);lv_obj_set_pos(button,action_x[page%4],1);lv_obj_set_size(button,page%4==3?58:118,40);
        if(page==7) {
            lv_obj_t *qrz=lv_button_create(s);lv_obj_set_pos(qrz,64,2);lv_obj_set_size(qrz,126,40);
        }
        lv_obj_set_style_bg_color(button,lv_color_hex(0x102A3D),0);
        lv_obj_set_style_border_width(button,1,0);
        lv_obj_set_style_border_color(button,lv_color_hex(0xFFCF5A),LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(button,lv_color_hex(0x39D98A),LV_STATE_CHECKED);ui_theme_adopt_control(button);lv_obj_add_state(button,LV_STATE_CHECKED);
        lv_obj_t *card=legacy_card(s,630);lv_obj_t *heading=label(card,"REGIONAL MAP",0,0,&lv_font_montserrat_14);
        lv_obj_set_style_text_color(heading,lv_color_hex(0x67D7FF),0);
        lv_obj_t *map=lv_obj_create(card);lv_obj_remove_style_all(map);lv_obj_set_pos(map,14,41);lv_obj_set_size(map,576,220);
        lv_obj_t *spot=lv_obj_create(map);lv_obj_remove_style_all(spot);lv_obj_set_pos(spot,215,76);lv_obj_set_size(spot,6,6);
        lv_obj_set_style_border_width(spot,1,0);lv_obj_set_style_border_color(spot,lv_color_hex(0xFFCF5A),0);
        lv_obj_t *ring=lv_obj_create(map);lv_obj_remove_style_all(ring);lv_obj_set_size(ring,100,100);
        lv_obj_set_style_radius(ring,LV_RADIUS_CIRCLE,0);lv_obj_set_style_border_width(ring,1,0);lv_obj_set_style_border_color(ring,lv_color_hex(0xA78BFA),0);
        lv_obj_t *photo=lv_obj_create(s);lv_obj_remove_style_all(photo);lv_obj_set_size(photo,100,100);lv_obj_set_pos(photo,670,72);
        lv_obj_t *small=legacy_card(s,150);lv_obj_set_pos(small,670,200);lv_obj_t *long_title=label(small,"NOAA SPACE WEATHER SCALES",0,0,&lv_font_montserrat_14);
        lv_obj_t *status_card=legacy_card(s,250);lv_obj_set_pos(status_card,670,320);
        lv_obj_t *status=label(status_card,"RUNNING\nSTACK / ELAPSED",0,0,&lv_font_montserrat_16);
        lv_obj_update_layout(s);lv_area_t before;lv_obj_get_coords(spot,&before);
        int w=lv_obj_get_content_width(card),h=lv_obj_get_content_height(card);unsigned n=count(s);
        ham_page_style_apply(s,accents[page]);lv_obj_update_layout(s);lv_area_t after;lv_obj_get_coords(spot,&after);
        assert(before.x1==after.x1&&before.y1==after.y1&&before.x2==after.x2&&before.y2==after.y2);
        assert(lv_obj_get_content_width(card)==w&&lv_obj_get_content_height(card)==h);
        assert(lv_obj_get_style_border_width(card,0)==UI_PANEL_BORDER_PX&&lv_obj_get_style_pad_left(card,0)==18-UI_PANEL_BORDER_PX&&lv_obj_get_style_pad_right(card,0)==14-UI_PANEL_BORDER_PX);
        assert(lv_obj_get_style_shadow_width(card,0)==0&&lv_obj_get_style_outline_width(card,0)==0);
        assert(lv_obj_get_style_text_font(heading,0)==&ham_title_font);
        assert(lv_color_eq(lv_obj_get_style_text_color(heading,0),lv_color_hex(accents[page])));
        assert(lv_color_eq(lv_obj_get_style_border_color(card,0),lv_color_hex(HAM_PANEL_BORDER_COLOR)));
        assert(lv_obj_get_style_text_font(long_title,0)==&lv_font_montserrat_14);
        assert(lv_obj_get_style_text_font(status,0)==&lv_font_montserrat_16);
        assert(lv_obj_get_style_border_width(photo,0)==0);
        assert(lv_color_eq(lv_obj_get_style_border_color(spot,0),lv_color_hex(0xFFCF5A)));
        assert(lv_color_eq(lv_obj_get_style_border_color(ring,0),lv_color_hex(0xA78BFA)));
        assert(lv_color_eq(lv_obj_get_style_bg_color(button,0),lv_color_hex(UI_SELECTED_SURFACE)));
        assert(lv_color_eq(lv_obj_get_style_border_color(button,0),lv_color_hex(HAM_PANEL_BORDER_COLOR)));
        assert(lv_obj_get_x(title)+lv_obj_get_width(title)<=lv_obj_get_x(button)-16);
        assert(2*lv_obj_get_x(title)+lv_obj_get_width(title)==lv_obj_get_content_width(s));
        lv_area_t title_area;lv_obj_get_coords(title,&title_area);assert(title_area.x1+title_area.x2==1023);
        lv_point_t title_size;lv_text_get_size(&title_size,lv_label_get_text(title),lv_obj_get_style_text_font(title,0),0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
        assert(title_size.x<=lv_obj_get_width(title));
        if(brand)assert(lv_obj_has_flag(brand,LV_OBJ_FLAG_HIDDEN));
        assert(lv_obj_get_y(source)==46);
        assert(2*lv_obj_get_x(source)+lv_obj_get_width(source)==lv_obj_get_content_width(s));
        for(unsigned i=0;i<20;i++)ham_page_style_apply(s,accents[page]);
        lv_obj_update_layout(s);lv_obj_get_coords(spot,&after);assert(before.x1==after.x1&&before.y1==after.y1&&count(s)==n);
        lv_obj_get_coords(title,&title_area);assert(title_area.x1+title_area.x2==1023);
        assert(lv_obj_get_style_pad_left(card,0)==18-UI_PANEL_BORDER_PX);
        lv_obj_clean(s);
    }
    lv_obj_t *root=lv_screen_active();ui_theme_page(root);
    lv_obj_t *panel=as_box(root,10,10,200,100,true),*inner=as_box(panel,0,0,50,50,false);
    ui_theme_surface(inner,UI_INNER_SURFACE,0);lv_obj_update_layout(root);
    assert(lv_obj_get_style_border_width(panel,0)==UI_PANEL_BORDER_PX);
    assert(lv_obj_get_style_border_width(inner,0)==0);
    assert(lv_obj_get_style_pad_left(panel,0)+lv_obj_get_style_border_width(panel,0)==1);
    assert(lv_color_eq(lv_obj_get_style_border_color(panel,0),lv_color_hex(UI_ACCENT_BLUE)));
    lv_obj_t *tile=lv_button_create(root);ui_theme_panel(tile,1);lv_obj_add_state(tile,LV_STATE_PRESSED);lv_obj_update_layout(root);
    assert(lv_obj_get_style_border_width(tile,0)==UI_PANEL_BORDER_PX);
    assert(lv_obj_get_style_pad_left(tile,0)+lv_obj_get_style_border_width(tile,0)==1);
    lv_obj_t *control=lv_button_create(root);ui_theme_control(control,8);
    lv_obj_add_state(control,LV_STATE_FOCUSED);lv_obj_update_layout(root);
    assert(lv_obj_get_style_border_width(control,0)==0&&lv_obj_get_style_outline_width(control,0)==2);
    lv_obj_remove_state(control,LV_STATE_FOCUSED);lv_obj_add_state(control,LV_STATE_CHECKED);lv_obj_update_layout(root);
    assert(lv_color_eq(lv_obj_get_style_bg_color(control,0),lv_color_hex(UI_SELECTED_SURFACE)));
    lv_deinit();puts("Ham page styling PASS: insets/map alignment, borderless photo, state colors, header controls, title fit, idempotence, teardown");
}
