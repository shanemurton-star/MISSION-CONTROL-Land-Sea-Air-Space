/* Original editable dashboard SVGs. Offline conversion only; all assets are
 * embedded and bounded. Navigation icons remain lightweight native strokes. */
const fs=require('fs'),path=require('path');
const sharp=require('/Users/smurton/.cache/codex-runtimes/codex-primary-runtime/dependencies/node/node_modules/sharp');
const root=path.resolve(__dirname,'../..'),dir=path.join(root,'main/assets');
const cyan='#a4edf6',blue='#3caac5',dark='#143d52',mint='#76e2b1',amber='#edbd67';
const shapes={
 spotting:`<circle cx="45" cy="34" r="26" fill="${dark}"/><circle cx="45" cy="34" r="17" stroke="${blue}"/><path d="M45 6v56M17 34h56m-28 0 18-17"/><path d="M45 34 63 17a25 25 0 0 1 7 24Z" fill="${blue}" opacity=".5"/><circle cx="35" cy="22" r="3" fill="${mint}"/><circle cx="57" cy="44" r="3" fill="${amber}"/><path d="m65 55 12 12" stroke-width="5"/>`,
 weather:`<circle cx="34" cy="27" r="13" fill="${amber}" stroke="${amber}"/><path d="M34 5v-3m0 50v-4M12 27H7m54 0h-5M18 11l-4-4m40 40-4-4M18 43l-4 4m40-40-4 4" stroke="${amber}"/><path d="M28 59h43c20 0 20-26 3-28-8-21-37-15-39 3-18-4-24 21-7 25Z" fill="${dark}"/><path d="M32 57h35" stroke="${blue}"/>`,
 ship:`<path d="M33 29V15h34v14M43 15V7h14v8" fill="${dark}"/><path d="M44 22h12"/><path d="M50 25 81 38 72 58 50 66 28 58 19 38Z" fill="${dark}"/><path d="M50 31v29M28 42l11 5m33-5-11 5" stroke="${blue}"/><path d="M10 65q10 8 20 0 10-8 20 0 10 8 20 0 10-8 20 0"/>`,
 aircraft:`<g transform="rotate(32 50 36)"><path d="M50 4c-4 0-6 8-6 17v8L16 43v7l28-7v14l-10 7v4l16-4 16 4v-4l-10-7V43l28 7v-7L56 29v-8c0-9-2-17-6-17Z" fill="${dark}"/><path d="M50 13v43M28 44l15-6m29 6-15-6" stroke="${blue}"/></g>`,
 satellite:`<g transform="rotate(-27 50 36)"><path d="M41 23h18v27H41Z" fill="${dark}"/><path d="M7 24h27v24H7Zm59 0h27v24H66Z" fill="#15546b"/><path d="M16 24v24m9-24v24m50-24v24m9-24v24M7 36h27m32 0h27M34 36h7m18 0h7" stroke="${blue}"/><path d="M44 53q6 9 12 0m-16 7q10 11 20 0M50 23v-8"/></g>`,
 radio:`<circle cx="50" cy="21" r="5" fill="${cyan}"/><path d="m50 28-16 38h32Zm-9 18 19 12m-23 0 19-12M27 9q-13 14 0 28m-8-34q-20 20 0 40M73 9q13 14 0 28m8-34q20 20 0 40"/>`,
 sun:`<circle cx="50" cy="36" r="17" fill="${amber}" stroke="${amber}"/><path d="M50 7v-5m0 68v-5M21 36h-5m68 0h-5M29 15l-4-4m50 50-4-4M29 57l-4 4m50-50-4 4" stroke="${amber}"/><path d="M44 26q-9 5-8 14" stroke="#fff0b8"/>`,
 bands:`<path d="M15 62h70"/><rect x="20" y="43" width="9" height="15" rx="2" fill="${blue}"/><rect x="37" y="33" width="9" height="25" rx="2" fill="${blue}"/><rect x="54" y="22" width="9" height="36" rx="2" fill="${cyan}"/><rect x="71" y="9" width="9" height="49" rx="2" fill="${cyan}"/>`,
 park:`<path d="m28 7-16 25h9L9 49h15v14h8V49h15L35 32h9Z" fill="#28725e" stroke="${mint}"/><path d="m63 19-13 22h8l-12 18h34L68 41h8Z" fill="#205d50" stroke="${mint}"/><path d="M16 66h69" stroke="${mint}"/>`,
 book:`<path d="M50 18Q32 8 12 16v43q19-6 38 4 19-10 38-4V16q-20-8-38 2Z" fill="${dark}"/><path d="M50 18v45M21 25q11-3 20 1m-20 9q11-3 20 1m18-10q9-4 20-1m-20 11q9-4 20-1" stroke="${blue}"/>`,
 reach:`<circle cx="50" cy="36" r="27" fill="${dark}"/><ellipse cx="50" cy="36" rx="13" ry="27" stroke="${blue}"/><path d="M24 36h52M29 21q21 12 42 0M29 51q21-12 42 0" stroke="${blue}"/><path d="M18 58Q39 0 79 23M23 56Q59 20 79 23"/><circle cx="23" cy="56" r="4" fill="${mint}" stroke="${mint}"/><circle cx="79" cy="23" r="4" fill="${cyan}"/>`,
 mountain:`<path d="m9 61 24-35 13 18 17-29 29 46Z" fill="#205d50" stroke="${mint}"/><path d="m25 38 8 5 5-7m17-7 8 8 7-10" stroke="${mint}"/><path d="M40 65q15-9 10-18" stroke="${cyan}"/>`,
 search:`<rect x="38" y="17" width="45" height="36" rx="5" fill="${dark}" stroke="${blue}"/><path d="M60 27h15m-15 8h10" stroke="${blue}"/><circle cx="35" cy="33" r="18" fill="${dark}"/><path d="m48 47 19 19" stroke-width="7"/><circle cx="35" cy="33" r="10" stroke="${blue}"/>`,
 aprs:`<path d="M17 49h64l-7-18H32l-9 18m-6 0v12h64V49M42 32v17m-22-1h58" fill="${dark}"/><circle cx="30" cy="61" r="6" fill="${blue}"/><circle cx="68" cy="61" r="6" fill="${blue}"/><path d="M46 20q10-10 20 0m-25-6q15-16 30 0M56 26v-1"/>`
};
function svg(shape){return `<svg xmlns="http://www.w3.org/2000/svg" width="100" height="72" viewBox="0 0 100 72"><g fill="none" stroke="${cyan}" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round">${shape}</g></svg>`;}
(async()=>{
 let c='#include "ham_overview.h"\n';let index=0;
 async function pack(text,name,w,h){fs.writeFileSync(path.join(dir,name+'.svg'),text);const {data,info}=await sharp(Buffer.from(text)).resize(w,h,{fit:'contain',background:{r:0,g:0,b:0,alpha:0}}).png().toBuffer({resolveWithObject:true});fs.writeFileSync(path.join(dir,name+'.png'),data);const id=index++;c+=`static const uint8_t png_${id}[]={${[...data].join(',')}};\nstatic const lv_image_dsc_t img_${id}={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=${info.width},.h=${info.height}},.data_size=sizeof(png_${id}),.data=png_${id}};\n`;return '&img_'+id;}
 const home=[];for(const name of ['weather','ship','aircraft','satellite','radio'])home.push(await pack(svg(shapes[name]),'dashboard_'+name, name==='satellite'?96:name==='radio'?64:88,64));
 const rf=[];for(const name of ['sun','bands','park','book','reach','spotting','search','aprs'])rf.push(await pack(svg(shapes[name]),'dashboard_'+name,56,48));
 const station=[];for(const i of [5,6])station.push(await pack(fs.readFileSync(path.join(dir,'mission_home_'+i+'.svg'),'utf8'),'dashboard_station_'+i,36,34));
 c+='const lv_image_dsc_t *const mission_home_images[5]={'+home.join(',')+'};\nconst lv_image_dsc_t *const mission_rf_images[8]={'+rf.join(',')+'};\nconst lv_image_dsc_t *const mission_home_station_images[2]={'+station.join(',')+'};\n';fs.writeFileSync(path.join(root,'main/mission_home_assets.c'),c);
})();
