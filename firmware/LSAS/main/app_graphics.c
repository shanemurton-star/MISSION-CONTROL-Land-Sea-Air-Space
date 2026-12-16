#include "app_graphics.h"
#include "ui_icons.h"
extern const lv_image_dsc_t cargo_profile_generic, profile_tanker_generic,
    profile_tug_generic, profile_passenger_generic, profile_sail_generic,
    profile_unspecified_generic;
app_graphic_t app_graphic_vessel(vessel_art_class_t family) {
  if ((unsigned)family >= VESSEL_ART_UNKNOWN)
    return (app_graphic_t){&profile_unspecified_generic, 540, 176,
                           "Unspecified vessel / generic illustration",
                           540 * 176 * 4};
  if (family == VESSEL_ART_CARGO)
    return (app_graphic_t){&cargo_profile_generic, 540, 176,
                           "Cargo / generic family illustration",
                           540 * 176 * 4};
  const lv_image_dsc_t *images[] = {
      &cargo_profile_generic,     &cargo_profile_generic,
      &profile_tanker_generic,    &profile_tug_generic,
      &profile_passenger_generic, &profile_sail_generic};
  return (app_graphic_t){images[family], 540, 176,
                         vessel_art_class_name(family), 540 * 176 * 4};
}
lv_obj_t *app_graphic_place(lv_obj_t *p, const app_graphic_t *a, int x, int y,
                            int w, int h) {
  if (!a || !a->image)
    return ui_icon(p, UI_ICON_SHIP, x + (w - 150) / 2, y + (h - 150) / 2, 150,
                   UI_ICON);
  lv_obj_t *o = lv_image_create(p);
  lv_image_set_src(o, a->image);
  int scale = w * 256 / a->width;
  if (h * 256 / a->height < scale)
    scale = h * 256 / a->height;
  lv_image_set_pivot(o, 0, 0);
  lv_image_set_scale(o, scale);
  lv_obj_set_pos(o, x + (w - a->width * scale / 256) / 2,
                 y + (h - a->height * scale / 256) / 2);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}
