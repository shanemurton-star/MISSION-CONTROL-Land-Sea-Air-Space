"""Native LVGL evidence beside concept references; never modifies renderer output."""
from pathlib import Path
from PIL import Image,ImageDraw
import json,html
r=Path(__file__).resolve().parents[2];b=r/'build/editorial-coordinated';c=b/'comparisons';c.mkdir(exist_ok=True)
refs=r/'output/imagegen/remaining-editorial-concepts';external=Path('/Users/smurton/Documents/Codex/2026-11-06/referenced-chatgpt-conversation-this-is-an/outputs')
pages=[('system-health','System Health','system-health.png'),('aircraft-dossier','Aircraft dossier','aircraft-dossier-actual.png'),('vessel-dossier','Vessel dossier','vessel-dossier.png-cargo-profile.png'),('satellite-dossier','Satellite dossier','satellite-dossier-actual.png'),('aprs-dossier','APRS station','aprs-dossier.png'),('fleet-watch','Fleet Watch','polish/fleet-watch-history.png'),('spotting','Spotting','spotting/v2-selected.png'),('parks-on-the-air','Parks on the Air','ham/parks-observatory-preview.png'),('my-pota','My POTA','ham/my-pota-preview.png'),('station-logbook','Station Logbook','ham/logbook-observatory-preview.png'),('ham-alerts','Ham Alerts','alerts/ham-alert-evidence.png'),('settings','Settings','polish/settings-keyboard.png'),('waterway-detail','Waterway detail','vessel-dossier.png-waterway-0.png'),('parks-hunted','Parks Hunted','history/official-parks-list.png'),('contact-history','Contact history','contact-history.png'),('navigation','Navigation','navigation/navigation-main.png'),('signal-reach','Signal Reach','regression/signal-reference-actual.png'),('contact-lookup','Contact Lookup','regression/contact-reference-actual.png')]
items=[];sheet=Image.new('RGB',(1536,6*328),'#101B23');draw=ImageDraw.Draw(sheet)
for i,(key,title,file) in enumerate(pages):
 actual_path=b/'screens'/file;reference=refs/(key+'-concept.png') if i<16 else external/(key+'-editorial-concept.png')
 actual=Image.open(actual_path).convert('RGB');assert actual.size==(1024,600),(key,actual.size)
 raw=Image.open(reference).convert('RGB');target=raw.resize((1024,600),Image.Resampling.LANCZOS)
 # Normalization is for comparison only; concept canvas aspect ratios vary.
 pair=Image.new('RGB',(2048,628),'#101B23');pd=ImageDraw.Draw(pair);pd.text((16,8),'REFERENCE — normalized concept',fill='white');pd.text((1040,8),'ACTUAL — native LVGL / host fixture',fill='white');pair.paste(target,(0,28));pair.paste(actual,(1024,28));pair.save(c/(key+'-comparison.png'))
 Image.blend(target,actual,.5).save(c/(key+'-overlay.png'))
 for region,box in [('header',(0,0,1024,72)),('content',(20,72,1004,540)),('footer',(0,536,1024,600))]:
  a=target.crop(box);d=actual.crop(box);crop=Image.new('RGB',(a.width*2,a.height));crop.paste(a,(0,0));crop.paste(d,(a.width,0));crop.save(c/(key+'-'+region+'.png'))
 sheet.paste(actual.resize((512,300)),(i%3*512,i//3*328+24));draw.text((i%3*512+10,i//3*328+5),title+' — actual LVGL',fill='white')
 items.append({'key':key,'title':title,'actual':str(actual_path.relative_to(b)),'reference':str(reference),'reference_size':raw.size,'comparison':'comparisons/'+key+'-comparison.png','overlay':'comparisons/'+key+'-overlay.png'})
sheet.save(b/'native-screens-contact-sheet.png');(b/'screenshots.json').write_text(json.dumps(items,indent=2)+'\n')
body='''<!doctype html><meta charset="utf-8"><title>Editorial implementation — native LVGL previews</title><style>body{background:#101b23;color:#edf1f0;font:18px system-ui;max-width:1500px;margin:32px auto}a{color:#74c3ae}img{max-width:100%;height:auto}section{margin:48px 0;border-top:1px solid #34454f;padding-top:20px}p{color:#a8b5bc}</style><h1>Editorial implementation — 18 native screens</h1><p>1024×600 native LVGL renders using explicit host fixtures. No panel or live-provider testing; no flashing. Concepts contain illustrative data/art/geography. Comparison files normalize the reference canvas for inspection; they are not native screenshots. Read implementation-report.txt for departures and testing limits.</p><a href="implementation-report.txt">Implementation report</a><br><a href="native-screens-contact-sheet.png">All actual screens</a>'''
for x in items:
 body+=f'<section><h2>{html.escape(x["title"])}</h2><a href="{x["actual"]}">Actual 1024×600 PNG</a> · <a href="{x["comparison"]}">Reference / actual</a> · <a href="{x["overlay"]}">50% overlay</a><br><img loading="lazy" src="{x["actual"]}"></section>'
(b/'gallery.html').write_text(body)
print('18 actual screens, 18 comparisons, 18 overlays, 54 crops and gallery written.')
