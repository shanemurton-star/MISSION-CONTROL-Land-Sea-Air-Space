#include "ham_alert_panel.h"
#include "src/libs/lodepng/lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static ham_alert_result_t fixture;static unsigned routes,marks,saves,spot_routes;
static void open_spot(uint32_t id){assert(id==2);spot_routes++;}
bool ham_alert_service_copy(ham_alert_result_t *r){*r=fixture;return true;}
esp_err_t ham_alert_service_configure(const ham_alert_config_t *c){if(!ham_alert_config_valid(c))return ESP_ERR_INVALID_ARG;fixture.state.config=*c;saves++;return ESP_OK;}
void ham_alert_service_mark(uint32_t id,bool dismiss){marks++;for(unsigned i=0;i<fixture.state.count;i++)if(!id||id==fixture.state.entries[i].id){fixture.state.entries[i].read=true;if(dismiss)fixture.state.entries[i].dismissed=true;}}
bool ham_alert_service_get_config(ham_alert_config_t *c){*c=fixture.state.config;return true;}
static void open(ham_alert_kind_t k,const char *id){assert(k==HAM_ALERT_GRID&&!strcmp(id,"K1TEST"));routes++;}
static uint32_t fb[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){for(int y=a->y1;y<=a->y2;y++)memcpy(fb+y*1024+a->x1,p+(y-a->y1)*(a->x2-a->x1+1)*4,(a->x2-a->x1+1)*4);lv_display_flush_ready(d);}
static void shot(const char *dir,const char *name){lv_obj_update_layout(lv_layer_top());lv_obj_invalidate(lv_layer_top());lv_refr_now(lv_display_get_default());uint8_t *rgba=malloc(sizeof(fb));for(unsigned i=0;i<1024*600;i++){uint8_t *s=(uint8_t*)(fb+i),*d=rgba+i*4;d[0]=s[2];d[1]=s[1];d[2]=s[0];d[3]=255;}unsigned char *png;size_t n;assert(!lodepng_encode32(&png,&n,rgba,1024,600));char path[512];snprintf(path,sizeof(path),"%s/%s.png",dir,name);FILE *f=fopen(path,"wb");assert(f);fwrite(png,1,n,f);fclose(f);free(png);free(rgba);}
static lv_obj_t *find(lv_obj_t *o,const char *text){if(lv_obj_check_type(o,&lv_label_class)&&strstr(lv_label_get_text(o),text))return o;for(unsigned i=0;i<lv_obj_get_child_count(o);i++){lv_obj_t *r=find(lv_obj_get_child(o,i),text);if(r)return r;}return NULL;}
static void tap(const char *text){lv_obj_t *l=find(lv_layer_top(),text);assert(l);lv_obj_send_event(lv_obj_get_parent(l),LV_EVENT_SHORT_CLICKED,NULL);}
int main(int argc,char **argv){assert(argc==2);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t buffer[1024*24];lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);ham_alert_defaults(&fixture.state.config);fixture.state.config.rules=63;fixture.preferences_saved=true;fixture.state.count=3;for(unsigned i=0;i<3;i++){ham_alert_t *a=&fixture.state.entries[i];a->id=i+1;a->kind=i;a->observed_at=a->created_at=time(NULL)-120;strcpy(a->identity,"K1TEST");strcpy(a->context,"PREVIEW FIXTURE / source observation");strcpy(a->band,"20m");strcpy(a->mode,"FT8");}
 for(unsigned i=0;i<20;i++){ham_alert_panel_open(open);if(!i)shot(argv[1],"ham-alert-inbox");tap("UNLOGGED GRID");assert(marks==i+1);if(!i)shot(argv[1],"ham-alert-evidence");tap("Open source");assert(routes==i+1);fixture.state.entries[0].read=false;assert(lv_obj_get_child_count(lv_layer_top())==0);}
 ham_alert_panel_set_spotting(open_spot);ham_alert_panel_open(open);tap("WATCHED CALL");tap("Open source");assert(spot_routes==1);
 ham_alert_panel_settings();if(argc>1)shot(argv[1],"ham-alert-rules");tap("SAVE RULES");assert(saves==1);tap("CLOSE");assert(lv_obj_get_child_count(lv_layer_top())==0);lv_deinit();puts("Ham alert native UI PASS: inbox, evidence/action payload lifetime, read marks, rules/save, timer deletion and 20 navigation cycles.");}
