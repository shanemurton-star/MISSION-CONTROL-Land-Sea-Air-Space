"""Small one-time official OSM extracts for offline map preparation only."""
from pathlib import Path
import urllib.request,ssl,xml.etree.ElementTree as E,time
ROOT=Path(__file__).resolve().parents[2];base=ROOT/'main/assets/waterways';ctx=ssl.create_default_context(cafile='/etc/ssl/cert.pem')
areas={'detroit':(-83.065,42.320,-83.035,42.340),'stclair':(-82.43,42.97,-82.40,43.0),'welland':(-79.22,43.145,-79.185,43.18),'seaway':(-75.53,44.69,-75.48,44.73)}
def get(url,path):
 if path.exists():return
 req=urllib.request.Request(url,headers={'User-Agent':'MissionControl-offline-map-preparation/1.0'})
 with urllib.request.urlopen(req,timeout=50,context=ctx) as r:data=r.read(24*1024*1024)
 E.fromstring(data);path.write_bytes(data);print(path.name,len(data),flush=True);time.sleep(1.1)
extras=[('welland','north',(-79.215,43.235,-79.19,43.25)),('welland','south',(-79.255,42.88,-79.235,42.90)),('seaway','cornwall',(-74.75,44.995,-74.73,45.015))]
for name,tag,b in extras:
 folder=base/(name+'-source');folder.mkdir(exist_ok=True);path=folder/(tag+'.osm');get('https://api.openstreetmap.org/api/0.6/map?bbox='+','.join(map(str,b)),path)
 for e in E.parse(path).getroot().findall('relation'):
  t={x.get('k'):x.get('v') for x in e.findall('tag')}
  if t.get('natural')=='water':
   ident=e.get('id');print(name,ident,t,flush=True);get(f'https://api.openstreetmap.org/api/0.6/relation/{ident}/full',folder/f'relation-{ident}.osm')
