#include "ui_theme.h"

bool ui_theme_is_panel(lv_obj_t *o){return lv_obj_has_flag(o,LV_OBJ_FLAG_USER_1);}
void ui_theme_graphic(lv_obj_t *o)
{lv_obj_clear_flag(o,LV_OBJ_FLAG_USER_1|LV_OBJ_FLAG_USER_2);lv_obj_add_flag(o,LV_OBJ_FLAG_USER_3);}
static void inset(lv_obj_t *o,int n,int border)
{lv_obj_set_style_pad_all(o,n-border,0);}
void ui_theme_surface(lv_obj_t *o,uint32_t color,int n)
{
 lv_obj_clear_flag(o,LV_OBJ_FLAG_USER_1|LV_OBJ_FLAG_USER_2);
 lv_obj_set_style_border_width(o,0,0);lv_obj_set_style_outline_width(o,0,0);lv_obj_set_style_shadow_width(o,0,0);
 lv_obj_set_style_bg_color(o,lv_color_hex(color),0);lv_obj_set_style_bg_grad_dir(o,LV_GRAD_DIR_NONE,0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
 inset(o,n,0);
}
void ui_theme_panel(lv_obj_t *o,int n)
{
 lv_obj_add_flag(o,LV_OBJ_FLAG_USER_1);lv_obj_clear_flag(o,LV_OBJ_FLAG_USER_2|LV_OBJ_FLAG_USER_3);
 lv_obj_set_style_bg_color(o,lv_color_hex(UI_PANEL_SURFACE),0);lv_obj_set_style_bg_grad_dir(o,LV_GRAD_DIR_NONE,0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
 const lv_state_t states[]={0,LV_STATE_PRESSED,LV_STATE_CHECKED,LV_STATE_FOCUSED,LV_STATE_FOCUS_KEY,LV_STATE_DISABLED};
 for(unsigned i=0;i<sizeof(states)/sizeof(states[0]);i++) {
  lv_obj_set_style_border_color(o,lv_color_hex(UI_PANEL_BORDER_COLOR),states[i]);lv_obj_set_style_border_width(o,UI_PANEL_BORDER_PX,states[i]);
 }
 lv_obj_set_style_radius(o,UI_PANEL_RADIUS,0);lv_obj_set_style_outline_width(o,0,0);lv_obj_set_style_shadow_width(o,0,0);inset(o,n,UI_PANEL_BORDER_PX);
}
void ui_theme_control(lv_obj_t *o,int n)
{
 lv_obj_add_flag(o,LV_OBJ_FLAG_USER_2);lv_obj_clear_flag(o,LV_OBJ_FLAG_USER_1|LV_OBJ_FLAG_USER_3);
 const lv_state_t states[]={0,LV_STATE_PRESSED,LV_STATE_CHECKED,LV_STATE_FOCUSED,LV_STATE_FOCUS_KEY,LV_STATE_DISABLED};
 for(unsigned i=0;i<sizeof(states)/sizeof(states[0]);i++) {
  lv_obj_set_style_border_width(o,0,states[i]);lv_obj_set_style_border_color(o,lv_color_hex(UI_ACCENT_BLUE),states[i]);
 }
 lv_obj_set_style_bg_color(o,lv_color_hex(UI_CONTROL_SURFACE),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
 lv_obj_set_style_bg_color(o,lv_color_hex(UI_PRESSED_SURFACE),LV_STATE_PRESSED);
 lv_obj_set_style_bg_color(o,lv_color_hex(UI_SELECTED_SURFACE),LV_STATE_CHECKED);
 lv_obj_set_style_text_color(o,lv_color_hex(UI_TEXT),0);
 lv_obj_set_style_opa(o,LV_OPA_40,LV_STATE_DISABLED);
 lv_obj_set_style_outline_width(o,0,0);lv_obj_set_style_outline_color(o,lv_color_hex(UI_ACCENT_BLUE),0);
 lv_obj_set_style_outline_width(o,2,LV_STATE_FOCUSED);lv_obj_set_style_outline_width(o,2,LV_STATE_FOCUS_KEY);
 lv_obj_set_style_outline_pad(o,1,LV_STATE_FOCUSED);lv_obj_set_style_outline_pad(o,1,LV_STATE_FOCUS_KEY);
 lv_obj_set_style_shadow_width(o,0,0);lv_obj_set_style_radius(o,10,0);inset(o,n,0);
}
void ui_theme_separator(lv_obj_t *o)
{lv_obj_set_style_bg_color(o,lv_color_hex(UI_ACCENT_BLUE),0);lv_obj_set_style_bg_opa(o,LV_OPA_TRANSP,0);ui_theme_graphic(o);}
static lv_theme_t *application_theme;
static void apply(lv_theme_t *theme,lv_obj_t *o)
{
 (void)theme;
 /* Class-based defaults only. Generic objects are opted in by semantic
  * constructors, never inferred from shape, size or background fingerprints. */
 if(lv_obj_check_type(o,&lv_button_class)||lv_obj_check_type(o,&lv_textarea_class)||lv_obj_check_type(o,&lv_dropdown_class)||lv_obj_check_type(o,&lv_roller_class)) {
  int n=lv_obj_get_style_pad_left(o,0)+lv_obj_get_style_border_width(o,0);ui_theme_control(o,n);
 }
 if(lv_obj_check_type(o,&lv_dropdownlist_class)) {
  ui_theme_surface(o,UI_CONTROL_SURFACE,lv_obj_get_style_pad_left(o,0)+lv_obj_get_style_border_width(o,0));
  lv_obj_set_style_text_color(o,lv_color_hex(UI_TEXT),0);
  const lv_state_t states[]={0,LV_STATE_CHECKED,LV_STATE_PRESSED};
  for(unsigned i=0;i<sizeof(states)/sizeof(states[0]);i++) {
   lv_obj_set_style_bg_color(o,lv_color_hex(UI_SELECTED_SURFACE),LV_PART_SELECTED|states[i]);
   lv_obj_set_style_text_color(o,lv_color_hex(UI_TEXT),LV_PART_SELECTED|states[i]);
  }
 }
 if(lv_obj_check_type(o,&lv_keyboard_class)||lv_obj_check_type(o,&lv_buttonmatrix_class)) {
  ui_theme_surface(o,UI_INNER_SURFACE,lv_obj_get_style_pad_left(o,0));
  lv_obj_set_style_bg_color(o,lv_color_hex(UI_CONTROL_SURFACE),LV_PART_ITEMS);lv_obj_set_style_text_color(o,lv_color_hex(UI_TEXT),LV_PART_ITEMS);
  lv_obj_set_style_border_width(o,0,LV_PART_ITEMS);lv_obj_set_style_shadow_width(o,0,LV_PART_ITEMS);
  lv_obj_set_style_bg_color(o,lv_color_hex(UI_SELECTED_SURFACE),LV_PART_ITEMS|LV_STATE_CHECKED);
  lv_obj_set_style_bg_color(o,lv_color_hex(UI_PRESSED_SURFACE),LV_PART_ITEMS|LV_STATE_PRESSED);
 }
 if(lv_obj_check_type(o,&lv_checkbox_class)||lv_obj_check_type(o,&lv_switch_class)) {
  lv_obj_set_style_bg_color(o,lv_color_hex(UI_ACCENT_BLUE),LV_PART_INDICATOR|LV_STATE_CHECKED);
  lv_obj_set_style_border_color(o,lv_color_hex(UI_ACCENT_BLUE),LV_PART_INDICATOR);
  lv_obj_set_style_text_color(o,lv_color_hex(UI_TEXT),0);
 }
}
static void theme_deleted(lv_event_t *e)
{lv_theme_t *theme=lv_event_get_user_data(e);if(application_theme==theme)application_theme=NULL;lv_theme_delete(theme);}
void ui_theme_install(lv_display_t *display)
{
 if(!display)return;
 if(application_theme&&lv_display_get_theme(display)==application_theme)return;
 lv_theme_t *base=lv_display_get_theme(display),*theme=lv_theme_create();if(!theme)return;
 if(base)lv_theme_copy(theme,base);
 lv_theme_set_parent(theme,base);lv_theme_set_apply_cb(theme,apply);application_theme=theme;
 lv_display_set_theme(display,theme);lv_display_add_event_cb(display,theme_deleted,LV_EVENT_DELETE,theme);
}
void ui_theme_page(lv_obj_t *screen)
{lv_obj_clear_flag(screen,LV_OBJ_FLAG_USER_4);ui_theme_install(lv_obj_get_display(screen));lv_obj_set_style_bg_color(screen,lv_color_hex(UI_PAGE_SURFACE),0);}
static void adopt(lv_obj_t *o,bool panel)
{
 if(lv_obj_has_flag(o,LV_OBJ_FLAG_USER_4))return;
 int border=lv_obj_get_style_border_width(o,0);
 int l=lv_obj_get_style_pad_left(o,0)+border,r=lv_obj_get_style_pad_right(o,0)+border;
 int t=lv_obj_get_style_pad_top(o,0)+border,b=lv_obj_get_style_pad_bottom(o,0)+border;
 if(panel)ui_theme_panel(o,l);else ui_theme_control(o,l);
 int next=panel?UI_PANEL_BORDER_PX:0;
 lv_obj_set_style_pad_right(o,r-next,0);lv_obj_set_style_pad_top(o,t-next,0);lv_obj_set_style_pad_bottom(o,b-next,0);
 lv_obj_add_flag(o,LV_OBJ_FLAG_USER_4);
}
void ui_theme_adopt_panel(lv_obj_t *o){adopt(o,true);}
void ui_theme_adopt_control(lv_obj_t *o){adopt(o,false);}

#include "mission_home.h"
const lv_font_t *ui_type_font(ui_type_role_t role){switch(role){case UI_TYPE_PAGE:return &mission_header_font;case UI_TYPE_SECTION:return &mission_label_font;case UI_TYPE_HERO:return &mission_hero_font;case UI_TYPE_METRIC:return &ui_metric_font;case UI_TYPE_BODY:return &mission_value_font;case UI_TYPE_CAPTION:return &mission_status_font;case UI_TYPE_TABLE:return &mission_value_font;default:return &ui_dense_font;}}
lv_obj_t *ui_text(lv_obj_t *p,const char *s,ui_type_role_t role,uint32_t color,int x,int y,int w,int h){lv_obj_t *o=lv_label_create(p);lv_label_set_text(o,s);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h>0?h:LV_SIZE_CONTENT);lv_obj_set_style_text_font(o,ui_type_font(role),0);lv_obj_set_style_text_color(o,lv_color_hex(color),0);lv_label_set_long_mode(o,LV_LABEL_LONG_DOT);lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE);return o;}
lv_obj_t *ui_centered_value(lv_obj_t *p,int x,int y,int w,int h,ui_type_role_t role,uint32_t color){lv_obj_t *area=lv_obj_create(p);lv_obj_remove_style_all(area);lv_obj_set_pos(area,x,y);lv_obj_set_size(area,w,h);lv_obj_clear_flag(area,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);lv_obj_t *o=ui_text(area,"--",role,color,0,0,w,0);lv_obj_set_style_text_align(o,LV_TEXT_ALIGN_CENTER,0);lv_obj_center(o);return o;}
void ui_text_fit(lv_obj_t *o,ui_type_role_t role){const lv_font_t *requested=ui_type_font(role);const lv_font_t *fonts[]={requested,&ui_metric_font,&mission_header_font,&mission_label_font,&mission_value_font,&mission_status_font,&lv_font_montserrat_14};for(unsigned i=0;i<7;i++){if(fonts[i]->line_height>requested->line_height)continue;lv_point_t size;lv_text_get_size(&size,lv_label_get_text(o),fonts[i],0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);if(size.x<=lv_obj_get_style_width(o,0)||i==6){lv_obj_set_style_text_font(o,fonts[i],0);break;}}}

ui_metric_t ui_metric_create(lv_obj_t *p,int x,int y,int w,int h,
 const char *caption,const char *value,const char *unit,const char *note,uint32_t color)
{
 ui_metric_t m={0};m.root=lv_obj_create(p);lv_obj_remove_style_all(m.root);
 lv_obj_set_pos(m.root,x,y);lv_obj_set_size(m.root,w,h);
 lv_obj_clear_flag(m.root,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
 int cap=caption&&caption[0]?(h>=100?34:20):4;
 int tail=note&&note[0]?22:4;int units=unit&&unit[0]?18:0;
 m.caption=ui_text(m.root,caption?caption:"",UI_TYPE_CAPTION,UI_TEXT,8,2,w-16,cap);
 lv_label_set_long_mode(m.caption,LV_LABEL_LONG_WRAP);
 int value_h=h-cap-tail-units;
 ui_type_role_t role=value_h>=ui_type_font(UI_TYPE_METRIC)->line_height?UI_TYPE_METRIC:UI_TYPE_SECTION;
 if(value_h<ui_type_font(role)->line_height)role=UI_TYPE_BODY;
 m.value=ui_centered_value(m.root,8,cap,w-16,value_h,role,color);
 lv_label_set_text(m.value,value?value:"--");ui_text_fit(m.value,role);
 m.unit=ui_text(m.root,unit?unit:"",UI_TYPE_CAPTION,UI_MUTED,8,h-tail-units,w-16,units);
 m.note=ui_text(m.root,note?note:"",UI_TYPE_CAPTION,UI_MUTED,8,h-tail,w-16,tail);
 if(!caption||!caption[0])lv_obj_add_flag(m.caption,LV_OBJ_FLAG_HIDDEN);
 if(!unit||!unit[0])lv_obj_add_flag(m.unit,LV_OBJ_FLAG_HIDDEN);
 if(!note||!note[0])lv_obj_add_flag(m.note,LV_OBJ_FLAG_HIDDEN);
 lv_obj_set_style_text_align(m.caption,LV_TEXT_ALIGN_CENTER,0);
 lv_obj_set_style_text_align(m.unit,LV_TEXT_ALIGN_CENTER,0);
 lv_obj_set_style_text_align(m.note,LV_TEXT_ALIGN_CENTER,0);return m;
}
