"""Small one-time official OSM extracts for offline map preparation only."""
from pathlib import Path
import urllib.request,urllib.error,ssl,xml.etree.ElementTree as E,time
ROOT=Path(__file__).resolve().parents[2];base=ROOT/'main/assets/waterways';ctx=ssl.create_default_context(cafile='/etc/ssl/cert.pem')
areas={'detroit':(-83.065,42.320,-83.035,42.340),'stclair':(-82.43,42.97,-82.40,43.0),'welland':(-79.22,43.145,-79.185,43.18),'seaway':(-75.53,44.69,-75.48,44.73)}
def get(url,path):
 if path.exists():return
 req=urllib.request.Request(url,headers={'User-Agent':'MissionControl-offline-map-preparation/1.0'})
 with urllib.request.urlopen(req,timeout=50,context=ctx) as r:data=r.read(24*1024*1024)
 E.fromstring(data);path.write_bytes(data);print(path.name,len(data),flush=True);time.sleep(1.1)
def get_map(bounds,path,depth=0):
 if path.exists():return
 try:get('https://api.openstreetmap.org/api/0.6/map?bbox='+','.join(map(str,bounds)),path)
 except urllib.error.HTTPError as error:
  detail=error.read().decode('utf8',errors='replace')
  if error.code!=400 or 'too many nodes' not in detail or depth>=3:raise
  w,s,e,n=bounds;mx=(w+e)/2;my=(s+n)/2;merged={};
  for i,b in enumerate([(w,s,mx,my),(mx,s,e,my),(w,my,mx,n),(mx,my,e,n)]):
   part=path.with_name(path.stem+f'-part{i}.osm');get_map(b,part,depth+1)
   for el in E.parse(part).getroot():
    if el.tag in ['node','way','relation']:merged[(el.tag,el.get('id'))]=el
  root=E.Element('osm',version='0.6',generator='MissionControl offline source merge')
  root.extend(merged.values());E.ElementTree(root).write(path,encoding='utf-8',xml_declaration=True);print(path.name,'merged',len(merged),flush=True)
extras=[('welland','middle',(-79.23,42.98,-79.19,43.02)),('stclair','delta',(-82.56,42.55,-82.47,42.62)),('seaway','islands',(-76.20,44.22,-76.10,44.30)),('seaway','brockville',(-75.72,44.54,-75.64,44.62)),('seaway','morristown',(-75.44,44.73,-75.36,44.80)),('seaway','iroquois',(-75.36,44.81,-75.26,44.89)),('seaway','morrisburg',(-75.22,44.85,-75.10,44.92))]
for name,tag,b in extras:
 folder=base/(name+'-source');folder.mkdir(exist_ok=True);path=folder/(tag+'.osm');get_map(b,path)
 for e in E.parse(path).getroot().findall('relation'):
  t={x.get('k'):x.get('v') for x in e.findall('tag')}
  if t.get('natural')=='water' and t.get('type')=='multipolygon':
   ident=e.get('id');print(name,ident,t.get('water'),t.get('name',''),flush=True);get(f'https://api.openstreetmap.org/api/0.6/relation/{ident}/full',folder/f'relation-{ident}.osm')
