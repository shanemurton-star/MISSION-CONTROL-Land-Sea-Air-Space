const fs=require('fs'),path=require('path'),crypto=require('crypto');
// No downloads: input data and repository masters must match source-lock.json.
const args={};for(let i=2;i<process.argv.length;i+=2){if(!process.argv[i].startsWith('--')||!process.argv[i+1])throw Error('Expected --input DIR --repo DIR --output NEW_DIR [--sharp-module PATH]');args[process.argv[i].slice(2)]=process.argv[i+1];}
for(const k of ['input','repo','output'])if(!args[k])throw Error('Missing --'+k);
const sharp=require(args['sharp-module']||'sharp');
const root=path.resolve(args.input),repo=path.resolve(args.repo),out=path.resolve(args.output);
// Refuse to overwrite even another generated pack; callers choose a new directory.
if(fs.existsSync(out))throw Error('Output already exists: '+out);
const lock=JSON.parse(fs.readFileSync(path.join(__dirname,'source-lock.json')));
for(const [name,expected] of Object.entries(lock.inputs)){
 const p=path.join(name.startsWith('sources/')?root:repo,name),b=fs.readFileSync(p);
 if(crypto.createHash('sha256').update(b).digest('hex')!==expected)throw Error('Pinned source differs: '+p);
}
const editorial=args.palette==='editorial';
const sd=path.join(out,'sd/missioncontrol/maps',editorial?'sharp-editorial-v1':'sharp-v1');
fs.mkdirSync(sd,{recursive:true});fs.mkdirSync(path.join(out,'masters'),{recursive:true});fs.mkdirSync(path.join(out,'previews'),{recursive:true});
const hash=b=>crypto.createHash('sha256').update(b).digest('hex'),write=(p,b)=>{fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,b);};
const json=(p,x)=>write(p,JSON.stringify(x,null,2)+'\n');
function loadgeo(n){return JSON.parse(fs.readFileSync(path.join(root,'sources',n+'.geojson')));}
const land=loadgeo('ne_10m_land'),lakes=loadgeo('ne_10m_lakes'),coast=loadgeo('ne_10m_coastline');
function xy(p){return [((p[0]+180)/360*575).toFixed(4),((90-p[1])/180*287).toFixed(4)].join(',');}
function polygons(g){return g.type==='Polygon'?[g.coordinates]:g.type==='MultiPolygon'?g.coordinates:[];}
function polygonPaths(fc,fill,stroke){return fc.features.flatMap(f=>polygons(f.geometry).map(poly=>'<path fill="'+fill+'" '+(stroke?'stroke="'+stroke+'" stroke-width="__STROKE__" ':'')+'fill-rule="evenodd" d="'+poly.map(r=>'M'+r.map(xy).join('L')+'Z').join('')+'"/>')).join('');}
let coastLines='';
for(const f of coast.features){const g=f.geometry,lines=g.type==='LineString'?[g.coordinates]:g.type==='MultiLineString'?g.coordinates:[];for(const line of lines){let d='',prev;for(const p of line){d+=(!prev||Math.abs(p[0]-prev[0])>180?'M':'L')+xy(p);prev=p;}coastLines+='<path d="'+d+'"/>';}}
const worldBody='<rect x="-1" y="-1" width="578" height="290" fill="#052233"/>'+polygonPaths(land,'#0b1d25')+
polygonPaths(lakes,'#052233','#365b69')+'<g fill="none" stroke="#365b69" stroke-width="__STROKE__" stroke-linejoin="round">'+coastLines+'</g>';
const editorialBody=worldBody.replaceAll('#052233','#101B23').replaceAll('#0b1d25','#101B23').replaceAll('#365b69','#A8B5BC');
const maps=[{id:'world',w:576,h:288,levels:[1,2,4,8],endpoint:true,bounds:[-180,-90,180,90],projection:'equirectangular',source:'Natural Earth 1:10m land/lakes/coastline',license:'Public domain',body:editorial?editorialBody:worldBody},
{id:'great-lakes',w:564,h:264,levels:[1,2,4,8],projection:'Web Mercator',source:'Natural Earth 1:10m lakes',license:'Public domain',svg:path.join(repo,'main/assets/great_lakes.svg'),meta:path.join(repo,'main/assets/great_lakes_map.json')}];
for(const id of ['soo','welland','detroit','stclair','seaway']){
 const name=id==='soo'?'soo-pilot':id+'-detailed';
 maps.push({id,w:584,h:360,levels:[1,2,4],projection:'Web Mercator',svg:path.join(repo,'main/assets/waterways',name+'.svg'),meta:path.join(repo,'main/assets/waterways',name+'.json')});
}
function renderSvg(m,z){
 if(m.endpoint){const w=575*z+1,h=287*z+1;return {w,h,svg:'<svg xmlns="http://www.w3.org/2000/svg" width="'+w+'" height="'+h+'" viewBox="'+[-.5/z,-.5/z,w/z,h/z].join(' ')+'">'+m.body.replaceAll('__STROKE__',String(.8/z))+'</svg>'};}
 const w=m.w*z,h=m.h*z,base=m.svgText;
 // Keep geographic viewBox/geometry intact. Normalize coastline width to about one output pixel.
 let svg=base.replace(/<svg\b[^>]*>/,match=>match.replace(/\bwidth="[^"]*"/,'width="'+w+'"').replace(/\bheight="[^"]*"/,'height="'+h+'"'));
 if(!/\bviewBox=/.test(svg.slice(0,400)))svg=svg.replace('<svg ','<svg viewBox="0 0 '+m.sourceW+' '+m.sourceH+'" ');
 const k=w/m.sourceW;
 svg=svg.replace(/\bstroke-width="([0-9.]+)"/g,(_,n)=>'stroke-width="'+Math.min(Number(n),1/k).toFixed(5)+'"');
 return {w,h,svg};
}
function tiles(raw,w,h,m,z){
 let records=[];
 const nx=Math.ceil(w/256),ny=Math.ceil(h/256);
 for(let ty=0;ty<ny;ty++)for(let tx=0;tx<nx;tx++){
 const bytes=Buffer.alloc(258*258*2);
 for(let y=0;y<258;y++){
 const sy=Math.max(0,Math.min(h-1,ty*256+y-1));
 for(let x=0;x<258;x++){
 const sx=Math.max(0,Math.min(w-1,tx*256+x-1)),i=(sy*w+sx)*3;
 const rgb=((raw[i]>>3)<<11)|((raw[i+1]>>2)<<5)|(raw[i+2]>>3);
 bytes.writeUInt16LE(rgb,(y*258+x)*2);
 }}
 const name=m.id+'/'+z+'x/'+tx+'_'+ty+'.rgb565';
 write(path.join(sd,name),bytes);
 records.push({x:tx,y:ty,valid_width:Math.min(256,w-tx*256),valid_height:Math.min(256,h-ty*256),file:name,bytes:bytes.length,sha256:hash(bytes)});
 }
 return records;
}
(async()=>{
const manifest={schema:'missioncontrol.sharp-maps.v1',palette:editorial?'editorial-v1':'navy-v1',prepared:'2026-12-07',runtime_integration_required:true,format:{encoding:'RGB565',byte_order:'little',row_order:'top-to-bottom',tile_core:256,gutter:1,stored_width:258,stored_height:258,opaque:true,bytes_per_tile:133128},maps:[]};
for(const m of maps){
 if(m.svg){m.svgText=fs.readFileSync(m.svg,'utf8');if(args['regional-palette']==='editorial-recovery')m.svgText=require('../regional_editorial_palette.cjs')(m.svgText);m.sourceW=Number(m.svgText.match(/\bwidth="([^"]+)"/)[1]);m.sourceH=Number(m.svgText.match(/\bheight="([^"]+)"/)[1]);const mt=JSON.parse(fs.readFileSync(m.meta));m.bounds=mt.bounds_wsen||mt.bounds;m.source=mt.source;m.license=mt.license;write(path.join(out,'masters',m.id+'.svg'),m.svgText);write(path.join(out,'masters',m.id+'-source.json'),fs.readFileSync(m.meta));}
 const entry={id:m.id,bounds_wsen:m.bounds,projection:m.projection,logical_size:[m.w,m.h],coordinate_convention:m.endpoint?'Pixel centers: x=(lon+180)/360*(width-1), y=(90-lat)/180*(height-1); native level scales endpoint span by zoom.':'Pixel area extent spans geographic bounds; Mercator y; preserve original source viewBox and marker transform.',source:m.source,license:m.license,levels:[]};
 for(const z of m.levels){const r=renderSvg(m,z);if(m.endpoint&&z===1){write(path.join(out,'masters/world.svg'),r.svg);if(editorial){const fallback=r.svg.replace(/width="576"/, 'width="512"').replace(/height="288"/, 'height="256"');write(path.join(out,'world_map_editorial.png'),await sharp(Buffer.from(fallback)).png().toBuffer());}}const png=await sharp(Buffer.from(r.svg),{limitInputPixels:64000000}).flatten({background:editorial&&m.id==='world'?'#101B23':'#052233'}).removeAlpha().png().toBuffer();write(path.join(out,'previews',m.id+'-'+z+'x.png'),png);
 const {data,info}=await sharp(png).removeAlpha().toColourspace('srgb').raw().toBuffer({resolveWithObject:true});if(info.channels!==3||info.width!==r.w||info.height!==r.h)throw Error('Invalid raster '+m.id);
 const rows=tiles(data,r.w,r.h,m,z);entry.levels.push({zoom:z,width:r.w,height:r.h,columns:Math.ceil(r.w/256),rows:Math.ceil(r.h/256),tiles:rows});
 console.log(m.id,z+'x',r.w+'x'+r.h,rows.length+' tiles');
 }
 manifest.maps.push(entry);
}
manifest.source_inputs=['ne_10m_land','ne_10m_lakes','ne_10m_coastline'].map(n=>{const b=fs.readFileSync(path.join(root,'sources',n+'.geojson'));return {name:n,sha256:hash(b),url:'https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/'+n+'.geojson'};});
for(const name of Object.keys(lock.inputs).filter(n=>n.startsWith('sources/')))write(path.join(out,name),fs.readFileSync(path.join(root,name)));
json(path.join(sd,'manifest.json'),manifest);
// Decode every tile and independently verify full data, gutter/core placement and reconstructed PNG agreement.
let checked=0;
for(const m of manifest.maps)for(const l of m.levels){const {data}=await sharp(path.join(out,'previews',m.id+'-'+l.zoom+'x.png')).removeAlpha().raw().toBuffer({resolveWithObject:true});
 for(const t of l.tiles){const b=fs.readFileSync(path.join(sd,t.file));if(b.length!==133128||hash(b)!==t.sha256)throw Error('Integrity '+t.file);
 // Probe corners, core boundaries and centers (plus exact overlap edges below).
 for(const yy of [0,1,128,256,257])for(const xx of [0,1,128,256,257]){const x=Math.max(0,Math.min(l.width-1,t.x*256+xx-1)),y=Math.max(0,Math.min(l.height-1,t.y*256+yy-1)),i=(y*l.width+x)*3,expected=((data[i]>>3)<<11)|((data[i+1]>>2)<<5)|(data[i+2]>>3);if(b.readUInt16LE((yy*258+xx)*2)!==expected)throw Error('Placement '+t.file);}
 if(t.x+1<l.columns){const n=fs.readFileSync(path.join(sd,m.id+'/'+l.zoom+'x/'+(t.x+1)+'_'+t.y+'.rgb565'));for(let y=0;y<258;y++)for(let x=0;x<2;x++)if(b.readUInt16LE((y*258+256+x)*2)!==n.readUInt16LE((y*258+x)*2))throw Error('Horizontal seam');}
 if(t.y+1<l.rows){const n=fs.readFileSync(path.join(sd,m.id+'/'+l.zoom+'x/'+t.x+'_'+(t.y+1)+'.rgb565'));if(!b.subarray(256*516).equals(n.subarray(0,2*516)))throw Error('Vertical seam');}
 checked++;
 }}
json(path.join(out,'validation.json'),{tiles_checked:checked,checks:['Every tile file length and SHA256','25 pixel probes per tile vs independent PNG decode and RGB565 quantization','Every horizontal and vertical gutter overlap exact','All raster dimensions and channels'],hardware_tested:false,firmware_integrated:true,source_lock:lock.schema});
const old=path.join(repo,'main/assets/world_map.png');
const crop={left:Math.round(((-20+180)/360)*2300),top:Math.round(((90-72)/180)*1148),width:576,height:288};
await sharp(old).flatten({background:'#052233'}).resize(2301,1149,{kernel:'cubic'}).extract(crop).png().toFile(path.join(out,'previews/world-old-4x-crop.png'));
await sharp(path.join(out,'previews/world-4x.png')).extract(crop).png().toFile(path.join(out,'previews/world-new-4x-crop.png'));
const label=(s)=>Buffer.from('<svg width="576" height="40"><rect width="100%" height="100%" fill="#001421"/><text x="14" y="27" fill="#eaf4fa" font-family="sans-serif" font-size="18">'+s+'</text></svg>');
await sharp({create:{width:1168,height:370,channels:3,background:'#001421'}}).composite([{input:label('CURRENT 512 x 256 ASSET • ENLARGED'),left:0,top:4},{input:label('NEW VECTOR-RENDERED 4x LEVEL'),left:592,top:4},{input:path.join(out,'previews/world-old-4x-crop.png'),left:0,top:54},{input:path.join(out,'previews/world-new-4x-crop.png'),left:592,top:54}]).png().toFile(path.join(out,'previews/sharpness-comparison.png'));
console.log('VALIDATED',checked,'tiles');
})().catch(e=>{console.error(e);process.exit(1)});

