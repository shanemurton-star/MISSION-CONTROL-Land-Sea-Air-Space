"""One-time offline source preparation; not required by the panel."""
from pathlib import Path
import urllib.request, ssl, xml.etree.ElementTree as E, time
ROOT=Path(__file__).resolve().parents[2]
out=ROOT/'main/assets/waterways/soo-source';out.mkdir(exist_ok=True)
ctx=ssl.create_default_context(cafile='/etc/ssl/cert.pem')
# Twelve bounded official map API requests, well below the 50,000-node cap.
for row in range(3):
 for col in range(4):
  w=-84.405+col*.02625;e=w+.02625;s=46.481+row*.015;n=s+.015
  dest=out/f'cell-{row}-{col}.osm'
  if dest.exists():continue
  url=f'https://api.openstreetmap.org/api/0.6/map?bbox={w:.6f},{s:.6f},{e:.6f},{n:.6f}'
  req=urllib.request.Request(url,headers={'User-Agent':'MissionControl-offline-map-preparation/1.0'})
  with urllib.request.urlopen(req,timeout=45,context=ctx) as r:data=r.read(16*1024*1024)
  E.fromstring(data);dest.write_bytes(data);print(dest.name,len(data),flush=True);time.sleep(.5)
