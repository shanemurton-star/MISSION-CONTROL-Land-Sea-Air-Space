"""Compare native LVGL pixels before/after the new roles' lossless RLE stage."""
from pathlib import Path
import json,re,subprocess,os
root=Path(__file__).resolve().parents[2];out=root/'build/mission-editorial/font-roundtrip';out.mkdir(parents=True,exist_ok=True)
roles=json.loads((root/'main/mission_editorial_fonts.json').read_text())['roles'];raw=(root/'build/mission-editorial/fonts-before-compression.c').read_text();raw=re.sub(r'\b(mc_|rf_|contact_)(\w+)',r'raw_\1\2',raw);(out/'raw-fonts.c').write_text(raw)
head='';pairs=''
for r in roles:
 n=r['name'];head+=f'extern const lv_font_t raw_{n};\n';pairs+='{&'+n+',&raw_'+n+','+json.dumps(r['symbols'])+'},\n'
src='''#include "lvgl.h"
#include "mission_editorial_fonts.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
'''+head+'''
static uint32_t buffer[1024*600],before[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){(void)a;(void)p;lv_display_flush_ready(d);}
static void render(lv_obj_t *label,const lv_font_t *font){lv_obj_set_style_text_font(label,font,0);lv_obj_update_layout(lv_screen_active());lv_obj_invalidate(lv_screen_active());lv_refr_now(NULL);lv_obj_invalidate(lv_screen_active());lv_refr_now(NULL);}
int main(void){lv_init();lv_display_t *d=lv_display_create(1024,600);lv_display_set_buffers(d,buffer,NULL,sizeof(buffer),LV_DISPLAY_RENDER_MODE_DIRECT);lv_display_set_flush_cb(d,flush);lv_obj_set_style_bg_color(lv_screen_active(),lv_color_black(),0);lv_obj_set_style_bg_opa(lv_screen_active(),255,0);
struct {const lv_font_t *packed,*raw;const char *symbols;} pairs[]={'''+pairs+'''};
for(unsigned i=0;i<sizeof(pairs)/sizeof(pairs[0]);i++){lv_obj_clean(lv_screen_active());lv_obj_t *label=lv_label_create(lv_screen_active());lv_obj_set_pos(label,0,0);lv_obj_set_size(label,1000,580);lv_label_set_long_mode(label,LV_LABEL_LONG_WRAP);lv_label_set_text(label,pairs[i].symbols);lv_obj_set_style_text_color(label,lv_color_white(),0);render(label,pairs[i].raw);memcpy(before,buffer,sizeof(buffer));unsigned visible=0;for(unsigned p=0;p<1024*600;p++)visible+=(before[p]&0xffffff)!=0;assert(visible>100);render(label,pairs[i].packed);assert(!memcmp(before,buffer,sizeof(buffer)));}
lv_deinit();puts("Lossless font RLE PASS: all scoped role glyph sets produce identical native LVGL pixels before/after compression.");}
'''
(out/'test.c').write_text(src)
flags=['-std=c11','-fsanitize=address,undefined','-fno-omit-frame-pointer','-DLV_CONF_INCLUDE_SIMPLE','-I'+str(root/'test/host/ham_ui'),'-I'+str(root/'managed_components/lvgl__lvgl'),'-I'+str(root/'main')]
objs=[]
for i,file in enumerate([out/'test.c',out/'raw-fonts.c',root/'main/mission_editorial_fonts.c']):
 obj=out/f'{i}.o';subprocess.run(['cc',*flags,'-c',str(file),'-o',str(obj)],check=True);objs.append(str(obj))
binary=out/'test';subprocess.run(['c++','-fsanitize=address,undefined',*objs,str(root/'build/ham-ui-host/lvgl/lib/liblvgl.a'),'-lm','-o',str(binary)],check=True)
subprocess.run([str(binary)],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
