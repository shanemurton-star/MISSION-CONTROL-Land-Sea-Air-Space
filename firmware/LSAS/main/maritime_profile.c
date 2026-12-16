#include "maritime_profile.h"
#include "app_graphics.h"
#include "editorial_widgets.h"
#include "recovery_art.h"
#include "ui_icons.h"
#include "vessel_art.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static void close_profile(lv_event_t *e) {
  lv_obj_delete(lv_event_get_user_data(e));
}
const char *maritime_navigation_name(uint8_t s) {
  switch (s) {
  case 0:
    return "Underway using engine";
  case 1:
    return "At anchor";
  case 2:
    return "Not under command";
  case 3:
    return "Restricted manoeuvrability";
  case 4:
    return "Constrained by draught";
  case 5:
    return "Moored";
  case 6:
    return "Aground";
  case 7:
    return "Engaged in fishing";
  case 8:
    return "Underway sailing";
  default:
    return "Not available / reserved";
  }
}
lv_obj_t *maritime_profile_open(const maritime_vessel_t *v, int64_t now) {
  if (!v)
    return NULL;
  lv_obj_t *scrim = ed_box(lv_layer_top(), 0, 0, 1024, 600);
  ed_page(scrim);
  lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t *p = scrim;
  lv_obj_t *wifi = ed_header(p, "Vessel Profile & Status", NULL, NULL);
  lv_obj_set_x(lv_obj_get_parent(wifi), 910);
  ed_icon_button(p, UI_ICON_CLOSE, 962, 5, close_profile, scrim);
  lv_obj_t *name = ed_text(p, v->name[0] ? v->name : "Unnamed AIS contact",
                           UI_TYPE_HERO, UI_TEXT, 25, 64, 622, 65);
  ed_identity(name);
  vessel_art_class_t family = vessel_art_classify(v->ship_type, v->length_m);
  ed_text(p, vessel_art_class_name(family), UI_TYPE_SECTION, UI_MUTED, 25, 129,
          620, 32);
  bool dated = now > 1704067200 && v->position_received_at_utc > 0 &&
               v->position_received_at_utc <= now + 30;
  int64_t age = dated && now > v->position_received_at_utc
                    ? now - v->position_received_at_utc
                    : 0;
  char s[240];
  snprintf(s, sizeof(s), "%s · %s",
           dated && age <= 300 ? "Recent position" : "Saved / stale position",
           maritime_navigation_name(v->navigation_status));
  ed_text(p, s, UI_TYPE_BODY, dated && age <= 300 ? UI_MINT : UI_AMBER, 25, 166,
          622, 26);
  char key[40];
  snprintf(key, sizeof(key), "vessel_%u", (unsigned)family);
  recovery_art_place(p, key, 25, 194, 620, 131);
  ed_text(p, "Generic family illustration", UI_TYPE_CAPTION, UI_MUTED, 25, 329,
          620, 24);
  char len[24] = "--", beam[24] = "--", draft[24] = "--";
  if (v->length_m > 0 && v->length_m < 1022)
    snprintf(len, sizeof(len), "%u", v->length_m);
  if (v->beam_m > 0 && v->beam_m < 126)
    snprintf(beam, sizeof(beam), "%u", v->beam_m);
  if (isfinite(v->draft_m) && v->draft_m > 0 && v->draft_m < 25.5)
    snprintf(draft, sizeof(draft), "%.1f", v->draft_m);
  ed_metric(p, 25, 346, 190, 100, "LENGTH", len, "m", "", UI_TEXT, false);
  ed_metric(p, 235, 346, 190, 100, "BEAM", beam, "m", "", UI_TEXT, false);
  ed_metric(p, 445, 346, 190, 100, "DRAFT", draft, "m", "", UI_TEXT, false);
  editorial_rule(p, 667, 76, 1, 364);
  ed_text(p, "AIS report", UI_TYPE_PAGE, UI_TEXT, 690, 77, 310, 44);
  int y = 134;
  const char *caps[] = {"MMSI", "IMO", "Call sign"};
  char ids[3][32];
  snprintf(ids[0], 32, "%lu", (unsigned long)v->mmsi);
  if (v->imo)
    snprintf(ids[1], 32, "%lu", (unsigned long)v->imo);
  else
    strcpy(ids[1], "Not reported");
  snprintf(ids[2], 32, "%s", v->call_sign[0] ? v->call_sign : "Not reported");
  for (unsigned i = 0; i < 3; i++) {
    ed_text(p, caps[i], UI_TYPE_BODY, UI_MUTED, 690, y, 110, 25);
    ed_text(p, ids[i], UI_TYPE_BODY, UI_TEXT, 804, y, 196, 25);
    y += 34;
  }
  bool pos = v->position_received_at_utc > 0 && isfinite(v->latitude) &&
             isfinite(v->longitude) && fabs(v->latitude) <= 90 &&
             fabs(v->longitude) <= 180;
  if (pos)
    snprintf(s, sizeof(s), "%.5f° %c\n%.5f° %c", fabs(v->latitude),
             v->latitude < 0 ? 'S' : 'N', fabs(v->longitude),
             v->longitude < 0 ? 'W' : 'E');
  else
    strcpy(s, "Position unavailable");
  ed_text(p, "Position", UI_TYPE_BODY, UI_MUTED, 690, y, 110, 25);
  lv_obj_t *t = ed_text(p, s, UI_TYPE_BODY, UI_TEXT, 804, y, 196, 55);
  lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  y += 65;
  ed_text(p, "Destination", UI_TYPE_BODY, UI_MUTED, 690, y, 310, 26);
  t = ed_text(p, v->destination[0] ? v->destination : "Not reported",
              UI_TYPE_BODY, UI_TEXT, 690, y + 29, 310, 50);
  lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  ed_text(p,
          "Vessel-reported particulars may be older. No verified berth, lock "
          "queue or arrival time.",
          UI_TYPE_CAPTION, UI_MUTED, 690, 398, 310, 50);
  char speed[24] = "--", course[24] = "--", heading[24] = "--",
       receipt[24] = "--";
  if (isfinite(v->speed_knots) && v->speed_knots >= 0 && v->speed_knots < 102.3)
    snprintf(speed, sizeof(speed), "%.1f", v->speed_knots);
  if (isfinite(v->course) && v->course >= 0 && v->course < 360)
    snprintf(course, sizeof(course), "%03.0f°", v->course);
  if (v->heading < 360)
    snprintf(heading, sizeof(heading), "%03u°", v->heading);
  if (dated)
    snprintf(receipt, sizeof(receipt), "%lld", (long long)(age / 60));
  editorial_rule(p, 22, 451, 980, 1);
  const char *captions[] = {"SPEED", "COURSE", "TRUE HEADING", "POSITION AGE"};
  const char *values[] = {speed, course, heading, receipt};
  const char *units[] = {"kn", " ", " ", "min / at opening"};
  for (unsigned i = 0; i < 4; i++) {
    ed_metric(p, 25 + i * 245, 458, 230, 108, captions[i], values[i], units[i],
              "", i == 0 || i == 3 ? UI_AMBER : UI_TEXT, false);
    if (i)
      editorial_rule(p, 17 + i * 245, 477, 1, 80);
  }
  editorial_rule(p, 22, 571, 980, 1);
  ed_text(p, "AIS sample · Coverage varies", UI_TYPE_SMALL, UI_MUTED, 25, 579,
          975, 20);
  return scrim;
}
