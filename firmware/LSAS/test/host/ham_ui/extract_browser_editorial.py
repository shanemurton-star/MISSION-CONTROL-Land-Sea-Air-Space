from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text()
def fn(n):
 m=re.search(r'static [^;{}]*?\b'+n+r'\([^;{}]*?\)\n\{',s);assert m,n
 end=s.index('{',m.start())+1;d=1
 while d:d+=(s[end]=='{')-(s[end]=='}');end+=1
 return s[m.start():end]
a=s.index('    if (logbook_search_status_label) {')
end=s.index('{',a)+1;d=1
while d:d+=(s[end]=='{')-(s[end]=='}');end+=1
names=['logbook_search_keyboard_done','logbook_search_focus','submit_logbook_query','start_logbook_search','clear_logbook_optional_filters','create_logbook_search']
Path(sys.argv[2]).write_text('\n'.join(fn(n) for n in names)+'\nstatic void refresh_browser(void) {\n'+s[a:end]+'\n}\n')
