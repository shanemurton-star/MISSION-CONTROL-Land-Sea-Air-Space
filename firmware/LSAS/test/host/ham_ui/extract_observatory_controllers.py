"""Test actual controller/render code with host provider and ownership fixtures."""
from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text()
names=['add_label','style_card','add_modal_close','add_track_segment','format_cached_source',
       'solar_propagation','solar_condition_color','solar_band_grade','solar_grade_color',
       'solar_scale_detail','solar_scale_color','close_solar_explanation','show_solar_explanation',
       'refresh_solar_dashboard','pota_compass','pota_frequency_text','pota_mode_color',
       'close_pota_detail','show_pota_detail','update_pota_map_view',
       'update_pota_dashboard_view','refresh_pota_dashboard','pota_zoom_changed']
parts=[]
for name in names:
    match=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\n\{',s)
    if not match:raise RuntimeError(name)
    a=match.start();i=s.index('{',a)+1;depth=1
    while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
    parts.append(s[a:i])
Path(sys.argv[2]).write_text('\n\n'.join(parts)+'\n')
