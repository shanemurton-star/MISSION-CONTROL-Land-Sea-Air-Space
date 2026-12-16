"""Compare actual native LVGL direct-mode captures with the locked reference.
Requires Pillow and NumPy. Does not fabricate or composite UI elements.
"""
from pathlib import Path
import hashlib,json
import numpy as np
from PIL import Image,ImageChops,ImageEnhance
root=Path(__file__).resolve().parents[2]
out=root/'build/weather-locked-dark'
reference=Path('/Users/smurton/Documents/Codex/2026-11-06/referenced-chatgpt-conversation-this-is-an/outputs/weather-APPROVED-dark-LOCKED.png')
assert hashlib.sha256(reference.read_bytes()).hexdigest()=='1cc4326174d2237f5474e0009ce54cf4bea210711aac06cb666a14334dd6b639'
r=Image.open(reference).convert('RGB').resize((1024,600),Image.Resampling.LANCZOS)
a=Image.open(out/'direct/weather-locked-actual.png').convert('RGB')
assert a.size==(1024,600)
r.save(out/'reference-native.png')
Image.blend(r,a,.5).save(out/'comparison-overlay.png')
diff=ImageChops.difference(r,a)
ImageEnhance.Contrast(diff).enhance(3).save(out/'comparison-difference-3x.png')
pair=Image.new('RGB',(2048,600));pair.paste(r,(0,0));pair.paste(a,(1024,0));pair.save(out/'comparison-side-by-side.png')
regions={'header':(0,0,1024,59),'hero':(23,90,570,280),'instruments':(23,286,570,439),'forecast':(620,64,1003,439),'facts':(23,464,1003,546)}
for name,box in regions.items():
 r.crop(box).save(out/f'reference-{name}.png');a.crop(box).save(out/f'actual-{name}.png')
 p=Image.new('RGB',((box[2]-box[0])*2,box[3]-box[1]));p.paste(r.crop(box),(0,0));p.paste(a.crop(box),(box[2]-box[0],0));p.save(out/f'comparison-{name}.png')
# Exact specified flat rules, independent of artistic mockup texture.
pixels=np.array(a)
for y,x1,x2 in [(59,23,1002),(463,23,1002),(546,23,1002)]:
 assert np.all(pixels[y,x1:x2+1]==[0x34,0x45,0x4f]),(y,x1,x2)
assert np.all(pixels[80:440,597]==[0x34,0x45,0x4f])
result={'reference_sha256':hashlib.sha256(reference.read_bytes()).hexdigest(),'actual_sha256':hashlib.sha256((out/'direct/weather-locked-actual.png').read_bytes()).hexdigest(),'native_size':[1024,600],'actual_source':'Native LVGL production Weather renderer/data/time APIs in direct display mode; deterministic reference fixture, not live readings.','rule_anchors':'PASS: y59/463/546 and x597','comparison':'Reference left, actual right. Overlay and amplified difference retained; texture, unknown font and original vector paths prevent pixel identity. No pixel-perfect assertion.'}
(out/'comparison.json').write_text(json.dumps(result,indent=2)+'\n')
print('Weather visual comparison PASS: actual 1024x600 captures, reference hash and specified flat-rule anchors; comparison artifacts written.')
