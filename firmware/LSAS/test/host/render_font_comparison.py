"""Compare unchanged native LVGL captures; no restyling in the image compositor."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import json
root=Path(__file__).resolve().parents[2];out=root/'build/font-comparison';out.mkdir(exist_ok=True)
profiles=[('current','Current / Montserrat Bold'),('balanced','Balanced / Roboto 90% width'),('condensed','Compact / Roboto Condensed')]
font=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf',19)
canvas=Image.new('RGB',(1536,704),'#001421');draw=ImageDraw.Draw(canvas)
for x,(profile,label) in enumerate(profiles):
 for y,name in enumerate(['mission-control-actual.png','rf-operations.png']):
  im=Image.open(root/('build/font-trial-'+profile)/'previews'/name).convert('RGB');assert im.size==(1024,600)
  canvas.paste(im.resize((512,300),Image.Resampling.LANCZOS),(x*512,y*352+42));draw.text((x*512+10,y*352+12),label,font=font,fill='#c9e7f7')
canvas.save(out/'native-comparison.png')
for name in ['mission-control-actual.png','rf-operations.png']:
 strip=Image.new('RGB',(1024,1920),'#001421');sd=ImageDraw.Draw(strip)
 for i,(profile,label) in enumerate(profiles):
  im=Image.open(root/('build/font-trial-'+profile)/'previews'/name).convert('RGB');strip.paste(im,(0,i*640+40));sd.text((12,i*640+10),label,font=font,fill='#c9e7f7')
 strip.save(out/('fullsize-'+name))
print(out/'native-comparison.png')
