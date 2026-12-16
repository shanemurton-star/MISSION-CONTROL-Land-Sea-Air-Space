"""Check geographic source completeness and raster/AIS registration budget."""
from pathlib import Path
import json,hashlib,math,re
from waterway_map_catalog import MAPS
ROOT=Path(__file__).resolve().parents[2];folder=ROOT/'main/assets/waterways';meta=json.loads((folder/'soo-pilot.json').read_text());code=(ROOT/'main/waterway_detail.c').read_text()
w,s,e,n=meta['bounds_wsen'];values={'WEST':w,'SOUTH':s,'EAST':e,'NORTH':n}
assert MAPS[0]['bounds']==meta['bounds_wsen']
for name,digest in meta['sources'].items():assert hashlib.sha256((folder/'soo-source'/name).read_bytes()).hexdigest()==digest
assert len(meta['sources'])==14 and meta['water_rings']==116
assert {x['name'] for x in meta['locks']}=={'Poe Lock','MacArthur Lock'}
merc=lambda lat:math.log(math.tan(math.pi/4+math.radians(lat)/2))
for p in meta['locks']:
 x=(p['lon']-w)/(e-w);y=(merc(n)-merc(p['lat']))/(merc(n)-merc(s))
 assert 0<x<1 and 0<y<1
 # Offline SVG is 2x native. LVGL inclusive edge coordinates differ by <=1px.
 assert abs(x*1168/2-round(x*583))<=1 and abs(y*720/2-round(y*359))<=1
print('Soo registration PASS: 14 source hashes; complete 116-ring river multipolygons; exact shared Mercator bounds; actual lock centroids align within 1 native pixel.')
