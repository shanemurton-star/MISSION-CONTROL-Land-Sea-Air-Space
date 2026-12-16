"""Consolidated host checks. Native PNGs contain deterministic fixture data;
serial/flash/hardware operations are deliberately absent."""
from pathlib import Path
import subprocess,sys,json
root=Path(__file__).resolve().parents[2];report=root/'build/consolidated-next';out=report/'previews';out.mkdir(parents=True,exist_ok=True);results=[]
def run(name,cmd):
 p=subprocess.run(cmd,cwd=root,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
 (report/(name+'.log')).write_text(p.stdout);results.append({'name':name,'passed':p.returncode==0});print(name,': PASS' if not p.returncode else ': FAIL',flush=True);return p.returncode==0
run('native-regressions',[sys.executable,'test/host/run_next_polish_ui.py','--output-dir',str(out),'--report-dir',str(report),'--prefix','consolidated'])
for target,args in [('band_controller_test',[str(out)]),('ham_alert_panel_test',[str(out)]),('aprs_detail_test',[str(out/'aprs-detail.png')]),('font_roles_test',['extended'])]:run(target,[str(root/'build/ham-ui-host'/target),*args])
run('retained-models',[sys.executable,'test/host/run_next_polish_models.py'])
cases={
 'ham-alert-rules':('test_ham_alerts',['ham_alerts','ham_contact']),
 'waterway-assets':('test_waterway_assets',['waterway_assets','waterway_geography']),
 'aprs-semantics':('test_aprs_semantics',['aprs_parser','aprs_store']),
 'aprs-cache-migration':('test_aprs_cache',['aprs_cache']),
 'aprs-track-store':('test_aprs_store',['aprs_store'])}
for name,(test,mods) in cases.items():
 exe=report/name
 cmd=['cc','-std=c11','-D_GNU_SOURCE','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I','main','-I','test/host',f'test/host/{test}.c',*[f'main/{m}.c' for m in mods],'-lm','-o',str(exe)]
 if run(name+'-compile',cmd):run(name,[str(exe)])
for size in [2,3,4]:
 exe=report/f'dots-{size}'
 if run(f'dots-{size}-compile',['cc','-std=c11','-fsanitize=address,undefined','-fno-omit-frame-pointer',f'-DREACH_DOT_DIAMETER_PX={size}','-I','main','test/host/test_reach_dot_draw.c','-lm','-o',str(exe)]):run(f'dots-{size}',[str(exe)])
run('theme-audit',[sys.executable,'test/host/audit_ui_theme.py'])
(report/'checks.json').write_text(json.dumps(results,indent=2))
assert all(r['passed'] for r in results),'One or more consolidated checks failed'
