const path = require('path');
const fs = require('fs');
const sharp = require('/Users/smurton/.cache/codex-runtimes/codex-primary-runtime/dependencies/node/node_modules/sharp');
const root = path.resolve(__dirname, '../..');
(async () => {
  let out = '#include "ham_overview.h"\n';
  for (let i=0;i<8;i++) {
    const svg=path.join(root,`main/assets/ham_tile_${i}.svg`);
    const png=await sharp(svg).png().toBuffer();
    fs.writeFileSync(path.join(root,`main/assets/ham_tile_${i}.png`), png);
    out += `static const uint8_t icon_${i}[] = {${[...png].join(',')}};\n`;
    out += `static const lv_image_dsc_t image_${i} = {.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=112,.h=78},.data_size=sizeof(icon_${i}),.data=icon_${i}};\n`;
  }
  out+='const lv_image_dsc_t *const ham_tile_images[8] = {'+Array.from({length:8},(_,i)=>`&image_${i}`).join(',')+'};\n';
  for (const i of [5,7]) {
    const {data:png,info}=await sharp(path.join(root,`main/assets/ham_tile_${i}.svg`)).trim().resize({height:29}).png().toBuffer({resolveWithObject:true});
    out+=`static const uint8_t small_${i}[] = {${[...png].join(',')}};\n`;
    out+=`static const lv_image_dsc_t station_${i} = {.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=${info.width},.h=${info.height}},.data_size=sizeof(small_${i}),.data=small_${i}};\n`;
  }
  out+='const lv_image_dsc_t *const ham_station_images[2] = {&station_5,&station_7};\n';
  for (let i=0;i<5;i++) {
    const png=await sharp(path.join(root,`main/assets/mission_tile_${i}.svg`)).png().toBuffer();
    fs.writeFileSync(path.join(root,`main/assets/mission_tile_${i}.png`),png);
    out+=`static const uint8_t mission_${i}[] = {${[...png].join(',')}};\n`;
    out+=`static const lv_image_dsc_t mission_image_${i} = {.header={.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RAW_ALPHA,.w=112,.h=78},.data_size=sizeof(mission_${i}),.data=mission_${i}};\n`;
  }
  out+='const lv_image_dsc_t *const mission_tile_images[5] = {'+Array.from({length:5},(_,i)=>`&mission_image_${i}`).join(',')+'};\n';
  fs.writeFileSync(path.join(root,'main/ham_art.c'),out);
})();
