"""Preserve the reviewed, unflashed firmware and its verification evidence."""
from pathlib import Path
import hashlib,json,shutil
root=Path(__file__).resolve().parents[2]
release=root/'build/next-polish-20261109';release.mkdir(exist_ok=True)
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
checks={}
for label,name,count in [('native_ui','next-polish-host-results.txt',15),('theme_variant','next-polish-variant-host-results.txt',8),('retained_models','next-polish-model-results.txt',10)]:
 lines=(root/'build'/name).read_text().splitlines();assert len(lines)==count and all(l.endswith(': PASS') for l in lines),(name,lines)
 checks[label]=lines
assert 'Project build complete.' in (root/'build/next-polish-build.log').read_text()
assert 'Display ISR code-placement PASS' in (root/'build/next-polish-display-audit.log').read_text()
assert 'Fleet store PASS' in (root/'build/next-polish-storage-test.log').read_text()
for name in ['MissionControl.bin','MissionControl.elf','flasher_args.json','project_description.json','next-polish-build.log','next-polish-host-build.log','next-polish-variant-build.log','next-polish-display-audit.log','next-polish-storage-test.log','next-polish-theme-audit.log','next-polish-theme-audit.json','next-polish-host-results.txt','next-polish-variant-host-results.txt','next-polish-model-results.txt']:
 shutil.copy2(root/'build'/name,release/name)
for name in ['sdkconfig','partitions.csv','main/CMakeLists.txt','CMakeLists.txt']:
 p=root/name
 if p.exists():d=release/'configuration'/name;d.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(p,d)
shutil.copytree(root/'build/next-polish-preview',release/'previews',dirs_exist_ok=True)
for p in (root/'build').glob('next-polish-*.log'):
 if p.is_file():shutil.copy2(p,release/p.name)
for name in ['NEXT_POLISH_COORDINATED.md','FLEET_HISTORY.md']:shutil.copy2(root/'docs'/name,release/name)
before=root/'build/next-polish-before-l76bonbp';changed=[];removed=[]
for prefix,saved in [('main',before/'main'),('test/host',before/'host')]:
 for p in (root/prefix).rglob('*'):
  if not p.is_file() or '__pycache__' in p.parts:continue
  old=saved/p.relative_to(root/prefix)
  if not old.exists() or sha(old)!=sha(p):changed.append(str(p.relative_to(root)))
 for old in saved.rglob('*'):
  if old.is_file() and not (root/prefix/old.relative_to(saved)).exists():removed.append(str(Path(prefix)/old.relative_to(saved)))
changed+=['docs/NEXT_POLISH_COORDINATED.md','docs/FLEET_HISTORY.md']
(release/'changed-files.json').write_text(json.dumps({'relative_to':str(root),'compared_with':str(before),'changed_or_new':sorted(set(changed)),'removed_from_original_locations':sorted(removed)},indent=2)+'\n')
source_hashes={str(p.relative_to(root)):sha(p) for p in (root/'main').rglob('*') if p.is_file()}
(release/'source-sha256.json').write_text(json.dumps(source_hashes,indent=2,sort_keys=True)+'\n')
image=release/'MissionControl.bin';manifest={'date':'2026-11-09','project':str(root),'firmware':str(image),'sha256':sha(image),'size_bytes':image.stat().st_size,'app_partition_bytes':0x600000,'free_app_bytes':0x600000-image.stat().st_size,'flashed':False,'target':'ESP32-P4 / Waveshare 1024x600','display_trial':'MC_DISPLAY_DIRECT_TRIAL=ON; existing cache-safe paths retained','checks':checks,'archive_stress':'12,000 records, paging/restart/corrupt tail/batching, position provenance/deduplication/budget/no-SD','display_audit':'11 required symbols, 54 reachable symbols; indirect/data runtime checks pending','hardware_checks':'Not run; no flash authorized. SD/FAT durability, eject/full media, concurrent card latency, actual settings persistence and touch/wake acceptance pending.','previews':'Native LVGL host renders with fixture data; not panel photographs.'}
(release/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
print(json.dumps({k:manifest[k] for k in ['sha256','size_bytes','free_app_bytes','flashed']}))
