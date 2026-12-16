from pathlib import Path
import re, sys
source=Path(sys.argv[1]).read_text()
parts=[]
for name in ['label_update_if_changed','contact_history_pending','refresh_contact_history']:
    m=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',source)
    if not m: raise RuntimeError(name)
    start=m.start();end=source.index('{',start)+1;depth=1
    while depth: depth+=(source[end]=='{')-(source[end]=='}');end+=1
    parts.append(source[start:end])
Path(sys.argv[2]).write_text('\n\n'.join(parts)+'\n')
