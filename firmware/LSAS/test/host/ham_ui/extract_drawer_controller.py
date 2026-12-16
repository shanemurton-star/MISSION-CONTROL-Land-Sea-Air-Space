"""Compile the production drawer and refresh-admission paths in native tests."""
from pathlib import Path
import re, sys
source = Path(sys.argv[1]).read_text()
names = ['ui_heavy_refresh_allowed', 'add_label', 'close_drawer', 'drawer_button',
         'navigation_drawer_deleted', 'begin_drawer', 'drawer_links',
         'drawer_common_actions', 'show_main_menu', 'show_ham_menu', 'show_maritime_menu']
parts = []
for name in names:
    match = re.search(r'static [^;{}]*?\b' + name + r'\([^;{}]*?\)\n\{', source)
    if not match:
        raise RuntimeError(name)
    start = match.start()
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    parts.append(source[start:end])
Path(sys.argv[2]).write_text('\n\n'.join(parts) + '\n')
