from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text();parts=[];heads=[]
for name in ['solar_propagation','solar_condition_color','create_mission_dashboard','refresh_mission_overview']:
 m=re.search(r'^static [^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',s,re.M)
 if not m:raise RuntimeError(name)
 a=m.start();i=s.index('{',a)+1;heads.append(s[a:i-1].strip()+';');depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 parts.append(s[a:i])
Path(sys.argv[2]).write_text('\n'.join(heads)+'\n'+'\n\n'.join(parts)+'\n')
