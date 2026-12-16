"""Native sixteen-screen evidence and retained-controller checks. No device access."""
from pathlib import Path
import os, subprocess, json, concurrent.futures
r=Path(__file__).resolve().parents[2];b=r/'build/editorial-recovery';s=b/'screens';p=b/'protected';p.mkdir(exist_ok=True)
env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0','MC_RECOVERY_ART_ROOT':str(b/'sd/missioncontrol/art/editorial-v2')}
cases=[('ham_ui_test',[s/'settings']),('ham_observatory_test',[s/'ham']),('solar_parks_logbook_test',[s/'ham']),('weather_dossiers_test',[s]),('maritime_live_test',[s/'vessel.png']),('spotting_ui_test',[s/'spotting',r/'main/assets/world_map_editorial.png']),('pota_history_ui_test',[s/'history']),('navigation_test',[s/'navigation']),('ham_alert_panel_test',[s/'alerts']),('aprs_detail_test',[s/'aprs.png']),('browser_editorial_test',[s/'contact-history.png']),('system_health_test',[s/'system-health.png']),('mission_home_test',[p]),('contact_editorial_test',[p]),('signal_observatory_test',[p/'signal-reference.png',p/'signal-empty.png',p/'signal-scrolled.png']),('band_controller_test',[p]),('weather_dossiers_direct_test',[p]),('air_space_direct_test',[p]),('solar_parks_logbook_direct_test',[p]),('rf_editorial_direct_test',[p]),('contact_history_ui_test',[])]
for _,args in cases:
 if args:
  x=args[0]
  (x.parent if x.suffix else x).mkdir(parents=True,exist_ok=True)
def run(case):
 name,args=case
 result=subprocess.run([str(r/'build/ham-ui-host'/name),*[str(x) for x in args]],cwd=r,env=env,capture_output=True,text=True)
 (b/(name+'.log')).write_text(result.stdout+result.stderr)
 print(name, 'PASS' if result.returncode==0 else f'FAIL {result.returncode}',flush=True)
 return {'name':name,'passed':result.returncode==0,'exit':result.returncode}
# Controllers write fixed fixture-cache names: serialize shared fixtures for reproducibility.
results=[run(c) for c in cases]
(b/'ui-results.json').write_text(json.dumps(results,indent=2)+'\n')
assert all(x['passed'] for x in results)
