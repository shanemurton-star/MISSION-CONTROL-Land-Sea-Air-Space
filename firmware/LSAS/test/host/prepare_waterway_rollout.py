"""Prepare local, reproducible native-LVGL map assets; no panel network client."""
from pathlib import Path
import xml.etree.ElementTree as E,json,math,hashlib
from waterway_map_catalog import MAPS
ROOT=Path(__file__).resolve().parents[2];base=ROOT/'main/assets/waterways';width,height=1168,720
merc=lambda lat:math.log(math.tan(math.pi/4+math.radians(lat)/2))
land='#183d3e';water='#0c3147';shore='#386365'
def tags(e):return {a.get('k'):a.get('v') for a in e.findall('tag')}
def refs(w):return [a.get('ref') for a in w.findall('nd')]
def join(parts):
 result=[]
 while parts:
  r=parts.pop()
  if len(r)<2:continue
  while r[0]!=r[-1]:
   for i,p in enumerate(parts):
    if p[0]==r[-1]:r+=p[1:]
    elif p[-1]==r[-1]:r+=p[-2::-1]
    elif p[-1]==r[0]:r=p[:-1]+r
    elif p[0]==r[0]:r=p[:0:-1]+r
    else:continue
    parts.pop(i);break
   else:raise ValueError('Unclosed water relation')
  result.append(r)
 return result
# A bounded higher-detail image for curated entry views. Only one map image is
# decoded/drawn at a time; panning outside its footprint uses the regional image.
for spec in MAPS:
 if spec['initial_zoom']>1:
  w,s,e,n=spec['bounds'];z=spec['initial_zoom'];factor=1.25/z
  fm=merc(spec['focus_lat']);mh=(merc(n)-merc(s))*factor/2
  inv=lambda y:math.degrees(2*math.atan(math.exp(y))-math.pi/2)
  spec['focus_bounds']=[spec['focus_lon']-(e-w)*factor/2,inv(fm-mh),spec['focus_lon']+(e-w)*factor/2,inv(fm+mh)]
 else:spec['focus_bounds']=[0,0,0,0]
for spec in MAPS[1:]:
 name=spec['key'];folder=base/(name+'-source');N={};W={};R={}
 for p in sorted(folder.glob('*.osm')):
  for x in E.parse(p).getroot():
   if x.tag=='node':N[x.get('id')]=x
   elif x.tag=='way':W[x.get('id')]=x
   elif x.tag=='relation':R[x.get('id')]=x
 w,s,e,n=spec['bounds']
 def xy(lon,lat):return (lon-w)/(e-w)*width,(merc(n)-merc(lat))/(merc(n)-merc(s))*height
 def point(ident):
  node=N[ident];return xy(float(node.get('lon')),float(node.get('lat')))
 def path(ids,closed=True):return 'M'+'L'.join(f'{x:.2f},{y:.2f}' for x,y in [point(i) for i in ids])+('Z' if closed else '')
 svg=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}"><rect width="100%" height="100%" fill="{land}"/>']
 # Public-domain regional lake context. Detailed OSM water/island areas follow.
 lakes=json.loads((ROOT/'main/assets/great_lakes_shorelines.geojson').read_text())
 for f in lakes['features']:
  if f['properties'].get('name') not in ['Lake Erie','Lake Ontario','Lake Huron']:continue
  rings=f['geometry']['coordinates']
  d=' '.join('M'+'L'.join(f'{x:.2f},{y:.2f}' for x,y in [xy(*p[:2]) for p in ring])+'Z' for ring in rings)
  svg.append(f'<path d="{d}" fill="{water}" stroke="{shore}" stroke-width="1.5" fill-rule="evenodd"/>')
 counts=0;used=set();relations=[];skipped=[]
 for ident,r in R.items():
  t=tags(r)
  if t.get('natural')!='water' or t.get('type')!='multipolygon':continue
  members=[m for m in r.findall('member') if m.get('type')=='way']
  if not members:continue
  if any(m.get('ref') not in W for m in members):skipped.append(ident);continue
  try:
   rings=join([refs(W[m.get('ref')]) for m in members if m.get('role') in ['outer','']])+join([refs(W[m.get('ref')]) for m in members if m.get('role')=='inner'])
   d=' '.join(path(ids) for ids in rings)
  except (ValueError,KeyError):skipped.append(ident);continue
  # Draw outer water first, then real islands as land so underlying lake context
  # cannot fill an island through an even-odd transparent hole.
  outer=join([refs(W[m.get('ref')]) for m in members if m.get('role') in ['outer','']]);inner=join([refs(W[m.get('ref')]) for m in members if m.get('role')=='inner'])
  for ring in outer:svg.append(f'<path d="{path(ring)}" fill="{water}" stroke="{shore}" stroke-width="1.6"/>')
  for ring in inner:svg.append(f'<path d="{path(ring)}" fill="{land}" stroke="{shore}" stroke-width="1.6"/>')
  counts+=len(rings);relations.append(ident);used.update(m.get('ref') for m in members)
 for ident,way in W.items():
  ids=refs(way);t=tags(way)
  if ident in used or len(ids)<2 or any(i not in N for i in ids):continue
  if t.get('natural')=='water' and len(ids)>3 and ids[0]==ids[-1]:svg.append(f'<path d="{path(ids)}" fill="{water}" stroke="{shore}" stroke-width="1.5"/>')
  # A canal route is a cartographic line with deliberately visible width, never
  # a claim that the channel or lock chamber is physically that wide.
  if name=='welland' and t.get('waterway')=='canal':svg.append(f'<path d="{path(ids,False)}" fill="none" stroke="#57a7b8" stroke-width="3"/>')
  if t.get('waterway')=='lock_gate':svg.append(f'<path d="{path(ids,False)}" fill="none" stroke="#a4bdc7" stroke-width="4"/>')
 svg.append('</svg>');(base/(name+'-detailed.svg')).write_text(''.join(svg))
 if spec['initial_zoom']>1:
  fw,fs,fe,fn=spec['focus_bounds'];x=(fw-w)/(e-w)*width;y=(merc(n)-merc(fn))/(merc(n)-merc(s))*height;bw=(fe-fw)/(e-w)*width;bh=(merc(fn)-merc(fs))/(merc(n)-merc(s))*height
  focus=''.join(svg).replace(f'height="{height}">',f'height="{height}" viewBox="{x} {y} {bw} {bh}">',1).replace('<rect width="100%" height="100%"','<rect x="-100000" y="-100000" width="200000" height="200000"')
  (base/(name+'-focus.svg')).write_text(focus)

 meta=dict(spec,projection='Web Mercator',raster_size=[width,height],source='OpenStreetMap contributors; Natural Earth regional lake context',license='ODbL 1.0 / Natural Earth public domain',water_rings=counts,water_relations=relations,incomplete_relations_skipped=skipped,sources={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(folder.glob('*.osm'))})
 (base/(name+'-detailed.json')).write_text(json.dumps(meta,indent=2)+'\n');print(name,'rings',counts,'skipped',skipped,flush=True)
# Shared registry gives every renderer one canonical bounds/label configuration.
h='''#pragma once
#include "lvgl.h"
typedef struct {const char *text;double lat,lon;int dx,dy,width,min_zoom;bool leader;} waterway_map_label_t;
typedef struct {const char *title,*subtitle,*map_title;double west,south,east,north;const lv_image_dsc_t *image,*focus_image;double focus_west,focus_south,focus_east,focus_north;const waterway_map_label_t *labels;unsigned label_count;int initial_zoom;double focus_lat,focus_lon;} waterway_map_t;
extern const waterway_map_t waterway_maps[5];
''';(ROOT/'main/waterway_maps.h').write_text(h)
c='#include "waterway_maps.h"\nextern const lv_image_dsc_t soo_pilot_map,waterway_welland_map,waterway_detroit_map,waterway_stclair_map,waterway_seaway_map,waterway_welland_focus,waterway_detroit_focus,waterway_seaway_focus;\n'
for i,spec in enumerate(MAPS):
 c+=f'static const waterway_map_label_t labels_{i}[]={{\n'
 for label in spec['labels']:c+='{'+json.dumps(label[0])+','+','.join(str(x) for x in label[1:])+'},\n'
 c+='};\n'
c+='const waterway_map_t waterway_maps[5]={\n'
for i,spec in enumerate(MAPS):
 c+='{'+','.join(json.dumps(spec[k]) for k in ['title','subtitle','map_title'])+','+','.join(map(str,spec['bounds']))+',&'+('soo_pilot_map' if not i else 'waterway_'+spec['key']+'_map')+(','+('&waterway_'+spec['key']+'_focus' if spec['initial_zoom']>1 else 'NULL'))+','+','.join(map(str,spec['focus_bounds']))+f',labels_{i},sizeof(labels_{i})/sizeof(labels_{i}[0]),'+','.join(str(spec[k]) for k in ['initial_zoom','focus_lat','focus_lon'])+'},\n'
c+='};\n';(ROOT/'main/waterway_maps.c').write_text(c)
