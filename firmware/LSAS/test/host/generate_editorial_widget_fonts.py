"""Reusable full-width Roboto editorial roles. Existing font foundation stays unchanged."""
from pathlib import Path
import subprocess,json,hashlib,re
r=Path(__file__).resolve().parents[2];b=r/'build/editorial-coordinated/fonts';b.mkdir(parents=True,exist_ok=True)
source=r/'test/host/fonts/roboto/Roboto.ttf';converter=r/'build/weather-locked-dark/font-tools/node_modules/lv_font_conv/lv_font_conv.js'
raw_out='/* Uncompressed reference for native roundtrip only. */\n#include \"editorial_widget_fonts.h\"\n';symbols=''.join(chr(i) for i in list(range(32,127))+list(range(160,256))+[0x2013,0x2014,0x2026,0x2212]);out='/* Roboto full width, SIL OFL 1.1. test/host/fonts/roboto/OFL.txt. */\n#include "editorial_widget_fonts.h"\n';roles=[]
for name,size,weight in [('ed_heading_font',28,700),('ed_section_font',24,700),('ed_number_font',44,750),('ed_metric_number_font',60,750),('ed_hero_number_font',72,750)]:
 face=r/f'build/weather-locked-dark/Roboto-{weight}-full.ttf';assert face.exists(), 'Run the Weather font preparation first'
 p=b/f'{name}.c';subprocess.run(['node',str(converter),'--font',str(face),'--size',str(size),'--bpp','4','--format','lvgl','--lv-font-name',name,'--lv-include','lvgl.h','--symbols',('0123456789+-%°/.,− ' if 'number' in name else symbols),'--output',str(p)],check=True,stdout=subprocess.DEVNULL)
 rawp=b/f'{name}-raw.c'
 subprocess.run(['node',str(converter),'--font',str(face),'--size',str(size),'--bpp','4','--format','lvgl','--no-compress','--lv-font-name',name,'--lv-include','lvgl.h','--symbols',('0123456789+-%°/.,− ' if 'number' in name else symbols),'--output',str(rawp)],check=True,stdout=subprocess.DEVNULL)
 s=p.read_text();raw=rawp.read_text()
 for local in ['glyph_bitmap','glyph_dsc','unicode_list_0','unicode_list_1','unicode_list_2','unicode_list_3','cmaps','kern_left_class_mapping','kern_right_class_mapping','kern_class_values','kern_classes','kern_pair_glyph_ids','kern_pair_values','kern_pairs','font_dsc','cache']:
  s=re.sub(r'(?<!\.)\b'+local+r'\b',name+'_'+local,s)
  raw=re.sub(r'(?<!\.)\b'+local+r'\b',name+'_'+local,raw)
 out+=s+'\n';raw_out+=raw+'\n';roles.append({'name':name,'pixels':size,'weight':weight,'width':100,'symbols':('0123456789+-%°/.,− ' if 'number' in name else symbols)})
(b/'uncompressed.c').write_text(raw_out);p=r/'main/editorial_widget_fonts.c';p.write_text(out);print('lv_font_conv lossless 4bpp compression; raw reference emitted separately')
(r/'main/editorial_widget_fonts.h').write_text('#pragma once\n#include "lvgl.h"\nextern const lv_font_t ed_heading_font;\nextern const lv_font_t ed_section_font;\nextern const lv_font_t ed_number_font;\nextern const lv_font_t ed_metric_number_font;\nextern const lv_font_t ed_hero_number_font;\n')
(r/'main/editorial_widget_fonts.json').write_text(json.dumps({'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'bitmap':'lossless 4bpp RLE','roles':roles},indent=2)+'\n')
