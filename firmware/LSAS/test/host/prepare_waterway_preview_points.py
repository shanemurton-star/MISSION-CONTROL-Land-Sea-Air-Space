"""Native test-only positions sampled from cached mapped centerline geometry."""
from pathlib import Path
import json,math
from waterway_map_catalog import MAPS
root=Path(__file__).resolve().parents[2];base=root/'main/assets/waterways';sets=[[(46.504,-84.378),(46.501,-84.325),(46.5029555,-84.35210155),(46.505,-84.31)]]
merc=lambda lat:math.log(math.tan(math.pi/4+math.radians(lat)/2))
for spec in MAPS[1:]:
 source=json.loads((base/(spec['key']+'-search.json')).read_text())[0]['geojson'];lines=source['coordinates'] if source['type']=='MultiLineString' else [source['coordinates']]
 w,s,e,n=spec['bounds'];z=spec['initial_zoom'];mid=merc(spec['focus_lat']) if z>1 else (merc(n)+merc(s))/2;lon=spec['focus_lon'] if z>1 else (e+w)/2;dx=(e-w)/(2*z);dy=(merc(n)-merc(s))/(2*z)
 points=sorted({(lat,lng) for line in lines for lng,lat,*rest in line if abs(lng-lon)<dx*.82 and abs(merc(lat)-mid)<dy*.82})
 if len(points)<4:raise ValueError(spec['key'])
 sets.append([points[int((len(points)-1)*f)] for f in [.12,.37,.63,.88]])
c='/* Test fixtures from mapped source centerlines, never production data. */\nstatic const double waterway_preview_points[5][4][2]={\n'
for points in sets:c+='{'+','.join('{'+f'{lat:.9f},{lon:.9f}'+'}' for lat,lon in points)+'},\n'
c+='};\n';(root/'test/host/ham_ui/waterway_preview_points.h').write_text(c)
