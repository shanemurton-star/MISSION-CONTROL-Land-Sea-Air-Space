from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2];out=root/'build/reach-contact-editorial';s=(root/'main/radio_spots_service.c').read_text();parts=[]
for name in ['publish_reach','radio_spots_service_copy_reach_summary','radio_spots_service_set_station_callsign']:
 m=re.search(r'^(?:static )?[^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',s,re.M);assert m,name
 a=m.start();j=s.index('{',a)+1;depth=1
 while depth:depth+=(s[j]=='{')-(s[j]=='}');j+=1
 parts.append(s[a:j])
(out/'reach-publication.inc').write_text('\n'.join(parts))
cmd=['cc','-std=c11','-fsanitize=address,undefined','-I'+str(root/'main'),'-I'+str(root/'test/host'),'-I'+str(out),str(root/'test/host/test_reach_publication.c'),str(root/'main/reach_summary.c'),'-lm','-o',str(out/'reach-publication-test')];subprocess.run(cmd,check=True);subprocess.run([str(out/'reach-publication-test')],check=True)
