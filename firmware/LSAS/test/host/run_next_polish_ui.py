"""Reproduce native theme regressions and unmodified LVGL pixel captures."""
from pathlib import Path
import subprocess,sys,argparse
root=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--variant',action='store_true')
parser.add_argument('--output-dir',type=Path)
parser.add_argument('--report-dir',type=Path,default=root/'build')
parser.add_argument('--prefix',default='next-polish')
args=parser.parse_args();variant=args.variant
binary=root/'build'/('next-polish-width2-host' if variant else 'ham-ui-host')
out=args.output_dir or root/'build'/('next-polish-width2-preview' if variant else 'next-polish-preview');out.mkdir(parents=True,exist_ok=True)
args.report_dir.mkdir(parents=True,exist_ok=True)
commands=[['mission_home_test',str(out)],['ham_style_test'],['ham_observatory_test',str(out)],['signal_observatory_test',str(out/'signal-reach.png'),str(out/'signal-reach-empty.png'),str(out/'signal-reach-scrolled.png')],['aircraft_ui_test',str(out)],['weather_dossiers_test',str(out)],['maritime_live_test',str(out/'maritime-live.png')],['ham_ui_test',str(out)]]
if not variant:commands += [['mission_home_direct_test',str(out)],['solar_parks_logbook_test',str(out)],['solar_parks_logbook_direct_test',str(out)],['air_space_direct_test',str(out)],['weather_dossiers_direct_test',str(out)],['maritime_direct_test'],['contact_history_ui_test']]
results=[]
for c in commands:
 p=subprocess.run([str(binary/c[0]),*c[1:]],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,cwd=root)
 status='PASS' if not p.returncode else f'FAILED ({p.returncode})'
 results.append(f'{c[0]}: {status}');print(results[-1],flush=True)
 (args.report_dir/f'{args.prefix}-{"variant-" if variant else ""}{c[0]}.log').write_text(p.stdout)
(args.report_dir/f'{args.prefix}-{"variant-" if variant else ""}host-results.txt').write_text('\n'.join(results)+'\n')
assert all(': PASS' in r for r in results),'One or more native tests failed; see logs'
