"""Compile the production UI controllers against deterministic host services."""
from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text();parts=[];declarations=[]
names=['add_label','style_card','add_modal_close','draw_vector_star_fill','add_vector_star',
'blend_rgb','temperature_color','display_temperature','normalize_degrees','solar_event_hour','format_hour','format_cached_source','moon_phase_name',
'create_dashboard','show_weather_alert','create_hourly_weather_screen','refresh_weather_dashboard',
'aircraft_identity','aircraft_motion_text','close_aircraft_detail','close_aircraft_alias_modal','save_aircraft_alias','remove_aircraft_alias','toggle_favorite_aircraft','open_aircraft_track','refresh_aircraft_route_label','show_aircraft_detail_index','show_bound_aircraft_detail',
'satellite_time_text','refresh_satellite_dossier','close_satellite_dossier','show_satellite_dossier']
for name in names:
 m=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',s)
 if not m:raise RuntimeError(name)
 a=m.start();i=s.index('{',a)+1;declarations.append(s[a:i-1].rstrip()+';');depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 parts.append(s[a:i])
Path(sys.argv[2]).write_text('\n'.join(declarations)+'\n\n'+'\n\n'.join(parts)+'\n')
