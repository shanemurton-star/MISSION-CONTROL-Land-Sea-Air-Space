"""Independent PNG reference probes against actual C compositor output.
No network or generated expected raster is used by the C test itself.
"""
import argparse, json, math, struct
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('artifacts',type=Path);a=p.parse_args();checked=0
for name in ('world','great-lakes','soo','welland','detroit','stclair','seaway'):
 for z in (1,2,4):
  im=Image.open(a.artifacts/'reproduced/previews'/f'{name}-{z}x.png').convert('RGB');w,h=im.size
  data=(a.artifacts/f'{name}-{z}x.rgb565').read_bytes();assert len(data)==576*288*2
  def rgb565(x,y):
   r,g,b=im.getpixel((min(w-1,x),min(h-1,y)));return (r>>3)<<11|(g>>2)<<5|b>>3
  xs=set(range(0,576,17))|{0,575,155,156,255,256,257,411,412};ys=set(range(0,288,13))|{0,287,175,176,255,256}
  for y in ys:
   for x in xs:
    endpoint=name=='world';fx=((x+(0 if endpoint else .5)+100.25*z)/z)*z-(0 if endpoint else .5);fy=((y+(0 if endpoint else .5)+80.375*z)/z)*z-(0 if endpoint else .5)
    fx=max(0,min(w-1,fx));fy=max(0,min(h-1,fy));ix,iy=math.floor(fx),math.floor(fy);wx=math.floor((fx-ix)*256+.5);wy=math.floor((fy-iy)*256+.5)
    v=[rgb565(ix,iy),rgb565(ix+1,iy),rgb565(ix,iy+1),rgb565(ix+1,iy+1)];expected=0
    for shift,mask in ((11,31),(5,63),(0,31)):
     top=((v[0]>>shift)&mask)*(256-wx)+((v[1]>>shift)&mask)*wx;bottom=((v[2]>>shift)&mask)*(256-wx)+((v[3]>>shift)&mask)*wx
     expected|=(((top*(256-wy)+bottom*wy+32768)>>16)&mask)<<shift
    logical_x=(x+(0 if endpoint else .5)+100.25*z)/z;logical_y=(y+(0 if endpoint else .5)+80.375*z)/z
    if logical_x>(575 if endpoint else w/z) or logical_y>(287 if endpoint else h/z):expected=0x0106
    actual=struct.unpack_from('<H',data,(y*576+x)*2)[0];assert expected==actual,(name,z,x,y,expected,actual);checked+=1
print(f'PASS: {checked} independent PNG reference probes across 21 fractional frames, including core seams and partial edges')
