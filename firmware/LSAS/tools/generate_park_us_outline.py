"""Compile the existing public-domain Natural Earth geography for native drawing."""
import json, math
from pathlib import Path
root=Path(__file__).resolve().parents[1]
data=json.loads((root/'main/assets/aircraft-geography/states-provinces.geojson').read_text())
def simplify(points,tolerance=12):
 keep={0,len(points)-1};pending=[(0,len(points)-1)]
 while pending:
  lo,hi=pending.pop();a,b=points[lo],points[hi];dx,dy=b[0]-a[0],b[1]-a[1];norm=dx*dx+dy*dy;best=-1;error=tolerance*tolerance
  for i in range(lo+1,hi):
   p=points[i];u=0 if not norm else max(0,min(1,((p[0]-a[0])*dx+(p[1]-a[1])*dy)/norm));dist=(p[0]-a[0]-u*dx)**2+(p[1]-a[1]-u*dy)**2
   if dist>error:error=dist;best=i
  if best>=0:keep.add(best);pending.extend(((lo,best),(best,hi)))
 return [points[i] for i in sorted(keep)]
segments=[]
for feature in data['features']:
 p=feature['properties']
 if p.get('iso_a2')!='US' or p.get('postal') in ('AK','HI'):continue
 geom=feature['geometry'];polys=geom['coordinates'] if geom['type']=='MultiPolygon' else [geom['coordinates']]
 for poly in polys:
  points=[]
  for lon,lat,*_ in poly[0]:
   if not(-125<=lon<=-66 and 24<=lat<=50):continue
   xy=(round((lon+125)/59*10000),round((50-lat)/26*10000))
   if not points or xy!=points[-1]:points.append(xy)
  if len(points)>=3:
   if points[-1]!=points[0]:points.append(points[0])
   segments.append(simplify(points))
out=['/* Existing Natural Earth admin-1 geography; generated, public domain. */','#pragma once','static const int16_t park_us_outline[][2] = {']
for segment in segments:out += [','.join('{%d,%d}'%p for p in segment)+',','{-1,-1},']
out+=['};'];(root/'main/park_us_outline.inc').write_text('\n'.join(out)+'\n');print(sum(map(len,segments)), 'vertices',len(segments),'rings')
