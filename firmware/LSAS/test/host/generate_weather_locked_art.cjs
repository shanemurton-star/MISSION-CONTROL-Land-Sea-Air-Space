/* Original scoped SVG geometry traced to the approved Weather silhouette.
 * Offline source -> 2x PNG assets. No mockup pixels or runtime rasterizer. */
const fs=require('fs'),path=require('path'),crypto=require('crypto');
const sharp=require(process.env.MC_SHARP_MODULE||'/Users/smurton/.cache/codex-runtimes/codex-primary-runtime/dependencies/node/node_modules/sharp');
const root=path.resolve(__dirname,'../..'),out=path.join(root,'main/assets/weather-locked');fs.mkdirSync(out,{recursive:true});
const slate='#A4B8C4',warm='#D9B578',green='#74C3AE',white='#EDF1F0';
const cloud=`<path fill="${slate}" d="M50 121C22 121 0 101 0 75C0 49 21 36 44 39C50 16 69 0 103 0C132 0 150 23 151 46C178 42 200 60 200 84C200 105 184 121 161 121Z"/>`;
const drops=[44,95,146].map(x=>`<path fill="${slate}" d="M${x} 158c-12 0-14-9-7-18l14-17-1 23c0 8-2 12-6 12Z"/>`).join('');
const sun=`<circle cx="100" cy="70" r="45" fill="${warm}"/>`+Array.from({length:8},(_,i)=>{let a=i*Math.PI/4;return `<path d="M${100+58*Math.cos(a)} ${70+58*Math.sin(a)}L${100+72*Math.cos(a)} ${70+72*Math.sin(a)}"/>`;}).join('');
const stroke=(body,color=slate,width=5)=>`<g fill="none" stroke="${color}" stroke-width="${width}" stroke-linecap="round" stroke-linejoin="round">${body}</g>`;
const specs=[
 ['cloud',200,160,cloud],['rain_forecast',65,60,`<g transform="scale(.325)">${cloud}</g>`+[14,31,48].map(x=>`<path fill="${slate}" d="M${x} 57c-6 0-7-4-4-8l8-9-1 11c0 4-1 6-3 6Z"/>`).join('')],['rain',200,160,cloud+drops],['sun',200,160,stroke(sun,warm,6)],
 ['partly',200,160,stroke('<g transform="translate(-29 -19) scale(.86)">'+sun+'</g>',warm,6)+`<g transform="translate(18 44) scale(.9)">${cloud}</g>`],
 ['snow',200,160,cloud+stroke([45,100,155].map(x=>`<path d="M${x-8} 144h16m-8-8v16m-6-14 12 12m-12 0 12-12"/>`).join(''),slate,3)],
 ['storm',200,160,cloud+`<path fill="${warm}" d="M96 113h25l-17 24h17l-40 24 10-25H78Z"/>`],
 ['fog',200,160,cloud+stroke('<path d="M19 133h159M7 147h160M40 158h134"/>',slate,4)],
 ['clear_night',200,160,`<path fill="${warm}" d="M118 14C65 21 44 81 81 117c22 22 61 23 86-4-50 9-83-44-49-99Z"/>`],
 ['partly_night',200,160,`<path fill="${warm}" d="M96 4C53 10 36 58 66 87c18 18 49 19 69-3C95 91 68 49 96 4Z"/><g transform="translate(18 44) scale(.9)">${cloud}</g>`],
 ['unreported',200,160,stroke('<path d="M72 80h56"/>',slate,4)],
 ['unknown',200,160,stroke('<path d="M83 57a21 21 0 1 1 28 19c-11 5-13 9-13 20"/><path d="M98 115v1"/>',slate,6)],
 ['wind',100,80,stroke('<path d="M12 31h67c23 0 22-30 4-30-10 0-14 7-14 13M1 52h73c23 0 23 25 5 25H38M24 64h45"/>',slate,7)],
 ['humidity',56,72,stroke('<path d="M28 3C22 15 5 30 5 45C5 76 51 76 51 45C51 30 34 15 28 3Z"/>',slate,5)],
 ['leaf',100,100,stroke('<path d="M3 83C-2 34 30 11 94 7C92 73 63 88 29 78M1 97C14 65 35 49 59 39"/>',green,5)],
 ['sunrise',64,52,stroke('<path d="M17 39a15 15 0 0 1 30 0M3 46h58M32 0v8M9 11l6 6M1 29l8 2M55 11l-6 6M63 29l-8 2"/>',warm,4)],
 ['moon',42,48,stroke('<path d="M25 2C-4 6-3 39 20 44C29 46 37 41 40 34C16 39 9 17 25 2Z"/>',warm,3.3)],
 ['bell',64,80,stroke('<path d="M4 63h56c-10-11-12-17-12-32C48 7 16 7 16 31C16 46 14 53 4 63ZM25 71q7 8 14 0"/><path d="M32 7v1"/>',green,5)],
 ['menu',32,28,stroke('<path d="M3 4h26M3 14h26M3 24h26"/>',white,3.7)],
 ['wifi',44,34,stroke('<path d="M3 10Q22-5 41 10M10 19q12-10 24 0M17 27q5-4 10 0"/>',white,4)+`<circle cx="22" cy="32" r="2.6" fill="${white}"/>`]
];
(async()=>{let c='#include "weather_locked_art.h"\n',meta=[];
 for(const [name,w,h,body] of specs){let svg=`<svg xmlns="http://www.w3.org/2000/svg" width="${w*2}" height="${h*2}" viewBox="0 0 ${w} ${h}">${body}</svg>`;fs.writeFileSync(path.join(out,name+'.svg'),svg);let nativeWidth=({wind:56,humidity:34,leaf:53,sunrise:37,moon:27,bell:25,menu:26,wifi:29})[name]||w;let nativeHeight=Math.round(h*nativeWidth/w);let png=await sharp(Buffer.from(svg)).resize(nativeWidth,nativeHeight).png().toBuffer();fs.writeFileSync(path.join(out,name+'.png'),png);let sym='wx_art_'+name;c+=`static const uint8_t ${sym}_data[]={${[...png].join(',')}};\nconst lv_image_dsc_t ${sym}={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=${nativeWidth},.h=${nativeHeight}},.data_size=${png.length},.data=${sym}_data};\n`;meta.push({name,width:nativeWidth,height:nativeHeight,bytes:png.length,sha256:crypto.createHash('sha256').update(png).digest('hex')});}
 fs.writeFileSync(path.join(root,'main/weather_locked_art.c'),c);fs.writeFileSync(path.join(root,'main/weather_locked_art.h'),'#pragma once\n#include "lvgl.h"\n'+specs.map(([n])=>`extern const lv_image_dsc_t wx_art_${n};`).join('\n')+'\n');fs.writeFileSync(path.join(out,'manifest.json'),JSON.stringify(meta,null,2)+'\n');console.log('Generated',meta.length,'native artwork assets from 2x SVG masters,',meta.reduce((n,m)=>n+m.bytes,0),'compressed bytes');
})().catch(e=>{console.error(e);process.exit(1)});
