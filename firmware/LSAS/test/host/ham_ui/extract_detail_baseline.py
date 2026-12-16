"""Retained production renderers for honest, reproducible native before captures."""
from pathlib import Path
import re,sys,json,hashlib
root=Path(sys.argv[1]);archive=root/'build/editorial-recovery/originals/main/main.c';current=root/'main/main.c'
parts=[];declarations=[];provenance=[]
for path,names in [(archive,['create_aircraft_track_page','aircraft_track_zoom_changed','show_solar_explanation']), (current,['add_header','add_settings_wifi_button','add_screen_close','aircraft_motion_text','altitude_track_color','add_track_segment','close_solar_explanation'])]:
 text=path.read_text()
 for name in names:
  m=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',text)
  if not m:raise RuntimeError(name)
  a=m.start();i=text.index('{',a)+1;depth=1
  while depth:depth+=(text[i]=='{')-(text[i]=='}');i+=1
  code=text[a:i];parts.append(code);declarations.append(text[a:text.index('{',a)].strip()+';');provenance.append({'function':name,'source':str(path.relative_to(root)),'sha256':hashlib.sha256(code.encode()).hexdigest()})
Path(sys.argv[2]).write_text('\n'.join(declarations)+'\n\n'+'\n\n'.join(parts)+'\n')
(root/'build/detail-refinements/before/renderer-provenance.json').write_text(json.dumps(provenance,indent=2)+'\n')
