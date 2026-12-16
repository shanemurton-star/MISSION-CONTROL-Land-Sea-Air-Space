from pathlib import Path
import sys
s=Path(sys.argv[1]).read_text();parts=[]
for name in ['contact_task','contact_worker','ensure_contact_worker','logbook_service_request_contact']:
    prefix='static void ' if name in ('contact_task','contact_worker') else 'static bool ' if name=='ensure_contact_worker' else 'esp_err_t '
    marker=prefix+name+'('
    a=s.index(marker);i=s.index('{',a)+1;depth=1
    while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
    parts.append(s[a:i])
Path(sys.argv[2]).write_text('\n'.join(parts)+'\n')
