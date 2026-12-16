const fs=require('fs'),path=require('path');
const sharp=require('/Users/smurton/.cache/codex-runtimes/codex-primary-runtime/dependencies/node/node_modules/sharp');
const quiet=process.env.MC_REGIONAL_EDITORIAL?require('./regional_editorial_palette.cjs'):(s=>s);
const root=path.resolve(__dirname,'../..'),dir=path.join(root,'main/assets/waterways');
(async()=>{const png=await sharp(Buffer.from(quiet(fs.readFileSync(path.join(dir,'soo-pilot.svg'),'utf8')))).png().toBuffer();fs.writeFileSync(path.join(dir,'soo-pilot.png'),png);fs.writeFileSync(path.join(root,'main/soo_map_art.c'),'#include "lvgl.h"\nstatic const uint8_t bytes[]={'+[...png].join(',')+'};\nconst lv_image_dsc_t soo_pilot_map={.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=1168,.h=720},.data=bytes,.data_size=sizeof(bytes)};\n');console.log('Soo map:',png.length,'bytes; decoded',1168*720*4);})();
