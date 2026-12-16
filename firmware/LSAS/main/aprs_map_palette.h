#pragma once
#include <stdint.h>
/* OSM raster semantic classes: retain linework/antialias contrast rather than
 * apply a uniform tint. Version changes invalidate styled derivatives. */
#define APRS_MAP_STYLE_VERSION 4U
static inline uint16_t aprs_map_color(unsigned r, unsigned g, unsigned b) {
  unsigned R, G, B;
  if (b > r + 12 && b >= g && g > 170) {
    R = 56; G = 89; B = 103;
  } /* water fill */
  else if (b > r + 12 && b >= g && g > 70) {
    R = 77;
    G = 125;
    B = 145;
  } /* blue water labels */
  else if (r > g + 25 && r > b + 15 && r > 180) {
    R = 156; G = 132; B = 87;
  } /* pink/red arterial roads */
  else if (g > r + 9 && g > b + 5) {
    R = 16; G = 27; B = 35;
  } /* parks */
  else if (r > 215 && g > 170 && b < 190) {
    R = 165; G = 140; B = 91;
  } /* primary roads */
  else {
    unsigned lum = (r * 3 + g * 6 + b) / 10;
    if (lum > 245) {
      R = 26; G = 39; B = 48;
    } /* pale streets */
    else if (lum < 130) {
      R = 117 + (130-lum)/4; G = 136 + (130-lum)/5; B = 145 + (130-lum)/5;
    } /* labels */
    else {
      R = 16 + (255-lum)/24; G = 27 + (255-lum)/24; B = 35 + (255-lum)/24;
    }
  }
  return (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3));
}
