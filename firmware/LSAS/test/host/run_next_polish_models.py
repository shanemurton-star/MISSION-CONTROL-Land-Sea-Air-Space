"""Compile retained data semantics against current production sources under ASan/UBSan."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[2]
cases={'aircraft_view_model':['aircraft_view_model'],'satellite_overview':['satellite_pass_view'],'satellite_pass_view':['satellite_pass_view'],'satellite_radio':['satellite_radio'],'radio_band_activity':['radio_band_activity'],'ui_render_profile':[],'snapshot_policy':[],'wsjtx_contact_state':['wsjtx_contact_state'],'logbook_query':['logbook_query','logbook_types'],'logbook_stats':['logbook_stats','logbook_types']}
results=[]
for name,modules in cases.items():
 binary=root/'build'/('next-polish-model-'+name)
 command=['cc','-std=c11','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I','main','-I','test/host','-I','test/host/contact_storage',str(root/'test/host'/('test_'+name+'.c')),*[str(root/'main'/(m+'.c')) for m in modules],'-lm','-o',str(binary)]
 p=subprocess.run(command,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,cwd=root)
 if not p.returncode:p=subprocess.run([str(binary)],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,cwd=root)
 (root/'build'/('next-polish-model-'+name+'.log')).write_text(p.stdout)
 results.append(name+(': PASS' if not p.returncode else ': FAIL'));print(results[-1],flush=True)
(root/'build/next-polish-model-results.txt').write_text('\n'.join(results)+'\n')
assert all(r.endswith(': PASS') for r in results)
