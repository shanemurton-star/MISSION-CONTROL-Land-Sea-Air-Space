from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text();parts=[]
for name in ['add_label','style_card','add_modal_close','aprs_type_color','show_aprs_station_detail']:
 m=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',s);a=m.start();i=s.index('{',a)+1;depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 parts.append(s[a:i])
Path(sys.argv[2]).write_text('\n\n'.join(parts))
