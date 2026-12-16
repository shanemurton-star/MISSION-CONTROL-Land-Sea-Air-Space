"""Exercise actual async file loader, without modifying the supplied pack."""
import argparse,copy,json,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('binary',type=Path);p.add_argument('pack',type=Path);p.add_argument('artifacts',type=Path);a=p.parse_args();m=json.loads((a.pack/'manifest.json').read_text());base=Path(tempfile.mkdtemp(prefix='fault-fixtures-',dir=a.artifacts));count=0
for kind in ('absent','version','projection','bounds','unsafe-path','missing-tile','short-tile','extra-tile','checksum'):
 root=base/kind;target=root/'maps/sharp-v1';target.mkdir(parents=True);doc=copy.deepcopy(m)
 if kind=='version':doc['schema']='missioncontrol.sharp-maps.v99'
 if kind=='projection':doc['maps'][0]['projection']='Web Mercator'
 if kind=='bounds':doc['maps'][0]['bounds_wsen'][0]=-181
 if kind=='unsafe-path':doc['maps'][0]['levels'][0]['tiles'][0]['file']='../../outside.rgb565'
 if kind!='absent':(target/'manifest.json').write_text(json.dumps(doc))
 if kind in ('short-tile','extra-tile','checksum'):
  name=m['maps'][0]['levels'][0]['tiles'][0]['file'];data=(a.pack/name).read_bytes()
  if kind=='short-tile':data=data[:-1]
  elif kind=='extra-tile':data+=b'!'
  else:data=b'!'+data[1:]
  f=target/name;f.parent.mkdir(parents=True);f.write_bytes(data)
 r=subprocess.run([str(a.binary.resolve()),str(root.resolve()),str(a.artifacts.resolve()),'--expect-fallback'],capture_output=True,text=True,timeout=15)
 assert r.returncode==0,(kind,r.stdout,r.stderr);count+=1;print(kind+': PASS')
print(f'PASS: {count} real async loader failure fixtures; supplied pack untouched')

# A damaged preferred palette must not disable a healthy installed legacy pack.
# Links are read-only fixtures; neither supplied pack nor its tiles are changed.
for kind, text in [('truncated-preferred', '{}'),
                   ('invalid-preferred', '{"schema":"invalid"}' + ' ' * 120)]:
 root=base/kind;maps=root/'maps';maps.mkdir(parents=True)
 (maps/'sharp-v1').symlink_to(a.pack.resolve(),target_is_directory=True)
 preferred=maps/'sharp-editorial-v1';preferred.mkdir()
 (preferred/'manifest.json').write_text(text)
 r=subprocess.run([str(a.binary.resolve()),str(root.resolve()),str(a.artifacts.resolve())],capture_output=True,text=True,timeout=60)
 assert r.returncode==0,(kind,r.stdout,r.stderr)
 print(kind+': PASS (valid legacy pack retained)')
