"""Bounded Mission Control display roles; shared editorial foundation is untouched.
Roboto full width, SIL OFL 1.1, lossless LVGL 4bpp compression.
"""
from pathlib import Path
import json,re,hashlib,subprocess
from PIL import Image,ImageDraw,ImageFont
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
root=Path(__file__).resolve().parents[2];build=root/'build/mission-editorial';build.mkdir(exist_ok=True,parents=True)
source=root/'test/host/fonts/roboto/Roboto.ttf';conv=root/'build/weather-locked-dark/font-tools/node_modules/lv_font_conv/lv_font_conv.js'
roles=[('contact_call_compact',64,700,'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/+- '),('contact_call',92,700,'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/+- '),('rf_hero',40,700,'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/+-., miContact Lookup'),('mc_heading',28,700,'MaritimeAircraftSatellitesRF Operations'),('mc_title',35,800,'MISSION CONTROLWeather'),('mc_temperature',112,900,'0123456789- '),('mc_temperature_compact',84,900,'0123456789- '),('mc_unit',48,700,'FC'),('mc_condition',36,400,'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz /-,.()'),('mc_satellite_count',48,700,'0123456789- '),('mc_outlook',42,800,'GOODFAIRPOORNORMAL- '),('mc_body',19,500,''.join(chr(i) for i in list(range(32,127))+list(range(160,256))+[0x2013,0x2014,0x2026,0x2212])),('mc_summary',24,600,'0123456789Noneactivecachedmphkm/h- ')]
output='/* Roboto full-width, SIL OFL 1.1. See test/host/fonts/roboto/OFL.txt. */\n#include "mission_editorial_fonts.h"\n';head='#pragma once\n#include "lvgl.h"\n';faces={};manifest=[]
def scaled_numerals(name,size,face_path):
 # Uniformly sample the verified Weather-sized 152px master. This avoids
 # small-size hinting changing numeric proportions; no horizontal stretching.
 face=ImageFont.truetype(str(face_path),152);scale=size/152;bits=[];glyphs=['{0}'];ascent=descent=0
 for code in [32,45]+list(range(48,58)):
  ch=chr(code);l,t,r,b=face.getbbox(ch,anchor='ls');w,h=r-l,b-t
  W,H=round(w*scale),round(h*scale);offset=len(bits)
  if w and h:
   im=Image.new('L',(w,h));ImageDraw.Draw(im).text((-l,-t),ch,font=face,fill=255,anchor='ls');im=im.resize((W,H),Image.Resampling.LANCZOS);pixels=[round(v/17) for v in im.tobytes()]
   for i in range(0,len(pixels),2):bits.append(pixels[i]*16+(pixels[i+1] if i+1<len(pixels) else 0))
  ascent=max(ascent,round(-t*scale));descent=max(descent,round(b*scale))
  glyphs.append('{.bitmap_index=%d,.adv_w=%d,.box_w=%d,.box_h=%d,.ofs_x=%d,.ofs_y=%d}'%(offset,round(face.getlength(ch)*scale*16),W,H,round(l*scale),round(-b*scale)))
 rows=',\n'.join(','.join(map(str,bits[i:i+24])) for i in range(0,len(bits),24))
 maps='{.range_start=32,.range_length=1,.glyph_id_start=1,.type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY},{.range_start=45,.range_length=1,.glyph_id_start=2,.type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY},{.range_start=48,.range_length=10,.glyph_id_start=3,.type=LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}'
 return f"static const uint8_t {name}_bits[] = {{ {rows} }};\nstatic const lv_font_fmt_txt_glyph_dsc_t {name}_glyphs[] = {{ {','.join(glyphs)} }};\nstatic const lv_font_fmt_txt_cmap_t {name}_map[] = {{ {maps} }};\nstatic const lv_font_fmt_txt_dsc_t {name}_dsc = {{.glyph_bitmap={name}_bits,.glyph_dsc={name}_glyphs,.cmaps={name}_map,.cmap_num=3,.bpp=4}};\nconst lv_font_t {name}={{.get_glyph_dsc=lv_font_get_glyph_dsc_fmt_txt,.get_glyph_bitmap=lv_font_get_bitmap_fmt_txt,.line_height={ascent+descent},.base_line={descent},.dsc=&{name}_dsc}};\n"

for name,size,weight,symbols in roles:
 if weight not in faces:
  f=instantiateVariableFont(TTFont(source),{'wght':weight,'wdth':100},inplace=True);faces[weight]=build/f'Roboto-{weight}.ttf';f.save(faces[weight])
 if name.startswith('mc_temperature'):
  output+=scaled_numerals(name,size,faces[weight]);head+=f'extern const lv_font_t {name};\n';manifest.append({'name':name,'size':size,'weight':weight,'symbols':symbols,'master_pixels':152,'sampling':'uniform, lossless 4bpp RLE after rasterization'});continue
 p=build/(name+'.c');subprocess.run(['node',str(conv),'--font',str(faces[weight]),'--size',str(size),'--bpp','4','--format','lvgl','--lv-font-name',name,'--lv-include','lvgl.h','--symbols',symbols,'--output',str(p)],check=True,stdout=subprocess.DEVNULL)
 s=p.read_text()
 for local in ['glyph_bitmap','glyph_dsc','unicode_list_0','unicode_list_1','unicode_list_2','unicode_list_3','cmaps','kern_left_class_mapping','kern_right_class_mapping','kern_class_values','kern_classes','kern_pair_glyph_ids','kern_pair_values','kern_pairs','font_dsc','cache']:
  s=re.sub(r'(?<!\.)\b'+local+r'\b',name+'_'+local,s)
 output+=s+'\n';head+=f'extern const lv_font_t {name};\n';manifest.append({'name':name,'size':size,'weight':weight,'symbols':symbols})
(build/'fonts-before-compression.c').write_text(output);(root/'main/mission_editorial_fonts.c').write_text(output);subprocess.run(['node',str(root/'test/host/compress_shared_fonts.cjs'),str(root/'main/mission_editorial_fonts.c')],check=True);(root/'main/mission_editorial_fonts.h').write_text(head);(root/'main/mission_editorial_fonts.json').write_text(json.dumps({'family':'Roboto wdth=100','source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'bitmap':'lossless 4bpp RLE','converter':'lv_font_conv 1.5.3','roles':manifest},indent=2)+'\n')
print('Generated',len(roles),'bounded editorial roles; shared and Weather font files untouched.')
