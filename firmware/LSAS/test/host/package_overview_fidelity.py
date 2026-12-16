"""Named visual evidence and exact unflashed build package. No panel operations."""
from pathlib import Path
from PIL import Image,ImageOps,ImageDraw,ImageFont
import hashlib,html,json,shutil
root=Path(__file__).resolve().parents[2];out=root/'build/overview-fidelity';dest=out/'comparisons';dest.mkdir(exist_ok=True)
refs=Path('/Users/smurton/Downloads')
items=[('maritime','Maritime.png','maritime.png','maritime.png-reference.png'),('aircraft','Air Traffic.png','aircraft-observatory-actual.png','direct-air/aircraft-observatory-actual.png'),('satellites','Sat.png','satellite-observatory-actual.png','direct-air/satellite-observatory-actual.png')]
font=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf',21)
sections=[];thumbs=[];manifest=[]
for name,ref,before,after in items:
 r=Image.open(refs/ref).convert('RGB');target=ImageOps.fit(r,(1024,600),Image.Resampling.LANCZOS,centering=(.5,.5));old=Image.open(out/'before'/before).convert('RGB');actual=Image.open(out/'after'/after).convert('RGB')
 assert old.size==actual.size==(1024,600)
 shutil.copy2(out/'after'/after,dest/(name+'-after.png'));shutil.copy2(out/'before'/before,dest/(name+'-before.png'));target.save(dest/(name+'-target.png'));shutil.copy2(refs/ref,dest/(name+'-reference-original.png'))
 sheet=Image.new('RGB',(3072,642),'#101b23');d=ImageDraw.Draw(sheet)
 for i,(text,im) in enumerate([('BEFORE — native LVGL',old),('TARGET — illustrative mockup',target),('AFTER — native LVGL fixture',actual)]):d.text((i*1024+15,10),text,font=font,fill='#edf1f0');sheet.paste(im,(i*1024,42))
 sheet.save(dest/(name+'-before-target-after.png'));Image.blend(target,actual,.5).save(dest/(name+'-overlay.png'))
 crops={'header':(0,0,1024,118 if name=='maritime' else 72),'main':(0,118 if name=='maritime' else 72,1024,550),'footer':(0,537 if name=='aircraft' else 550,1024,600)}
 for key,box in crops.items():
  a=target.crop(box);b=actual.crop(box);pair=Image.new('RGB',(2048,a.height));pair.paste(a,(0,0));pair.paste(b,(1024,0));pair.save(dest/(name+'-'+key+'-target-after.png'))
 sections.append(f'<h2>{name.title()}</h2><a href="comparisons/{name}-before-target-after.png"><img src="comparisons/{name}-before-target-after.png"></a><p><a href="comparisons/{name}-after.png">Actual 1024×600</a> · <a href="comparisons/{name}-overlay.png">50% overlay</a> · '+ ' · '.join(f'<a href="comparisons/{name}-{key}-target-after.png">{key} crop</a>' for key in crops)+'</p>')
 thumbs.append((name,actual));manifest.append({'page':name,'original_reference':str(refs/ref),'reference_size':r.size,'reference_sha256':hashlib.sha256((refs/ref).read_bytes()).hexdigest(),'normalization':'Aspect preserved, centered fit to 1024×600; full original retained','before':before,'after':after,'after_sha256':hashlib.sha256((out/'after'/after).read_bytes()).hexdigest()})
contact=Image.new('RGB',(1024,642*3),'#101b23');d=ImageDraw.Draw(contact)
for i,(name,im) in enumerate(thumbs):d.text((18,i*642+8),name.title()+' — actual native LVGL host fixture',font=font,fill='#edf1f0');contact.paste(im,(0,i*642+42))
contact.save(out/'actual-previews.png');contact.resize((512,963),Image.Resampling.LANCZOS).save(out/'preview-summary.png')
(out/'visual-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
states=[('Aircraft sweep after a quarter turn','direct-air/aircraft-sweep-quarter-turn.png'),('Aircraft refresh','direct-air/aircraft-refreshed-actual.png'),('Aircraft reopen','direct-air/aircraft-reopened-actual.png'),('Aircraft dense/long','direct-air/aircraft-capacity-actual.png'),('Aircraft unknown','direct-air/aircraft-unknown-actual.png'),('Aircraft cached','direct-air/aircraft-cached-actual.png'),('Aircraft error','direct-air/aircraft-error-actual.png'),('Satellite refresh','direct-air/satellite-refreshed-actual.png'),('Satellite reopen','direct-air/satellite-reopened-actual.png'),('Satellite dense/long','direct-air/satellite-capacity-actual.png'),('Satellite cached','direct-air/satellite-cached-actual.png'),('Satellite unavailable','direct-air/satellite-empty-error-actual.png'),('Maritime refresh','maritime.png-refreshed.png'),('Maritime reopen','maritime.png-reopened.png'),('Maritime long name','maritime.png-long.png'),('Maritime cached','maritime.png-cached.png'),('Maritime empty/error','maritime.png-empty.png')]
state_html='<h2>Controller refresh, reopen and edge states</h2><div class="states">'+''.join(f'<figure><a href="after/{p}"><img src="after/{p}"></a><figcaption>{html.escape(n)}</figcaption></figure>' for n,p in states)+'</div>'
protected=[('Weather','weather-locked-actual.png'),('Mission Control','protected/mission-control-actual.png'),('Signal Reach','protected/signal-reference-actual.png'),('Contact Lookup','protected/contact-reference-actual.png')]
state_html+='<h2>Protected pages</h2><div class="states">'+''.join(f'<figure><a href="after/{p}"><img src="after/{p}"></a><figcaption>{n}</figcaption></figure>' for n,p in protected)+'</div>'
(out/'gallery.html').write_text('<!doctype html><meta charset="utf-8"><title>Three overview corrections</title><style>body{background:#101b23;color:#edf1f0;font:17px/1.5 sans-serif;margin:24px}img{max-width:100%}a{color:#74c3ae}.states{display:grid;grid-template-columns:1fr 1fr}figure{margin:12px}</style><h1>Maritime, Aircraft and Satellites — visual correction</h1><p>Actual native LVGL host renders, not generated implementation images or panel photos. Fixture values are synthetic tests; production uses existing services. Full source targets are preserved beside proportionally normalized references.</p><p><a href="RESULTS.html">Results, differences and hardware limitations</a> · <a href="checks.json">Regression checks</a> · <a href="visual-manifest.json">Reference and capture provenance</a> · <a href="firmware-ready/manifest.json">Firmware hashes and headroom</a></p>'+''.join(sections)+state_html)
ready=out/'firmware-ready';ready.mkdir(exist_ok=True);files={}
for name in ['MissionControl.bin','MissionControl.elf','bootloader/bootloader.bin','partition_table/partition-table.bin','ota_data_initial.bin','flash_args']:
 p=root/'build'/name;q=ready/name;q.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(p,q);files[name]={'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()}
size=files['MissionControl.bin']['bytes'];m={'flashed':False,'app_partition_bytes':0x600000,'app_bytes':size,'app_headroom_bytes':0x600000-size,'app_headroom_percent':round((0x600000-size)/0x600000*100,2),'display_direct_trial':True,'pota_connection_probe':False,'files':files};(ready/'manifest.json').write_text(json.dumps(m,indent=2)+'\n');print({k:v for k,v in m.items() if k!='files'})
