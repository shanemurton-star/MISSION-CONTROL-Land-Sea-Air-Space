#include "maritime_command.h"
#include "maritime_demo.h"
#include <stdint.h>
#include "ui_theme.h"
#include <stdio.h>
#define CYAN 0x63DBF2
#define WHITE 0xE6F2F8
#define MUTED 0x97B2C7
#define AMBER 0xF5BD64
extern const lv_image_dsc_t great_lakes_basemap;
static const uint32_t state_colors[]={CYAN,AMBER,0xA8B9D1};
static const char *const states[]={"UNDERWAY","WAITING","AT BERTH"};
static lv_obj_t *box(lv_obj_t *p,int x,int y,int w,int h,uint32_t color)
{
 lv_obj_t *o=lv_obj_create(p);lv_obj_remove_style_all(o);
 lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
 lv_obj_set_style_bg_color(o,lv_color_hex(color),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
 ui_theme_panel(o,1);
 lv_obj_set_style_radius(o,8,0);lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
 return o;
}
static lv_obj_t *text(lv_obj_t *p,const char *s,int x,int y,int width,const lv_font_t *font,uint32_t color)
{
 lv_obj_t *o=lv_label_create(p);lv_label_set_text(o,s);lv_obj_set_pos(o,x,y);lv_obj_set_width(o,width);
 lv_obj_set_style_text_font(o,font,0);lv_obj_set_style_text_color(o,lv_color_hex(color),0);
 lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE);return o;
}
static void bind(lv_obj_t *o,lv_event_cb_t cb,unsigned id)
{
 lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
 lv_obj_set_style_bg_color(o,lv_color_hex(UI_PRESSED_SURFACE),LV_STATE_PRESSED);
 lv_obj_add_event_cb(o,cb,LV_EVENT_SHORT_CLICKED,(void *)(uintptr_t)id);
}
static void close_detail(lv_event_t *e)
{
 lv_obj_t *overlay=lv_obj_get_parent(lv_event_get_target_obj(e));
 lv_obj_delete(overlay);
}
static lv_obj_t *detail(const char *title)
{
 /* Root-owned modal: deletion on page navigation cannot leave stale pointers. */
 lv_obj_t *o=box(lv_screen_active(),64,90,840,430,0x0B2033);
 lv_obj_move_foreground(o);
 /* Capture taps outside the card so the dashboard cannot stack modals. */
 lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
 lv_obj_set_ext_click_area(o,1024);
 text(o,title,22,20,770,&lv_font_montserrat_24,WHITE);
 text(o,"SIMULATED DATA / NOT LIVE",22,57,770,&lv_font_montserrat_16,AMBER);
 lv_obj_t *b=box(o,650,360,164,48,0x14374B);
 text(b,"CLOSE",46,14,100,&lv_font_montserrat_16,CYAN);bind(b,close_detail,0);
 return o;
}
static void vessel_detail(lv_event_t *e)
{
 unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(i>=10)return;
 const maritime_demo_vessel_t *v=&maritime_demo_vessels[i];
 lv_obj_t *o=detail(v->name);char s[512];
 snprintf(s,sizeof(s),"%s  /  %s\n\n%s  /  %s\nSpeed %.1f kn   |   Heading %03u deg\nPosition %.3f N, %.3f W\nDestination: %s\n\nFictional vessel. No MMSI, AIS timestamp or live ETA.",
 v->type,maritime_demo_lakes[v->lake].name,states[v->status],"DEMO TRACK",v->speed,v->heading,v->lat,-v->lon,v->destination);
 text(o,s,24,100,786,&lv_font_montserrat_20,WHITE);
}
static void lake_detail(lv_event_t *e)
{
 unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(i>=5)return;
 lv_obj_t *o=detail(maritime_demo_lakes[i].name);char s[650];
 snprintf(s,sizeof(s),"%u sample vessels / %u underway\nWind %s\n\nPORT ACTIVITY / SIMULATED\n%s\n\nSAMPLE VESSELS\n",
 maritime_demo_count(i,3),maritime_demo_count(i,DEMO_UNDERWAY),maritime_demo_lakes[i].conditions,maritime_demo_lakes[i].ports);
 text(o,s,24,96,780,&lv_font_montserrat_20,WHITE);
 unsigned row=0;
 for(unsigned n=0;n<10;n++)if(maritime_demo_vessels[n].lake==i){
  lv_obj_t *b=box(o,24,282+(int)row*54,590,48,0x12364A);
  text(b,maritime_demo_vessels[n].name,12,14,550,&lv_font_montserrat_16,CYAN);bind(b,vessel_detail,n);row++;
 }
}
static void waterway_detail(lv_event_t *e)
{
 unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(e);if(i>=5)return;
 lv_obj_t *o=detail(maritime_demo_waterways[i].name);
 text(o,maritime_demo_waterways[i].detail,24,100,780,&lv_font_montserrat_20,WHITE);
 /* A simple queue diagram, intentionally not a lock operating indicator. */
 for(unsigned n=0;n<5;n++){
  lv_obj_t *cell=box(o,24+(int)n*110,300,96,44,0x153D50);
  text(cell,n==2?((i==2 || i==3)?"CHANNEL":"CHAMBER"):n<2?"APPROACH":"EXIT",5,15,90,&lv_font_montserrat_14,n==2?AMBER:CYAN);
 }
}
static void ports_detail(lv_event_t *e)
{
 (void)e;lv_obj_t *o=detail("PORT ACTIVITY");
 for(unsigned i=0;i<5;i++){
  text(o,maritime_demo_lakes[i].name,24,100+(int)i*48,160,&lv_font_montserrat_16,CYAN);
  char s[120];snprintf(s,sizeof(s),"%s",maritime_demo_lakes[i].ports);
  for(char *p=s;*p;p++)if(*p=='\n')*p=' ';
  text(o,s,190,100+(int)i*48,620,&lv_font_montserrat_16,WHITE);
 }
}
static void conditions_detail(lv_event_t *e)
{
 (void)e;lv_obj_t *o=detail("LAKE CONDITIONS");
 for(unsigned i=0;i<5;i++){
  text(o,maritime_demo_lakes[i].name,24,105+(int)i*46,190,&lv_font_montserrat_16,CYAN);
  text(o,maritime_demo_lakes[i].conditions,230,105+(int)i*46,570,&lv_font_montserrat_20,WHITE);
 }
}
void maritime_command_create(lv_obj_t *parent)
{
 lv_obj_t *root=box(parent,0,76,968,468,0x081321);
 ui_theme_surface(root,UI_PAGE_SURFACE,1);
 lv_obj_t *kpi=box(root,0,0,164,328,0x0D2437);
 text(kpi,"TRAFFIC / DEMO",12,12,140,&lv_font_montserrat_14,CYAN);
 const char *captions[]={"SAMPLE VESSELS","UNDERWAY","WAITING","AT BERTH"};
 for(unsigned i=0;i<4;i++){
  char s[16];snprintf(s,sizeof(s),"%02u",maritime_demo_count(5,i==0?3:i-1));
  text(kpi,s,12,40+(int)i*70,128,&lv_font_montserrat_28,i==2?AMBER:WHITE);
  text(kpi,captions[i],12,74+(int)i*70,145,&lv_font_montserrat_14,MUTED);
 }
 lv_obj_t *map=box(root,176,0,570,328,0x0A1C2D);
 lv_obj_t *image=lv_image_create(map);lv_image_set_src(image,&great_lakes_basemap);lv_obj_set_pos(image,3,0);
 text(map,"GREAT LAKES / TRAFFIC PICTURE",12,10,420,&lv_font_montserrat_14,CYAN);
 const int lx[]={175,196,320,337,436},ly[]={47,165,105,231,167};
 for(unsigned i=0;i<5;i++)text(map,maritime_demo_lakes[i].name,lx[i],ly[i],120,&lv_font_montserrat_14,MUTED);
 for(unsigned i=0;i<10;i++){
  const maritime_demo_vessel_t *v=&maritime_demo_vessels[i];
  int x=3+80+(int)((v->lon+93)*22.5),y=6+(int)((49-v->lat)*31.8);
  lv_obj_t *b=box(map,x-22,y-22,44,44,0x0A1C2D);
  lv_obj_set_style_bg_opa(b,LV_OPA_TRANSP,0);lv_obj_set_style_border_width(b,0,0);
  lv_obj_t *symbol=text(b,v->status==DEMO_UNDERWAY?LV_SYMBOL_UP:v->status==DEMO_WAITING?LV_SYMBOL_PAUSE:LV_SYMBOL_STOP,14,13,24,&lv_font_montserrat_16,state_colors[v->status]);
  if(v->status==DEMO_UNDERWAY){
   lv_obj_set_style_transform_pivot_x(symbol,8,0);lv_obj_set_style_transform_pivot_y(symbol,8,0);
   lv_obj_set_style_transform_rotation(symbol,v->heading*10,0);
  }
  bind(b,vessel_detail,i);
 }
 text(map,"N ^  /  Natural Earth",12,249,245,&lv_font_montserrat_14,MUTED);
 for(unsigned i=0;i<5;i++){
  lv_obj_t *b=box(map,8+(int)i*111,276,106,44,0x12364A);char s[40];
  snprintf(s,sizeof(s),"%s\n2 TARGETS",maritime_demo_lakes[i].name);
  text(b,s,5,5,100,&lv_font_montserrat_14,CYAN);bind(b,lake_detail,i);
 }
 lv_obj_t *feature=box(root,758,0,210,158,0x0D2437);
 text(feature,"FEATURED / DEMO",12,12,188,&lv_font_montserrat_14,CYAN);
 /* Lightweight native ship silhouette. */
 lv_obj_t *hull=box(feature,16,47,175,16,0x386279);lv_obj_set_style_radius(hull,8,0);
 box(feature,148,33,24,16,0x9FC7D6);box(feature,28,40,104,7,0x4B8298);
 text(feature,"NORTHSTAR",12,76,186,&lv_font_montserrat_20,WHITE);
 text(feature,"12.4 kn / 045 deg\nTo Thunder Bay  >",12,106,186,&lv_font_montserrat_14,MUTED);bind(feature,vessel_detail,0);
 lv_obj_t *conditions=box(root,758,170,210,72,0x0D2437);
 text(conditions,"LAKE CONDITIONS >",12,10,187,&lv_font_montserrat_14,CYAN);
 text(conditions,"Wind 8-14 kn\nWaves 0.4-1.2 m / demo",12,32,190,&lv_font_montserrat_14,WHITE);bind(conditions,conditions_detail,0);
 lv_obj_t *ports=box(root,758,254,210,74,0x0D2437);
 text(ports,"PORT ACTIVITY >",12,10,187,&lv_font_montserrat_14,CYAN);
 text(ports,"10 sample port calls\nTap for port board",12,33,187,&lv_font_montserrat_14,WHITE);bind(ports,ports_detail,0);
 for(unsigned i=0;i<5;i++){
  lv_obj_t *b=box(root,(int)i*196,340,184,86,0x0D2437);
  text(b,i==4?"ST. LAWRENCE":maritime_demo_waterways[i].name,10,10,164,&lv_font_montserrat_14,CYAN);
  text(b,maritime_demo_waterways[i].summary,10,34,164,&lv_font_montserrat_14,WHITE);
  text(b,"DEMO / DETAILS >",10,61,168,&lv_font_montserrat_14,MUTED);bind(b,waterway_detail,i);
 }
 text(root,LV_SYMBOL_UP " Underway",4,444,170,&lv_font_montserrat_14,CYAN);
 text(root,LV_SYMBOL_PAUSE " Waiting",184,444,150,&lv_font_montserrat_14,AMBER);
 text(root,LV_SYMBOL_STOP " At berth",344,444,150,&lv_font_montserrat_14,0xA8B9D1);
 text(root,"ALL VALUES SIMULATED / NO LIVE FEED",530,444,438,&lv_font_montserrat_14,AMBER);
}
