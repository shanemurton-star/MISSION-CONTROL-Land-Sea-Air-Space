#include "ham_page_style.h"
#include "ham_overview.h"
#include "instrument_style.h"
#include <string.h>

static bool color_is(lv_color_t color, uint32_t rgb)
{ return lv_color_eq(color,lv_color_hex(rgb)); }

static void card_heading(lv_obj_t *card,uint32_t accent)
{
    if(!lv_obj_get_child_count(card))return;
    lv_obj_t *label=lv_obj_get_child(card,0);
    if(!lv_obj_check_type(label,&lv_label_class)||lv_obj_get_y(label)>2)return;
    if(color_is(lv_obj_get_style_text_color(label,0),0x67D7FF))
        lv_obj_set_style_text_color(label,lv_color_hex(accent),0);
    const lv_font_t *font=lv_obj_get_style_text_font(label,0);
    if(font!=&lv_font_montserrat_14&&font!=&lv_font_montserrat_16)return;
    if(!lv_label_get_text(label)[0]||strchr(lv_label_get_text(label),'\n'))return;
    lv_point_t size;lv_text_get_size(&size,lv_label_get_text(label),&ham_title_font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
    if(size.x>lv_obj_get_content_width(card))return;
    /* Never grow into a neighboring control, value, or chart. */
    for(unsigned i=1;i<lv_obj_get_child_count(card);i++) {
        lv_obj_t *other=lv_obj_get_child(card,i);
        if(lv_obj_has_flag(other,LV_OBJ_FLAG_HIDDEN))continue;
        if(lv_obj_get_y(other)<lv_font_get_line_height(&ham_title_font)+3 &&
           lv_obj_get_y(other)+lv_obj_get_height(other)>lv_obj_get_y(label) &&
           lv_obj_get_x(other)<lv_obj_get_x(label)+size.x+8)return;
    }
    lv_obj_set_style_text_font(label,&ham_title_font,0);
}

static void walk(lv_obj_t *object,uint32_t accent)
{
 if(ui_theme_is_panel(object))card_heading(object,accent);
 for(unsigned i=0;i<lv_obj_get_child_count(object);i++)walk(lv_obj_get_child(object,i),accent);
}

static void page_heading(lv_obj_t *screen)
{
    int width=lv_obj_get_content_width(screen),left=70,right=width-70;
    bool legacy_header=false;
    for(unsigned i=0;i<lv_obj_get_child_count(screen);i++) {
        lv_obj_t *object=lv_obj_get_child(screen,i);
        if(lv_obj_check_type(object,&lv_label_class)&&lv_obj_get_y(object)<=5 &&
           !strcmp(lv_label_get_text(object),"MISSION / CONTROL")) {
            legacy_header=true;lv_obj_add_flag(object,LV_OBJ_FLAG_HIDDEN);
        }
        if(lv_obj_check_type(object,&lv_button_class)&&lv_obj_get_y(object)<16) {
            int x=lv_obj_get_x(object),end=x+lv_obj_get_width(object);
            if(x>=width/2)right=LV_MIN(right,x-16);
            else if(end<=width/2)left=LV_MAX(left,end+16);
        }
    }
    /* Equal margins anchor the title to the screen, not leftover toolbar space. */
    left=LV_MAX(left,width-right);right=width-left;
    if(right-left<200)return;
    for(unsigned i=0;i<lv_obj_get_child_count(screen);i++) {
        lv_obj_t *label=lv_obj_get_child(screen,i);
        if(!lv_obj_check_type(label,&lv_label_class)||lv_obj_get_y(label)>5||lv_obj_has_flag(label,LV_OBJ_FLAG_HIDDEN))continue;
        const lv_font_t *old=lv_obj_get_style_text_font(label,0);
        if(old!=&lv_font_montserrat_24&&old!=&lv_font_montserrat_28&&
           !(legacy_header&&old==&lv_font_montserrat_16))continue;
        const lv_font_t *const fonts[]={&ham_header_font,&lv_font_montserrat_28,&lv_font_montserrat_24,&ham_title_font};
        const lv_font_t *font=fonts[3];
        for(unsigned f=0;f<4;f++) {
            lv_point_t size;lv_text_get_size(&size,lv_label_get_text(label),fonts[f],0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
            if(size.x<=right-left) {font=fonts[f];break;}
        }
        lv_obj_set_style_text_font(label,font,0);lv_obj_set_width(label,right-left);
        lv_obj_set_style_text_color(label,lv_color_hex(0xF5F9FF),0);
        lv_label_set_long_mode(label,LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
        lv_obj_align(label,LV_ALIGN_TOP_MID,0,0);
        /* Source line stays beneath the larger title, clear of the first panel. */
        for(unsigned j=0;j<lv_obj_get_child_count(screen);j++) {
            lv_obj_t *source=lv_obj_get_child(screen,j);
            if(!lv_obj_check_type(source,&lv_label_class))continue;
            int y=lv_obj_get_y(source);
            if(y>=30&&y<=40) {
                lv_obj_set_style_text_font(source,&lv_font_montserrat_14,0);
                lv_obj_set_width(source,width-148);
                lv_label_set_long_mode(source,LV_LABEL_LONG_DOT);
                lv_obj_set_style_text_align(source,LV_TEXT_ALIGN_CENTER,0);
                lv_obj_align(source,LV_ALIGN_TOP_MID,0,46);
            }
        }
        break;
    }
}

void ham_page_style_apply(lv_obj_t *root,uint32_t accent)
{
 if(!root||(root!=lv_layer_top()&&lv_obj_has_flag(root,LV_OBJ_FLAG_USER_4)))return;
 if(root==lv_screen_active())ui_theme_page(root);
 lv_obj_update_layout(root);walk(root,accent);
 if(root==lv_screen_active())page_heading(root);
 lv_obj_add_flag(root,LV_OBJ_FLAG_USER_4);
}
