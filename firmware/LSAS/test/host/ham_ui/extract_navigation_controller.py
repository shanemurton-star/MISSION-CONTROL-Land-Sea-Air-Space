"""Exercise the live unified drawer/controller routes, not the retired drawer."""
from pathlib import Path
import re, sys

def function(source, name):
    m=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\s*\{',source)
    if not m: raise RuntimeError(name)
    start=m.start();end=source.index('{',start)+1;depth=1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}');end+=1
    return source[start:end]
main=Path(sys.argv[1]).read_text()
settings=Path(sys.argv[2]).read_text()
names=['ui_heavy_refresh_allowed','wake_display','turn_off_display',
       'navigation_drawer_deleted','show_main_menu','show_ham_menu','show_maritime_menu']
parts=[function(main,n) for n in names]+[function(settings,'navigation_open')]
Path(sys.argv[3]).write_text('\n\n'.join(parts)+'\n')
