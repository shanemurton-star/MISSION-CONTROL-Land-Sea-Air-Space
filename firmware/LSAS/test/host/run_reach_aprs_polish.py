"""Native LVGL captures and source/controller regression checks. Never flashes."""
from pathlib import Path
import os,subprocess,json,time
from concurrent.futures import ThreadPoolExecutor
root=Path(__file__).resolve().parents[2];out=root/'build/reach-aprs-polish';screens=out/'after';protected=screens/'protected';protected.mkdir(exist_ok=True)
env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0','MC_SHARP_MAP_ROOT':str(root/'build/editorial-recovery/map-pack/sd/missioncontrol'),'MC_RECOVERY_ART_ROOT':str(root/'build/editorial-recovery/sd/missioncontrol/art/editorial-v2')}
cases=[('signal_controller_test',[screens,root/'build/editorial-recovery/map-pack/sd/missioncontrol'],{}),('signal_observatory_test',[screens/'signal-stress.png',screens/'signal-empty.png',screens/'signal-scroll.png'],{}),('rf_editorial_test',[screens/'rf-partial'],{}),('rf_editorial_direct_test',[screens],{}),('aprs_map_test',[screens/'aprs.png'],{}),('aprs_map_test',[screens/'aprs-regional.png'],{'MC_APRS_TILE_ROOT':str(out/'map-tiles')}),('aprs_detail_test',[screens/'aprs-dossier.png'],{}),('aprs_map_worker_test',[root/'build/pota-preview-tiles/6-15-22.png'],{}),('mission_home_test',[protected],{}),('contact_editorial_test',[protected],{}),('weather_dossiers_direct_test',[protected/'weather'],{}),('navigation_test',[protected/'navigation'],{})]
def run(item):
 name,args,extra=item
 if name!='aprs_map_worker_test':
  p=args[0];(p.parent if p.suffix else p).mkdir(parents=True,exist_ok=True)
 start=time.monotonic();r=subprocess.run([str(root/'build/ham-ui-host'/name),*map(str,args)],cwd=root,env={**env,**extra},capture_output=True,text=True)
 label=name+('-regional' if extra else '')
 (out/(label+'.log')).write_text(r.stdout+r.stderr)
 result={'name':label,'passed':r.returncode==0,'exit':r.returncode,'host_elapsed_s':round(time.monotonic()-start,3)}
 print(label,'PASS' if result['passed'] else 'FAIL',flush=True);return result
with ThreadPoolExecutor(max_workers=3) as pool:results=list(pool.map(run,cases))
(out/'checks.json').write_text(json.dumps(results,indent=2)+'\n')
assert all(r['passed'] for r in results)
