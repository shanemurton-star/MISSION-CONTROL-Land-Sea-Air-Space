"""Compile unchanged production constructors; providers/actions supplied by host fixtures."""
from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text()
names=['add_label','style_card','add_hamburger','add_settings_wifi_button','add_header','add_screen_close','solar_mini_panel','add_settings_action','create_settings_screen','show_ham_station_settings','show_voacap_settings','build_hf_day','refresh_hf_day','hf_day_select','create_aprs_dashboard','draw_voacap_grid','create_hf_forecast_dashboard']
parts=[];prototypes=[]
for n in names:
 m=re.search(r'static [^;{}]*?\b'+n+r'\([^;{}]*?\)\n\{',s)
 if not m:raise RuntimeError(n)
 a=m.start();i=s.index('{',a)+1;d=1
 while d:d+=(s[i]=='{')-(s[i]=='}');i+=1
 p=s[a:i];parts.append(('#undef MC_HF_STATION_PROBE\n'+p+'\n#define MC_HF_STATION_PROBE 1') if n=='create_hf_forecast_dashboard' else p);prototypes.append(p[:p.index('{')].strip()+';')
Path(sys.argv[2]).write_text('\n'.join(prototypes)+'\n\n'+'\n\n'.join(parts))
