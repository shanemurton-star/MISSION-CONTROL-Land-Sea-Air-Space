/* Application bindings for the reusable Settings shell. All persistence/network
 * work runs outside LVGL; completion is polled and bound by category/revision.
 */
#include "freertos/queue.h"
typedef struct {
  settings_id_t id;
  uint32_t revision;
  unsigned action;
  char values[8][96];
} settings_job_t;
typedef struct {
  settings_id_t id;
  uint32_t revision;
  unsigned action;
  esp_err_t error;
  char message[192];
} settings_result_t;
static QueueHandle_t settings_results;
static bool settings_job_active;
static unsigned settings_confirmed_action;
static lv_obj_t *settings_confirmation;
static bool number(const char *s, unsigned lo, unsigned hi, unsigned *out) {
  if (!s || !*s)
    return false;
  char *end;
  unsigned long x = strtoul(s, &end, 10);
  if (*end || x < lo || x > hi)
    return false;
  *out = x;
  return true;
}
static void settings_load(settings_shell_t *s) {
  settings_draft_t *d = &s->drafts[s->selected];
  if (d->loaded)
    return;
  memset(d->values, 0, sizeof(d->values));
  char (*v)[96] = d->values;
  switch (s->selected) {
  case SET_WIFI: {
    wifi_config_t c = {0};
    if (wifi_initialized && esp_wifi_get_config(WIFI_IF_STA, &c) == ESP_OK)
      snprintf(v[0], 96, "%s", c.sta.ssid);
    break;
  }
  case SET_SPOTTING: {
    sp_config_t cfg={0};if(spotting_service_config(&cfg)){
      snprintf(v[0],96,"%u",cfg.cluster_enabled);snprintf(v[1],96,"%s",cfg.host);snprintf(v[2],96,"%u",cfg.port);snprintf(v[3],96,"%s",cfg.login);snprintf(v[4],96,"%u",cfg.psk_enabled);snprintf(v[5],96,"%u",cfg.pota_enabled);
    }break;
  }
  case SET_POTA: {
    pota_account_state_t a={0};pota_account_copy(&a);snprintf(v[0],96,"%s",a.username);break;
  }
  case SET_LOCATION:
    snprintf(v[0], 96, "%s", app_state.postal_code);
    snprintf(v[1], 96, "%u", app_state.use_fahrenheit ? 0 : 1);
    break;
  case SET_ALERTS:
    snprintf(v[0], 96, "%u", app_state.maritime_alerts_enabled);
    snprintf(v[1], 96, "%u", app_state.maritime_horn_enabled);
    snprintf(v[2], 96, "%u", app_state.speaker_volume);
    snprintf(v[3], 96, "%u", radio_spots_service_grid_alerts_enabled());
    snprintf(v[4], 96, "%u", app_state.favorite_alert_mask);
    snprintf(v[5], 96, "%u", app_state.favorite_horn_mask);
    snprintf(v[6], 96, "%u", app_state.favorite_camera_mask);
    for (unsigned i = 0; i < APP_MARITIME_FAVORITES_MAX; i++) {
      unsigned n = app_state.favorite_alert_lead_minutes[i];
      v[7][i] = '0' + (n == 5    ? 0
                       : n == 10 ? 1
                       : n == 30 ? 3
                       : n == 60 ? 4
                                 : 2);
    }
    break;
  case SET_STATION:
    radio_spots_service_get_station_callsign(v[0], 96);
    radio_spots_service_get_station_grid(v[1], 96);
    break;
  case SET_CONTACT: {
    uint16_t port;
    char provider[12], user[48], secret[64];
    wsjtx_service_get_listener(v[0], 96, &port);
    snprintf(v[1], 96, "%u", port);
    wsjtx_service_get_callbook(provider, sizeof(provider), user, sizeof(user),
                               secret, sizeof(secret));
    snprintf(v[2], 96, "%u",
             !strcasecmp(provider, "QRZ")      ? 2
             : !strcasecmp(provider, "HamQTH") ? 1
                                               : 0);
    snprintf(v[3], 96, "%s", user);
    memset(secret, 0, sizeof(secret));
    break;
  }
  case SET_APRS: {
    aprs_config_t c = {0};
    aprs_service_get_config(&c);
    snprintf(v[0], 96, "%u", c.enabled);
    snprintf(v[1], 96, "%s", c.server);
    snprintf(v[2], 96, "%u", c.port);
    snprintf(v[3], 96, "%u", c.radius_km);
    snprintf(v[4], 96, "%u", c.expiration_minutes);
    break;
  }
  case SET_FLEET: {
    aircraft_history_status_t h = {.enabled = true, .budget_mib = 128};
    aircraft_history_status(&h);
    snprintf(v[0], 96, "%u", h.enabled);
    snprintf(v[1], 96, "%u", h.budget_mib);
    break;
  }
  default:
    break;
  }
}
static void settings_vessel_changed(lv_event_t *e) {
  settings_shell_t *s = unified_settings;
  if (!s || s->building)
    return;
  unsigned packed = (unsigned)(uintptr_t)lv_event_get_user_data(e),
           slot = packed >> 8, kind = packed & 255;
  if (slot >= APP_MARITIME_FAVORITES_MAX)
    return;
  settings_draft_t *d = &s->drafts[SET_ALERTS];
  if (kind < 3) {
    unsigned mask = (unsigned)strtoul(d->values[4 + kind], NULL, 10);
    if (lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED))
      mask |= 1U << slot;
    else
      mask &= ~(1U << slot);
    snprintf(d->values[4 + kind], 96, "%u", mask);
  } else
    d->values[7][slot] =
        '0' + lv_dropdown_get_selected(lv_event_get_target_obj(e));
  d->dirty = true;
  d->revision++;
  settings_shell_message(s, SET_ALERTS,
                         "Vessel policy draft / press Save to apply", false);
}
static void settings_vessel_controls(settings_shell_t *s) {
  settings_shell_note(
      s,
      "SAVED VESSEL POLICIES / passage, horn, camera and lead time. Policies "
      "do not establish live route/ETA availability.",
      UI_MUTED);
  for (unsigned slot = 0; slot < APP_MARITIME_FAVORITES_MAX; slot++) {
    if (!app_state.favorite_vessel_mmsi[slot])
      continue;
    char title[64];
    snprintf(title, sizeof(title), "VESSEL MMSI %lu",
             (unsigned long)app_state.favorite_vessel_mmsi[slot]);
    settings_shell_note(s, title, UI_TEXT);
    const char *names[] = {"Passage", "Horn", "Camera"};
    for (unsigned kind = 0; kind < 3; kind++) {
      lv_obj_t *check = lv_checkbox_create(s->pane);
      lv_checkbox_set_text(check, names[kind]);
      lv_obj_set_pos(check, 8 + kind * 220, s->next_y);
      lv_obj_set_size(check, 210, 48);
      lv_obj_set_style_text_font(check, ui_type_font(UI_TYPE_CAPTION), 0);
      if (strtoul(s->drafts[SET_ALERTS].values[4 + kind], NULL, 10) &
          (1U << slot))
        lv_obj_add_state(check, LV_STATE_CHECKED);
      lv_obj_add_event_cb(check, settings_vessel_changed,
                          LV_EVENT_VALUE_CHANGED,
                          (void *)(uintptr_t)((slot << 8) | kind));
    }
    s->next_y += 58;
    ui_text(s->pane, "ALERT LEAD TIME", UI_TYPE_CAPTION, UI_MUTED, 8,
            s->next_y + 12, 234, 32);
    lv_obj_t *lead = lv_dropdown_create(s->pane);
    lv_obj_set_pos(lead, 250, s->next_y);
    lv_obj_set_size(lead, 432, 52);
    lv_dropdown_set_options(
        lead, "5 minutes\n10 minutes\n15 minutes\n30 minutes\n60 minutes");
    lv_dropdown_set_selected(lead, s->drafts[SET_ALERTS].values[7][slot] - '0');
    lv_obj_add_event_cb(lead, settings_vessel_changed, LV_EVENT_VALUE_CHANGED,
                        (void *)(uintptr_t)((slot << 8) | 3));
    s->next_y += 76;
  }
}
static void settings_build(settings_shell_t *s) {
  settings_load(s);
  char note[320];
  switch (s->selected) {
  case SET_WIFI:
    settings_shell_note(
        s,
        app_state.wifi_ready
            ? "Connected / saved network retained until a new connection "
              "succeeds"
            : "Not connected / choose a network or enter its name",
        UI_MUTED);
    settings_shell_field(s, 0, "NETWORK NAME", false, NULL);
    settings_shell_field(s, 1, "PASSWORD", true, NULL);
    settings_shell_action(s, "SCAN FOR NETWORKS", 1);
    settings_shell_note(
        s,
        "Save connects using this draft. Blank password retains the saved "
        "password only for the same network. Cancel closes the keyboard; "
        "changing category retains the draft.",
        UI_MUTED);
    for (unsigned i = 0; i < ap_count; i++) {
      snprintf(note, sizeof(note), "%s / %d dBm", ap_records[i].ssid,
               ap_records[i].rssi);
      settings_shell_action(s, note, 100 + i);
    }
    break;
  case SET_SPOTTING:
    settings_shell_field(s,0,"CLUSTER ENABLED",false,"Off\nOn");
    settings_shell_field(s,1,"READ-ONLY HOST",false,NULL);
    settings_shell_field(s,2,"TCP PORT",false,NULL);
    settings_shell_field(s,3,"CLUSTER CALLSIGN / SSID",false,NULL);
    settings_shell_field(s,4,"PSK REGIONAL ADAPTER",false,"Off\nOn");
    settings_shell_field(s,5,"POTA EVENT ADAPTER",false,"Off\nOn");
    settings_shell_note(s,"Use an operator-permitted read-only Telnet node. Plaintext connection, no password, no posting. Verified option: dx.ea7jxh.eu port 7600. Server filters/coverage vary; PSK is regional and POTA is bounded. Manage saved calls in Spotting; quiet hours and global sound remain in Ham Alerts.",UI_MUTED);
    break;
  case SET_LOCATION:
    settings_shell_field(s, 0, "US ZIP CODE (5 digits)", false, NULL);
    settings_shell_field(s, 1, "TEMPERATURE UNITS", false,
                         "Fahrenheit\nCelsius");
    snprintf(note, sizeof(note),
             "%s / %.4f, %.4f\nZIP supplies the fallback; Ham Station grid "
             "takes precedence for RF home.",
             app_state.location_name, app_state.latitude, app_state.longitude);
    settings_shell_note(s, note, UI_MUTED);
    break;
  case SET_ALERTS:
    settings_shell_field(s, 0, "VESSEL PASSAGE ALERTS", false, "Off\nOn");
    settings_shell_field(s, 1, "HORN SOUND", false, "Off\nOn");
    settings_shell_field(s, 2, "VOLUME / 10-100", false, NULL);
    settings_shell_field(s, 3, "GRID OPPORTUNITIES", false, "Off\nOn");
    settings_shell_note(s,
                        "Vessel ETA alerts require usable route/checkpoint "
                        "data; live command-center AIS alone does not "
                        "establish ETA. Sound retains the 10-minute cooldown.",
                        UI_AMBER);
    settings_shell_action(s, "TEST HORN AT SAVED VOLUME", 2);
    settings_shell_action(s, "HAM ALERT INBOX / RULES", 3);
    settings_shell_action(s, "CONFIGURE HAM ALERT RULES", 14);
    settings_vessel_controls(s);
    break;
  case SET_STATION:
    settings_shell_field(s, 0, "CALLSIGN", false, NULL);
    settings_shell_field(s, 1, "MAIDENHEAD GRID", false, NULL);
    snprintf(note, sizeof(note),
             "RF HOME %s\nGrid location preferred; ZIP location is "
             "fallback.\nUsed by Signal Reach, POTA and contact distance.",
             s->drafts[SET_STATION].values[1][0]
                 ? s->drafts[SET_STATION].values[1]
                 : "ZIP FALLBACK");
    settings_shell_note(s, note, UI_MUTED);
    break;
  case SET_AIS:
    settings_shell_note(s,
                        "DIRECT AISSTREAM / PANEL ONLY\nNo Mac gateway. A "
                        "changed key is used after restarting the panel.",
                        UI_MUTED);
    settings_shell_field(s, 0, "AIS API KEY", true, NULL);
    snprintf(
        note, sizeof(note),
        maritime_service_has_api_key()
            ? "Key saved / fingerprint %08lX / enter a replacement to change it"
            : "No key saved / expected 40 hexadecimal characters (hyphens "
              "accepted)",
        (unsigned long)maritime_service_api_key_fingerprint());
    settings_shell_note(s, note, UI_AMBER);
    settings_shell_action(s, "SHOW / HIDE ENTERED KEY", 4);
    break;
  case SET_CONTACT:
    settings_shell_note(
        s,
        "WSJT-X multicast listener and optional callbook. These credentials "
        "are separate from the QRZ Logbook API key.",
        UI_MUTED);
    settings_shell_field(s, 0, "MULTICAST ADDRESS", false, NULL);
    settings_shell_field(s, 1, "UDP PORT", false, NULL);
    settings_shell_field(s, 2, "CALLBOOK PROVIDER", false, "NONE\nHamQTH\nQRZ");
    settings_shell_field(s, 3, "USERNAME", false, NULL);
    settings_shell_field(s, 4, "PASSWORD", true, NULL);
    break;
  case SET_POTA: {
    pota_account_state_t a={0};pota_account_copy(&a);
    snprintf(note,sizeof(note),"POTA ACCOUNT / %s\n%s",a.connected?"CONNECTED":a.configured?"SAVED SESSION":"NOT CONNECTED",a.message);
    settings_shell_note(s,note,a.connected?UI_MINT:UI_MUTED);
    settings_shell_field(s,0,"POTA EMAIL / USERNAME",false,NULL);
    settings_shell_field(s,1,"PASSWORD / USED ONCE, NOT SAVED",true,NULL);
    settings_shell_field(s,2,"VERIFICATION CODE / IF REQUESTED",true,NULL);
    lv_textarea_set_placeholder_text(s->fields[1],"Enter password to connect");
    lv_textarea_set_placeholder_text(s->fields[2],"Only if POTA requests a code");
    settings_shell_action(s,"CONNECT POTA ACCOUNT",20);
    settings_shell_action(s,"SUBMIT VERIFICATION CODE",23);
    settings_shell_action(s,"SYNC ACCOUNT NOW",21);
    settings_shell_action(s,"REFRESH CONNECTION STATUS",24);
    settings_shell_action(s,"DISCONNECT POTA ACCOUNT",22);
    settings_shell_note(s,"Uses POTA username/password SRP sign-in. The panel remembers a renewable session in device credentials, not your password or SD files. Google/Amazon sign-in and password-reset challenges are not supported. Official DX means entities with parks hunted or activated, including your home entity.",UI_MUTED);
    break;
  }
  case SET_LOGBOOK: {
    qrz_service_config_t c = {0};
    qrz_sync_state_t q = {0};
    logbook_state_t l = {0};
    qrz_service_get_config(&c);
    qrz_service_copy_state(&q);
    logbook_service_copy_state(&l);
    snprintf(note, sizeof(note),
             "LOCAL SD LOGBOOK / %s\nQRZ read-only link: %s / key %s (%u "
             "characters)\n%s",
             l.message, c.configured ? "configured" : "not configured",
             c.api_key_saved ? "saved" : "not saved", c.api_key_length,
             q.message);
    settings_shell_note(s, note, UI_MUTED);
    settings_shell_field(s, 0, "QRZ LOGBOOK API KEY", true, NULL);
    settings_shell_action(s, "SYNC NOW", 5);
    settings_shell_action(s, "FULL QRZ RESYNC", 6);
    settings_shell_action(s, "CHECK / IMPORT SD ADIF", 7);
    settings_shell_action(s, "REFRESH LOCAL STATISTICS", 8);
    settings_shell_action(s, "REFRESH CONNECTION STATUS", 9);
    break;
  }
  case SET_APRS:
    settings_shell_note(s,
                        "Receive-only APRS-IS / station callsign and location "
                        "come from Ham Station. No RF or message transmission.",
                        UI_MUTED);
    settings_shell_field(s, 0, "APRS ENABLED", false, "Off\nOn");
    settings_shell_field(s, 1, "APRS-IS SERVER", false, NULL);
    settings_shell_field(s, 2, "TCP PORT", false, NULL);
    settings_shell_field(s, 3, "RADIUS / 10-1000 KM", false, NULL);
    settings_shell_field(s, 4, "EXPIRE / 15-1440 MIN", false, NULL);
    break;
  case SET_FLEET: {
    aircraft_history_status_t h = {0};
    aircraft_history_status(&h);
    settings_shell_field(s, 0, "SAVE OBSERVATIONS / WATCH", false, "Off\nOn");
    settings_shell_field(s, 1, "BUDGET / 4-512 MiB", false, NULL);
    snprintf(note, sizeof(note),
             "Archive usage %.2f MiB / %s\nDropped queued observations: %lu",
             h.used / 1048576.0, h.message, (unsigned long)h.dropped);
    settings_shell_note(s, note, UI_MUTED);
    settings_shell_note(
        s,
        "Retention: keep existing history; pause at budget/full card. No "
        "automatic purge. Removing a favorite does not delete its history. "
        "Records cover only positions received while this panel runs: regional "
        "25 NM feed and manual Locate Now queries. No offline backfill or "
        "continuous global tracking. Power loss may lose queued/unflushed "
        "records.",
        UI_AMBER);
    settings_shell_note(s,"Favorite aircraft are checked in the background every 30 minutes. Scheduled positions keep a rolling 365 UTC days. View them with VIEW 30-MIN YEAR in Fleet Watch. Existing detailed observations share the storage budget.",UI_MUTED);
    break;
  }
  case SET_STORAGE:
    settings_shell_note(
        s,
        "Refresh reads mounted-card status in a worker. Formatting requires an "
        "explicit destructive confirmation and erases every SD file.",
        UI_MUTED);
    settings_shell_action(s, "REFRESH SD STATUS", 10);
    settings_shell_action(s, "FORMAT SD CARD…", 11);
    break;
  case SET_DEVICE: {
    const esp_app_desc_t *d = esp_app_get_description();
    const esp_partition_t *p = esp_ota_get_running_partition();
    snprintf(note, sizeof(note),
             "Mission Control %s\nBuilt %s %s\nESP-IDF %s / Partition %s\nOTA "
             "release channel not configured",
             d->version, d->date, d->time, d->idf_ver,
             p ? p->label : "unknown");
    settings_shell_note(s, note, UI_MUTED);
    settings_shell_action(s, "RESTART PANEL…", 12);
    settings_shell_action(s, "RESET WIFI / APP PREFERENCES…", 13);
    break;
  }
  default:
    break;
  }
}
static bool station_values_valid(const char *call, const char *grid) {
  size_t n = strlen(call), g = strlen(grid);
  if (n < 3 || n > 18)
    return false;
  for (size_t i = 0; i < n; i++)
    if (!isalnum((unsigned char)call[i]) && call[i] != '/' && call[i] != '-')
      return false;
  if (!g)
    return true;
  if (g != 4 && g != 6)
    return false;
  return toupper(grid[0]) >= 'A' && toupper(grid[0]) <= 'R' &&
         toupper(grid[1]) >= 'A' && toupper(grid[1]) <= 'R' &&
         isdigit((unsigned char)grid[2]) && isdigit((unsigned char)grid[3]) &&
         (g == 4 || (toupper(grid[4]) >= 'A' && toupper(grid[4]) <= 'X' &&
                     toupper(grid[5]) >= 'A' && toupper(grid[5]) <= 'X'));
}
static void settings_worker(void *arg) {
  settings_job_t *j = arg;
  settings_result_t result = {
      .id = j->id, .revision = j->revision, .action = j->action};
  char (*v)[96] = j->values;
  esp_err_t e = ESP_OK;
  unsigned x = 0, y = 0, z = 0;
  snprintf(result.message, sizeof(result.message), "Settings saved");
  if (j->action) {
    switch (j->action) {
    case 1:
      e = initialize_wifi();
      if (e == ESP_OK) {
        wifi_scan_config_t scan = {0};
        e = esp_wifi_scan_start(&scan, true);
        if (e == ESP_OK) {
          ap_count = MAX_APS;
          e = esp_wifi_scan_get_ap_records(&ap_count, ap_records);
        }
      }
      snprintf(result.message, sizeof(result.message),
               "Network scan complete / %u networks", ap_count);
      break;
    case 2:
      e = audio_alert_play_horn();
      break;
    case 24: {pota_account_state_t a={0};pota_account_copy(&a);snprintf(result.message,sizeof(result.message),"%s",a.message);break;}
    case 20: case 21: case 22: case 23: {
      char station[20]={0};radio_spots_service_get_station_callsign(station,sizeof(station));
      if(j->action==20)e=pota_account_connect(v[0],v[1],station);
      else if(j->action==21)e=pota_account_sync(station);
      else if(j->action==22)e=pota_account_disconnect();
      else e=pota_account_code(v[2],station);
      pota_account_state_t a={0};pota_account_copy(&a);snprintf(result.message,sizeof(result.message),"%s",a.message[0]?a.message:"POTA connection operation could not start");break;
    }
    case 5:
      e = qrz_service_request_sync();
      snprintf(result.message, sizeof(result.message),
               "QRZ sync requested; refresh status to view progress");
      break;
    case 6:
      e = qrz_service_request_full_sync();
      snprintf(result.message, sizeof(result.message),
               "Full QRZ resync requested");
      break;
    case 7:
      e = logbook_service_request_import();
      snprintf(result.message, sizeof(result.message),
               "SD ADIF check/import requested");
      break;
    case 8:
      e = logbook_service_refresh_stats();
      break;
    case 10: {
      sd_storage_status_t st;
      e = sd_storage_status(&st);
      snprintf(result.message, sizeof(result.message),
               "SD %s / capacity %.1f GiB / free %.1f GiB",
               st.mounted ? "mounted" : "unavailable",
               st.capacity_bytes / 1073741824.0, st.free_bytes / 1073741824.0);
      break;
    }
    case 111:
      e = sd_storage_format();
      snprintf(result.message, sizeof(result.message), "SD format completed");
      break;
    case 112:
      vTaskDelay(pdMS_TO_TICKS(200));
      esp_restart();
      break;
    case 113:
      e = app_state_clear_preferences();
      if (e == ESP_OK)
        e = initialize_wifi();
      if (e == ESP_OK)
        e = esp_wifi_restore();
      if (e == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_restart();
      }
      break;
    default:
      e = ESP_ERR_INVALID_ARG;
      break;
    }
  } else
    switch (j->id) {
    case SET_WIFI: {
      if (!v[0][0] || strlen(v[0]) > 32 || strlen(v[1]) > 63) {
        e = ESP_ERR_INVALID_ARG;
        break;
      }
      e = initialize_wifi();
      wifi_config_t c = {0}, old = {0};
      if (e == ESP_OK) {
        esp_wifi_get_config(WIFI_IF_STA, &old);
        strlcpy((char *)c.sta.ssid, v[0], sizeof(c.sta.ssid));
        if (!v[1][0] && !strcmp((char *)old.sta.ssid, v[0]))
          memcpy(c.sta.password, old.sta.password, sizeof(c.sta.password));
        else
          snprintf((char *)c.sta.password, sizeof(c.sta.password), "%s", v[1]);
        c.sta.threshold.authmode =
            c.sta.password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        esp_wifi_disconnect();
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT);
        e = esp_wifi_set_config(WIFI_IF_STA, &c);
        if (e == ESP_OK) {
          connection_pending = true;
          e = esp_wifi_connect();
          if (e == ESP_OK) {
            EventBits_t bits = xEventGroupWaitBits(
                wifi_events, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT, pdTRUE,
                pdFALSE, pdMS_TO_TICKS(20000));
            if (!(bits & WIFI_CONNECTED_BIT))
              e = ESP_ERR_TIMEOUT;
          }
          connection_pending = false;
        }
        if (e != ESP_OK) {
          esp_wifi_set_config(WIFI_IF_STA, &old);
          esp_wifi_connect();
        } else {
          app_state.wifi_ready = true;
          e = app_state_save(&app_state);
        }
        memset(&c, 0, sizeof(c));
        memset(&old, 0, sizeof(old));
      }
      snprintf(result.message, sizeof(result.message),
               "Network connected and saved");
      break;
    }
    case SET_SPOTTING: {
      sp_config_t cfg={0};cfg.cluster_enabled=atoi(v[0])!=0;cfg.psk_enabled=atoi(v[4])!=0;cfg.pota_enabled=atoi(v[5])!=0;
      if(!number(v[2],1,65535,&x)){e=ESP_ERR_INVALID_ARG;break;}cfg.port=x;
      snprintf(cfg.host,sizeof(cfg.host),"%s",v[1]);snprintf(cfg.login,sizeof(cfg.login),"%.19s",v[3]);
      e=spotting_service_configure(&cfg);snprintf(result.message,sizeof(result.message),"Spotting source settings saved; connection remains best effort");break;
    }
    case SET_LOCATION: {
      if (strlen(v[0]) != 5) {
        e = ESP_ERR_INVALID_ARG;
        break;
      }
      for (unsigned i = 0; i < 5; i++)
        if (!isdigit((unsigned char)v[0][i]))
          e = ESP_ERR_INVALID_ARG;
      if (e != ESP_OK)
        break;
      char name[APP_LOCATION_NAME_LENGTH];
      double lat, lon;
      e = weather_service_lookup_zip(v[0], name, sizeof(name), &lat, &lon);
      if (e == ESP_OK) {
        app_state_t next = app_state;
        strlcpy(next.postal_code, v[0], sizeof(next.postal_code));
        snprintf(next.location_name, sizeof(next.location_name), "%s", name);
        next.latitude = lat;
        next.longitude = lon;
        next.use_fahrenheit = atoi(v[1]) == 0;
        e = app_state_save(&next);
        if (e == ESP_OK) {
          app_state = next;
          e = weather_service_set_location(lat, lon);
          pota_service_set_location(lat, lon);
          satellite_service_set_location(lat, lon);
          radio_spots_service_set_location(lat, lon);
          wsjtx_service_set_location(lat, lon);
          aprs_service_set_location(lat, lon);
        }
      }
      snprintf(result.message, sizeof(result.message),
               "Location saved: %s / Weather refreshing in background",
               e == ESP_OK ? name : "not applied");
      break;
    }
    case SET_ALERTS:
      if (!number(v[2], 10, 100, &x)) {
        e = ESP_ERR_INVALID_ARG;
        break;
      }
      {
        app_state_t next = app_state;
        next.maritime_alerts_enabled = atoi(v[0]) != 0;
        next.maritime_horn_enabled = atoi(v[1]) != 0;
        next.speaker_volume = x;
        next.favorite_alert_mask = strtoul(v[4], NULL, 10);
        next.favorite_horn_mask = strtoul(v[5], NULL, 10);
        next.favorite_camera_mask = strtoul(v[6], NULL, 10);
        for (unsigned i = 0; i < APP_MARITIME_FAVORITES_MAX; i++) {
          static const unsigned minutes[] = {5, 10, 15, 30, 60};
          unsigned option = v[7][i] - '0';
          next.favorite_alert_lead_minutes[i] =
              minutes[option < 5 ? option : 2];
        }
        e = app_state_save(&next);
        if (e == ESP_OK) {
          app_state = next;
          audio_alert_set_volume(x);
          e = radio_spots_service_set_grid_alerts(atoi(v[3]) != 0);
        }
      }
      break;
    case SET_STATION:
      if (!station_values_valid(v[0], v[1])) {
        e = ESP_ERR_INVALID_ARG;
        break;
      }
      e = radio_spots_service_set_station_callsign(v[0]);
      if (e == ESP_OK)
        e = radio_spots_service_set_station_grid(v[1]);
      if (e == ESP_OK) {
        radio_spots_service_start_signal_reach(v[0], app_state.latitude,
                                               app_state.longitude);
        aprs_service_start(v[0], app_state.latitude, app_state.longitude);
      }
      break;
    case SET_AIS:
      if (v[0][0]) {
        e = maritime_service_set_api_key(v[0]);
        snprintf(result.message, sizeof(result.message),
                 "AIS key saved / restart panel to reconnect with new key");
      } else
        snprintf(result.message, sizeof(result.message),
                 "Existing AIS key retained");
      break;
    case SET_CONTACT: {
      char provider[12], user[48], secret[64];
      wsjtx_service_get_callbook(provider, sizeof(provider), user, sizeof(user),
                                 secret, sizeof(secret));
      const char *providers[] = {"", "HamQTH", "QRZ"};
      if (!number(v[1], 1, 65535, &x) || !number(v[2], 0, 2, &y)) {
        e = ESP_ERR_INVALID_ARG;
        break;
      }
      if (y && (!v[3][0] || (!v[4][0] && (!secret[0] ||
                                          strcasecmp(provider, providers[y]) ||
                                          strcmp(user, v[3]))))) {
        e = ESP_ERR_INVALID_ARG;
        break;
      }
      e = wsjtx_service_set_listener(v[0], x);
      if (e == ESP_OK)
        e = wsjtx_service_set_callbook(providers[y], v[3],
                                       v[4][0] ? v[4] : secret);
      memset(secret, 0, sizeof(secret));
      break;
    }
    case SET_POTA: {
      char station[20]={0};radio_spots_service_get_station_callsign(station,sizeof(station));e=pota_account_connect(v[0],v[1],station);
      pota_account_state_t a={0};pota_account_copy(&a);snprintf(result.message,sizeof(result.message),"%s",a.message[0]?a.message:"Enter POTA username/password and Connect");break;
    }
    case SET_LOGBOOK:
      if (v[0][0])
        e = qrz_service_set_api_key(v[0]);
      if (e == ESP_OK)
        e = qrz_service_start();
      snprintf(result.message, sizeof(result.message),
               "QRZ key saved/retained; read-only sync service started");
      break;
    case SET_APRS: {
      aprs_config_t c = {0};
      aprs_service_get_config(&c);
      if (!number(v[2], 1, 65535, &x) || !number(v[3], 10, 1000, &y) ||
          !number(v[4], 15, 1440, &z) || !v[1][0]) {
        e = ESP_ERR_INVALID_ARG;
        break;
      }
      c.enabled = atoi(v[0]) != 0;
      snprintf(c.server, sizeof(c.server), "%s", v[1]);
      c.port = x;
      c.radius_km = y;
      c.expiration_minutes = z;
      e = aprs_service_set_config(&c);
      break;
    }
    case SET_FLEET:
      if (!number(v[1], 4, 512, &x))
        e = ESP_ERR_INVALID_ARG;
      else
        e = aircraft_history_configure(atoi(v[0]) != 0, x);
      break;
    case SET_STORAGE:
    case SET_DEVICE:
      snprintf(result.message, sizeof(result.message),
               "Use the explicit action buttons; no changes made");
      break;
    default:
      e = ESP_ERR_INVALID_ARG;
      break;
    }
  result.error = e;
  if (e != ESP_OK && j->id != SET_POTA)
    snprintf(result.message, sizeof(result.message),
             "Could not apply all changes: %s / check validation and "
             "persistence; retry",
             esp_err_to_name(e));
  pota_secret_clear(j, sizeof(*j));
  free(j);
  xQueueSend(settings_results, &result, portMAX_DELAY);
  ESP_LOGI(TAG, "Settings operation category=%u error=%s stack_unused=%u",
           (unsigned)result.id, esp_err_to_name(e), (unsigned)uxTaskGetStackHighWaterMark(NULL));
  vTaskDelete(NULL);
}
static void settings_submit(unsigned action) {
  if (!unified_settings)
    return;
  if (settings_job_active) {
    settings_shell_message(
        unified_settings, unified_settings->selected,
        "Another settings operation is running / draft retained", true);
    return;
  }
  settings_job_t *j =
      heap_caps_calloc(1, sizeof(*j), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!j) {
    settings_shell_message(unified_settings, unified_settings->selected,
                           "Insufficient memory / draft retained", true);
    return;
  }
  j->id = unified_settings->selected;
  j->revision = unified_settings->drafts[j->id].revision;
  j->action = action;
  memcpy(j->values, unified_settings->drafts[j->id].values, sizeof(j->values));
  settings_job_active = true;
  unified_settings->drafts[j->id].busy = true;
  settings_shell_message(unified_settings, j->id,
                         "Working / navigation and drafts remain available",
                         false);
  /* ZIP/TLS and NVS commits require an internal stack with room for both. */
  if (xTaskCreate(settings_worker, "settings_save", 16384, j, 3, NULL) != pdPASS) {
    settings_job_active = false;
    unified_settings->drafts[j->id].busy = false;
    pota_secret_clear(j,sizeof(*j));free(j);
    settings_shell_message(unified_settings, unified_settings->selected,
                           "Could not start background save", true);
  }
}
static void settings_save(settings_shell_t *s) {
  (void)s;
  settings_submit(0);
}
static void settings_confirm(lv_event_t *e) {
  unsigned a = settings_confirmed_action;
  (void)e;
  if (settings_confirmation) {
    lv_obj_delete(settings_confirmation);
    settings_confirmation = NULL;
  }
  settings_submit(a);
}
static void settings_cancel(lv_event_t *e) {
  (void)e;
  if (settings_confirmation) {
    lv_obj_delete(settings_confirmation);
    settings_confirmation = NULL;
  }
}
static void settings_action(unsigned a) {
  settings_shell_t *s = unified_settings;
  if (a == 0) { show_main_menu(NULL); return; }
  if (a >= 100 && a < 100 + ap_count) {
    snprintf(s->drafts[SET_WIFI].values[0], 96, "%s", ap_records[a - 100].ssid);
    s->drafts[SET_WIFI].dirty = true;
    s->drafts[SET_WIFI].revision++;
    settings_shell_select(s, SET_WIFI);
    return;
  }
  if (a == 3) {
    show_opportunity_inbox(NULL);
    return;
  }
  if (a == 14) {ham_alert_panel_settings();return;}
  if (a == 4) {
    lv_textarea_set_password_mode(s->fields[0],
                                  !lv_textarea_get_password_mode(s->fields[0]));
    return;
  }
  if (a == 9) {
    settings_shell_select(s, SET_LOGBOOK);
    return;
  }
  if (a >= 11 && a <= 13) {
    if (settings_confirmation)
      return;
    settings_confirmed_action = a + 100;
    settings_confirmation = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(settings_confirmation);
    lv_obj_set_size(settings_confirmation, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(settings_confirmation, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(settings_confirmation, LV_OPA_70, 0);
    lv_obj_add_flag(settings_confirmation, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *dialog = lv_obj_create(settings_confirmation);
    lv_obj_clear_flag(dialog, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dialog, 900, 400);
    lv_obj_center(dialog);
    ui_theme_panel(dialog, 24);
    ui_text(
        dialog,
        a == 11
            ? "ERASE ALL FILES ON THE MICROSD CARD?\n\nCreates a fresh FAT "
              "filesystem and Mission Control folders. This cannot be undone."
        : a == 12 ? "RESTART THIS PANEL?\n\nUnsaved drafts and queued "
                    "observations may be lost."
                  : "RESET WI-FI AND APP PREFERENCES?\n\nThis cannot be "
                    "undone. SD files are retained.",
        UI_TYPE_SECTION, UI_TEXT, 0, 0, 850, 230);
    lv_obj_t *b = lv_button_create(dialog);
    lv_obj_set_pos(b, 10, 280);
    lv_obj_set_size(b, 300, 60);
    lv_obj_center(ui_text(b, "CANCEL", UI_TYPE_BODY, UI_TEXT, 0, 0, 260, 32));
    lv_obj_add_event_cb(b, settings_cancel, LV_EVENT_SHORT_CLICKED, NULL);
    b = lv_button_create(dialog);
    lv_obj_set_pos(b, 510, 280);
    lv_obj_set_size(b, 300, 60);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x8A3D45), 0);
    lv_obj_center(ui_text(b, a == 11 ? "ERASE & FORMAT" : "CONFIRM",
                          UI_TYPE_BODY, UI_TEXT, 0, 0, 260, 32));
    lv_obj_add_event_cb(b, settings_confirm, LV_EVENT_SHORT_CLICKED, NULL);
    return;
  }
  settings_submit(a);
}
static void settings_pota_cleanup(settings_shell_t*s){
  volatile char*p=s->drafts[SET_POTA].values[1];for(unsigned i=0;i<96;i++)p[i]=0;
  p=s->drafts[SET_POTA].values[2];for(unsigned i=0;i<96;i++)p[i]=0;
}
static const settings_category_t settings_categories[SET_COUNT] = {
    {SET_WIFI, "Wi-Fi", LV_SYMBOL_WIFI, settings_build, settings_save, NULL},
    {SET_LOCATION, "Location & Units", LV_SYMBOL_GPS, settings_build,
     settings_save, NULL},
    {SET_ALERTS, "Alerts", LV_SYMBOL_BELL, settings_build, settings_save, NULL},
    {SET_STATION, "Ham Station", LV_SYMBOL_AUDIO, settings_build, settings_save,
     NULL},
    {SET_AIS, "AIS Provider", LV_SYMBOL_CHARGE, settings_build, settings_save,
     NULL},
    {SET_CONTACT, "Contact Lookup", LV_SYMBOL_EYE_OPEN, settings_build,
     settings_save, NULL},
    {SET_LOGBOOK, "Logbook", LV_SYMBOL_DIRECTORY, settings_build, settings_save,
     NULL},
    {SET_APRS, "APRS", LV_SYMBOL_GPS, settings_build, settings_save, NULL},
    {SET_FLEET, "Fleet History", LV_SYMBOL_REFRESH, settings_build,
     settings_save, NULL},
    {SET_STORAGE, "Storage", LV_SYMBOL_SD_CARD, settings_build, settings_save,
     NULL},
    {SET_DEVICE, "Device & Firmware", LV_SYMBOL_SETTINGS, settings_build,
     settings_save, NULL},
    {SET_SPOTTING,"Spotting Sources",LV_SYMBOL_AUDIO,settings_build,settings_save,NULL},
    {SET_POTA,"POTA Account",LV_SYMBOL_DIRECTORY,settings_build,settings_save,settings_pota_cleanup}};
static void settings_close(void) { navigation_open(settings_return); }
static void settings_open(settings_id_t id) {
  if (!unified_settings)
    unified_settings = heap_caps_calloc(1, sizeof(*unified_settings),
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!unified_settings)
    return;
  if (settings_shell_active(unified_settings)) {
    settings_shell_select(unified_settings, id);
    return;
  }
  if (!settings_results)
    settings_results = xQueueCreate(2, sizeof(settings_result_t));
  if (!settings_results)
    return;
  settings_return = navigation_current;
  prepare_screen();
  settings_shell_create(unified_settings, settings_categories, id,
                        settings_close, settings_action);
}
static void settings_poll(lv_timer_t *timer) {
  ed_connectivity(wifi_events && (xEventGroupGetBits(wifi_events)&WIFI_CONNECTED_BIT),create_settings_screen);
  ed_navigation(show_main_menu);
  (void)timer;
  if (!settings_results || !unified_settings)
    return;
  settings_result_t r;
  if (xQueueReceive(settings_results, &r, 0) == pdTRUE) {
    settings_job_active = false;
    if(r.id==SET_POTA){pota_secret_clear(unified_settings->drafts[r.id].values[1],96);pota_secret_clear(unified_settings->drafts[r.id].values[2],96);}
    /* A ZIP save can finish after the user closes Settings. Rebuild the
     * visible weather page so its title/units follow the committed settings,
     * rather than leaving the previous city above the new service data. */
    if (!r.error && !r.action && r.id == SET_LOCATION &&
        !settings_shell_active(unified_settings) && navigation_current == NAV_WEATHER) {
      bool dashboard = weather_source_label != NULL;
      if (dashboard) create_dashboard(NULL);
      else create_hourly_weather_screen(NULL);
    }
    if (!r.error && !r.action &&
        unified_settings->drafts[r.id].revision == r.revision) {
      if (r.id == SET_WIFI)
        memset(unified_settings->drafts[r.id].values[1], 0, 96);
      if (r.id == SET_AIS || r.id == SET_LOGBOOK)
        memset(unified_settings->drafts[r.id].values[0], 0, 96);
      if (r.id == SET_CONTACT)
        memset(unified_settings->drafts[r.id].values[4], 0, 96);
    }
    if(r.id==SET_POTA && settings_shell_active(unified_settings) && unified_settings->selected==SET_POTA)settings_shell_select(unified_settings,SET_POTA);
    if (!r.action)
      settings_shell_complete(unified_settings, r.id, r.revision, r.message,
                              r.error != ESP_OK);
    else {
      unified_settings->drafts[r.id].busy = false;
      settings_shell_message(unified_settings, r.id, r.message,
                             r.error != ESP_OK);
      if (settings_shell_active(unified_settings) &&
          unified_settings->selected == r.id)
        settings_shell_select(unified_settings, r.id);
    }
  }
}
static void navigation_open(nav_id_t id) {
  switch (id) {
  case NAV_HOME:
    create_mission_dashboard(NULL);
    break;
  case NAV_WEATHER:
    create_dashboard(NULL);
    break;
  case NAV_MARITIME:
    create_maritime_dashboard(NULL);
    break;
  case NAV_AIRCRAFT:
    create_aircraft_dashboard(NULL);
    break;
  case NAV_SATELLITES:
    create_satellite_dashboard(NULL);
    break;
  case NAV_RF:
    create_ham_dashboard(NULL);
    break;
  case NAV_HEALTH:
    create_system_health_screen(NULL);
    break;
  case NAV_SOLAR:
    create_solar_dashboard(NULL);
    break;
  case NAV_BANDS:
    create_radio_spots_dashboard(NULL);
    break;
  case NAV_PARKS:
    create_pota_dashboard(NULL);
    break;
  case NAV_LOGBOOK:
    create_logbook_dashboard(NULL);
    break;
  case NAV_REACH:
    create_signal_reach_dashboard(NULL);
    break;
  case NAV_MY_POTA:
    create_my_pota_dashboard(NULL);
    break;
  case NAV_CONTACT:
    create_contact_lookup_placeholder(NULL);
    break;
  case NAV_APRS:
    create_aprs_dashboard(NULL);
    break;
  case NAV_GRID:
    show_opportunity_inbox(NULL);
    break;
  case NAV_SPOTTING:
    create_spotting_dashboard(NULL);
    break;
  case NAV_FLEET:
    create_aircraft_favorites_page(NULL);
    break;
  case NAV_SETTINGS:
    settings_open(SET_WIFI);
    break;
  case NAV_SLEEP:
    turn_off_display(NULL);
    break;
  }
}
