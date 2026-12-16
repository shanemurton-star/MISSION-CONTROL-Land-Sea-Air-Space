"""Semantic source coverage guard; pairs with native 0/2px geometry tests.
Only explicit constructors are treated as frames. Chart/map/icon strokes are
listed as informational exceptions rather than inferred from object shape.
"""
from pathlib import Path
import re,json,sys
root=Path(__file__).resolve().parents[2]
s=(root/'main/main.c').read_text()
functions=[]
for m in re.finditer(r'^static [^;{}]*?\b(\w+)\([^;{}]*?\)\n\{',s,re.M):
 i=s.index('{',m.start())+1;depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 functions.append((m.start(),i,m[1],s[m.start():i]))
exceptions={('create_nautical_dial','dial'):'speed/heading instrument bezel',('build_detroit_map','marker'):'AIS location marker',('show_pota_detail','circle'):'range ring',('update_pota_map_view','pota_range_rings[i]'):'geographic range rings',('update_pota_dashboard_view','dot'):'park marker',('update_aprs_dashboard_objects','aprs_map_markers[i]'):'own/favorite station outline',('create_aprs_dashboard','home'):'station position',('create_aprs_dashboard','dot'):'APRS marker',('update_aircraft_marker','marker'):'favorite target outline',('create_aircraft_track_page','home'):'home position'}
report=[]
for m in re.finditer(r'lv_obj_set_style_border_width\(([^,]+),([^,]+),([^;]+?)\);',s):
 obj,width=m[1].strip(),m[2].strip()
 if width=='0':continue
 f=next(f for f in functions if f[0]<=m.start()<f[1]);name,body=f[2:]
 if (name,obj) in exceptions:role=exceptions[name,obj]
 else:
  assert re.search(r'ui_theme_(?:adopt_panel|adopt_control|panel)\(\s*'+re.escape(obj)+r'\s*[,)]',body),(name,obj,'unclassified legacy frame')
  role='explicit canonical panel/control adapter'
 report.append({'function':name,'object':obj,'former_width':width,'role':role})
h=(root/'main/ui_theme.h').read_text()
assert '#define UI_PANEL_BORDER_PX 0' in h
assert '#define UI_PANEL_BORDER_COLOR UI_ACCENT_BLUE' in h
assert '#define UI_ACCENT_BLUE 0x00BFFF' in h
assert 'MISSION OVERVIEW' not in s and 'Mission Overview' not in s
for file,needle in {'instrument_style.h':'ui_theme_panel(panel,inset)','air_space_style.h':'ui_theme_panel(o,1)','ham_observatory.c':'ui_theme_panel(o,1)','signal_observatory.c':'ui_theme_panel(o,1)','maritime_live.c':'ui_theme_panel(o,1)'}.items():
 assert needle in (root/'main'/file).read_text(),file
# No service code is needed by this styling audit. The full firmware link remains
# the authority for target compilation and included variants.
if len(sys.argv)>1:Path(sys.argv[1]).write_text(json.dumps(report,indent=2)+'\n')
print(f'Theme source PASS: {len(report)} positive legacy stroke calls classified, canonical helpers/aliases/default0px/blue and navigation rename checked')

shipping=(root/'main/CMakeLists.txt').read_text()
assert not re.search(r'hf_|voacap|maritime_demo|maritime_command',shipping)
assert not re.search(r'create_hf_forecast|MC_HF_|create_maritime_demo|MISSION / CONTROL',s)
print('Production removal PASS: HF worker/controller/build sources and Maritime demo absent')
