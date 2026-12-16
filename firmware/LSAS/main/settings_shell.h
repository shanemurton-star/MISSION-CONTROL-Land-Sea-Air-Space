#pragma once
#include "ui_theme.h"
#define SETTINGS_FIELDS 8
#define SETTINGS_TEXT 96
typedef enum {
  SET_WIFI,
  SET_LOCATION,
  SET_ALERTS,
  SET_STATION,
  SET_AIS,
  SET_CONTACT,
  SET_LOGBOOK,
  SET_APRS,
  SET_FLEET,
  SET_STORAGE,
  SET_DEVICE,
  SET_SPOTTING,
  SET_POTA,
  SET_COUNT
} settings_id_t;
typedef struct {
  bool loaded, dirty, busy;
  uint32_t revision;
  char values[SETTINGS_FIELDS][SETTINGS_TEXT];
  char message[192];
  bool error;
} settings_draft_t;
typedef struct settings_shell settings_shell_t;
typedef struct {
  settings_id_t id;
  const char *title, *icon;
  void (*build)(settings_shell_t *);
  void (*save)(settings_shell_t *);
  void (*cleanup)(settings_shell_t *);
} settings_category_t;
struct settings_shell {
  lv_obj_t *root, *rail, *pane, *status, *save, *keyboard, *menu,
      *fields[SETTINGS_FIELDS], *items[SET_COUNT];
  settings_id_t selected;
  uint32_t generation;
  int next_y;
  const settings_category_t *registry;
  settings_draft_t drafts[SET_COUNT];
  void (*close)(void);
  void (*action)(unsigned);
  bool building;
};
void settings_shell_create(settings_shell_t *s,
                           const settings_category_t *registry,
                           settings_id_t category, void (*close)(void),
                           void (*action)(unsigned));
void settings_shell_select(settings_shell_t *s, settings_id_t category);
void settings_shell_field(settings_shell_t *s, unsigned index,
                          const char *caption, bool secret,
                          const char *choices);
void settings_shell_note(settings_shell_t *s, const char *text, uint32_t color);
void settings_shell_action(settings_shell_t *s, const char *text,
                           unsigned action);
void settings_shell_message(settings_shell_t *s, settings_id_t id,
                            const char *text, bool error);
void settings_shell_complete(settings_shell_t *s, settings_id_t id,
                             uint32_t revision, const char *text, bool error);
bool settings_shell_active(const settings_shell_t *s);
