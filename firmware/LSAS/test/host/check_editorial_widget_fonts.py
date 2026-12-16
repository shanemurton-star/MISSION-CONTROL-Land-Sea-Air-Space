from pathlib import Path
import subprocess,os,re
r=Path(__file__).resolve().parents[2];b=r/'build/editorial-coordinated/fonts';raw=(b/'uncompressed.c').read_text();raw=re.sub(r'\bed_(heading|section|number|metric_number|hero_number)_font\b',r'raw_ed_\1_font',raw);(b/'raw.c').write_text(raw)
(b/'roundtrip.c').write_text('''#include "lvgl.h"
#include "editorial_widget_fonts.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
extern const lv_font_t raw_ed_heading_font,raw_ed_section_font,raw_ed_number_font,raw_ed_metric_number_font,raw_ed_hero_number_font;
static uint32_t pixels[1024*600],before[1024*600];
static void flush(lv_display_t *d,const lv_area_t *a,uint8_t *p){(void)a;(void)p;lv_display_flush_ready(d);}
int main(void){lv_init();lv_display_t *d=lv_display_create(1024,600);lv_display_set_buffers(d,pixels,NULL,sizeof(pixels),LV_DISPLAY_RENDER_MODE_DIRECT);lv_display_set_flush_cb(d,flush);lv_obj_t *label=lv_label_create(lv_screen_active());lv_obj_set_size(label,1000,580);char symbols[800];unsigned n=0;for(unsigned i=32;i<127;i++)symbols[n++]=i;for(unsigned i=160;i<256;i++){symbols[n++]=0xc0|(i>>6);symbols[n++]=0x80|(i&63);}strcpy(symbols+n,"–—…−");lv_label_set_text(label,symbols);const lv_font_t *packed[]={&ed_heading_font,&ed_section_font,&ed_number_font,&ed_metric_number_font,&ed_hero_number_font},*raw[]={&raw_ed_heading_font,&raw_ed_section_font,&raw_ed_number_font,&raw_ed_metric_number_font,&raw_ed_hero_number_font};for(unsigned i=0;i<5;i++){if(i>=2)lv_label_set_text(label,"0123456789+-%°/.,− ");lv_obj_set_style_text_font(label,raw[i],0);lv_refr_now(d);memcpy(before,pixels,sizeof(before));lv_obj_set_style_text_font(label,packed[i],0);lv_refr_now(d);assert(!memcmp(before,pixels,sizeof(before)));}lv_deinit();puts("Editorial heading fonts PASS: lossless native pixels across ASCII, Latin-1 and punctuation.");}
''')
flags=['-std=c11','-fsanitize=address,undefined','-DLV_CONF_INCLUDE_SIMPLE','-I'+str(r/'test/host/ham_ui'),'-I'+str(r/'managed_components/lvgl__lvgl'),'-I'+str(r/'main')];objects=[]
for i,f in enumerate([b/'roundtrip.c',b/'raw.c',r/'main/editorial_widget_fonts.c']):
 o=b/f'{i}.o';subprocess.run(['cc',*flags,'-c',str(f),'-o',str(o)],check=True);objects.append(str(o))
subprocess.run(['c++','-fsanitize=address,undefined',*objects,str(r/'build/ham-ui-host/lvgl/lib/liblvgl.a'),'-lm','-o',str(b/'roundtrip')],check=True)
subprocess.run([str(b/'roundtrip')],check=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
