#include "recovery_art.h"
#include "editorial_widgets.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){(void)a;(void)p;lv_display_flush_ready(d);}
static unsigned text(lv_obj_t *p,const char *s){if(lv_obj_check_type(p,&lv_label_class)&&strstr(lv_label_get_text(p),s))return 1;for(unsigned i=0;i<lv_obj_get_child_count(p);i++)if(text(lv_obj_get_child(p,i),s))return 1;return 0;}
int main(int argc,char **argv){assert(argc==2);recovery_art_host_root(argv[1]);lv_init();lv_display_t *d=lv_display_create(1024,600);static uint32_t buf[1024*24];lv_display_set_buffers(d,buf,NULL,sizeof(buf),LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(d,flush);unsigned peak=0;
 for(unsigned i=0;i<100;i++){for(unsigned j=0;j<5;j++)recovery_art_place(lv_screen_active(),j%2?"satellite_iss":"aircraft_0",j*10,j*10,580,200);unsigned n=recovery_art_live_bytes();assert(n>0&&n<=5*640*320*4);if(n>peak)peak=n;recovery_art_place(lv_screen_active(),"aircraft_0",0,0,580,200);assert(recovery_art_live_bytes()==n);lv_obj_update_layout(lv_screen_active());lv_obj_clean(lv_screen_active());assert(recovery_art_live_bytes()==0);}
 const char *bad[]={"absent","../aircraft_0","bad_magic","bad_crc","bad_size","truncated"};for(unsigned i=0;i<6;i++){recovery_art_place(lv_screen_active(),bad[i],0,0,580,200);assert(!recovery_art_live_bytes());assert(text(lv_screen_active(),"unavailable"));lv_obj_clean(lv_screen_active());}
 lv_deinit();printf("Recovery artwork PASS: 100 five-client lifecycle cycles, sixth-client cap, CRC/size/truncation/path checks, all decoded frames released; measured peak %u bytes. Worker scheduling/SD timing needs hardware verification.\n",peak);}
