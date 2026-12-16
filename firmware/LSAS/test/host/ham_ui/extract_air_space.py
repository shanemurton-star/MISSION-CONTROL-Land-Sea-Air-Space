"""Extract production controllers so preview fixtures exercise actual rendering/bindings."""
from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text()
names=['add_label','style_card','add_modal_close','refresh_satellite_dossier','close_satellite_dossier','show_satellite_dossier','aircraft_identity','text_contains_ci','aircraft_class','aircraft_class_name','aircraft_state_color','update_aircraft_marker','add_aircraft_marker','update_aircraft_dashboard_view','refresh_aircraft_dashboard','satellite_time_text','refresh_satellite_dashboard']
parts=[]
for name in names:
 m=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',s)
 if not m:raise RuntimeError(name)
 a=m.start();i=s.index('{',a)+1;depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 parts.append(s[a:i])
Path(sys.argv[2]).write_text('\n\n'.join(parts)+'\n')
