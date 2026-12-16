"""Build a geographically registered Soo pilot SVG from reviewed OSM XML.
Offline only. No tracing of the mockup and no invented shoreline/lock geometry.
"""
from pathlib import Path
import xml.etree.ElementTree as E, math,json,hashlib
ROOT=Path(__file__).resolve().parents[2];out=ROOT/'main/assets/waterways';src=out/'soo-source'
N={};W={};R={}
for p in sorted(src.glob('*.osm')):
 for x in E.parse(p).getroot():
  if x.tag=='node':N[x.get('id')]=x
  elif x.tag=='way':W[x.get('id')]=x
  elif x.tag=='relation':R[x.get('id')]=x
bounds=(-84.405,46.481,-84.300,46.526);west,south,east,north=bounds
width,height=1168,720
merc=lambda lat:math.log(math.tan(math.pi/4+math.radians(lat)/2))
def xy(i):
 n=N[i];return ((float(n.get('lon'))-west)/(east-west)*width,(merc(north)-merc(float(n.get('lat'))))/(merc(north)-merc(south))*height)
def tags(e):return {x.get('k'):x.get('v') for x in e.findall('tag')}
def refs(e):return [x.get('ref') for x in e.findall('nd')]
def dpath(ids):
 pts=[xy(i) for i in ids];return 'M'+'L'.join(f'{x:.2f},{y:.2f}' for x,y in pts)+'Z'
def rings(relation,role):
 parts=[refs(W[m.get('ref')]) for m in relation.findall('member') if m.get('type')=='way' and m.get('role', 'outer')==role]
 result=[]
 while parts:
  ring=parts.pop()
  while ring[0]!=ring[-1]:
   found=False
   for k,part in enumerate(parts):
    if part[0]==ring[-1]:ring+=part[1:]
    elif part[-1]==ring[-1]:ring+=part[-2::-1]
    elif part[-1]==ring[0]:ring=part[:-1]+ring
    elif part[0]==ring[0]:ring=part[:0:-1]+ring
    else:continue
    parts.pop(k);found=True;break
   if not found:raise ValueError('Unclosed river ring: '+relation.get('id'))
  result.append(ring)
 return result
land='#183d3e';water='#0c3147';shore='#386365'
svg=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}"><rect width="100%" height="100%" fill="{land}"/>']
water_count=0
for ident in ['5793579','5793581']:
 r=R[ident];rr=rings(r,'outer')+rings(r,'inner');svg.append(f'<path d="{" ".join(dpath(ids) for ids in rr)}" fill="{water}" fill-rule="evenodd" stroke="{shore}" stroke-width="2"/>');water_count+=len(rr)
locks=[]
for i,w in W.items():
 t=tags(w);ids=refs(w)
 if not ids or any(i not in N for i in ids):continue
 if ids[0]==ids[-1] and t.get('natural')=='water':
  svg.append(f'<path d="{dpath(ids)}" fill="{water}" stroke="{shore}" stroke-width="1.5"/>')
  if t.get('water')=='lock':
   svg.append(f'<path d="{dpath(ids)}" fill="#496a77" stroke="#a4bdc7" stroke-width="2.6"/>');pts=[xy(j) for j in ids[:-1]];locks.append({'name':t.get('name'),'way':i,'lon':sum(float(N[j].get('lon')) for j in ids[:-1])/len(pts),'lat':sum(float(N[j].get('lat')) for j in ids[:-1])/len(pts)})
 # Lightly restrained geographic roads/rail; no buildings or address clutter.
 if t.get('highway') in ['primary','secondary','trunk','motorway','primary_link']:
  pts=[xy(i) for i in ids];svg.append('<path d="M'+'L'.join(f'{x:.2f},{y:.2f}' for x,y in pts)+'" fill="none" stroke="#46605c" stroke-width="3"/>')
 if t.get('bridge')=='yes' and t.get('highway'):
  pts=[xy(i) for i in ids];svg.append('<path d="M'+'L'.join(f'{x:.2f},{y:.2f}' for x,y in pts)+'" fill="none" stroke="#82928b" stroke-width="4"/>')
svg.append('</svg>');(out/'soo-pilot.svg').write_text(''.join(svg))
meta={'source':'OpenStreetMap contributors','license':'ODbL 1.0','attribution':'© OpenStreetMap contributors / openstreetmap.org/copyright','prepared':'2026-11-10','projection':'Web Mercator','bounds_wsen':bounds,'raster_size':[width,height],'water_rings':water_count,'locks':locks,'sources':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(src.glob('*.osm'))},'note':'Verified geographic features only; no operational lock status, queues or navigational assurance.'}
(out/'soo-pilot.json').write_text(json.dumps(meta,indent=2)+'\n');print(json.dumps({'rings':water_count,'locks':locks},indent=2))
