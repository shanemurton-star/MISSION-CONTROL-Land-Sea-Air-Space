"""Vectorize isolated approved illustrations, never the dashboard/text.
Pure Pillow/NumPy boundary tracing; source-resolution paths, flat shared slate.
"""
from pathlib import Path
import hashlib,json,math
import numpy as np
from PIL import Image
root=Path(__file__).resolve().parents[2];out=root/'main/assets/rf-editorial';out.mkdir(parents=True,exist_ok=True)
ref=Path('/Users/smurton/.codex/generated_images/01a06455-724b-72d2-912a-2b5cfead8dfe/exec-ff442dbd-6080-4031-a7f2-d4b08f3b6efa.png')
a=np.array(Image.open(ref).convert('RGB'));sx,sy=1024/a.shape[1],600/a.shape[0]
regions={'solar':(30,110,100,179),'bands':(282,116,345,174),'parks':(528,113,620,177),'logbook':(778,116,851,172),'reach':(30,335,105,405),'spotting':(283,335,348,405),'contact':(528,337,590,402),'aprs':(783,337,846,404),'bell':(919,11,943,40)}
def simplify(p,eps=.45):
 if len(p)<3:return p
 x,y=p[0];dx,dy=p[-1][0]-x,p[-1][1]-y;n=math.hypot(dx,dy)
 ds=[abs(dy*(u-x)-dx*(v-y))/n if n else math.hypot(u-x,v-y) for u,v in p]
 k=max(range(len(p)),key=lambda k:ds[k])
 if ds[k]<=eps:return [p[0],p[-1]]
 return simplify(p[:k+1],eps)[:-1]+simplify(p[k:],eps)
manifest=[]
for name,(x1,y1,x2,y2) in regions.items():
 X,Y=int(x1/sx),int(y1/sy);crop=a[Y:math.ceil(y2/sy),X:math.ceil(x2/sx)];mask=crop.min(2)>90
 yy,xx=np.where(mask);lx,ly,rx,by=int(xx.min()),int(yy.min()),int(xx.max()),int(yy.max());mask=mask[ly:by+1,lx:rx+1];X+=lx;Y+=ly
 edges={};h,w=mask.shape
 def add(start,end,d):edges.setdefault(start,[]).append((end,d))
 for y,x in zip(*np.where(mask)):
  x,y=int(x),int(y)
  if y==0 or not mask[y-1,x]:add((x,y),(x+1,y),0)
  if x==w-1 or not mask[y,x+1]:add((x+1,y),(x+1,y+1),1)
  if y==h-1 or not mask[y+1,x]:add((x+1,y+1),(x,y+1),2)
  if x==0 or not mask[y,x-1]:add((x,y+1),(x,y),3)
 paths=[]
 while edges:
  start=next(iter(edges));pos=start;previous=0;points=[pos]
  while True:
   choices=edges[pos];idx=min(range(len(choices)),key=lambda k:{1:0,0:1,3:2,2:3}[(choices[k][1]-previous)%4])
   end,d=choices.pop(idx)
   if not choices:del edges[pos]
   pos=end;previous=d;points.append(pos)
   if pos==start:break
  if len(points)>4:paths.append(simplify(points))
 nx,ny=math.floor(X*sx),math.floor(Y*sy);nw=math.ceil((X+w)*sx)-nx;nh=math.ceil((Y+h)*sy)-ny
 # Cloud shares the weather condition-family's fixed 202x162 canvas.

 path=' '.join('M'+' L'.join(f'{(X+x)*sx-nx:.3f},{(Y+y)*sy-ny:.3f}' for x,y in pts)+' Z' for pts in paths)
 svg=f'<svg xmlns="http://www.w3.org/2000/svg" width="{2*nw}" height="{2*nh}" viewBox="0 0 {nw} {nh}"><path fill="#A4B8C4" fill-rule="evenodd" d="{path}"/></svg>'
 if name=='spotting':svg='<svg xmlns="http://www.w3.org/2000/svg" width="122" height="124" viewBox="0 0 61 62"><g fill="none" stroke="#A4B8C4" stroke-width="2.7" stroke-linecap="round"><circle cx="30.5" cy="31" r="22"/><circle cx="30.5" cy="31" r="8.5"/><path d="M30.5 1.5V20 M30.5 42V60.5 M1.5 31H19 M42 31H59.5"/></g><circle cx="30.5" cy="31" r="3" fill="#A4B8C4"/></svg>' # Clean concentric paths replace raster-edge artifacts.
 (out/(name+'.svg')).write_text(svg+'\n');manifest.append({'name':name,'x':nx,'y':ny,'w':nw,'h':nh,'contours':len(paths),'source':'Approved illustration silhouette, vector traced; no text or screen raster','reference_sha256':hashlib.sha256(ref.read_bytes()).hexdigest()})
(out/'traced-geometry.json').write_text(json.dumps(manifest,indent=2)+'\n');print([(m['name'],m['x'],m['y'],m['w'],m['h']) for m in manifest])
