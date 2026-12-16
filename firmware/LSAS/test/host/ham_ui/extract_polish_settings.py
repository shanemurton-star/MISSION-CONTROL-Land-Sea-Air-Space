from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text();parts=[]
for name in ['number','settings_load','settings_vessel_changed','settings_vessel_controls','settings_build','station_values_valid','settings_pota_cleanup']:
 m=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\s*\{',s);a=m.start();i=s.index('{',a)+1;depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 parts.append(s[a:i])
a=s.index('static const settings_category_t settings_categories');b=s.index('\nstatic void settings_close',a);parts.append(s[a:b])
Path(sys.argv[2]).write_text('\n\n'.join(parts))
