"""Package native screenshot evidence and unflashed firmware; never accesses hardware."""
from pathlib import Path
from PIL import Image, ImageOps, ImageDraw
import hashlib,json,shutil,html
root=Path(__file__).resolve().parents[2]; out=root/'build/detail-refinements'; c=out/'comparisons';c.mkdir(exist_ok=True)
refs=Path('/Users/smurton/Documents/Codex/2026-11-06/referenced-chatgpt-conversation-this-is-an/outputs/detail-refinements-2026-12-09')
items=[('my-pota-drilldown',root/'build/panel-repairs/screens/history/fixture-local-with-map.png',out/'screens/history/pota-reference-fixture.png'),('solar-metric-detail',out/'before/solar-detail-before.png',out/'screens/solar/solar-detail-1.png'),('aircraft-track',out/'before/aircraft-track-before.png',out/'screens/track/aircraft-track.png'),('fleet-watch',out/'before/fleet-watch-history.png',out/'screens/settings/fleet-watch-history.png')]
sections=[];thumbs=[]
for name,before,after in items:
 target=Image.open(refs/(name+'.png')).convert('RGB').resize((1024,600),Image.Resampling.LANCZOS);actual=Image.open(after).convert('RGB');old=Image.open(before).convert('RGB').resize((1024,600))
 target.save(c/(name+'-target.png'));shutil.copy2(after,c/(name+'-after.png'));shutil.copy2(before,c/(name+'-before.png'))
 canvas=Image.new('RGB',(3072,636),'#17242b');d=ImageDraw.Draw(canvas)
 for i,(label,im) in enumerate([('BEFORE — native archived renderer',old),('TARGET — illustrative data',target),('AFTER — native LVGL host fixture',actual)]):d.text((i*1024+12,10),label,fill='white');canvas.paste(im,(i*1024,36))
 canvas.save(c/(name+'-before-target-after.png'));Image.blend(target,actual,.5).save(c/(name+'-overlay.png'))
 for crop,box in [('header',(0,0,1024,160)),('detail',(0,160,1024,570))]:
  a=target.crop(box);b=actual.crop(box);pair=Image.new('RGB',(2048,a.height));pair.paste(a,(0,0));pair.paste(b,(1024,0));pair.save(c/(name+'-'+crop+'-target-after.png'))
 thumb=actual.resize((512,300));thumbs.append((name,thumb))
 sections.append(f'<h2>{name}</h2><a href="comparisons/{name}-before-target-after.png"><img src="comparisons/{name}-before-target-after.png"></a><p><a href="comparisons/{name}-overlay.png">50% overlay</a> · <a href="comparisons/{name}-header-target-after.png">Header crop</a> · <a href="comparisons/{name}-detail-target-after.png">Detail crop</a></p>')
contact=Image.new('RGB',(1024,648),'#101c23');d=ImageDraw.Draw(contact)
for i,(n,im) in enumerate(thumbs):x=(i%2)*512;y=(i//2)*324;d.text((x+8,y+5),n,fill='white');contact.paste(im,(x,y+24))
contact.save(out/'actual-ui-previews.png')
(out/'gallery.html').write_text('<!doctype html><meta charset="utf-8"><title>Panel repairs — actual native previews</title><style>body{background:#101c23;color:#e9efed;font:16px sans-serif;margin:24px}img{max-width:100%}a{color:#84c9b4}</style><h1>December 9 panel repairs</h1><p>Actual 1024×600 LVGL host renders, not panel photographs. Fixture values are tests, not live claims. Reference artwork contains illustrative values. Archived Track/Solar before-render provenance is in before/renderer-provenance.json.</p><p><a href="RESULTS.html">Issue-by-issue report and hardware limitations</a> · <a href="checks.json">Regression results</a></p>'+''.join(sections)+'<h2>Additional states and protected screens</h2><p><a href="screens/">All native captures</a>: empty/error/long text, satellite radio scroll, logbook scroll, POTA source variants and Settings keyboard. Protected-page captures are in screens/protected.</p>')
ready=out/'firmware-ready';ready.mkdir(exist_ok=True);files={}
for src in ['MissionControl.bin','MissionControl.elf','bootloader/bootloader.bin','partition_table/partition-table.bin','ota_data_initial.bin','flash_args']:
 p=root/'build'/src;q=ready/src;q.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(p,q);files[src]={'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()}
size=files['MissionControl.bin']['bytes'];manifest={'flashed':False,'app_partition_bytes':0x600000,'app_bytes':size,'app_headroom_bytes':0x600000-size,'app_headroom_percent':round(100*(0x600000-size)/0x600000,2),'display_direct_trial':True,'pota_connection_probe':False,'files':files}
(ready/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n');print(json.dumps({k:v for k,v in manifest.items() if k!='files'},indent=2))
