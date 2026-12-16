"""Package actual native captures and an unflashed firmware with visual evidence."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont,ImageChops
import shutil,hashlib,json,html
root=Path(__file__).resolve().parents[2];out=root/'build/reach-aprs-polish';cmp=out/'comparisons';cmp.mkdir(exist_ok=True);crops=out/'crops';crops.mkdir(exist_ok=True)
refs=Path('/Users/smurton/Documents/Codex/2026-11-06/referenced-chatgpt-conversation-this-is-an/outputs/reach-aprs-polish-2026-12-14')
font=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf',20)
items=[('signal-reach','signal-reach-refined.png','signal-reference-actual.png','signal-reference-actual.png'),('aprs','aprs-user-reference.png','aprs.png','aprs-regional.png')]
sections=[]
for name,ref,before,after in items:
 original=Image.open(refs/ref).convert('RGB');target=original.resize((1024,600),Image.Resampling.LANCZOS);old=Image.open(out/'before'/before).convert('RGB');actual=Image.open(out/'after'/after).convert('RGB');assert old.size==actual.size==(1024,600)
 for label,im in [('before',old),('target',target),('after',actual)]:im.save(cmp/f'{name}-{label}.png')
 shutil.copy2(refs/ref,cmp/f'{name}-original-reference.png')
 sheet=Image.new('RGB',(3072,640),'#101b23');d=ImageDraw.Draw(sheet)
 for i,(title,im) in enumerate([('BEFORE — actual native LVGL',old),('TARGET — supplied illustrative reference',target),('AFTER — actual native LVGL / fixture data',actual)]):d.text((i*1024+12,10),title,font=font,fill='#edf1f0');sheet.paste(im,(i*1024,40))
 sheet.save(cmp/f'{name}-before-target-after.png');Image.blend(target,actual,.5).save(cmp/f'{name}-overlay.png')
 for region,box in [('header',(0,0,1024,140)),('map',(20,140,654,480)),('list',(664,140,1024,490)),('footer',(0,490,1024,600))]:
  a,b=target.crop(box),actual.crop(box);pair=Image.new('RGB',(a.width*2,a.height));pair.paste(a,(0,0));pair.paste(b,(a.width,0));pair.save(cmp/f'{name}-{region}-target-after.png')
 sections.append(f'<h2>{name}</h2><p>Actual native renderer, host fixtures. Reference normalized to 1024×600 solely for composition comparison; original is retained.</p><img src="comparisons/{name}-before-target-after.png"><p><a href="comparisons/{name}-after.png">Actual native 1024×600</a> · <a href="comparisons/{name}-overlay.png">50% overlay</a> · <a href="comparisons/{name}-original-reference.png">Original reference</a></p>')
counts=[0,1,9,10,99,100,4294967295];sheet=Image.new('RGB',(7*180,150),'#101b23');d=ImageDraw.Draw(sheet)
for i,c in enumerate(counts):
 im=Image.open(out/'after'/f'rf-badge-{c}.png').convert('RGB').crop((890,0,1024,54));im.save(crops/f'rf-badge-{c}.png');sheet.paste(im.resize((174,70)),(i*180,40));d.text((i*180+8,12),str(c),fill='#edf1f0')
sheet.save(crops/'rf-badge-counts.png')
old=Image.open(root/'main/assets/rf-editorial/bell.png').convert('RGBA');alpha=old.getchannel('A');bell={'old_asset_size':old.size,'old_asset_alpha_bounds':alpha.getbbox(),'old_right_edge_opaque_pixels':sum(alpha.getpixel((old.width-1,y))>0 for y in range(old.height))}
checks={}
for page,old_path,new_path in [('mission-control','after/protected/mission-editorial-reference-actual.png','after/protected/mission-editorial-reference-actual.png'),('contact-lookup','after/protected/contact-reference-actual.png','after/protected/contact-reference-actual.png'),('weather','after/direct/weather-locked-actual.png','after/protected/weather/weather-locked-actual.png')]:
 before=Image.open(root/'build/overview-fidelity'/old_path).convert('RGB');after=Image.open(out/new_path).convert('RGB');delta=ImageChops.difference(before,after).getbbox();checks[page]={'pixel_identical':delta is None,'difference_bounds':delta};assert delta is None,(page,delta)
(out/'protected-comparison.json').write_text(json.dumps(checks,indent=2)+'\n');(out/'bell-artwork-audit.json').write_text(json.dumps(bell,indent=2)+'\n')
sections.append('<h2>RF bell/badge count crops</h2><img src="crops/rf-badge-counts.png"><p>0, 1, 9, 10, 99, 100 and UINT_MAX. 100+ is capped to 99+. Native bell stays inside its hit target and clear of Wi-Fi.</p>')
sections.append('<h2>Additional native states</h2><ul>'+''.join(f'<li><a href="after/{p}">{html.escape(p)}</a></li>' for p in ['signal-rate-limited-actual.png','signal-no-data-actual.png','signal-empty-actual.png','signal-stress.png-4x-pan.png','aprs-regional.png-all-rows.png','aprs-regional.png-empty-error.png','aprs-regional.png-retry-retained.png','aprs-regional.png-trail.png'])+'</ul>')
(out/'gallery.html').write_text('<!doctype html><meta charset="utf-8"><title>Signal Reach / APRS / RF corrections — actual native evidence</title><style>body{background:#101b23;color:#edf1f0;font:18px system-ui;margin:24px}img{max-width:100%;height:auto}a{color:#74c3ae}p{max-width:1000px}</style><h1>Signal Reach / APRS / RF — native LVGL evidence</h1><p>Unflashed build. UI screenshots are native LVGL, not generated designs. APRS uses genuine OSM tiles with model fixtures; artist geography and sample spots are not copied. Physical panel acceptance remains pending.</p>'+''.join(sections))
package=out/'firmware-ready';package.mkdir(exist_ok=True)
files=['MissionControl.bin','MissionControl.elf','bootloader/bootloader.bin','partition_table/partition-table.bin','ota_data_initial.bin','flash_args','flasher_args.json']
manifest={'flashed':False,'app_partition_bytes':0x600000,'display_direct_trial':True,'pota_connection_probe':False,'files':{},'source_sha256':{}}
for name in files:
 src=root/'build'/name;dst=package/name;dst.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(src,dst);manifest['files'][name]={'bytes':src.stat().st_size,'sha256':hashlib.sha256(src.read_bytes()).hexdigest()}
size=(package/'MissionControl.bin').stat().st_size;manifest.update(app_bytes=size,app_headroom_bytes=0x600000-size,app_headroom_percent=round((0x600000-size)/0x600000*100,2))
for name in ['main/main.c','main/aprs_dashboard.c','main/aprs_dashboard.h','main/aprs_count_font.c','main/aprs_types.h','main/aprs_service.c','main/aprs_map_palette.h','main/signal_observatory.c','main/signal_observatory.h','main/reach_viewport.h','main/editorial_widgets.c','main/editorial_widgets.h','main/rf_editorial.c','main/CMakeLists.txt']:
 manifest['source_sha256'][name]=hashlib.sha256((root/name).read_bytes()).hexdigest()
(package/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n');print(json.dumps({k:v for k,v in manifest.items() if k not in ['files','source_sha256']},indent=2))
