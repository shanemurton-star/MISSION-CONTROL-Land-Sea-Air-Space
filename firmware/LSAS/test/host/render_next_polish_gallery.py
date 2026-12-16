"""Package unmodified native LVGL pixel captures and separate reference comparisons."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
root=Path(__file__).resolve().parents[2]
out=root/'build/next-polish-20261109';out.mkdir(exist_ok=True)
previews=root/'build/next-polish-preview'
refs=Path('/Users/smurton/Documents/Codex/2026-11-06/referenced-chatgpt-conversation-this-is-an/outputs')
views=[('RF Operations','rf-operations.png','rf-operations-v2-concept.png'),('Unified Settings','settings-station-initial.png','settings-unified-v2-concept.png'),('Shared Navigation','navigation-main.png','navigation-menu-v2-concept.png'),('Fleet Watch','fleet-watch-history.png','fleet-watch-history-v2-concept.png'),('Maritime Command Center','maritime-live.png','maritime-command-v2-concept.png'),('Solar Conditions','solar-observatory-preview.png','solar-centered-typography-v2-concept.png')]
font=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial Bold.ttf',20)
small=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf',16)
sheet=Image.new('RGB',(1536,710),'#001421');draw=ImageDraw.Draw(sheet)
draw.text((12,8),'ACTUAL NATIVE LVGL RENDERS · FIXTURE DATA · EACH SOURCE 1024×600',font=font,fill='#f5f9ff')
for i,(title,name,reference) in enumerate(views):
 im=Image.open(previews/name).convert('RGB');assert im.size==(1024,600)
 x=(i%3)*512;y=44+(i//3)*332;sheet.paste(im.resize((512,300),Image.Resampling.LANCZOS),(x,y+28));draw.text((x+8,y+2),title,font=small,fill='#b4d5ee')
 pair=Image.new('RGB',(2048,638),'#001421');pdraw=ImageDraw.Draw(pair)
 pdraw.text((12,8),'REFERENCE · '+title,font=font,fill='#b4d5ee');pdraw.text((1036,8),'ACTUAL LVGL · fixture data',font=font,fill='#b4d5ee')
 reference_im=Image.open(refs/reference).convert('RGB');reference_im.thumbnail((1024,600),Image.Resampling.LANCZOS)
 pair.paste(reference_im,((1024-reference_im.width)//2,38+(600-reference_im.height)//2));pair.paste(im,(1024,38));pair.save(out/('compare-'+name))
sheet.save(out/'actual-ui-overview.png')
lines=['# Actual native LVGL previews','', 'Rendered from production views/controllers with deterministic fixture data. These are host renders, not photographs of a flashed panel. The source PNGs below are unmodified 1024×600 pixel captures.','']
for title,name,_ in views:lines += ['## '+title,'',f'![{title}]({out}/previews/{name})','',f'[Reference comparison]({out}/compare-{name})','']
lines+=['## Additional native states','','The previews directory includes all eleven Settings panes/scroll/keyboard states, empty/error/cached states, Maritime 2×/4× zoom, eight active satellites and profile screens.','']
for p in sorted(previews.glob('*.png')):lines.append(f'- [{p.stem}]({out}/previews/{p.name})')
(out/'PREVIEWS.md').write_text('\n'.join(lines)+'\n')
print('Wrote overview, six reference comparisons and native screenshot index')
