"""Offline OSM hydrography preparation; never required on the running panel.
One bounded bbox query per region, source ODbL and attribution retained.
Read cached JSON by default; --download explicitly opts into Overpass requests.
"""
import json,math,sys,time,urllib.request,urllib.parse,ssl,struct
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
out=ROOT/'main/assets/waterways';out.mkdir(parents=True,exist_ok=True)
regions=[('soo',46.35,46.62,-84.52,-84.15),('welland',42.82,43.32,-79.36,-78.98),('detroit',41.72,42.55,-83.25,-82.55),('stclair',42.55,43.10,-82.65,-82.25),('seaway',44.,45.3,-76.5,-73.5)]
# Fixed Web Mercator bounds, identical transform for coastlines and AIS positions.
def my(lat):return math.log(math.tan(math.pi/4+math.radians(lat)/2))
entries=[];arrays=[]
for name,s,n,w,e in regions:
 cache=out/(name+'.json')
 if '--download' in sys.argv:
  query=f'[out:json][timeout:25][maxsize:16777216];(way["waterway"~"river|canal"]({s},{w},{n},{e});way["natural"="water"]({s},{w},{n},{e}););out geom;'
  req=urllib.request.Request('https://overpass.kumi.systems/api/interpreter?'+urllib.parse.urlencode({'data':query}),headers={'User-Agent':'MissionControl-offline-map-preparation/1.0'})
  with urllib.request.urlopen(req,timeout=50,context=ssl.create_default_context(cafile="/etc/ssl/cert.pem")) as r:cache.write_bytes(r.read(16777217))
  time.sleep(2)
 if not cache.exists():print('missing',name);continue
 j=json.loads(cache.read_text());points=[];segments=[]
 for way in j.get('elements',[]):
  geom=way.get('geometry',[]);prev=None
  for v in geom:
   if not v or 'lon' not in v:prev=None;continue
   x=round((v['lon']-w)/(e-w)*10000);y=round((my(n)-my(v['lat']))/(my(n)-my(s))*10000)
   if prev and prev!=(x,y) and all(-10000<=z<=20000 for z in (*prev,x,y)):segments.append((*prev,x,y))
   prev=(x,y)
 # Pack only complete valid normalized segments. Reject oversize rather than
 # silently reducing geography. The built-in fallback remains untouched.
 clipped=[]
 for a,b,c,d in segments:
  dx=c-a;dy=d-b;lo=0;hi=1;valid=True
  for p,q in [(-dx,a),(dx,10000-a),(-dy,b),(dy,10000-b)]:
   if p==0:
    if q<0:valid=False;break
   elif p<0:lo=max(lo,q/p)
   else:hi=min(hi,q/p)
  if valid and lo<=hi:clipped.append(tuple(round(v) for v in (a+lo*dx,b+lo*dy,a+hi*dx,b+hi*dy)))
 if not clipped or len(clipped)>2048:raise ValueError(f'{name}: {len(clipped)} segments; requires reviewed simplification to fit 2048 cap')
 payload=b''.join(struct.pack('<4h',*v) for v in clipped);checksum=2166136261
 for byte in payload:checksum=((checksum^byte)*16777619)&0xffffffff
 packed=struct.pack('<6I',0x31504d57,1,regions.index((name,s,n,w,e)),1,len(clipped),checksum)+payload
 (out/(name+'.wmap')).write_bytes(packed)
 print(name,len(clipped),'segments',len(packed),'bytes')
(out/'PROVENANCE.json').write_text(json.dumps({'source':'OpenStreetMap contributors','license':'ODbL 1.0','url':'https://www.openstreetmap.org/copyright','query_endpoint':'https://overpass.kumi.systems/api/interpreter','prepared_utc':'2026-11-10','projection':'Web Mercator normalized 0..10000','use':'Awareness only; not a navigational chart','regions':regions},indent=2))
