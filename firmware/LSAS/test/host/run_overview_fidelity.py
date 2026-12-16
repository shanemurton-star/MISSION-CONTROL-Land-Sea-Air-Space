"""Actual native LVGL and focused regression evidence. Never touches a panel."""
from pathlib import Path
import json, os, subprocess, time
root=Path(__file__).resolve().parents[2]
out=root/'build/overview-fidelity';screens=out/'after';screens.mkdir(parents=True,exist_ok=True)
protected=screens/'protected';protected.mkdir(exist_ok=True)
env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0','MC_RECOVERY_ART_ROOT':str(root/'build/editorial-recovery/sd/missioncontrol/art/editorial-v2'),'MC_SHARP_MAP_ROOT':str(root/'build/editorial-recovery/map-pack/sd/missioncontrol')}
cases=[
 ('aircraft_ui_test',[screens/'partial-air']),
 ('ham_ui_test',[screens/'settings']),('ham_observatory_test',[screens/'ham']),
 ('solar_parks_logbook_test',[screens/'ham']),('weather_dossiers_test',[screens]),
 ('maritime_live_test',[screens/'maritime.png']),('pota_history_ui_test',[screens/'history']),
 ('pota_dx_ui_test',[screens/'dx']),('solar_detail_test',[screens/'solar']),
 ('aircraft_track_test',[screens/'track']),('aprs_map_test',[screens/'aprs-map.png']),
 ('aprs_detail_test',[screens/'aprs-dossier.png']),
 ('signal_observatory_test',[screens/'signal-reach.png',screens/'signal-empty.png',screens/'signal-scroll.png']),
 ('signal_controller_test',[protected,root/'build/editorial-recovery/map-pack/sd/missioncontrol']),('mission_home_test',[protected]),('contact_editorial_test',[protected]),
 ('navigation_test',[screens/'navigation']),('ham_alert_panel_test',[screens/'alerts']),
 ('spotting_ui_test',[screens/'spotting',root/'main/assets/world_map_editorial.png']),
 ('band_controller_test',[protected]),('rf_editorial_direct_test',[protected]),
 ('weather_dossiers_direct_test',[screens/'direct']),('air_space_direct_test',[screens/'direct-air']),
 ('solar_parks_logbook_direct_test',[screens/'direct-ham']),('contact_history_ui_test',[]),
 ('recovery_art_worker_test',[root/'build/editorial-recovery/art-reliability/card']),
 ('recovery_art_test',[root/'build/editorial-recovery/art-faults']),
 ('sharp_worker_device_test',[root/'build/editorial-recovery/map-pack/sd/missioncontrol']),
 ('aprs_map_worker_test',[root/'build/pota-preview-tiles/6-15-22.png'])]
results=[]
for name,args in cases:
 if args and name not in {'recovery_art_worker_test','recovery_art_test','sharp_worker_device_test','aprs_map_worker_test'}:
  p=args[0];(p.parent if p.suffix else p).mkdir(parents=True,exist_ok=True)
 start=time.monotonic();r=subprocess.run([str(root/'build/ham-ui-host'/name),*map(str,args)],cwd=root,env=env,capture_output=True,text=True)
 (out/(name+'.log')).write_text(r.stdout+r.stderr)
 results.append({'name':name,'passed':r.returncode==0,'exit':r.returncode,'host_elapsed_s':round(time.monotonic()-start,3)})
 print(name,'PASS' if r.returncode==0 else f'FAIL {r.returncode}',flush=True)
(out/'checks.json').write_text(json.dumps(results,indent=2)+'\n')
assert all(r['passed'] for r in results)
