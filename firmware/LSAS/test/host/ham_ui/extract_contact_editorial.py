from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text();parts=[];heads=[]
for name in ['contact_context_copy','label_update_if_changed','contact_flag_block','clear_contact_profile_image','render_country_flag','render_contact_flag','render_contact_country_badge','render_contact_profile','contact_history_pending','refresh_contact_history','contact_history_open','refresh_contact_lookup']:
 m=re.search(r'^static [^;{}]*?\b'+name+r'\([^;{}]*?\)\s*\{',s,re.M);assert m,name
 a=m.start();i=s.index('{',a)+1;heads.append(s[a:i-1].strip()+';');d=1
 while d:d+=(s[i]=='{')-(s[i]=='}');i+=1
 parts.append(s[a:i])
Path(sys.argv[2]).write_text('\n'.join(heads)+'\n'+'\n'.join(parts))
