"""Extract real local vectors, never enlarge the overview PNG. Public-domain
Natural Earth 1:10m rivers/lakes: regional context only, not canal/lock detail.
"""
import json,math,hashlib
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2];out=ROOT/'main/assets/waterways'
regions=[('SOO LOCKS',46.35,46.62,-84.52,-84.15),('WELLAND CANAL',42.82,43.32,-79.36,-78.98),('DETROIT RIVER',41.72,42.55,-83.25,-82.55),('ST. CLAIR RIVER',42.55,43.10,-82.65,-82.25),('ST. LAWRENCE',44.,45.3,-76.5,-73.5)]
paths=[out/'natural_earth_rivers.geojson',ROOT/'main/assets/great_lakes_shorelines.geojson']
def my(lat):return math.log(math.tan(math.pi/4+math.radians(lat)/2))
features=sum((json.loads(p.read_text())['features'] for p in paths),[])
arrays=[];entries=[]
for i,(name,s,n,w,e) in enumerate(regions):
 lines=[]
 for f in features:
  g=f['geometry'];t=g['type'];c=g['coordinates'];rings=[c] if t=='LineString' else c if t in ('Polygon','MultiLineString') else sum(c,[]) if t=='MultiPolygon' else []
  for ring in rings:
   for a,b in zip(ring,ring[1:]):
    if max(a[0],b[0])<w or min(a[0],b[0])>e or max(a[1],b[1])<s or min(a[1],b[1])>n:continue
    # Liang-Barsky clip in normalized projected coordinates, no edge-clamped dots.
    x1=(a[0]-w)/(e-w)*10000;y1=(my(n)-my(a[1]))/(my(n)-my(s))*10000
    x2=(b[0]-w)/(e-w)*10000;y2=(my(n)-my(b[1]))/(my(n)-my(s))*10000
    dx=x2-x1;dy=y2-y1;lo=0;hi=1;valid=True
    for p,q in [(-dx,x1),(dx,10000-x1),(-dy,y1),(dy,10000-y1)]:
     if p==0:
      if q<0:valid=False;break
     elif p<0:lo=max(lo,q/p)
     else:hi=min(hi,q/p)
    if valid and lo<=hi:lines.append(tuple(round(z) for z in (x1+lo*dx,y1+lo*dy,x1+hi*dx,y1+hi*dy)))
 arrays.append('static const int16_t local_%d[][4]={\n'%i+',\n'.join('{'+','.join(map(str,p))+'}' for p in lines or [(0,0,0,0)])+'\n};')
 entries.append('{"%s",%s,%s,%s,%s,local_%d,%d}'%(name,s,n,w,e,i,len(lines)))
 print(name,len(lines))
(ROOT/'main/waterway_geography.c').write_text('#include "waterway_geography.h"\n'+'\n'.join(arrays)+'\nconst waterway_geography_t waterway_geography[5]={\n'+',\n'.join(entries)+'\n};\n')
(out/'FALLBACK_PROVENANCE.json').write_text(json.dumps({'source':'Natural Earth 1:10m rivers and lakes','license':'public domain','terms':'https://www.naturalearthdata.com/about/terms-of-use/','prepared_utc':'2026-11-10','projection':'Web Mercator normalized 0..10000','limitations':'Coarse regional context; canal/lock shorelines unavailable. Not for navigation.','files':{str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in paths},'regions':regions},indent=2))
