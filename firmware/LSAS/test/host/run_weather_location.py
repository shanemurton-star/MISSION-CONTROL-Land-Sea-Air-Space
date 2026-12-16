"""Exercise actual weather task/setter and ZIP gate wrapper with deterministic IO."""
from pathlib import Path
import re, subprocess
root=Path(__file__).resolve().parents[2]
out=root/'build/settings-pota';out.mkdir(parents=True,exist_ok=True)
s=(root/'main/weather_service.c').read_text()
def function(name):
 m=re.search(r'(?:static )?(?:bool |void |float |esp_err_t |const char \*|const cJSON \*)'+name+r'\([^;]*?\)\s*\{',s)
 assert m,name
 i=s.index('{',m.start())+1;depth=1
 while depth:depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[m.start():i]
(out/'weather_location.inc').write_text('\n\n'.join(function(n) for n in ['path2','measurement','c_to_f','kmh_to_mph','compass','parse_observation','forecast_temperature','forecast_dates','parse_forecast','parse_alerts','same_location','cache_load','weather_service_set_location','lookup_zip_unlocked','weather_service_lookup_zip','weather_task']))
binary=out/'weather-location-test'
subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',str(root/'main'),'-I',str(root/'test/host'),'-I',str(out),'-I',str(root/'managed_components/espressif__cjson/cJSON'),str(root/'test/host/test_weather_location.c'),str(root/'managed_components/espressif__cjson/cJSON/cJSON.c'),'-lm','-o',str(binary)],check=True)
p=subprocess.run([str(binary),str(root/'test/host/fixtures/zip-48327.json')],capture_output=True,text=True)
(out/'weather-location-test.log').write_text(p.stdout+p.stderr);print(p.stdout,end='');p.check_returncode()
