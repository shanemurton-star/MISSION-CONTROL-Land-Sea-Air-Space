"""Run the production Fleet Watch scheduler/archive models under ASan/UBSan."""
from pathlib import Path
import subprocess
root = Path(__file__).resolve().parents[2]
out = root / 'build/fleet-background'
out.mkdir(parents=True, exist_ok=True)
for name, modules in {
    'aircraft_geography': ['aircraft_geography'],
    'aircraft_watch_model': ['aircraft_watch_model'],
    'aircraft_year_store': ['aircraft_year_store', 'aircraft_history_store'],
}.items():
    binary = out / name
    subprocess.run(['cc', '-std=c11', '-D_GNU_SOURCE', '-fsanitize=address,undefined',
                    '-fno-omit-frame-pointer', '-I', str(root/'main'),
                    str(root/'test/host'/f'test_{name}.c'),
                    *[str(root/'main'/f'{m}.c') for m in modules], '-lm', '-o', str(binary)],
                   check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    (out/f'{name}.log').write_text(result.stdout + result.stderr)
    print(result.stdout, end='', flush=True)
    result.check_returncode()
