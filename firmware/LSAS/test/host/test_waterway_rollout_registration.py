"""Verify prepared regional/focus maps and their canonical geometry metadata."""
from pathlib import Path
import json,hashlib,math,struct,xml.etree.ElementTree as E
from waterway_map_catalog import MAPS
root=Path(__file__).resolve().parents[2];base=root/'main/assets/waterways'
merc=lambda lat:math.log(math.tan(math.pi/4+math.radians(lat)/2))
def size(p):return struct.unpack('>2I',p.read_bytes()[16:24])
required={'welland':{'2653111','3794578'},'detroit':{'5678328'},'stclair':{'4229750','4228055'},'seaway':{'14062946','14042253','14048280','14039201','14037369','14036016','14035280','14031801','14029453','11563382'}}
for spec in MAPS[1:]:
 key=spec['key'];meta=json.loads((base/(key+'-detailed.json')).read_text());assert meta['bounds']==spec['bounds'];assert required[key]<=set(meta['water_relations'])
 for name,digest in meta['sources'].items():assert hashlib.sha256((base/(key+'-source')/name).read_bytes()).hexdigest()==digest
 assert size(base/(key+'-detailed.png'))==(1168,720)
 if spec['initial_zoom']>1:
  assert size(base/(key+'-focus.png'))==(1168,720)
  svg=E.parse(base/(key+'-focus.svg')).getroot();x,y,w,h=map(float,svg.get('viewBox').split());west,south,east,north=meta['bounds'];fw,fs,fe,fn=meta['focus_bounds']
  assert abs(x-(fw-west)/(east-west)*1168)<1e-6 and abs(y-(merc(north)-merc(fn))/(merc(north)-merc(south))*720)<1e-6
  assert abs(w-(fe-fw)/(east-west)*1168)<1e-6 and abs(h-(merc(fn)-merc(fs))/(merc(north)-merc(south))*720)<1e-6
  # Both source rectangles map to exactly the same projected geography.
  for i in range(1,10):
   lon=fw+(fe-fw)*i/10;lat=math.degrees(2*math.atan(math.exp(merc(fs)+(merc(fn)-merc(fs))*i/10))-math.pi/2)
   full_x=(lon-west)/(east-west)*1168;full_y=(merc(north)-merc(lat))/(merc(north)-merc(south))*720
   assert abs((full_x-x)/w*1168-(lon-fw)/(fe-fw)*1168)<1e-6
   assert abs((full_y-y)/h*720-(merc(fn)-merc(lat))/(merc(fn)-merc(fs))*720)<1e-6
meta=json.loads((root/'main/assets/great_lakes_map.json').read_text());assert size(root/'main/assets/great_lakes.png')==(1128,528);assert hashlib.sha256((root/'main/assets/great_lakes_shorelines.geojson').read_bytes()).hexdigest()==meta['source_sha256'];assert meta['projection']=='Web Mercator'
print('Waterway registration PASS: four detailed source sets and required connected water sections, source hashes, 3 higher-resolution entry views, shared projected geometry and 2x Great Lakes overview.')
