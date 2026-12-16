"""Verify native regression pixels, protected sources and bounded SD assets."""
from pathlib import Path
import hashlib,json,struct,zlib
from PIL import Image,ImageChops
r=Path(__file__).resolve().parents[2];b=r/'build/editorial-recovery';results={}
hashes=json.loads((b/'protected-hashes.json').read_text());sources={p:hashlib.sha256((r/p).read_bytes()).hexdigest()==h for p,h in hashes.items()};assert all(sources.values());results['protected_sources']=sources
old=r/'build/editorial-coordinated/screens';cases={'Weather':(old/'weather-locked-actual.png',b/'screens/weather-locked-actual.png'),'Mission Control':(old/'regression/mission-editorial-controller-actual.png',b/'protected/mission-editorial-controller-actual.png'),'Signal Reach':(old/'regression/signal-reference-actual.png',b/'protected/signal-reference-actual.png'),'Contact Lookup':(old/'regression/contact-reference-actual.png',b/'protected/contact-reference-actual.png')};pixels={}
for name,(a,c) in cases.items():
 x,y=Image.open(a).convert('RGB'),Image.open(c).convert('RGB');assert x.size==y.size==(1024,600);diff=ImageChops.difference(x,y);box=diff.getbbox();pixels[name]={'baseline':str(a.relative_to(r)),'actual':str(c.relative_to(r)),'identical':box is None,'difference_bounds':box};pair=Image.new('RGB',(2048,600));pair.paste(x);pair.paste(y,(1024,0));pair.save(b/'comparisons'/('protected-'+name.lower().replace(' ','-')+'.png'))
results['protected_pixels']=pixels
art=b/'sd/missioncontrol/art/editorial-v2';manifest=json.loads((art/'manifest.json').read_text());assert len(manifest['assets'])==44
for item in manifest['assets']:
 raw=(art/(item['key']+'.mca')).read_bytes();assert raw[:8]==b'MCART02\0';w,h,n,crc=struct.unpack('<IIII',raw[8:24]);assert w<=640 and h<=320 and len(raw)==24+n and n==w*h*4 and crc==zlib.crc32(raw[24:]);assert hashlib.sha256(raw).hexdigest()==item['sha256']
results['art']={'assets':44,'runtime_file_bytes':sum(x['bytes'] for x in manifest['assets']),'largest_decoded':max(x['width']*x['height']*4 for x in manifest['assets']),'all_crc_sha_dimensions_valid':True}
a=r/'build/reach-contact-editorial/map-pack-v2/sd/missioncontrol/maps/sharp-editorial-v1';c=b/'map-pack/sd/missioncontrol/maps/sharp-editorial-v1';world=[p for p in (a/'world').rglob('*') if p.is_file()];assert world and all(p.read_bytes()==(c/p.relative_to(a)).read_bytes() for p in world)
ma,mc=json.loads((a/'manifest.json').read_text()),json.loads((c/'manifest.json').read_text())
for old_map,new_map in zip(ma['maps'],mc['maps']):
 for key in ['id','bounds_wsen','projection','logical_size']:
  assert old_map[key]==new_map[key],(key,old_map['id'])
results['map_geometry']={'world_tiles_byte_identical':len(world),'all_seven_projections_bounds_sizes_unchanged':True}
results['all_protected_pixels_identical']=all(x['identical'] for x in pixels.values());(b/'verification.json').write_text(json.dumps(results,indent=2)+'\n');print(json.dumps(results,indent=2));assert results['all_protected_pixels_identical']
