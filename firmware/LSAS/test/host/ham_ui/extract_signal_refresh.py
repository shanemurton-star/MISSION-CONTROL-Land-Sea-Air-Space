from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text();parts=[];heads=[]
for name in ['reach_country','reach_region','refresh_signal_reach_dashboard']:
 m=re.search(r'^static [^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',s,re.M);assert m,name
 a=m.start();i=s.index('{',a)+1;heads.append(s[a:i-1].strip()+';');d=1
 while d:d+=(s[i]=='{')-(s[i]=='}');i+=1
 parts.append(s[a:i])
Path(sys.argv[2]).write_text('\n'.join(heads)+'\n'+'\n'.join(parts))
