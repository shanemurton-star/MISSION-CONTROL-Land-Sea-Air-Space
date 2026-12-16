"""Extract only approved decorative illustrations, never text, maps or data.
Pack bounded BGRA pixels for worker-owned loading. Existing family assets remain
semantically classified; the provided reference supplies the HD airliner and ISS.
"""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFilter
import json,struct,zlib,hashlib,subprocess
subprocess.run(['node','-e',"require('/Users/smurton/.cache/codex-runtimes/codex-primary-runtime/dependencies/node/node_modules/sharp')('main/assets/recovery/satellite_generic.svg').png().toFile('build/editorial-recovery/satellite-generic.png')"],check=True)
r=Path(__file__).resolve().parents[2];refs=Path('/Users/smurton/Documents/Codex/2026-11-06/referenced-chatgpt-conversation-this-is-an/outputs/editorial-recovery-2026-12-07');out=r/'build/editorial-recovery/sd/missioncontrol/art/editorial-v2';out.mkdir(parents=True,exist_ok=True);records=[]
def save(key,im,box,source):
 im=im.convert('RGBA');a=im.getchannel('A').point(lambda a: 255 if a>8 else 0).getbbox();assert a;im=im.crop(a);im.thumbnail(box,Image.Resampling.LANCZOS)
 # No page-sized image, text or geographic content is stored in this pack.
 data=im.tobytes('raw','BGRA');blob=b'MCART02\0'+struct.pack('<IIII',im.width,im.height,len(data),zlib.crc32(data))+data;p=out/(key+'.mca');p.write_bytes(blob);im.save(out/(key+'.png'))
 records.append({'key':key,'source':source,'width':im.width,'height':im.height,'bytes':len(blob),'sha256':hashlib.sha256(blob).hexdigest(),'semantics':('Existing real geographic reference; no illustrative QSO markers' if key=='world_overview' else 'Decorative amateur-radio illustration; not an operator photograph' if key.startswith('pota_') else 'Generic family illustration; not identification photograph')})
def isolated(file,box,polygon=None):
 im=Image.open(refs/file).convert('RGBA').crop(box);pixels=im.load();mask=Image.new('L',im.size,255)
 if polygon:mask=Image.new('L',im.size);ImageDraw.Draw(mask).polygon([(x-box[0],y-box[1]) for x,y in polygon],fill=255)
 for y in range(im.height):
  for x in range(im.width):
   R,G,B,_=pixels[x,y];lum=max(R,G,B);alpha=round(max(0,min(1,(lum-49)/22))*255)
   if file=='aircraft-dossier.png' and G-R>18:alpha=0
   pixels[x,y]=(R,G,B,alpha if mask.getpixel((x,y)) else 0)
 return im
plane=isolated('aircraft-dossier.png',(100,225,960,470),[(110,410),(130,386),(220,367),(590,350),(720,244),(750,232),(923,231),(900,323),(950,352),(948,366),(864,410),(760,427),(620,440),(500,447),(470,466),(380,467),(367,448),(225,442),(110,424)])
save('aircraft_0',plane,(580,190),'Approved aircraft illustration only')
# Preserve every existing classified family rather than showing one universal jet.
files=['narrowbody','long_narrowbody','widebody','regional_jet','business_jet','turboprop','light_aircraft','helicopter','high_performance','boeing_747','airbus_a380','boeing_777','boeing_787','airbus_a350','crj','embraer_ejet','atr','dash8','gulfstream','citation','cessna','piper_super_cub','piper_cherokee','piper_seneca','piper_mclass','dhc2_beaver','dhc6_twin_otter','beech_bonanza','beech_vtail_bonanza','beech_baron','beech_king_air']
for i,f in enumerate(files[1:],1):
 master=r/'main/assets/recovery/aircraft-hd'/(f+'.png')
 assert master.is_file(), 'Missing high-resolution family master: '+f
 save('aircraft_'+str(i),Image.open(master),(580,190),'High-resolution generic '+f+' family illustration')
save('vessel_0',Image.open(r/'main/assets/source/maritime-laker-profile-art.png'),(640,190),'User-provided generic bulk cargo master')
for i,file in enumerate(['cargo_profile_generic','profile_tanker_generic','profile_tug_generic','profile_passenger_generic','profile_sail_generic','profile_unspecified_generic'],1):
 if i==1:save('vessel_1',isolated('vessel-dossier.png',(40,280,1015,500)),(640,190),'Approved generic cargo-family illustration only')
 else:
  family=['tanker','tug','passenger','sail','unspecified'][i-2]
  save('vessel_'+str(i),Image.open(r/'main/assets/recovery/vessels-hd'/(family+'.png')),(640,190),'High-resolution generic '+family+' family illustration')
sat=isolated('satellite-dossier.png',(40,264,980,690),[(44,330),(268,314),(305,420),(620,388),(660,274),(804,264),(934,580),(978,581),(975,615),(758,660),(714,573),(470,596),(309,540),(351,650),(127,688)])
save('satellite_iss',sat,(595,255),'Approved generic ISS-family decorative illustration only')
# Small original vector satellite family silhouette is NOT used as an ISS image.
for key,box in [('pota_operator',(26,328,384,575)),('pota_hunter',(740,214,963,375)),('pota_activator',(1348,205,1557,374))]:save(key,isolated('my-pota.png',box),(225,170) if 'operator' in key else (145,115),'Approved POTA decorative illustration only')
save('satellite_generic',Image.open(r/'build/editorial-recovery/satellite-generic.png'),(595,255),'Original generic spacecraft silhouette')
save('world_overview',Image.open(r/'main/assets/world_map_editorial.png'),(640,320),'Existing geographic world map; no illustrative markers')
(out/'manifest.json').write_text(json.dumps({'version':2,'pixel_format':'BGRA8888','largest_decode_bound':640*320*4,'assets':records},indent=2)+'\n');print(len(records),'assets,',sum(x['bytes'] for x in records),'stored bytes')
