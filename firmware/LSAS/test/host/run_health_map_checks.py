#!/usr/bin/env python3
"""Bounded offline regression suite; never opens serial or fetches map tiles."""
from pathlib import Path
import os,subprocess
root=Path(__file__).resolve().parents[2]
out=root/'build/health-map-refinement';out.mkdir(parents=True,exist_ok=True)
cases={
 'reach_viewport':['test/host/test_reach_viewport.c'],
 'health_models':['test/host/test_health_models.c'],
 'reach_dot_draw':['test/host/test_reach_dot_draw.c'],
 'aprs_view_state':['test/host/test_aprs_view_state.c'],
 'aprs_map_feedback':['test/host/test_aprs_map_feedback.c'],
 'map_tile_owner':['test/host/test_map_tile_owner.c','main/map_tile_owner.c'],
 'aprs_store':['test/host/test_aprs_store.c','main/aprs_store.c'],
 'aprs_semantics':['test/host/test_aprs_semantics.c','main/aprs_parser.c','main/aprs_store.c'],
 'aprs_cache':['test/host/test_aprs_cache.c','main/aprs_cache.c'],
 'aprs_overview':['test/host/test_aprs_overview.c','main/aprs_overview.c'],
}
env=dict(os.environ,DEVELOPER_DIR='/Library/Developer/CommandLineTools')
with (out/'regressions.log').open('w') as log:
 for name,files in cases.items():
  exe=out/('test_'+name)
  subprocess.run(['cc','-std=c11','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',str(root/'main'),'-I',str(root/'test/host'),*files,'-lm','-lpthread','-o',str(exe)],cwd=root,env=env,check=True,stdout=log,stderr=log)
  subprocess.run([str(exe)],cwd=root,env=env,check=True,stdout=log,stderr=log)
print(f'{len(cases)} offline regression groups passed')
