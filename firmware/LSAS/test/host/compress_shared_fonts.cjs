/* Losslessly compress the existing 4-bpp shared font glyphs with lv_font_conv's
 * LVGL RLE codec. Glyph advances, offsets, coverage and alpha levels are intact. */
const fs=require('fs'),path=require('path');
const root=path.resolve(__dirname,'../..');
let compress;
try{compress=require(path.join(root,'build/weather-locked-dark/font-tools/node_modules/lv_font_conv/lib/font/compress'));}
catch{compress=require('lv_font_conv/lib/font/compress');}
const file=process.argv[2];if(!file)throw Error('Usage: node compress_shared_fonts.cjs FONT.c');
let source=fs.readFileSync(file,'utf8'),oldBytes=0,newBytes=0;
const names=[...source.matchAll(/static const uint8_t (\w+)_bits\[\]/g)].map(m=>m[1]);
for(const name of names){
 const bitmapRx=new RegExp('static const uint8_t '+name+'_bits\\[\\] = \\{([\\s\\S]*?)\\};');
 const descRx=new RegExp('static const lv_font_fmt_txt_glyph_dsc_t '+name+'_glyphs\\[\\] = \\{([\\s\\S]*?)\\};');
 const raw=Buffer.from(source.match(bitmapRx)[1].match(/\d+/g).map(Number));let payload=[];
 const descriptors=source.match(descRx)[1].replace(/\{\.bitmap_index=(\d+),\.adv_w=(\d+),\.box_w=(\d+),\.box_h=(\d+),\.ofs_x=(-?\d+),\.ofs_y=(-?\d+)\}/g,(all,start,advance,w,h)=>{
   const count=Number(w)*Number(h),offset=payload.length,pixels=[];
   for(let i=0;i<count;i++){const b=raw[Number(start)+(i>>1)];pixels.push(i%2?b&15:b>>4);}
   const bytes=[];let acc=0,bits=0;
   compress({writeBits(value,n){for(let j=n-1;j>=0;j--){acc=(acc<<1)|((value>>j)&1);if(++bits===8){bytes.push(acc);acc=bits=0;}}}},pixels,{bpp:4,no_prefilter:true});
   if(bits)bytes.push(acc<<(8-bits));
   payload.push(...bytes);
   return all.replace('.bitmap_index='+start,'.bitmap_index='+offset);
 });
 if(payload.length>=raw.length)throw Error('Compression not beneficial: '+name);
 oldBytes+=raw.length;newBytes+=payload.length;
 const rows=[];for(let i=0;i<payload.length;i+=24)rows.push(payload.slice(i,i+24).join(','));
 source=source.replace(bitmapRx,'static const uint8_t '+name+'_bits[] = { '+rows.join(',\n')+' };');
 source=source.replace(descRx,'static const lv_font_fmt_txt_glyph_dsc_t '+name+'_glyphs[] = { '+descriptors+' };');
 const dscRx=new RegExp('(static const lv_font_fmt_txt_dsc_t '+name+'_dsc = \\{[^\\n]*?\\.bpp=4)(\\};)');
 if(!dscRx.test(source))throw Error('Missing descriptor '+name);
 source=source.replace(dscRx,'$1,.bitmap_format=2$2');
}
fs.writeFileSync(file,source);
console.log('Lossless 4bpp shared fonts: '+oldBytes+' -> '+newBytes+' bitmap bytes ('+(oldBytes-newBytes)+' saved).');
