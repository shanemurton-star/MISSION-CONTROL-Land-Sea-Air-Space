from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text()
def fn(s,name):
 m=re.search(r'static [^;{}]*?\b'+name+r'\([^;{}]*?\)\s*\{',s);assert m,name
 a=m.start();i=s.index('{',m.start())+1;depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
parts=[s[s.index('static aprs_result_t *aprs_ui_result;'):s.index('static lv_obj_t *aprs_server_field;')]]
parts += [fn(s,n) for n in ['add_label','style_card','add_modal_close','solar_mini_panel','aprs_type_color','aprs_type_glyph','aprs_filter_matches','aprs_filter_changed','update_aprs_dashboard_objects','update_aprs_map_scale','aprs_map_zoom_changed','update_aprs_map_view','aprs_trail_deleted','show_aprs_trail','aprs_map_pointer','aprs_marker_selected','create_aprs_dashboard']]
Path(sys.argv[2]).write_text('\n\n'.join(parts))
s=Path(sys.argv[3]).read_text();a=s.index('typedef struct {');b=s.index('static uint32_t hash');Path(sys.argv[4]).write_text(s[a:b])
