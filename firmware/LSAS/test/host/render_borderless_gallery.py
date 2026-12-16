"""Contact sheets of actual native LVGL captures; raw PNGs are never edited."""
from pathlib import Path
from PIL import Image,ImageDraw
root=Path(__file__).resolve().parents[2]
p=root/'build/borderless-preview'
groups=[['rf-operations.png','signal-reach.png','solar-observatory-preview.png','my-pota-preview.png','band-activity-preview.png','contact-lookup-preview.png'],['parks-observatory-preview.png','logbook-observatory-preview.png','aircraft-observatory-actual.png','satellite-observatory-actual.png','weather-actual.png','forecast-actual.png'],['aircraft-dossier-actual.png','satellite-dossier-actual.png','maritime-live.png','maritime-command.png','station-keyboard.png','hf-input-matrix.png'],['settings-center.png','station-settings.png','hf-settings.png','hf-settings-scrolled.png','hf-dropdown.png','aprs-loading.png'],['drawer-0.png','drawer-1.png','drawer-2.png','hf-day-fixture.png','weather-alert-actual.png','signal-reach-scrolled.png']]
for n,files in enumerate(groups):
 out=Image.new('RGB',(1536,680),'#001421');d=ImageDraw.Draw(out)
 for i,f in enumerate(files):
  im=Image.open(p/f).convert('RGB');im.thumbnail((512,300));x=(i%3)*512;y=(i//3)*325
  out.paste(im,(x,y+23));d.text((x+8,y+5),f,fill='white')
 d.text((8,660),'ACTUAL NATIVE LVGL / HOST FIXTURES / 1024 x 600 source images / no panel flash',fill='#9cf5b0')
 out.save(p/f'coverage-{n+1}.png')
ref=Image.open('/Users/smurton/Documents/Codex/2026-11-06/referenced-chatgpt-conversation-this-is-an/outputs/mission-control-borderless-concept.png').convert('RGB');ref.thumbnail((1024,615))
actual=Image.open(p/'mission-control-actual.png').convert('RGB')
out=Image.new('RGB',(2048,670),'#001421');d=ImageDraw.Draw(out)
out.paste(ref,(0,24));out.paste(actual,(1024,24))
d.text((12,6),'APPROVED REFERENCE (scaled to 1024 wide)',fill='white');d.text((1036,6),'ACTUAL LVGL 1024 x 600 / CONTROLLER + HOST PROVIDER FIXTURES',fill='white')
d.text((1036,640),'All values supplied by existing view/controller interfaces; no hardware capture or flash.',fill='#9cf5b0');out.save(p/'mission-control-comparison.png')
print('Saved comparison and five native screenshot contact sheets')
