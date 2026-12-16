#include "aprs_dashboard.h"
#include "editorial_widget_fonts.h"
#include "mission_home.h"
#include "pota_service.h"
#include "aprs_parser.h"
#include <ctype.h>
extern const lv_font_t aprs_count_font;
#include <math.h>
#include <stdio.h>
#include <string.h>
uint32_t aprs_symbol_color(aprs_station_type_t type){
 const uint32_t colors[]={UI_MUTED,UI_AMBER,UI_MINT,0x98CFE4,0xBDAFCE,0xA7B1CF,0xD5A981};return colors[(unsigned)type<=APRS_STATION_OBJECT?type:0];
}
static void symbol_draw(lv_event_t *e){
 lv_obj_t *o=lv_event_get_target_obj(e);uintptr_t v=(uintptr_t)lv_obj_get_user_data(o);unsigned type=v&255;lv_color_t color=lv_color_hex(v>>8);lv_area_t a;lv_obj_get_coords(o,&a);float s=(lv_area_get_width(&a)-4)/24.f,ox=a.x1+2,oy=a.y1+2;lv_layer_t *layer=lv_event_get_layer(e);
 lv_draw_line_dsc_t l;lv_draw_line_dsc_init(&l);l.color=color;l.width=2;l.round_start=l.round_end=true;
#define LINE(x,y,u,v) do{l.p1=(lv_point_precise_t){ox+(x)*s,oy+(y)*s};l.p2=(lv_point_precise_t){ox+(u)*s,oy+(v)*s};lv_draw_line(layer,&l);}while(0)
#define RECT(x,y,w,h,c,r) do{lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.bg_color=(c);d.bg_opa=LV_OPA_COVER;d.radius=(r);lv_area_t b={ox+(x)*s,oy+(y)*s,ox+((x)+(w))*s,oy+((y)+(h))*s};lv_draw_rect(layer,&d,&b);}while(0)
 if(type==APRS_STATION_MOBILE){LINE(3,10,6,3);LINE(6,3,18,3);LINE(18,3,21,10);RECT(1,10,22,10,color,3);RECT(3,18,4,5,color,1);RECT(17,18,4,5,color,1);RECT(4,12,4,3,lv_color_hex(UI_PAGE_SURFACE),1);RECT(16,12,4,3,lv_color_hex(UI_PAGE_SURFACE),1);}
 else if(type==APRS_STATION_FIXED){lv_draw_triangle_dsc_t t;lv_draw_triangle_dsc_init(&t);t.color=color;t.opa=LV_OPA_COVER;t.p[0]=(lv_point_precise_t){ox,oy+11*s};t.p[1]=(lv_point_precise_t){ox+12*s,oy};t.p[2]=(lv_point_precise_t){ox+24*s,oy+11*s};lv_draw_triangle(layer,&t);RECT(4,10,16,13,color,0);RECT(10,15,5,8,lv_color_hex(UI_PAGE_SURFACE),0);}
 else if(type==APRS_STATION_WEATHER){lv_draw_arc_dsc_t d;lv_draw_arc_dsc_init(&d);d.color=color;d.width=2;d.center=(lv_point_t){ox+11*s,oy+8*s};d.radius=7*s;d.start_angle=180;d.end_angle=355;lv_draw_arc(layer,&d);d.center=(lv_point_t){ox+19*s,oy+11*s};d.radius=4*s;d.start_angle=270;d.end_angle=90;lv_draw_arc(layer,&d);d.center=(lv_point_t){ox+4*s,oy+12*s};d.radius=4*s;d.start_angle=90;d.end_angle=270;lv_draw_arc(layer,&d);LINE(4,16,19,16);LINE(7,20,5,23);LINE(13,20,11,23);LINE(19,20,17,23);}
 else if(type==APRS_STATION_DIGIPEATER||type==APRS_STATION_IGATE){LINE(12,1,23,12);LINE(23,12,12,23);LINE(12,23,1,12);LINE(1,12,12,1);if(type==APRS_STATION_IGATE){LINE(9,8,15,8);LINE(12,8,12,17);}}
 else if(type==APRS_STATION_OBJECT){LINE(2,2,22,2);LINE(22,2,22,22);LINE(22,22,2,22);LINE(2,22,2,2);LINE(6,12,18,12);LINE(12,6,12,18);}
 else{lv_draw_arc_dsc_t d;lv_draw_arc_dsc_init(&d);d.color=color;d.width=2;d.center=(lv_point_t){ox+12*s,oy+12*s};d.radius=9*s;d.start_angle=0;d.end_angle=360;lv_draw_arc(layer,&d);}
#undef LINE
#undef RECT
}
lv_obj_t *aprs_symbol_create(lv_obj_t *p,int x,int y,int size){lv_obj_t *o=ed_box(p,x,y,size,size);lv_obj_add_event_cb(o,symbol_draw,LV_EVENT_DRAW_MAIN,NULL);return o;}
void aprs_symbol_set(lv_obj_t *o,aprs_station_type_t t,uint32_t c){uintptr_t v=((uintptr_t)c<<8)|t;if((uintptr_t)lv_obj_get_user_data(o)!=v){lv_obj_set_user_data(o,(void*)v);lv_obj_invalidate(o);}}
static void star_draw(lv_event_t *e){
 lv_obj_t *o=lv_event_get_target_obj(e);lv_area_t a;lv_obj_get_coords(o,&a);lv_layer_t *layer=lv_event_get_layer(e);
 lv_draw_triangle_dsc_t d;lv_draw_triangle_dsc_init(&d);d.color=lv_color_hex(UI_AMBER);d.opa=LV_OPA_COVER;
 float cx=(a.x1+a.x2)/2.f,cy=(a.y1+a.y2)/2.f,r=lv_area_get_width(&a)/2.f-1;
 for(unsigned i=0;i<10;i++){float q=(-90+i*36)*3.14159265f/180,qn=(-90+(i+1)*36)*3.14159265f/180;
 d.p[0]=(lv_point_precise_t){cx,cy};d.p[1]=(lv_point_precise_t){cx+cosf(q)*r*(i%2?.43f:1),cy+sinf(q)*r*(i%2?.43f:1)};
 d.p[2]=(lv_point_precise_t){cx+cosf(qn)*r*(i%2?1:.43f),cy+sinf(qn)*r*(i%2?1:.43f)};lv_draw_triangle(layer,&d);}
}
static void set(lv_obj_t *o,const char *t){if(strcmp(lv_label_get_text(o),t))lv_label_set_text(o,t);}
void aprs_dashboard_create(aprs_dashboard_t *v,int selected,lv_event_cb_t menu,lv_event_cb_t settings,lv_event_cb_t filter,lv_event_cb_t zoom,lv_event_cb_t detail){
 memset(v,0,sizeof(*v));lv_obj_t *s=lv_screen_active();ed_page(s);ed_header(s,"APRS OPERATIONS",menu,settings);
 v->source=ed_text(s,"APRS-IS · Connecting",UI_TYPE_BODY,UI_AMBER,680,13,270,30);lv_obj_set_style_text_align(v->source,LV_TEXT_ALIGN_RIGHT,0);v->lamp=ed_box(s,662,23,10,10);lv_obj_set_style_radius(v->lamp,LV_RADIUS_CIRCLE,0);lv_obj_set_style_bg_opa(v->lamp,LV_OPA_COVER,0);
 ed_text(s,"Regional activity",UI_TYPE_SECTION,UI_TEXT,22,62,540,34);
 const char *tabs[]={"All","Mobile","Fixed","WX","Digi","Favorites"};const int xs[]={22,82,170,249,307,367},ws[]={50,78,69,49,50,137};
 for(unsigned i=0;i<6;i++){v->tabs[i]=ed_button(s,tabs[i],xs[i],94,ws[i],40,filter,(void*)(uintptr_t)i);lv_obj_add_flag(v->tabs[i],LV_OBJ_FLAG_CHECKABLE);lv_obj_set_ext_click_area(v->tabs[i],2);lv_obj_t *t=lv_obj_get_child(v->tabs[i],0);lv_obj_set_style_text_color(t,lv_color_hex((int)i==selected?UI_MINT:UI_TEXT),0);lv_obj_set_style_text_color(v->tabs[i],lv_color_hex(UI_MINT),LV_STATE_CHECKED);lv_obj_set_style_border_color(v->tabs[i],lv_color_hex(UI_MINT),LV_STATE_CHECKED);lv_obj_set_style_border_width(v->tabs[i],2,LV_STATE_CHECKED);lv_obj_set_style_border_side(v->tabs[i],LV_BORDER_SIDE_BOTTOM,LV_STATE_CHECKED);if((int)i==selected)lv_obj_add_state(v->tabs[i],LV_STATE_CHECKED);}
 lv_obj_t *fav_icon=ed_box(v->tabs[5],2,12,17,17);lv_obj_add_event_cb(fav_icon,star_draw,LV_EVENT_DRAW_MAIN,NULL);lv_obj_t *fav_text=lv_obj_get_child(v->tabs[5],0);lv_obj_set_x(fav_text,20);lv_obj_set_width(fav_text,117);
 v->plot=ed_box(s,22,136,POTA_MAP_VIEW_WIDTH,POTA_MAP_VIEW_HEIGHT);lv_obj_add_flag(v->plot,LV_OBJ_FLAG_CLICKABLE);v->content=ed_box(v->plot,0,0,POTA_MAP_VIEW_WIDTH,POTA_MAP_VIEW_HEIGHT);v->layer=ed_box(v->content,0,0,POTA_MAP_VIEW_WIDTH,POTA_MAP_VIEW_HEIGHT);
 const char *controls[]={"−","Home","+"};const int zx[]={462,504,562},zw[]={36,54,34};
 for(unsigned i=0;i<3;i++){v->zoom[i]=ed_button(v->plot,controls[i],zx[i]-10,6,zw[i],40,zoom,(void*)(intptr_t)((int)i-1));lv_obj_set_style_bg_color(v->zoom[i],lv_color_hex(UI_CONTROL_SURFACE),0);lv_obj_set_style_bg_opa(v->zoom[i],LV_OPA_COVER,0);lv_obj_set_style_radius(v->zoom[i],5,0);lv_obj_set_style_opa(v->zoom[i],LV_OPA_40,LV_STATE_DISABLED);lv_obj_set_ext_click_area(v->zoom[i],5);}
 v->map_status=ed_text(s,"Preparing regional map…",UI_TYPE_SMALL,UI_AMBER,22,576,570,20);
 v->coverage=ed_text(v->plot,"North up",UI_TYPE_SMALL,UI_TEXT,8,POTA_MAP_VIEW_HEIGHT-23,210,23);
 lv_obj_t *at=ed_text(v->plot,"© OpenStreetMap contributors",UI_TYPE_SMALL,UI_TEXT,300,POTA_MAP_VIEW_HEIGHT-23,288,23);lv_obj_set_style_text_align(at,LV_TEXT_ALIGN_RIGHT,0);lv_obj_set_style_bg_color(at,lv_color_hex(UI_PAGE_SURFACE),0);lv_obj_set_style_bg_opa(at,LV_OPA_70,0);
 v->home_label=ed_text(v->content,"",UI_TYPE_BODY,UI_TEXT,0,0,130,26);lv_obj_add_flag(v->home_label,LV_OBJ_FLAG_HIDDEN);
 editorial_rule(s,628,60,1,487);ed_text(s,"Stations nearby",UI_TYPE_SECTION,UI_TEXT,646,62,360,34);
 v->tracked=ed_text(s,"--",UI_TYPE_METRIC,UI_TEXT,660,96,144,52);v->packets=ed_text(s,"--",UI_TYPE_METRIC,UI_TEXT,847,96,154,52);editorial_rule(s,799,103,1,48);
 ed_center(ed_text(s,"TRACKED TOTAL",UI_TYPE_CAPTION,UI_MUTED,660,144,144,25));ed_center(ed_text(s,"PACKETS",UI_TYPE_CAPTION,UI_MUTED,847,144,154,25));
 ed_center(v->tracked);ed_center(v->packets);
 v->breakdown=ed_text(s,"Waiting for station data",UI_TYPE_CAPTION,UI_TEXT,647,167,355,29);
 ed_text(s,"STATION / TYPE",UI_TYPE_CAPTION,UI_MUTED,646,196,210,24);lv_obj_t *t=ed_text(s,"DISTANCE / HEARD",UI_TYPE_CAPTION,UI_MUTED,824,196,180,24);lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_RIGHT,0);
 editorial_rule(s,646,220,356,1);v->list=ed_box(s,646,221,362,270);ed_scrollable(v->list);lv_obj_set_style_width(v->list,4,LV_PART_SCROLLBAR);lv_obj_set_style_bg_color(v->list,lv_color_hex(UI_MUTED),LV_PART_SCROLLBAR);lv_obj_set_style_bg_opa(v->list,LV_OPA_60,LV_PART_SCROLLBAR);
 v->empty=ed_text(v->list,"Waiting for retained stations",UI_TYPE_BODY,UI_MUTED,0,12,345,60);
 for(unsigned i=0;i<APRS_DASHBOARD_ROWS;i++){aprs_dashboard_row_t *r=&v->rows[i];r->box=ed_box(v->list,0,i*54,352,54);lv_obj_add_flag(r->box,LV_OBJ_FLAG_CLICKABLE);lv_obj_set_style_bg_color(r->box,lv_color_hex(UI_PRESSED_SURFACE),LV_STATE_PRESSED);lv_obj_set_style_bg_opa(r->box,LV_OPA_COVER,LV_STATE_PRESSED);lv_obj_add_event_cb(r->box,detail,LV_EVENT_SHORT_CLICKED,(void*)(uintptr_t)(0x1000U|i));r->icon=aprs_symbol_create(r->box,0,9,30);r->name=ed_text(r->box,"",UI_TYPE_BODY,UI_TEXT,48,4,170,26);r->type=ed_text(r->box,"",UI_TYPE_BODY,UI_MUTED,48,28,170,25);r->distance=ed_text(r->box,"",UI_TYPE_BODY,UI_TEXT,238,4,112,26);lv_obj_set_style_text_align(r->distance,LV_TEXT_ALIGN_RIGHT,0);r->heard=ed_text(r->box,"",UI_TYPE_CAPTION,UI_MUTED,238,30,112,22);lv_obj_set_style_text_align(r->heard,LV_TEXT_ALIGN_RIGHT,0);r->favorite=ed_box(r->box,218,6,18,18);lv_obj_add_event_cb(r->favorite,star_draw,LV_EVENT_DRAW_MAIN,NULL);editorial_rule(r->box,0,53,352,1);lv_obj_add_flag(r->box,LV_OBJ_FLAG_HIDDEN);}
 ed_text(s,"Tap a station for details",UI_TYPE_BODY,UI_MUTED,646,501,355,27);
 const aprs_station_type_t kinds[]={APRS_STATION_FIXED,APRS_STATION_MOBILE,APRS_STATION_WEATHER,APRS_STATION_DIGIPEATER};const char *names[]={"Fixed","Mobile","Weather","Digi / IGate"};const int lx[]={28,135,259,393};
 for(unsigned i=0;i<4;i++){lv_obj_t *icon=aprs_symbol_create(s,lx[i],513,27);aprs_symbol_set(icon,kinds[i],aprs_symbol_color(kinds[i]));ed_text(s,names[i],UI_TYPE_BODY,UI_TEXT,lx[i]+32,515,i==3?180:98,27);}
 editorial_rule(s,16,552,992,1);ed_text(s,"APRS-IS · Receive only",UI_TYPE_BODY,UI_TEXT,20,558,450,28);v->receipt=ed_text(s,"Last decoded packet · Unknown",UI_TYPE_BODY,UI_TEXT,594,558,412,28);lv_obj_set_style_text_align(v->receipt,LV_TEXT_ALIGN_RIGHT,0);
}
void aprs_dashboard_source(aprs_dashboard_t *v,const char *t,uint32_t c){set(v->source,t);ed_fit_label(v->source,UI_TYPE_BODY);ed_optical_center(v->source,lv_obj_get_style_text_font(v->source,0),27);lv_obj_set_style_text_color(v->source,lv_color_hex(c),0);lv_point_t z;lv_text_get_size(&z,t,lv_obj_get_style_text_font(v->source,0),0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);lv_obj_set_x(v->lamp,950-z.x-18);lv_obj_set_style_bg_color(v->lamp,lv_color_hex(c),0);}
void aprs_dashboard_row(aprs_dashboard_t *v,unsigned i,const aprs_station_t *s,bool favorite,int64_t now){
 if(i>=APRS_DASHBOARD_ROWS){return;}
 aprs_dashboard_row_t *r=&v->rows[i];set(r->name,s->observation.identity);ed_fit_label(r->name,UI_TYPE_BODY);const char *types[]={"Other","Mobile","Fixed","Weather","Digipeater","IGate","Object"};set(r->type,types[(unsigned)s->observation.type<=APRS_STATION_OBJECT?s->observation.type:0]);char t[48];if(s->observation.has_position&&isfinite(s->distance_miles)&&s->distance_miles>=0)snprintf(t,sizeof(t),"%.1f mi",s->distance_miles);else snprintf(t,sizeof(t),"-- mi");set(r->distance,t);
 int64_t age=now-s->observation.heard_at_utc;if(now<=1704067200||s->observation.heard_at_utc<=0||age<0)snprintf(t,sizeof(t),"Time unknown");else if(age<60)snprintf(t,sizeof(t),"%lld s ago",(long long)age);else if(age<3600)snprintf(t,sizeof(t),"%lld m ago",(long long)age/60);else snprintf(t,sizeof(t),"%lld h ago",(long long)age/3600);set(r->heard,t);
 aprs_symbol_set(r->icon,s->observation.type,aprs_symbol_color(s->observation.type));if(favorite)lv_obj_remove_flag(r->favorite,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(r->favorite,LV_OBJ_FLAG_HIDDEN);
}

static void count_text(lv_obj_t *label,uint32_t number){
 char raw[16],pretty[20];snprintf(raw,sizeof(raw),"%lu",(unsigned long)number);
 unsigned n=strlen(raw),j=0;for(unsigned i=0;i<n;i++){if(i&&(n-i)%3==0)pretty[j++]=',';pretty[j++]=raw[i];}pretty[j]=0;set(label,pretty);
 const lv_font_t *fonts[]={&aprs_count_font,&mission_header_font,&mission_value_font};
 for(unsigned i=0;i<3;i++){lv_point_t size;lv_text_get_size(&size,pretty,fonts[i],0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);if(size.x<=lv_obj_get_style_width(label,0)||i==2){ed_optical_center(label,fonts[i],122);break;}}
}
void aprs_dashboard_counts(aprs_dashboard_t *v,uint32_t tracked,uint32_t packets){count_text(v->tracked,tracked);count_text(v->packets,packets);}
