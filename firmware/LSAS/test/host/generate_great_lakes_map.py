"""Prepare overview geography and the canonical C projection bounds together."""
from pathlib import Path
import json,hashlib,math
root=Path(__file__).resolve().parents[2];src=root/'main/assets/great_lakes_shorelines.geojson';w,h=1128,528
bounds=(-96.5555555556,40.8867924528,-71.4888888889,49.1886792453);west,south,east,north=bounds
merc=lambda lat:math.log(math.tan(math.pi/4+math.radians(lat)/2))
def project(lon,lat):return (lon-west)/(east-west)*w,(merc(north)-merc(lat))/(merc(north)-merc(south))*h
svg=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}"><rect width="100%" height="100%" fill="#183d3e"/>']
for f in json.loads(src.read_text())['features']:
 if f['properties'].get('name') not in ['Lake Superior','Lake Michigan','Lake Huron','Lake Erie','Lake Ontario']:continue
 d=' '.join('M'+'L'.join(f'{x:.2f},{y:.2f}' for x,y in [project(*p[:2]) for p in ring])+'Z' for ring in f['geometry']['coordinates'])
 svg.append(f'<path d="{d}" fill="#0c3147" stroke="#386365" stroke-width="2" fill-rule="evenodd"/>')
svg.append('</svg>');(root/'main/assets/great_lakes.svg').write_text(''.join(svg))
header='/* Generated with great_lakes.svg; one canonical Mercator projection. */\n#pragma once\n'
for key,val in zip(['WEST','SOUTH','EAST','NORTH'],bounds):header+=f'#define GREAT_LAKES_{key} ({val})\n'
(root/'main/great_lakes_projection.h').write_text(header)
meta={'source':'Natural Earth 1:10m lakes','license':'public domain','source_sha256':hashlib.sha256(src.read_bytes()).hexdigest(),'bounds_wsen':bounds,'raster_size':[w,h],'logical_size':[564,264],'projection':'Web Mercator','note':'Regional context, not a navigational chart'}
(root/'main/assets/great_lakes_map.json').write_text(json.dumps(meta,indent=2)+'\n')
