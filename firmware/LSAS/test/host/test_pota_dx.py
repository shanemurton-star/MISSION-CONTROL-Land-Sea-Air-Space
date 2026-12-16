"""Actual DX parser + QRZ park-join engine, independent fake fixtures only."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='pota-dx-') as tmp:
 out=Path(tmp)/'test'
 subprocess.run(['cc','-std=c11','-D_DARWIN_C_SOURCE','-g','-Wno-deprecated-declarations','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I'+str(root/'main'),'-I'+str(root/'managed_components/espressif__cjson/cJSON'),*[str(root/f) for f in ['test/host/test_pota_dx.c','main/pota_dx.c','main/pota_history.c','main/pota_catalogue.c','main/pota_park_metadata.c','managed_components/espressif__cjson/cJSON/cJSON.c']],'-lm','-o',str(out)],check=True)
 subprocess.run([str(out)],check=True)
