from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text();pieces=[]
for name in ['radio_mode_changed','refresh_radio_spots_dashboard']:
 m=re.search(r'static void '+name+r'\([^;{}]*\)\n\{',s);a=m.start();i=s.index('{',a)+1;depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 pieces.append(s[a:i])
Path(sys.argv[2]).write_text('\n'.join(pieces))
