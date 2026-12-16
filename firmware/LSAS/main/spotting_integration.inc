/* Native Spotting reuses the existing callbook side channel and logbook scope.
 * No radio state mutation, auto-logging, CAT or network work in UI callbacks.
 */
static void spotting_open_contact(const sp_report_t *report) {
  if (!report || !report->call[0])
    return;
  spotting_contact_report = *report;
  spotting_contact_pending = true;
  create_contact_lookup_placeholder(NULL);
}
static void spotting_open_logbook(const sp_report_t *report) {
  if (!report || !report->call[0])
    return;
  char call[20];
  snprintf(call, sizeof(call), "%s", report->call);
  memset(&logbook_browser_scope, 0, sizeof(logbook_browser_scope));
  snprintf(logbook_browser_scope.callsign,
           sizeof(logbook_browser_scope.callsign), "%s", call);
  snprintf(logbook_browser_title, sizeof(logbook_browser_title),
           "%s / SPOTTING CONTACT HISTORY", call);
  logbook_browser_initial_date = 0;
  create_logbook_search(NULL);
  if (logbook_search_field)
    lv_textarea_set_text(logbook_search_field, call);
  submit_logbook_query(logbook_browser_scope);
}
static void create_spotting_dashboard(lv_event_t *event) {
  (void)event;
  navigation_current = NAV_SPOTTING;
  prepare_screen();
  spotting_panel_create(show_ham_menu, create_settings_screen,
                        show_opportunity_inbox, spotting_open_contact,
                        spotting_open_logbook);
}
static void open_spotting_alert(uint32_t alert) {
  sp_report_t report;
  bool found = alert && spotting_service_alert(alert, &report);
  create_spotting_dashboard(NULL);
  if (found)
    spotting_panel_focus(&report);
}
static void spotting_notice_timer(lv_timer_t *timer) {
  (void)timer;
  spotting_notice_tick(startup_splash_active || navigation_drawer != NULL,
                       open_spotting_alert);
}
