"""Deterministic crop/resize of user-provided generic artwork. No runtime SVG,
network, full-dashboard raster, or oversized on-panel decode required."""
from pathlib import Path
from PIL import Image
import hashlib,json
ROOT=Path(__file__).resolve().parents[2]
src=ROOT/'main/assets/source/maritime-laker-profile-art.png'
im=Image.open(src).convert('RGBA');im=im.crop(im.getchannel('A').getbbox());im.thumbnail((540,176),Image.Resampling.LANCZOS)
canvas=Image.new('RGBA',(540,176));canvas.alpha_composite(im,((540-im.width)//2,(176-im.height)//2));dest=ROOT/'main/assets/cargo_profile_generic.png';canvas.save(dest,optimize=True)
b=dest.read_bytes();c='#include "lvgl.h"\nstatic const uint8_t art[]={\n'+'\n'.join(','.join(map(str,b[i:i+24]))+',' for i in range(0,len(b),24))+'\n};\nconst lv_image_dsc_t cargo_profile_generic={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=540,.h=176},.data=art,.data_size=sizeof(art)};\n';(ROOT/'main/cargo_profile_art.c').write_text(c)
(ROOT/'main/assets/cargo_profile_generic.json').write_text(json.dumps({'source':'User-provided maritime-laker-profile-art.png','source_sha256':hashlib.sha256(src.read_bytes()).hexdigest(),'prepared':'2026-11-10','canvas':[540,176],'decoded_argb_bytes':540*176*4,'compressed_bytes':len(b),'semantics':'Illustrative generic bulk cargo family, never identification or proof of laker subtype'},indent=2))
print(len(b),'compressed bytes',540*176*4,'decoded bytes')
