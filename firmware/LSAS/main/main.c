#include "aprs_dossier.h"
#include "editorial_widgets.h"
#include "aprs_map_style.h"
#include "system_health.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include "satellite_pass_view.h"

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_app_desc.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_lv_decoder.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "lvgl.h"
#include "misc/cache/instance/lv_image_cache.h"
#include "misc/cache/instance/lv_image_header_cache.h"
#include "bsp/esp-bsp.h"
#include "bsp/display.h"
#include "app_state.h"
#include "feed_service.h"
#include "ota_service.h"
#include "sports_data.h"
#include "weather_service.h"
#include "weather_icons.h"
#include "weather_observatory.h"
#include "observatory_dossiers.h"
#include "maritime_service.h"
#include "maritime_map.h"
#include "maritime_live.h"
#include "vessel_search_service.h"
#include "audio_alert.h"
#include "camera_service.h"
#include "vessel_detail_service.h"
#include "splash_image.h"
#include "startup_splash_policy.h"
#include "vessel_art.h"
#include "sd_storage.h"
#include "solar_service.h"
#include "solar_detail.h"
#include "aircraft_track_panel.h"
#include "aircraft_service.h"
#include "aircraft_view_model.h"
#include "aircraft_panel.h"
#include "satellite_panel.h"
#include "aircraft_art.h"
#include "pota_service.h"
#include "pota_history_panel.h"
#include "pota_dx_panel.h"
#include "pota_account.h"
#include "pota_srp.h"
#include "pota_park_metadata.h"
#include "satellite_service.h"
#include "satellite_radio.h"
#include "ham_alert_service.h"
#include "ham_alert_panel.h"
#include "waterway_assets.h"
#include "ham_overview.h"
#include "mission_editorial.h"
#include "mission_home.h"
#include "ham_page_style.h"
#include "signal_observatory.h"
#include "ham_observatory.h"
#include "contact_history_index.h"
#include "instrument_style.h"
#include "ui_theme.h"
#include "settings_shell.h"
#include "spotting_panel.h"
#include "ui_navigation.h"
#include "aircraft_history.h"
#include "fleet_watch.h"
#include "radio_spots_service.h"
#include "radio_band_activity.h"
#include "world_map_asset.h"
#include "wsjtx_service.h"
#include "network_gate.h"
#include "json_memory.h"
#include "aprs_map_feedback.h"
#include "stability_diagnostics.h"
#include "aprs_service.h"
#include "aprs_dashboard.h"
#include "aprs_parser.h"
#include "aprs_view_state.h"
#include "logbook_service.h"
#include "qrz_service.h"

#define MAX_APS 8
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAILED_BIT BIT1

static nav_id_t navigation_current=NAV_HOME,settings_return=NAV_HOME;
static bool spotting_contact_active,spotting_contact_pending;
static sp_report_t spotting_contact_report;
static esp_err_t spotting_contact_error;
static void create_spotting_dashboard(lv_event_t *);
static void open_spotting_alert(uint32_t);
static bool contact_context_copy(wsjtx_result_t *out) {
 if(!spotting_contact_active)return wsjtx_service_copy_latest(out);
 bool ok=wsjtx_service_copy_requested_profile(out);
 if(!ok||strcasecmp(out->callsign,spotting_contact_report.call)){memset(out,0,sizeof(*out));snprintf(out->callsign,sizeof(out->callsign),"%s",spotting_contact_report.call);out->distance_miles=out->bearing_degrees=-1;snprintf(out->lookup_status,sizeof(out->lookup_status),"%s",spotting_contact_error==ESP_OK?"CALLBOOK LOOKUP PENDING":"CALLBOOK PROFILE UNAVAILABLE / HISTORY STILL AVAILABLE");}
 out->dial_frequency_hz=spotting_contact_report.hz;snprintf(out->mode,sizeof(out->mode),"%s",spotting_contact_report.mode==SP_UNKNOWN?"":sp_mode_name(spotting_contact_report.mode));snprintf(out->grid,sizeof(out->grid),"%s",spotting_contact_report.grid);if(!out->callbook_valid)out->distance_miles=-1;out->transmitting=out->decoding=false;return true;
}
static settings_shell_t *unified_settings;
static void settings_open(settings_id_t id);
static void settings_poll(lv_timer_t *timer);
static void navigation_open(nav_id_t id);
static const char *TAG = "MissionControl";
static int64_t ham_page_draw_started_us;
static int64_t aircraft_page_draw_started_us;

static void log_ham_page_draw(lv_event_t *event)
{
    (void)event;
    if (!ham_page_draw_started_us && !aircraft_page_draw_started_us) return;
    if (ham_page_draw_started_us) {
        ESP_LOGI(TAG, "Ham dashboard first refresh: %lld ms",
                 (long long)((esp_timer_get_time() - ham_page_draw_started_us) / 1000));
        ham_page_draw_started_us = 0;
    }
    if (aircraft_page_draw_started_us) {
        ESP_LOGI(TAG, "Aircraft dashboard first refresh: %lld ms",
                 (long long)((esp_timer_get_time() - aircraft_page_draw_started_us) / 1000));
        aircraft_page_draw_started_us = 0;
    }
}
static lv_obj_t *status_label;
static lv_obj_t *wifi_status_label;
static lv_obj_t *password_field;
static lv_obj_t *ais_key_field;
static lv_obj_t *ais_key_status;
static lv_obj_t *ais_key_count;
static lv_obj_t *ais_key_keyboard;
static EventGroupHandle_t wifi_events;
static wifi_ap_record_t ap_records[MAX_APS];
static uint16_t ap_count;
static char selected_ssid[sizeof(((wifi_config_t *)0)->sta.ssid)];
static char selected_password[sizeof(((wifi_config_t *)0)->sta.password)];
static char assigned_ip[20];
static bool wifi_initialized;
static bool startup_splash_active;
static uint32_t startup_splash_started_ms;
static lv_obj_t *startup_splash_status;
static lv_obj_t *system_health_memory_label;
static lv_obj_t *system_health_services_label;
static bool setup_started;
static bool connection_pending;
static bool wifi_scan_screen_active;
static uint32_t selected_sports;
static uint32_t league_team_masks[6];
static lv_obj_t *selection_status;
static lv_obj_t *team_grid;
static lv_obj_t *league_dropdown;
static unsigned current_league;
static app_state_t app_state;
static sports_snapshot_t sports_snapshot;
static bool feed_started;
static bool weather_started;
static bool maritime_started;
static bool solar_started;
static int64_t solar_rendered_at;
static bool aircraft_started;
static volatile bool aircraft_start_pending;
static bool pota_started;
static bool satellite_started;
static bool radio_spots_started;
static bool wsjtx_started;
static bool aprs_started;
static bool logbook_started;
static bool background_services_task_started;
static bool time_sync_started;
static esp_lv_decoder_handle_t image_decoder;
static int64_t displayed_feed_time;
static int64_t weather_rendered_at;
static lv_obj_t *dashboard_score_label;
static lv_obj_t *dashboard_story_label;
static lv_obj_t *dashboard_feed_label;
static sports_view_mode_t rendered_view_mode;
static size_t rendered_game_count;
static sports_game_status_t rendered_game_status;
static weather_observatory_t weather_view;
static aircraft_dossier_t aircraft_dossier_view;
static satellite_dossier_t satellite_dossier_view;
static lv_obj_t *weather_temperature_label;
static lv_obj_t *weather_condition_label;
static lv_obj_t *weather_wind_label;
static lv_obj_t *weather_humidity_label;
static lv_obj_t *weather_forecast_label;
static lv_obj_t *weather_tomorrow_label;
static lv_obj_t *weather_alert_label;
static lv_obj_t *weather_today_icon;
static lv_obj_t *weather_tomorrow_icon;
static lv_obj_t *weather_source_label;
static lv_obj_t *weather_status_lamp;
static lv_obj_t *weather_gust_label;
static lv_obj_t *weather_aqi_label;
static lv_obj_t *weather_local_clock_label;
static lv_obj_t *weather_utc_clock_label;
static lv_obj_t *weather_date_label;
static lv_obj_t *weather_current_icon;
static lv_obj_t *weather_aqi_caption;
static lv_obj_t *aircraft_source_label;
static lv_obj_t *aircraft_count_label;
static lv_obj_t *aircraft_nearest_label;
static lv_obj_t *aircraft_nearest_detail_label;
static lv_obj_t *aircraft_roster_label;
static uint32_t aircraft_rendered_revision;
static bool aircraft_view_dirty;
static lv_obj_t *aircraft_scope;
static lv_obj_t *aircraft_traffic_list;
#define AIRCRAFT_ROSTER_ROWS 12U
typedef struct {
    lv_obj_t *button, *glyph;
    aircraft_target_binding_t binding;
} aircraft_marker_view_t;
typedef struct {
    lv_obj_t *button, *identity, *detail, *favorite, *classification, *glyph;
    aircraft_target_binding_t binding;
} aircraft_row_view_t;
static aircraft_marker_view_t aircraft_marker_views[AIRCRAFT_MAX_TARGETS];
static aircraft_row_view_t aircraft_row_views[AIRCRAFT_ROSTER_ROWS];
static aircraft_result_t *aircraft_ui_result;
static weather_result_t *mission_weather_result;
static size_t aircraft_selected_index;
/* Freeze retained target bindings while a dossier is open or touch is active. */
static bool aircraft_detail_open;
static bool aircraft_selected_valid;
static aircraft_target_t aircraft_selected_target;
static lv_obj_t *aircraft_route_label;

static lv_obj_t *aircraft_search_field;
static lv_obj_t *aircraft_friendly_field;
static lv_obj_t *aircraft_search_keyboard;
static lv_obj_t *aircraft_lookup_status_label;
static lv_obj_t *aircraft_lookup_detail_label;
static lv_obj_t *aircraft_lookup_favorite_button;
static lv_obj_t *aircraft_alias_field;
static lv_obj_t *aircraft_alias_star;
static aircraft_target_t aircraft_alias_target;
static aircraft_lookup_result_t aircraft_lookup_ui_result;
static aircraft_lookup_status_t aircraft_lookup_rendered_status = AIRCRAFT_LOOKUP_IDLE;
static int64_t aircraft_lookup_rendered_at;
static fleet_watch_t fleet_view;
static bool fleet_manual_lookup;
static char fleet_query[20],fleet_hex[8];
static uint32_t fleet_history_page,fleet_history_revision;
static unsigned fleet_selected;
static void fleet_action(unsigned action);
static aircraft_favorite_t aircraft_favorite_records[AIRCRAFT_FAVORITES_MAX];
static size_t aircraft_favorite_record_count;
static lv_obj_t *pota_source_label;
static uint32_t pota_rendered_revision;
static bool pota_detail_open;
static lv_obj_t *pota_plot;
static lv_obj_t *pota_map_layer;
static lv_obj_t *pota_map_loading_label;
static lv_obj_t *pota_map_tiles[POTA_MAP_MAX_TILES];
static lv_obj_t *pota_range_rings[3];
static lv_obj_t *pota_range_labels[3];
static bool pota_map_ready, pota_map_styled;
static pota_map_result_t pota_rendered_map;
static pota_map_lease_t *pota_tile_lease;
static pota_map_lease_t *aprs_tile_lease;
static pota_map_lease_t *aprs_trail_lease;
static pota_map_result_t aprs_rendered_map;
static lv_obj_t *pota_attribution;
static lv_obj_t *pota_park_list;
static lv_obj_t *pota_stat_values[3];
static lv_obj_t *pota_empty_label;
static lv_obj_t *pota_park_rows[5];
static lv_obj_t *pota_park_row_labels[5];
static lv_obj_t *pota_markers[POTA_MAX_SPOTS];
static lv_obj_t *pota_marker_dots[POTA_MAX_SPOTS];
static lv_obj_t *pota_marker_labels[6];
static pota_result_t *pota_ui_result;
static lv_obj_t *my_pota_source_label;
static pota_observatory_t my_pota_view;
static lv_obj_t *my_pota_dx_labels[2];
static char my_pota_account_station[20];
static lv_obj_t *my_pota_account_note;
static int64_t my_pota_rendered_at;
static pota_status_t my_pota_rendered_status;
static pota_spot_t pota_selected_spot;
static uint32_t pota_map_rendered_generation;
static lv_image_dsc_t pota_map_descriptors[POTA_MAP_MAX_TILES];
static satellite_panel_t satellite_panel;
static lv_obj_t *satellite_source_label;
static satellite_result_t satellite_ui_result;
static int64_t satellite_rendered_at;
static uint32_t satellite_row_catalog[SATELLITE_COUNT], satellite_dossier_catalog;
static lv_obj_t *satellite_dossier_status;
static radio_spots_result_t *radio_spots_ui_result;
static int64_t radio_spots_rendered_at;
static lv_obj_t *radio_spots_source_label;
static lv_obj_t *radio_spots_summary_label;
static lv_obj_t *radio_band_bars[11], *radio_band_counts[11], *radio_band_farthest[11];
static lv_obj_t *radio_matching_total;
static signal_reach_result_t *signal_reach_ui_result;
static signal_observatory_t signal_reach_view;
static lv_obj_t *signal_reach_source_label;
static lv_obj_t *signal_reach_receiver_label;
static lv_obj_t *signal_reach_region_values[6];
static lv_obj_t *signal_reach_refresh_label;
static lv_obj_t *signal_reach_list_label;
#define SIGNAL_REACH_LIST_ROWS 12
_Static_assert(SIGNAL_REACH_LIST_ROWS==SIGNAL_OBSERVATORY_ROWS,"Signal Reach row pool must match its presentation");
static lv_obj_t *signal_reach_list_scroll;
static lv_obj_t *signal_reach_list_rows[SIGNAL_REACH_LIST_ROWS];
static lv_obj_t *signal_reach_empty_label;
static lv_obj_t *signal_reach_map_overlay;
static int64_t signal_reach_rendered_at;

/* Large redraws must yield to the operator. LVGL records display activity on
 * every pressed pointer sample, so this also protects the short interval
 * after release when a click, keyboard key, or scroll is still settling. */
static lv_obj_t *navigation_drawer;
static bool ui_heavy_refresh_allowed(void)
{
    /* An idle open drawer still belongs to the operator. Do not install map
     * generations or rebuild the covered page while its menu is being used. */
    if (navigation_drawer) return false;
    lv_indev_t *touch = bsp_display_get_input_dev();
    if (touch && lv_indev_get_state(touch) == LV_INDEV_STATE_PRESSED) return false;
    return lv_display_get_inactive_time(NULL) >= 400;
}

static bool label_update_if_changed(lv_obj_t *label, const char *text)
{
    if (!label || !text) return false;
    const char *current = lv_label_get_text(label);
    if (current && !strcmp(current, text)) return false;
    lv_label_set_text(label, text);
    return true;
}
static lv_obj_t *ham_callsign_field;
static lv_obj_t *ham_grid_field;
static lv_obj_t *ham_callsign_keyboard;
static lv_obj_t *ham_callsign_status;
static lv_obj_t *contact_group_field;
static lv_obj_t *contact_port_field;
static lv_obj_t *contact_provider_dropdown;
static lv_obj_t *contact_username_field;
static lv_obj_t *contact_password_field;
static lv_obj_t *contact_settings_keyboard;
static lv_obj_t *contact_settings_status;
static lv_obj_t *wsjtx_listener_label;
static lv_obj_t *wsjtx_call_label;
static lv_obj_t *wsjtx_state_label;
static lv_obj_t *wsjtx_radio_label;
static lv_obj_t *wsjtx_path_label;
static lv_obj_t *wsjtx_station_label;
static lv_obj_t *wsjtx_intelligence_label;
static lv_obj_t *contact_history_label;
static lv_obj_t *contact_logged_total,*contact_confirmed_total;
static contact_observatory_t contact_editorial_view;
static lv_obj_t *contact_name_label,*contact_country_label,*contact_qso_list_label;
static lv_obj_t *contact_country_flag_panel;
static lv_obj_t *contact_city_label,*contact_radio_values[4],*contact_state_dot;
static char contact_history_displayed_call[20];
static int32_t contact_history_saved_scroll;
static bool contact_history_restore_scroll;
static lv_obj_t *contact_qso_scroll;
static lv_obj_t *contact_qso_rows[HAM_CONTACT_RECENT_MAX],*contact_qso_dates[HAM_CONTACT_RECENT_MAX],*contact_qso_details[HAM_CONTACT_RECENT_MAX],*contact_qso_reports[HAM_CONTACT_RECENT_MAX];

static ham_contact_query_t contact_requested;
static uint32_t contact_requested_generation;
static int64_t contact_request_retry;
static int64_t contact_request_started;
static esp_err_t contact_request_error;
static lv_obj_t *wsjtx_flag_panel;
static lv_obj_t *wsjtx_flag_caption;
static uint32_t wsjtx_rendered_revision;
static lv_image_dsc_t wsjtx_profile_descriptor;
static uint8_t *wsjtx_profile_buffer;
static uint32_t wsjtx_profile_rendered_revision;
static char wsjtx_profile_rendered_call[20];
#define APRS_UI_MARKERS 40U
#define APRS_UI_ROWS APRS_FAVORITES_MAX
static aprs_result_t *aprs_ui_result;
static aprs_dashboard_t aprs_dashboard_view;
static bool aprs_map_dragging,aprs_map_drag_moved;
static lv_point_t aprs_map_press;
static int aprs_map_drag_x,aprs_map_drag_y,aprs_map_offset_x,aprs_map_offset_y;
static lv_obj_t *aprs_source_label;
static lv_obj_t *aprs_summary_values[6];
static lv_obj_t *aprs_map_markers[APRS_UI_MARKERS];
static lv_obj_t *aprs_map_marker_dots[APRS_UI_MARKERS];
static lv_obj_t *aprs_map_marker_labels[APRS_UI_MARKERS];
static aprs_marker_view_t aprs_marker_views[APRS_UI_MARKERS];
static lv_obj_t *aprs_traffic_scroll;
static lv_obj_t *aprs_station_rows[APRS_UI_ROWS];
static lv_obj_t *aprs_station_row_labels[APRS_UI_ROWS];
static size_t aprs_station_row_indices[APRS_UI_ROWS];
static lv_obj_t *aprs_filter_buttons[6];
static lv_obj_t *aprs_favorite_button_label;
static lv_obj_t *aprs_trail_plot;
static lv_point_precise_t aprs_trail_points[APRS_TRACK_MAX];
static lv_image_dsc_t aprs_trail_tiles[POTA_MAP_MAX_TILES];
static int aprs_filter_selection;
static lv_image_dsc_t aprs_map_descriptors[POTA_MAP_MAX_TILES];
static lv_obj_t *aprs_map_layer;
static lv_obj_t *aprs_map_loading_label;
static lv_obj_t *aprs_map_scale_label;
static lv_obj_t *aprs_map_coverage_label;
static lv_obj_t *aprs_map_zoom_buttons[3];
static lv_obj_t *aprs_home_marker;
static bool aprs_focus_active;
static double aprs_focus_latitude,aprs_focus_longitude;
static uint8_t aprs_requested_zoom = POTA_MAP_ZOOM;
static uint8_t aprs_fitted_zoom = POTA_MAP_ZOOM;
static aprs_map_feedback_t aprs_map_feedback = APRS_MAP_LOADING;
static bool aprs_map_request_failed;
static uint32_t aprs_map_retry_seconds;
static uint32_t aprs_map_request_tick;
static uint32_t pota_map_request_tick;
static uint8_t pota_requested_zoom=POTA_MAP_ZOOM;
static lv_obj_t *aprs_map_tiles[POTA_MAP_MAX_TILES];
static uint32_t aprs_map_rendered_generation;
static uint32_t aprs_rendered_revision;
static aprs_status_t aprs_rendered_status;
static bool aprs_rendered_connected;
static uint32_t aprs_rendered_tick;
static aprs_station_t aprs_selected_station;
static lv_obj_t *aprs_server_field;
static lv_obj_t *aprs_port_field;
static lv_obj_t *aprs_radius_field;
static lv_obj_t *aprs_expiration_field;
static lv_obj_t *aprs_enabled_switch;
static lv_obj_t *aprs_settings_keyboard;
static lv_obj_t *aprs_settings_status;
static logbook_stats_t *logbook_ui_stats;
static uint32_t logbook_rendered_generation;
static lv_obj_t *logbook_source_label;
static lv_obj_t *logbook_metric_values[5];
static lv_obj_t *logbook_continent_values[LOGBOOK_CONTINENT_COUNT];
static lv_obj_t *logbook_band_label;
static lv_obj_t *logbook_mode_label;
static lv_obj_t *logbook_recent_label;
static lv_obj_t *logbook_search_field;
static lv_obj_t *logbook_search_keyboard;
static lv_obj_t *logbook_search_status_label;
static lv_obj_t *logbook_search_summary_label;
static lv_obj_t *logbook_browser_totals[2];
static lv_obj_t *logbook_search_history_label;
static lv_obj_t *logbook_search_band;
static lv_obj_t *logbook_search_mode;
static lv_obj_t *logbook_search_date;
static logbook_search_result_t *logbook_search_results;
static logbook_query_t logbook_browser_scope;
static logbook_query_t logbook_browser_active_query;
static logbook_query_t logbook_browser_pending_query;
static bool logbook_browser_pending;
static uint32_t logbook_browser_request_serial;
static lv_obj_t *logbook_page_buttons[3];
static lv_obj_t *logbook_browser_columns;
static lv_obj_t *logbook_browser_filter_label;
static bool logbook_browser_filters_visible;
static void submit_logbook_query(logbook_query_t query);
static char logbook_browser_title[64];
static unsigned logbook_browser_initial_date;
static unsigned logbook_metric_selection;
static unsigned logbook_metric_offset;
static lv_obj_t *logbook_profile_panel;
static lv_obj_t *logbook_profile_label;
static char logbook_profile_call[20];
static uint32_t logbook_profile_revision;
static uint8_t *logbook_profile_buffer;
static lv_image_dsc_t logbook_profile_descriptor;
static void refresh_logbook_profile(lv_timer_t *timer);
static void clear_logbook_profile(void);
static void show_logbook_contact(lv_event_t *event);
static lv_obj_t *render_country_flag(lv_obj_t *panel, const char *country);
static uint32_t logbook_search_rendered_revision;
static lv_obj_t *logbook_import_status_label;
static lv_obj_t *logbook_import_detail_label;
static uint32_t logbook_import_rendered_revision;
static lv_obj_t *qrz_logbook_key_field;
static lv_obj_t *qrz_logbook_keyboard;
static lv_obj_t *qrz_logbook_status_label;
static lv_obj_t *qrz_logbook_detail_label;
static lv_obj_t *qrz_logbook_key_count_label;
static lv_obj_t *location_zip_field;
static lv_obj_t *location_unit_dropdown;
static lv_obj_t *location_status_label;
typedef enum { MARITIME_OVERVIEW, MARITIME_DETROIT, MARITIME_MAP,
               MARITIME_FAVORITES, MARITIME_PASSAGES, MARITIME_LOCKS,
               MARITIME_EVENTS, MARITIME_RADIO } maritime_page_t;
typedef struct {
    const char *title;
    const char *detail;
    const char *url;
    const char *facts;
    double min_lat, max_lat, min_lon, max_lon;
    double control_lat, control_lon;
} waterway_resource_t;
static const waterway_resource_t waterway_resources[] = {
    {"SOO LOCKS", "St. Marys River / Lake Superior gateway",
     "https://soowebcams.lre.usace.army.mil/",
     "POE + MACARTHUR CHAMBERS\nUSACE Detroit District  |  Sault Ste. Marie, MI",
     46.35, 46.62, -84.52, -84.15, 46.502, -84.350},
    {"WELLAND CANAL", "Eight-lock Niagara Peninsula corridor",
     "https://greatlakes-seaway.com/en/news-and-information/notices/",
     "LAKE ERIE TO LAKE AMERICA\n~43 km canal  |  Niagara Escarpment transit",
     42.82, 43.32, -79.36, -78.98, 43.151, -79.194},
    {"ST. LAWRENCE SEAWAY", "Lake America to Montreal corridor",
     "https://e-navigation.canada.ca/topics/notices/index-en",
     "BINATIONAL DEEP-DRAFT WATERWAY\nLocks, channels, bridges and traffic control",
     44.65, 45.25, -76.05, -74.30, 44.990, -74.790},
};
static maritime_page_t active_maritime_page;
static lv_obj_t *maritime_count_label;
static lv_obj_t *maritime_closest_label;
static lv_obj_t *maritime_source_label;
static lv_obj_t *maritime_status_lamp;
static lv_obj_t *maritime_map_layer;
static lv_obj_t *maritime_markers[MARITIME_MAX_VESSELS];
static lv_obj_t *maritime_marker_heading_icons[MARITIME_MAX_VESSELS];
static int16_t maritime_marker_x[MARITIME_MAX_VESSELS];
static int16_t maritime_marker_y[MARITIME_MAX_VESSELS];
static uint8_t maritime_marker_state[MARITIME_MAX_VESSELS];
static lv_obj_t *maritime_direction_label;
static lv_obj_t *maritime_roster_label;
static lv_obj_t *maritime_roster_rows[9];
static lv_obj_t *maritime_roster_row_labels[9];
static size_t maritime_roster_indices[9];
static size_t maritime_roster_capacity;
static lv_obj_t *maritime_favorite_buttons[8];
static size_t maritime_favorite_snapshot_indices[8];
static maritime_vessel_t maritime_favorite_dossier[8];
static bool maritime_favorite_dossier_valid[8];
static lv_obj_t *maritime_favorites_status;
static lv_obj_t *vessel_search_status_label;
static lv_obj_t *vessel_search_keyboard;
static lv_obj_t *vessel_search_rows[VESSEL_SEARCH_MAX_RESULTS];
static lv_obj_t *vessel_search_row_labels[VESSEL_SEARCH_MAX_RESULTS];
static vessel_search_result_t vessel_search_snapshot;
static uint32_t vessel_search_version;
static lv_obj_t *passage_count_label;
static lv_obj_t *passage_event_label;
static lv_obj_t *passage_approach_label;
static lv_obj_t *passage_filter_dropdown;
static lv_obj_t *event_center_status_labels[3];
static lv_obj_t *event_center_rows[8];
static lv_obj_t *event_center_row_labels[8];
static lv_obj_t *event_center_pulse_label;
static maritime_vessel_t event_center_dossier[8];
static bool event_center_dossier_valid[8];
static lv_obj_t *passage_event_rows[5];
static lv_obj_t *passage_event_row_labels[5];
static lv_obj_t *passage_approach_rows[4];
static lv_obj_t *passage_approach_row_labels[4];
static size_t passage_event_indices[5];
static size_t passage_approach_indices[4];
static lv_obj_t *maritime_region_dropdown;
static lv_obj_t *maritime_watch_label;
static lv_obj_t *maritime_overview_underway_label;
static lv_obj_t *maritime_overview_fleet_label;
static lv_obj_t *maritime_overview_stats_label;
static lv_obj_t *maritime_overview_waterways_label;
static lv_obj_t *maritime_overview_instrument_values[6];
static lv_obj_t *maritime_overview_instrument_details[6];
static lv_obj_t *maritime_overview_waterway_values[3];
static lv_obj_t *maritime_overview_waterway_details[3];
static lv_obj_t *waterway_count_labels[3];
static lv_obj_t *waterway_detail_labels[3];
static lv_obj_t *waterway_status_lamps[3];
static lv_obj_t *waterway_traffic_label;
static lv_obj_t *waterway_traffic_rows[7];
static lv_obj_t *waterway_traffic_row_labels[7];
static size_t waterway_traffic_indices[7];
/* UI-owned snapshots are large, cold data; keep transport RAM available. */
static maritime_result_t *maritime_latest_storage;
static maritime_snapshot_t *maritime_render_storage;
#define maritime_latest_result (*maritime_latest_storage)
#define maritime_render_snapshot (*maritime_render_storage)
static maritime_vessel_t selected_vessel_snapshot;
static int64_t maritime_rendered_at;
static int64_t maritime_ui_rendered_at;
static lv_obj_t *detroit_camera_image;
static lv_obj_t *detroit_camera_status;
static lv_image_dsc_t detroit_camera_descriptor;
static uint32_t detroit_camera_version;
static lv_obj_t *vessel_track_panel;
static lv_obj_t *vessel_track_summary_label;
static lv_obj_t *vessel_track_chart;
static lv_obj_t *vessel_track_metrics;
static uint16_t vessel_track_range_hours = 6;
static lv_point_precise_t vessel_track_segments[VESSEL_DETAIL_MAX_TRACK][2];
static lv_obj_t *vessel_passage_label;
static lv_obj_t *vessel_camera_button;
static lv_obj_t *vessel_camera_button_label;
static lv_obj_t *vessel_alert_button;
static lv_obj_t *vessel_favorite_button;
static lv_obj_t *vessel_favorite_button_label;
static lv_obj_t *vessel_favorite_star;
static uint32_t vessel_track_mmsi;
static uint32_t vessel_track_version;
static lv_obj_t *sd_status_label;
static solar_observatory_t solar_view;
static parks_observatory_t parks_view;
static logbook_observatory_t book_view;
static lv_obj_t *solar_source_label;
static lv_obj_t *solar_propagation_label;
static lv_obj_t *solar_metrics_label;
static lv_obj_t *solar_scales_label;
static lv_obj_t *solar_bands_label;
static lv_obj_t *solar_station_label;
static lv_obj_t *solar_local_clock_label;
static lv_obj_t *solar_utc_clock_label;
static lv_obj_t *solar_date_label;
static lv_obj_t *solar_metric_value_labels[6];
static lv_obj_t *solar_band_day_labels[10];
static lv_obj_t *solar_band_night_labels[10];
static lv_obj_t *solar_scale_value_labels[3];
static lv_obj_t *solar_scale_detail_labels[3];

static const char *const nfl_teams[] = {
    "Arizona Cardinals", "Atlanta Falcons", "Baltimore Ravens", "Buffalo Bills",
    "Carolina Panthers", "Chicago Bears", "Cincinnati Bengals", "Cleveland Browns",
    "Dallas Cowboys", "Denver Broncos", "Detroit Lions", "Green Bay Packers",
    "Houston Texans", "Indianapolis Colts", "Jacksonville Jaguars", "Kansas City Chiefs",
    "Las Vegas Raiders", "Los Angeles Chargers", "Los Angeles Rams", "Miami Dolphins",
    "Minnesota Vikings", "New England Patriots", "New Orleans Saints", "New York Giants",
    "New York Jets", "Philadelphia Eagles", "Pittsburgh Steelers", "San Francisco 49ers",
    "Seattle Seahawks", "Tampa Bay Buccaneers", "Tennessee Titans", "Washington Commanders"
};
static const char *const nhl_teams[] = {
    "Anaheim Ducks", "Boston Bruins", "Buffalo Sabres", "Calgary Flames",
    "Carolina Hurricanes", "Chicago Blackhawks", "Colorado Avalanche", "Columbus Blue Jackets",
    "Dallas Stars", "Detroit Red Wings", "Edmonton Oilers", "Florida Panthers",
    "Los Angeles Kings", "Minnesota Wild", "Montreal Canadiens", "Nashville Predators",
    "New Jersey Devils", "New York Islanders", "New York Rangers", "Ottawa Senators",
    "Philadelphia Flyers", "Pittsburgh Penguins", "San Jose Sharks", "Seattle Kraken",
    "St. Louis Blues", "Tampa Bay Lightning", "Toronto Maple Leafs", "Utah Mammoth",
    "Vancouver Canucks", "Vegas Golden Knights", "Washington Capitals", "Winnipeg Jets"
};
static const char *const mlb_teams[] = {
    "Arizona Diamondbacks", "Athletics", "Atlanta Braves", "Baltimore Orioles",
    "Boston Red Sox", "Chicago Cubs", "Chicago White Sox", "Cincinnati Reds",
    "Cleveland Guardians", "Colorado Rockies", "Detroit Tigers", "Houston Astros",
    "Kansas City Royals", "Los Angeles Angels", "Los Angeles Dodgers", "Miami Marlins",
    "Milwaukee Brewers", "Minnesota Twins", "New York Mets", "New York Yankees",
    "Philadelphia Phillies", "Pittsburgh Pirates", "San Diego Padres", "San Francisco Giants",
    "Seattle Mariners", "St. Louis Cardinals", "Tampa Bay Rays", "Texas Rangers",
    "Toronto Blue Jays", "Washington Nationals"
};
static const char *const nba_teams[] = {
    "Atlanta Hawks", "Boston Celtics", "Brooklyn Nets", "Charlotte Hornets",
    "Chicago Bulls", "Cleveland Cavaliers", "Dallas Mavericks", "Denver Nuggets",
    "Detroit Pistons", "Golden State Warriors", "Houston Rockets", "Indiana Pacers",
    "LA Clippers", "Los Angeles Lakers", "Memphis Grizzlies", "Miami Heat",
    "Milwaukee Bucks", "Minnesota Timberwolves", "New Orleans Pelicans", "New York Knicks",
    "Oklahoma City Thunder", "Orlando Magic", "Philadelphia 76ers", "Phoenix Suns",
    "Portland Trail Blazers", "Sacramento Kings", "San Antonio Spurs", "Toronto Raptors",
    "Utah Jazz", "Washington Wizards"
};
static const char *const soccer_teams[] = {
    "Atlanta United", "Austin FC", "Charlotte FC", "Chicago Fire", "Columbus Crew",
    "D.C. United", "FC Cincinnati", "Inter Miami", "LA Galaxy", "Los Angeles FC",
    "Minnesota United", "Nashville SC", "New York City FC", "New York Red Bulls",
    "Orlando City", "Philadelphia Union", "Portland Timbers", "Seattle Sounders",
    "Sporting Kansas City", "St. Louis City", "Toronto FC", "Vancouver Whitecaps"
};
static const char *const college_teams[] = {
    "Alabama", "Clemson", "Florida", "Florida State", "Georgia", "LSU",
    "Michigan", "Michigan State", "Notre Dame", "Ohio State", "Oklahoma",
    "Oregon", "Penn State", "Texas", "Texas A&M", "USC", "Washington", "Wisconsin"
};

static const char *const *const team_catalogs[] = {
    nfl_teams, nhl_teams, mlb_teams, nba_teams, soccer_teams, college_teams
};
static const uint8_t team_catalog_counts[] = {32, 32, 30, 30, 22, 18};
static const char *const league_names[] = {"NFL", "NHL", "MLB", "NBA", "MLS", "NCAA"};

static void create_sports_screen(lv_event_t *event);
static void create_teams_screen(lv_event_t *event);
static void create_mission_dashboard(lv_event_t *event);
static void create_ham_dashboard(lv_event_t *event);
static void refresh_ham_overview(lv_timer_t *timer);
static void refresh_mission_overview(lv_timer_t *timer);
static void start_local_logbook(void);
static void show_opportunity_inbox(lv_event_t *event);
static void refresh_grid_opportunities(void);
static void create_signal_reach_dashboard(lv_event_t *event);
static void show_ham_station_settings(lv_event_t *event);
static void show_contact_lookup_settings(lv_event_t *event);
static void save_contact_lookup_settings(lv_event_t *event);
static void create_contact_lookup_placeholder(lv_event_t *event);
static void create_aprs_dashboard(lv_event_t *event);
static void create_logbook_dashboard(lv_event_t *event);
static void create_logbook_search(lv_event_t *event);
static void create_logbook_metric(lv_event_t *event);
static void create_logbook_import(lv_event_t *event);
static void create_qrz_logbook(lv_event_t *event);
static void refresh_logbook_dashboard(lv_timer_t *timer);
static void refresh_aprs_dashboard(lv_timer_t *timer);
static void show_aprs_station_detail(lv_event_t *event);
static void update_aprs_dashboard_objects(void);
static void show_aprs_settings(lv_event_t *event);
static void create_dashboard(lv_event_t *event);
static void create_settings_screen(lv_event_t *event);
static void create_system_health_screen(lv_event_t *event);
static void add_header(const char *step);
static lv_obj_t *add_settings_wifi_button(void);
static void show_location_info(lv_event_t *event);
static void save_location(lv_event_t *event);
static void create_hourly_weather_screen(lv_event_t *event);
static void show_weather_alert(lv_event_t *event);
static void create_maritime_dashboard(lv_event_t *event);
static void create_detroit_river_page(lv_event_t *event);
static void create_vessel_map_page(lv_event_t *event);
static void create_favorite_vessels_page(lv_event_t *event);
static void create_passage_board_page(lv_event_t *event);
static void create_event_center_page(lv_event_t *event);
static void open_event_center_row(lv_event_t *event);
static void open_passage_row(lv_event_t *event);
static void passage_filter_changed(lv_event_t *event);
static void create_locks_page(lv_event_t *event);
static void create_marine_radio_page(lv_event_t *event);
static void show_vessel_details(lv_event_t *event);
static void show_roster_vessel(lv_event_t *event);
static void show_vessel_dossier_record(const maritime_vessel_t *source);
static const char *ais_ship_type_name(uint8_t type);
static void show_waterway_vessel(lv_event_t *event);
static void show_favorite_vessel(lv_event_t *event);
static void show_vessel_search(lv_event_t *event);
static void close_vessel_details(lv_event_t *event);
static void toggle_favorite_vessel(lv_event_t *event);
static void maritime_region_changed(lv_event_t *event);
static void show_detroit_webcam(lv_event_t *event);
static void test_ship_horn(lv_event_t *event);
static void show_maritime_alert_settings(lv_event_t *event);
static void show_gateway_status(lv_event_t *event);
static void show_ais_provider_settings(lv_event_t *event);
static void show_storage_settings(lv_event_t *event);
static void confirm_sd_format(lv_event_t *event);
static void confirm_factory_reset(lv_event_t *event);
static void create_solar_dashboard(lv_event_t *event);
static void show_solar_explanation(lv_event_t *event);
static void close_solar_explanation(lv_event_t *event);
static void create_aircraft_dashboard(lv_event_t *event);
static void create_aircraft_favorites_page(lv_event_t *event);
static void refresh_aircraft_lookup(lv_timer_t *timer);
static void create_pota_dashboard(lv_event_t *event);
static void create_my_pota_dashboard(lv_event_t *event);
static void refresh_pota_dashboard(lv_timer_t *timer);
static void refresh_my_pota_dashboard(lv_timer_t *timer);
static void show_pota_detail(lv_event_t *event);
static void show_pota_profile_metric(lv_event_t *event);
static void pota_frequency_text(const char *raw, char *output, size_t size);
static void create_satellite_dashboard(lv_event_t *event);
static void refresh_satellite_dashboard(lv_timer_t *timer);
static void create_radio_spots_dashboard(lv_event_t *event);
static void refresh_radio_spots_dashboard(lv_timer_t *timer);
static void refresh_contact_lookup(lv_timer_t *timer);
static void refresh_aircraft_dashboard(lv_timer_t *timer);
static void refresh_aircraft_route_label(void);
static void show_aircraft_detail(lv_event_t *event);
static void create_aircraft_track_page(lv_event_t *event);

static void add_track_segment(lv_obj_t *parent, int x1, int y1, int x2, int y2,
                              uint32_t color);
static void toggle_favorite_aircraft(lv_event_t *event);
static void close_aircraft_alias_modal(lv_event_t *event);
static void save_aircraft_alias(lv_event_t *event);
static void remove_aircraft_alias(lv_event_t *event);
static void show_vessel_passage_alert(const maritime_vessel_t *vessel, bool camera_allowed);
static void show_vessel_alert_controls(lv_event_t *event);
static void show_vessel_route_plan(lv_event_t *event);
static void show_vessel_track_page(lv_event_t *event);
static void vessel_track_range_changed(lv_event_t *event);
static void vessel_alert_switch_changed(lv_event_t *event);
static void vessel_alert_lead_changed(lv_event_t *event);
static void show_waterway_detail(lv_event_t *event);
static void show_main_menu(lv_event_t *event);
static void show_maritime_menu(lv_event_t *event);
static void show_ham_menu(lv_event_t *event);
static void render_networks(void);
static void wifi_scan_task(void *argument);
static esp_err_t initialize_wifi(void);
static lv_obj_t *add_label(lv_obj_t *parent, const char *text,
                           const lv_font_t *font, uint32_t color);

static void cancel_wifi_change(lv_event_t *event)
{
    (void)event;
    wifi_scan_screen_active = false;
    selected_ssid[0] = '\0';
    selected_password[0] = '\0';
    create_settings_screen(NULL);
}

static lv_obj_t *add_hamburger(lv_event_cb_t callback)
{
    lv_obj_t *menu = lv_button_create(lv_screen_active());
    lv_obj_set_size(menu, 58, 52); lv_obj_set_pos(menu, 0, 0);
    lv_obj_set_style_bg_opa(menu, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(menu, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(menu, lv_color_hex(0x67D7FF), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(menu, 0, 0);
    lv_obj_set_style_border_width(menu, 0, 0);
    lv_obj_center(add_label(menu, LV_SYMBOL_BARS, &lv_font_montserrat_28, 0xBCEFFF));
    lv_obj_add_event_cb(menu, callback, LV_EVENT_PRESSED, NULL);
    return menu;
}

static lv_obj_t *add_settings_wifi_button(void)
{
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_set_size(button, 58, 52);
    lv_obj_align(button, LV_ALIGN_TOP_RIGHT, 0, -5);
    lv_obj_set_style_bg_opa(button, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x67D7FF), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_border_width(button, 0, 0);
    lv_obj_center(add_label(button, LV_SYMBOL_WIFI, &lv_font_montserrat_28, 0x67D7FF));
    lv_obj_clear_flag(button, LV_OBJ_FLAG_CLICKABLE);
    return button;
}

static void close_drawer(lv_event_t *event)
{
    lv_obj_delete_async(lv_event_get_target_obj(event));
}

static void wake_display(lv_event_t *event)
{
    lv_obj_t *wake_layer = lv_event_get_target_obj(event);
    /* Prepare the complete page while the backlight is still dark.  Without
     * this forced refresh the old contents of one of the DSI frame buffers can
     * be exposed briefly when the backlight comes back on. */
    lv_obj_add_flag(wake_layer, LV_OBJ_FLAG_HIDDEN);
    lv_refr_now(lv_obj_get_display(wake_layer));
    ESP_ERROR_CHECK_WITHOUT_ABORT(bsp_display_backlight_on());
    lv_obj_delete_async(wake_layer);
}

static void turn_off_display(lv_event_t *event)
{
    /* The unified drawer is already deleted before navigation_open dispatches
     * NAV_SLEEP with a null event. Legacy direct-button callers still own an
     * old drawer and retain their existing asynchronous close path. */
    if (event) {
        lv_obj_t *button = lv_event_get_target_obj(event);
        lv_obj_t *panel = lv_obj_get_parent(button);
        lv_obj_t *drawer = lv_obj_get_parent(panel);
        lv_obj_delete_async(drawer);
    }
    lv_obj_t *wake_layer = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(wake_layer);
    lv_obj_set_size(wake_layer, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(wake_layer, 0, 0);
    lv_obj_set_style_bg_color(wake_layer, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(wake_layer, LV_OPA_COVER, 0);
    lv_obj_add_flag(wake_layer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(wake_layer, wake_display, LV_EVENT_PRESSED, NULL);
    lv_obj_move_foreground(wake_layer);
    /* Put a known black frame into every active display path before disabling
     * the lamp.  This also guarantees that wake-up never starts on an
     * unfinished application frame. */
    lv_refr_now(lv_obj_get_display(wake_layer));
    ESP_ERROR_CHECK_WITHOUT_ABORT(bsp_display_backlight_off());
}

static lv_obj_t *drawer_button(lv_obj_t *panel, const char *text, int y,
                               lv_event_cb_t callback, bool active)
{
    lv_obj_t *button = lv_button_create(panel);
    lv_obj_set_size(button, 322, 44); lv_obj_set_pos(button, 0, y);
    lv_obj_set_style_bg_color(button, lv_color_hex(active ? 0x174766 : 0x15243A), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x245A78), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(active ? 0x52D3FF : 0x29415F), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    ui_theme_adopt_control(button);
    lv_obj_t *label = add_label(button, text, &lv_font_montserrat_16,
                                active ? 0x67D7FF : 0xF5F9FF);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_add_event_cb(button, callback, LV_EVENT_SHORT_CLICKED, NULL);
    if(active)lv_obj_add_state(button,LV_STATE_CHECKED);
    return button;
}

static void navigation_drawer_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) != navigation_drawer) return;
    navigation_drawer = NULL;
    stability_diagnostics_set_drawer(false);
}

static lv_obj_t *begin_drawer(const char *section)
{
    if (navigation_drawer) return NULL;
    lv_obj_t *scrim = lv_obj_create(lv_layer_top());
    navigation_drawer = scrim;
    lv_obj_add_event_cb(scrim, navigation_drawer_deleted, LV_EVENT_DELETE, NULL);
    stability_diagnostics_set_drawer(true);
    lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_60, 0);
    lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(scrim, close_drawer, LV_EVENT_PRESSED, NULL);
    lv_obj_t *panel = lv_obj_create(scrim);
    lv_obj_set_size(panel, 382, LV_PCT(100)); lv_obj_set_pos(panel, 0, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(UI_PANEL_SURFACE), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_radius(panel, 0, 0);
    lv_obj_set_style_pad_all(panel, 30, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    ui_theme_panel(panel,30);lv_obj_set_style_radius(panel,0,0);
    add_label(panel, "MISSION CONTROL", &lv_font_montserrat_20, 0x52D3FF);
    lv_obj_t *caption = add_label(panel, section, &lv_font_montserrat_16, 0x71869F);
    lv_obj_set_pos(caption, 0, 38);
    return panel;
}

static lv_obj_t *drawer_links(lv_obj_t *panel)
{
    lv_obj_t *links=lv_obj_create(panel);lv_obj_remove_style_all(links);
    lv_obj_set_pos(links,0,76);lv_obj_set_size(links,322,248);
    lv_obj_set_scroll_dir(links,LV_DIR_VER);lv_obj_set_scrollbar_mode(links,LV_SCROLLBAR_MODE_AUTO);
    return links;
}
static void drawer_common_actions(lv_obj_t *panel)
{
    /* Fixed footer: these actions never disappear below a module list. */
    drawer_button(panel,"MISSION CONTROL",336,create_mission_dashboard,false);
    drawer_button(panel,"SETTINGS",384,create_settings_screen,false);
    drawer_button(panel,"TURN SCREEN OFF",432,turn_off_display,false);
}

static void show_main_menu(lv_event_t *event)
{(void)event;if(navigation_drawer)return;navigation_drawer=ui_navigation_create(navigation_current,navigation_open);if(navigation_drawer){stability_diagnostics_set_drawer(true);lv_obj_add_event_cb(navigation_drawer,navigation_drawer_deleted,LV_EVENT_DELETE,NULL);}}


static void show_ham_menu(lv_event_t *event)
{(void)event;if(navigation_drawer)return;navigation_drawer=ui_navigation_create(navigation_current,navigation_open);if(navigation_drawer){stability_diagnostics_set_drawer(true);lv_obj_add_event_cb(navigation_drawer,navigation_drawer_deleted,LV_EVENT_DELETE,NULL);}}


static void show_maritime_menu(lv_event_t *event)
{(void)event;if(navigation_drawer)return;navigation_drawer=ui_navigation_create(navigation_current,navigation_open);if(navigation_drawer){stability_diagnostics_set_drawer(true);lv_obj_add_event_cb(navigation_drawer,navigation_drawer_deleted,LV_EVENT_DELETE,NULL);}}


/* Retained until fleet/history/camera dependencies can be retired together.
 * This drawer is intentionally not reachable in the phase 1 experience. */
static void __attribute__((unused)) show_legacy_maritime_menu(lv_event_t *event)
{
    (void)event;
    lv_obj_t *panel = begin_drawer("MARITIME");
    if (!panel) return;
    lv_obj_t *links=drawer_links(panel);
    drawer_button(links, "MARITIME OVERVIEW", 0, create_maritime_dashboard,
                  active_maritime_page == MARITIME_OVERVIEW);
    drawer_button(links, "DETROIT RIVER", 48, create_detroit_river_page,
                  active_maritime_page == MARITIME_DETROIT);
    drawer_button(links, "GLOBAL TRAFFIC", 96, create_vessel_map_page,
                  active_maritime_page == MARITIME_MAP);
    drawer_button(links, "FLEET WATCH", 144, create_favorite_vessels_page,
                  active_maritime_page == MARITIME_FAVORITES);
    drawer_button(links, "PASSAGE BOARD", 192, create_passage_board_page,
                  active_maritime_page == MARITIME_PASSAGES);
    drawer_button(links, "EVENT CENTER", 240, create_event_center_page,
                  active_maritime_page == MARITIME_EVENTS);
    drawer_button(links, "LOCKS & WATERWAYS", 288, create_locks_page,
                  active_maritime_page == MARITIME_LOCKS);
    drawer_button(links, "MARINE RADIO", 336, create_marine_radio_page,
                  active_maritime_page == MARITIME_RADIO);
    drawer_common_actions(panel);
}

static lv_obj_t *add_label(lv_obj_t *parent, const char *text,
                           const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static void style_card(lv_obj_t *card)
{
    ui_theme_panel(card,24);
    lv_obj_clear_flag(card,LV_OBJ_FLAG_SCROLLABLE);
}

/* Compact but finger-friendly modal dismissal. Keeping this in the header
 * returns the footer to the content while preserving a 48 px touch target. */
static lv_obj_t *add_modal_close(lv_obj_t *card, lv_event_cb_t callback)
{
    lv_obj_t *button = lv_button_create(card);
    lv_obj_set_size(button, 48, 48);
    lv_obj_align(button, LV_ALIGN_TOP_RIGHT, 2, -8);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x172B40), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xA53D4E), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(0x48647E), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    ui_theme_adopt_control(button);
    lv_obj_t *icon = lv_label_create(button);
    lv_label_set_text(icon, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(icon, lv_color_hex(0xDDEBFA), 0);
    lv_obj_center(icon);
    lv_obj_add_event_cb(button, callback, LV_EVENT_PRESSED, NULL);
    return button;
}

static lv_obj_t *add_modal_action_icon(lv_obj_t *card, const char *symbol,
                                       int right_offset, uint32_t color,
                                       lv_event_cb_t callback, void *user_data)
{
    lv_obj_t *button = lv_button_create(card);
    lv_obj_set_size(button, 48, 48);
    lv_obj_align(button, LV_ALIGN_TOP_RIGHT, right_offset, -8);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x172B40), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x245A78), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(0x48647E), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    ui_theme_adopt_control(button);
    lv_obj_t *icon = add_label(button, symbol, &lv_font_montserrat_20, color);
    lv_obj_center(icon);
    lv_obj_add_event_cb(button, callback, LV_EVENT_PRESSED, user_data);
    return button;
}

static void draw_vector_star_fill(lv_event_t *event)
{
    lv_obj_t *star = lv_event_get_target_obj(event);
    if (!lv_obj_has_state(star, LV_STATE_CHECKED)) return;

    static const lv_point_precise_t points[] = {
        {15, 1}, {19, 10}, {28, 10}, {21, 16}, {24, 28},
        {15, 21}, {6, 28}, {9, 16}, {2, 10}, {11, 10}
    };
    lv_area_t area;
    lv_obj_get_coords(star, &area);
    lv_draw_triangle_dsc_t triangle;
    lv_draw_triangle_dsc_init(&triangle);
    triangle.color = lv_color_hex(0xFFCF5A);
    triangle.opa = LV_OPA_COVER;
    for (size_t i = 0; i < sizeof(points) / sizeof(points[0]); ++i) {
        size_t next = (i + 1) % (sizeof(points) / sizeof(points[0]));
        triangle.p[0] = (lv_point_precise_t){area.x1 + 15, area.y1 + 15};
        triangle.p[1] = (lv_point_precise_t){area.x1 + points[i].x, area.y1 + points[i].y};
        triangle.p[2] = (lv_point_precise_t){area.x1 + points[next].x, area.y1 + points[next].y};
        lv_draw_triangle(lv_event_get_layer(event), &triangle);
    }
}

static lv_obj_t *add_vector_star(lv_obj_t *parent, bool filled)
{
    static lv_point_precise_t points[] = {
        {15, 1}, {19, 10}, {28, 10}, {21, 16}, {24, 28},
        {15, 21}, {6, 28}, {9, 16}, {2, 10}, {11, 10}, {15, 1}
    };
    lv_obj_t *star = lv_line_create(parent);
    lv_line_set_points(star, points, sizeof(points) / sizeof(points[0]));
    lv_obj_set_size(star, 30, 30);
    lv_obj_center(star);
    lv_obj_set_style_line_width(star, 2, 0);
    lv_obj_set_style_line_rounded(star, true, 0);
    lv_obj_set_style_line_color(star, lv_color_hex(0xFFCF5A), 0);
    if (filled) lv_obj_add_state(star, LV_STATE_CHECKED);
    lv_obj_add_event_cb(star, draw_vector_star_fill, LV_EVENT_DRAW_MAIN_BEGIN, NULL);
    return star;
}

static void add_vessel_silhouette(lv_obj_t *parent, const maritime_vessel_t *v,
                                  int x, int y, int width)
{
    vessel_art_class_t vessel_class = vessel_art_classify(v->ship_type, v->length_m);
    lv_obj_t *image = lv_image_create(parent);
    lv_image_set_src(image, vessel_art_image(vessel_class));
    int32_t scale = width * 256 / 360;
    lv_image_set_scale(image, scale);
    lv_obj_set_pos(image, x, y);

    char caption[96];
    snprintf(caption, sizeof(caption), "%s  /  CLASS PROFILE", vessel_art_class_name(vessel_class));
    lv_obj_t *label = add_label(parent, caption, &lv_font_montserrat_14,
                                v->speed_knots >= 1.0f ? 0x39D98A : 0x67D7FF);
    lv_obj_set_pos(label, x, y + (120 * scale / 256) + 2);
}

static lv_obj_t *add_screen_close(lv_event_cb_t callback)
{
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_set_size(button, 48, 48);
    /* Leave the upper-right instrument position for the shared Wi-Fi control. */
    lv_obj_align(button, LV_ALIGN_TOP_RIGHT, -60, -8);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x172B40), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xA53D4E), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(0x48647E), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    ui_theme_adopt_control(button);
    lv_obj_center(add_label(button, LV_SYMBOL_CLOSE, &lv_font_montserrat_20, 0xDDEBFA));
    lv_obj_add_event_cb(button, callback, LV_EVENT_PRESSED, NULL);
    return button;
}

static lv_obj_t *add_status_lamp(lv_obj_t *parent, int x, int y, uint32_t color)
{
    lv_obj_t *lamp = lv_obj_create(parent);
    lv_obj_remove_style_all(lamp);
    lv_obj_set_size(lamp, 10, 10); lv_obj_set_pos(lamp, x, y);
    lv_obj_set_style_radius(lamp, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(lamp, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(lamp, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_color(lamp, lv_color_hex(color), 0);
    lv_obj_set_style_shadow_width(lamp, 9, 0);
    lv_obj_set_style_shadow_opa(lamp, LV_OPA_70, 0);
    return lamp;
}

static void set_status_lamp(lv_obj_t *lamp, uint32_t color)
{
    if (!lamp) return;
    lv_color_t next = lv_color_hex(color);
    if (!lv_color_eq(lv_obj_get_style_bg_color(lamp, LV_PART_MAIN), next))
        lv_obj_set_style_bg_color(lamp, next, 0);
    if (!lv_color_eq(lv_obj_get_style_shadow_color(lamp, LV_PART_MAIN), next))
        lv_obj_set_style_shadow_color(lamp, next, 0);
}

static lv_obj_t *create_nautical_dial(lv_obj_t *parent, int x, int y, int size)
{
    lv_obj_t *dial = lv_obj_create(parent);
    lv_obj_set_size(dial, size, size); lv_obj_set_pos(dial, x, y);
    lv_obj_set_style_radius(dial, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dial, lv_color_hex(0x081522), 0);
    lv_obj_set_style_bg_grad_color(dial, lv_color_hex(0x122B40), 0);
    lv_obj_set_style_bg_grad_dir(dial, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_color(dial, lv_color_hex(0x536A7D), 0);
    lv_obj_set_style_border_width(dial, 4, 0);
    lv_obj_set_style_outline_color(dial, lv_color_hex(0x06101A), 0);
    lv_obj_set_style_outline_width(dial, 5, 0);
    lv_obj_set_style_outline_pad(dial, 1, 0);
    lv_obj_set_style_shadow_color(dial, lv_color_black(), 0);
    lv_obj_set_style_shadow_width(dial, 12, 0);
    lv_obj_set_style_shadow_opa(dial, LV_OPA_60, 0);
    lv_obj_set_style_pad_all(dial, 0, 0);
    lv_obj_clear_flag(dial, LV_OBJ_FLAG_SCROLLABLE);
    float radius = size * 0.42f;
    for (int i = 0; i < 24; ++i) {
        float degrees = i * 15.0f - 90.0f;
        float angle = degrees * (float)M_PI / 180.0f;
        int length = i % 3 == 0 ? 9 : 5;
        lv_obj_t *tick = lv_obj_create(dial); lv_obj_remove_style_all(tick);
        lv_obj_set_size(tick, 2, length);
        lv_obj_set_pos(tick, size / 2 + (int)lroundf(cosf(angle) * radius) - 1,
                       size / 2 + (int)lroundf(sinf(angle) * radius) - length / 2);
        lv_obj_set_style_bg_color(tick, lv_color_hex(i % 3 == 0 ? 0xDDEBFA : 0x71869F), 0);
        lv_obj_set_style_bg_opa(tick, LV_OPA_COVER, 0);
        lv_obj_set_style_transform_rotation(tick, (int32_t)lroundf((degrees + 90.0f) * 10.0f), 0);
    }
    return dial;
}

static uint32_t blend_rgb(uint32_t from, uint32_t to, float amount)
{
    amount = fminf(1.0f, fmaxf(0.0f, amount));
    uint8_t r = (uint8_t)(((from >> 16) & 0xff) +
        (((int)((to >> 16) & 0xff) - (int)((from >> 16) & 0xff)) * amount));
    uint8_t g = (uint8_t)(((from >> 8) & 0xff) +
        (((int)((to >> 8) & 0xff) - (int)((from >> 8) & 0xff)) * amount));
    uint8_t b = (uint8_t)((from & 0xff) +
        (((int)(to & 0xff) - (int)(from & 0xff)) * amount));
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

static uint32_t temperature_color(float fahrenheit)
{
    if (fahrenheit <= 32.0f) return blend_rgb(0x397BFF, 0x4EDBFF, (fahrenheit + 20.0f) / 52.0f);
    if (fahrenheit <= 70.0f) return blend_rgb(0x4EDBFF, 0x65E6A8, (fahrenheit - 32.0f) / 38.0f);
    if (fahrenheit <= 90.0f) return blend_rgb(0x65E6A8, 0xFFB84D, (fahrenheit - 70.0f) / 20.0f);
    return blend_rgb(0xFFB84D, 0xFF5263, (fahrenheit - 90.0f) / 30.0f);
}

static int display_temperature(float fahrenheit)
{
    return (int)lroundf(app_state.use_fahrenheit ? fahrenheit : (fahrenheit - 32.0f) / 1.8f);
}

static double normalize_degrees(double value)
{
    while (value < 0) value += 360.0;
    while (value >= 360.0) value -= 360.0;
    return value;
}

static double solar_event_hour(int day_of_year, double latitude, double longitude,
                               bool sunrise, int utc_offset)
{
    double longitude_hour = longitude / 15.0;
    double approximate = day_of_year +
        ((sunrise ? 6.0 : 18.0) - longitude_hour) / 24.0;
    double mean_anomaly = 0.9856 * approximate - 3.289;
    double longitude_sun = normalize_degrees(mean_anomaly +
        1.916 * sin(mean_anomaly * M_PI / 180.0) +
        0.020 * sin(2.0 * mean_anomaly * M_PI / 180.0) + 282.634);
    double right_ascension = normalize_degrees(atan(0.91764 *
        tan(longitude_sun * M_PI / 180.0)) * 180.0 / M_PI);
    right_ascension += floor(longitude_sun / 90.0) * 90.0 -
                       floor(right_ascension / 90.0) * 90.0;
    right_ascension /= 15.0;
    double sin_declination = 0.39782 * sin(longitude_sun * M_PI / 180.0);
    double cos_declination = cos(asin(sin_declination));
    double cos_hour = (cos(90.833 * M_PI / 180.0) - sin_declination *
        sin(latitude * M_PI / 180.0)) /
        (cos_declination * cos(latitude * M_PI / 180.0));
    if (cos_hour < -1.0 || cos_hour > 1.0) return NAN;
    double hour_angle = (sunrise ? 360.0 - acos(cos_hour) * 180.0 / M_PI :
                         acos(cos_hour) * 180.0 / M_PI) / 15.0;
    double utc = hour_angle + right_ascension - 0.06571 * approximate -
                 6.622 - longitude_hour;
    double local = fmod(utc + utc_offset + 24.0, 24.0);
    return local;
}

static void format_hour(double hour, char *output, size_t size)
{
    if (!isfinite(hour)) { strlcpy(output, "--:--", size); return; }
    int minutes = (int)lround(hour * 60.0) % (24 * 60);
    int display_hour = (minutes / 60) % 12;
    if (!display_hour) display_hour = 12;
    snprintf(output, size, "%d:%02d %s", display_hour, minutes % 60,
             minutes < 12 * 60 ? "AM" : "PM");
}

static void format_cached_source(const char *source, int64_t timestamp,
                                 char *output, size_t size)
{
    if (timestamp <= 0) {
        snprintf(output, size, "%s  /  CACHED", source);
        return;
    }
    time_t value = timestamp;
    struct tm local;
    char when[32] = "--";
    if (localtime_r(&value, &local)) strftime(when, sizeof(when), "%b %d  %I:%M %p", &local);
    snprintf(output, size, "%s  /  CACHED - %s", source, when);
}

static const char *moon_phase_name(time_t now)
{
    const double lunar_days = 29.53058867;
    double age = fmod((difftime(now, 947182440) / 86400.0), lunar_days);
    if (age < 0) age += lunar_days;
    int phase = (int)floor((age / lunar_days) * 8.0 + 0.5) & 7;
    static const char *const names[] = {"NEW MOON", "WAXING CRESCENT",
        "FIRST QUARTER", "WAXING GIBBOUS", "FULL MOON", "WANING GIBBOUS",
        "LAST QUARTER", "WANING CRESCENT"};
    return names[phase];
}

static void prepare_screen(void)
{
    if(spotting_contact_active){wsjtx_service_release_profile();spotting_contact_active=false;}
    ui_theme_install(lv_display_get_default());
    ham_overview_reset();
    stability_diagnostics_set_ui_page(UI_PAGE_OTHER);
    pota_map_lease_t *previous_pota_lease = pota_tile_lease;
    pota_map_lease_t *previous_aprs_lease = aprs_tile_lease;
    pota_tile_lease = NULL;
    aprs_tile_lease = NULL;
    clear_logbook_profile();
    if (wsjtx_profile_buffer) {
        lv_image_cache_drop(&wsjtx_profile_descriptor);
        lv_image_header_cache_drop(&wsjtx_profile_descriptor);
        free(wsjtx_profile_buffer);
        wsjtx_profile_buffer = NULL;
        memset(&wsjtx_profile_descriptor, 0, sizeof(wsjtx_profile_descriptor));
    }
    wsjtx_profile_rendered_revision = 0;
    wsjtx_profile_rendered_call[0] = 0;
    system_health_memory_label = NULL;
    system_health_services_label = NULL;
    dashboard_score_label = NULL;
    dashboard_story_label = NULL;
    dashboard_feed_label = NULL;
    weather_temperature_label = NULL;
    weather_condition_label = NULL;
    weather_wind_label = NULL;
    weather_humidity_label = NULL;
    weather_forecast_label = NULL;
    weather_tomorrow_label = NULL;
    weather_alert_label = NULL;
    weather_today_icon = NULL;
    weather_tomorrow_icon = NULL;
    weather_source_label = NULL;
    weather_status_lamp = NULL;
    weather_gust_label = NULL;
    weather_aqi_label = NULL;
    weather_local_clock_label = NULL;
    weather_utc_clock_label = NULL;
    weather_date_label = NULL;
    weather_current_icon = NULL;
    weather_aqi_caption = NULL;
    weather_rendered_at = 0;
    memset(&weather_view,0,sizeof(weather_view));
    pota_source_label = NULL;
    pota_plot = NULL;
    pota_map_layer = NULL;
    pota_map_loading_label = NULL;
    pota_map_ready = false;pota_map_styled=false;
    memset(&pota_rendered_map, 0, sizeof(pota_rendered_map));
    pota_map_rendered_generation = 0;
    memset(pota_map_tiles, 0, sizeof(pota_map_tiles));
    memset(pota_range_rings, 0, sizeof(pota_range_rings));
    memset(pota_range_labels, 0, sizeof(pota_range_labels));
    pota_attribution = NULL;
    pota_park_list = NULL;
    pota_empty_label = NULL;
    pota_detail_open = false;
    pota_rendered_revision = 0;
    memset(pota_stat_values, 0, sizeof(pota_stat_values));
    memset(pota_park_rows, 0, sizeof(pota_park_rows));
    memset(pota_park_row_labels, 0, sizeof(pota_park_row_labels));
    memset(pota_markers, 0, sizeof(pota_markers));
    memset(pota_marker_dots, 0, sizeof(pota_marker_dots));
    memset(pota_marker_labels, 0, sizeof(pota_marker_labels));
    my_pota_source_label = NULL;
    memset(&my_pota_view,0,sizeof(my_pota_view));
    memset(my_pota_dx_labels,0,sizeof(my_pota_dx_labels));
    my_pota_account_note=NULL;
    radio_matching_total = NULL;
    for (size_t i = 0; i < POTA_MAP_MAX_TILES; ++i) {
        lv_image_cache_drop(&pota_map_descriptors[i]);
        lv_image_header_cache_drop(&pota_map_descriptors[i]);
        memset(&pota_map_descriptors[i], 0, sizeof(pota_map_descriptors[i]));
    }
    satellite_source_label = NULL;
    memset(&satellite_panel,0,sizeof(satellite_panel));
    satellite_rendered_at = 0;
    satellite_dossier_catalog=0;
    satellite_dossier_status=NULL;
    memset(&satellite_dossier_view,0,sizeof(satellite_dossier_view));
    memset(satellite_row_catalog,0,sizeof(satellite_row_catalog));
    radio_spots_source_label = NULL;
    memset(radio_band_bars, 0, sizeof(radio_band_bars));
    memset(radio_band_counts, 0, sizeof(radio_band_counts));
    memset(radio_band_farthest, 0, sizeof(radio_band_farthest));
    radio_spots_summary_label = NULL;
    radio_spots_rendered_at = 0;
    signal_reach_source_label = NULL;
    signal_reach_receiver_label = NULL;
    memset(&signal_reach_view,0,sizeof(signal_reach_view));
    memset(signal_reach_region_values, 0, sizeof(signal_reach_region_values));
    signal_reach_refresh_label = NULL;
    signal_reach_list_label = NULL;
    signal_reach_list_scroll = NULL;
    memset(signal_reach_list_rows, 0, sizeof(signal_reach_list_rows));
    signal_reach_empty_label = NULL;
    signal_reach_map_overlay = NULL;
    signal_reach_rendered_at = 0;
    ham_callsign_field = NULL;
    ham_grid_field = NULL;
    ham_callsign_keyboard = NULL;
    ham_callsign_status = NULL;
    contact_group_field = NULL;
    contact_port_field = NULL;
    contact_provider_dropdown = NULL;
    contact_username_field = NULL;
    contact_password_field = NULL;
    contact_settings_keyboard = NULL;
    contact_settings_status = NULL;
    wsjtx_listener_label = NULL;
    wsjtx_call_label = NULL;
    wsjtx_state_label = NULL;
    wsjtx_radio_label = NULL;
    wsjtx_path_label = NULL;
    wsjtx_station_label = NULL;
    wsjtx_intelligence_label = NULL;
    contact_history_label=NULL;contact_logged_total=contact_confirmed_total=NULL;memset(&contact_editorial_view,0,sizeof(contact_editorial_view));
    contact_name_label=contact_country_label=contact_qso_list_label=NULL;
    contact_country_flag_panel=NULL;
    contact_city_label=contact_state_dot=NULL;memset(contact_radio_values,0,sizeof(contact_radio_values));
    contact_history_displayed_call[0]=0;contact_history_saved_scroll=0;contact_history_restore_scroll=false;contact_qso_scroll=NULL;
    memset(contact_qso_rows,0,sizeof(contact_qso_rows));memset(contact_qso_dates,0,sizeof(contact_qso_dates));memset(contact_qso_details,0,sizeof(contact_qso_details));memset(contact_qso_reports,0,sizeof(contact_qso_reports));
    /* Keep the independent local history request across page visits. Its key
     * is the selected call and local logbook generation, not radio state. */
    wsjtx_flag_panel = NULL;
    wsjtx_flag_caption = NULL;
    wsjtx_rendered_revision = UINT32_MAX;
    aprs_source_label = NULL;
    aprs_map_layer = NULL;
    aprs_map_loading_label = NULL;
    aprs_map_scale_label = NULL;
    aprs_map_coverage_label = NULL;
    memset(aprs_map_zoom_buttons, 0, sizeof(aprs_map_zoom_buttons));
    aprs_map_request_tick = 0;
    aprs_map_feedback = APRS_MAP_LOADING;
    aprs_map_request_failed = false;
    aprs_map_retry_seconds = 0;
    pota_map_request_tick = 0;
    memset(aprs_map_tiles, 0, sizeof(aprs_map_tiles));
    memset(aprs_summary_values, 0, sizeof(aprs_summary_values));
    aprs_home_marker=NULL;
    memset(aprs_map_markers, 0, sizeof(aprs_map_markers));
    memset(aprs_map_marker_dots, 0, sizeof(aprs_map_marker_dots));
    memset(aprs_map_marker_labels, 0, sizeof(aprs_map_marker_labels));
    memset(aprs_marker_views, 0, sizeof(aprs_marker_views));
    aprs_traffic_scroll = NULL;
    memset(aprs_station_rows, 0, sizeof(aprs_station_rows));
    memset(aprs_station_row_labels, 0, sizeof(aprs_station_row_labels));
    for (size_t i = 0; i < APRS_UI_ROWS; ++i) aprs_station_row_indices[i] = SIZE_MAX;
    memset(aprs_filter_buttons, 0, sizeof(aprs_filter_buttons));
    for (size_t i = 0; i < POTA_MAP_MAX_TILES; ++i) {
        lv_image_cache_drop(&aprs_map_descriptors[i]);
        lv_image_header_cache_drop(&aprs_map_descriptors[i]);
        memset(&aprs_map_descriptors[i], 0, sizeof(aprs_map_descriptors[i]));
    }
    memset(&aprs_rendered_map, 0, sizeof(aprs_rendered_map));
    aprs_rendered_revision = UINT32_MAX;
    aprs_rendered_status = APRS_IDLE;
    aprs_rendered_connected = false;
    aprs_rendered_tick = 0;
    aprs_server_field = NULL;
    aprs_port_field = NULL;
    aprs_radius_field = NULL;
    aprs_expiration_field = NULL;
    aprs_enabled_switch = NULL;
    aprs_settings_keyboard = NULL;
    aprs_settings_status = NULL;
    logbook_source_label = NULL;
    memset(logbook_metric_values, 0, sizeof(logbook_metric_values));
    memset(logbook_continent_values, 0, sizeof(logbook_continent_values));
    logbook_band_label = NULL;
    logbook_mode_label = NULL;
    logbook_recent_label = NULL;
    logbook_search_field = NULL;
    logbook_search_keyboard = NULL;
    logbook_search_status_label = NULL;
    logbook_search_summary_label = NULL;
    logbook_search_history_label = NULL;
    logbook_search_band = NULL;
    logbook_search_mode = NULL;
    logbook_search_date = NULL;
    logbook_browser_columns = NULL;
    logbook_browser_filter_label = NULL;
    memset(logbook_page_buttons, 0, sizeof(logbook_page_buttons));
    logbook_import_status_label = NULL;
    logbook_import_detail_label = NULL;
    qrz_logbook_key_field = NULL;
    qrz_logbook_keyboard = NULL;
    qrz_logbook_status_label = NULL;
    qrz_logbook_detail_label = NULL;
    qrz_logbook_key_count_label = NULL;
    location_zip_field = NULL;
    location_unit_dropdown = NULL;
    location_status_label = NULL;
    maritime_count_label = NULL;
    maritime_closest_label = NULL;
    maritime_source_label = NULL;
    maritime_status_lamp = NULL;
    maritime_map_layer = NULL;
    memset(maritime_markers, 0, sizeof(maritime_markers));
    memset(maritime_marker_heading_icons, 0, sizeof(maritime_marker_heading_icons));
    memset(maritime_marker_state, 0, sizeof(maritime_marker_state));
    maritime_direction_label = NULL;
    maritime_roster_label = NULL;
    memset(maritime_roster_rows, 0, sizeof(maritime_roster_rows));
    memset(maritime_roster_row_labels, 0, sizeof(maritime_roster_row_labels));
    for (size_t i = 0; i < 9; ++i) maritime_roster_indices[i] = SIZE_MAX;
    maritime_roster_capacity = 0;
    maritime_favorites_status = NULL;
    vessel_search_status_label = NULL;
    vessel_search_keyboard = NULL;
    memset(vessel_search_rows, 0, sizeof(vessel_search_rows));
    memset(vessel_search_row_labels, 0, sizeof(vessel_search_row_labels));
    passage_count_label = NULL;
    passage_event_label = NULL;
    passage_approach_label = NULL;
    passage_filter_dropdown = NULL;
    memset(event_center_status_labels, 0, sizeof(event_center_status_labels));
    memset(event_center_rows, 0, sizeof(event_center_rows));
    memset(event_center_row_labels, 0, sizeof(event_center_row_labels));
    event_center_pulse_label = NULL;
    memset(event_center_dossier_valid, 0, sizeof(event_center_dossier_valid));
    memset(passage_event_rows, 0, sizeof(passage_event_rows));
    memset(passage_event_row_labels, 0, sizeof(passage_event_row_labels));
    memset(passage_approach_rows, 0, sizeof(passage_approach_rows));
    memset(passage_approach_row_labels, 0, sizeof(passage_approach_row_labels));
    for (size_t i = 0; i < 5; ++i) passage_event_indices[i] = SIZE_MAX;
    for (size_t i = 0; i < 4; ++i) passage_approach_indices[i] = SIZE_MAX;
    maritime_region_dropdown = NULL;
    maritime_watch_label = NULL;
    maritime_overview_underway_label = NULL;
    maritime_overview_fleet_label = NULL;
    maritime_overview_stats_label = NULL;
    maritime_overview_waterways_label = NULL;
    memset(maritime_overview_instrument_values, 0, sizeof(maritime_overview_instrument_values));
    memset(maritime_overview_instrument_details, 0, sizeof(maritime_overview_instrument_details));
    memset(maritime_overview_waterway_values, 0, sizeof(maritime_overview_waterway_values));
    memset(maritime_overview_waterway_details, 0, sizeof(maritime_overview_waterway_details));
    memset(waterway_count_labels, 0, sizeof(waterway_count_labels));
    memset(waterway_detail_labels, 0, sizeof(waterway_detail_labels));
    memset(waterway_status_lamps, 0, sizeof(waterway_status_lamps));
    waterway_traffic_label = NULL;
    vessel_track_panel = NULL; vessel_track_summary_label = NULL; vessel_passage_label = NULL;
    vessel_camera_button = NULL; vessel_camera_button_label = NULL;
    vessel_alert_button = NULL; vessel_favorite_button = NULL;
    vessel_favorite_button_label = NULL;
    vessel_favorite_star = NULL;
    sd_status_label = NULL;
    memset(&solar_view,0,sizeof(solar_view));
    memset(&parks_view,0,sizeof(parks_view));
    memset(&book_view,0,sizeof(book_view));
    solar_source_label = NULL;
    solar_propagation_label = NULL;
    solar_metrics_label = NULL;
    solar_scales_label = NULL;
    solar_bands_label = NULL;
    solar_station_label = NULL;
    solar_local_clock_label = NULL;
    solar_utc_clock_label = NULL;
    solar_date_label = NULL;
    solar_rendered_at = 0;
    memset(solar_metric_value_labels, 0, sizeof(solar_metric_value_labels));
    memset(solar_band_day_labels, 0, sizeof(solar_band_day_labels));
    memset(solar_band_night_labels, 0, sizeof(solar_band_night_labels));
    memset(solar_scale_value_labels, 0, sizeof(solar_scale_value_labels));
    memset(solar_scale_detail_labels, 0, sizeof(solar_scale_detail_labels));
    aircraft_source_label = NULL;
    aircraft_count_label = NULL;
    aircraft_nearest_label = NULL;
    aircraft_nearest_detail_label = NULL;
    aircraft_roster_label = NULL;
    aircraft_scope = NULL;
    aircraft_traffic_list = NULL;
    aircraft_rendered_revision = 0;
    aircraft_view_dirty = true;
    aircraft_detail_open = false;
    aircraft_route_label = NULL;
    memset(&aircraft_dossier_view,0,sizeof(aircraft_dossier_view));
    memset(aircraft_marker_views, 0, sizeof(aircraft_marker_views));
    memset(aircraft_row_views, 0, sizeof(aircraft_row_views));
    aircraft_search_field = NULL;
    aircraft_friendly_field = NULL;
    aircraft_search_keyboard = NULL;
    aircraft_lookup_status_label = NULL;
    aircraft_lookup_detail_label = NULL;
    aircraft_lookup_favorite_button = NULL;
    aircraft_alias_field = NULL;
    aircraft_alias_star = NULL;
    vessel_track_mmsi = 0; vessel_track_version = 0;
    memset(waterway_traffic_rows, 0, sizeof(waterway_traffic_rows));
    memset(waterway_traffic_row_labels, 0, sizeof(waterway_traffic_row_labels));
    for (size_t i = 0; i < 7; ++i) waterway_traffic_indices[i] = SIZE_MAX;
    memset(maritime_favorite_buttons, 0, sizeof(maritime_favorite_buttons));
    memset(maritime_favorite_dossier_valid, 0, sizeof(maritime_favorite_dossier_valid));
    maritime_rendered_at = 0;
    maritime_ui_rendered_at = 0;
    /* Context drawers live on LVGL's top layer so they cover the screen's
     * padded content area. Remove any drawer when navigating to a new page. */
    lv_obj_clean(lv_layer_top());

    /* Build each page on a fresh, already-opaque root rather than clearing the
     * root which is currently being scanned out.  With the DSI triple-partial
     * renderer, cleaning the visible root could leave a bright or incomplete
     * frame in one buffer until the next redraw.  Loading a dark root first is
     * effectively an atomic page swap; the caller then populates the new
     * active screen before LVGL's next render pass. */
    lv_obj_t *screen = lv_obj_create(NULL);
    ui_theme_page(screen);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 28, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_screen_load_anim(screen, LV_SCREEN_LOAD_ANIM_NONE, 0, 0, true);
    /* LVGL's zero-duration load synchronously deletes the old root. Keep
     * compressed tile bytes alive until its images and decode caches are gone. */
    pota_service_release_map(previous_pota_lease);
    pota_service_release_map(previous_aprs_lease);
    aprs_map_style_pause();
}

static system_health_panel_t health_panel;
static void refresh_system_health(lv_timer_t *timer)
{
    (void)timer;
    if(!system_health_memory_label)return;
    system_health_snapshot_t snapshot;
    if(system_health_copy(&snapshot)){
        snapshot.max_delay=stability_diagnostics_max_ui_delay_ms();
        stability_diagnostics_recent(snapshot.trend,&snapshot.samples);
        system_health_update(&health_panel,&snapshot);
    }
}
static void create_system_health_screen(lv_event_t *event)
{
    (void)event;navigation_current=NAV_HEALTH;prepare_screen();
    system_health_create(&health_panel,show_main_menu,create_settings_screen);
    system_health_memory_label=health_panel.uptime;
    if(!system_health_collect_start())lv_label_set_text(health_panel.footer,"DIAGNOSTICS WORKER UNAVAILABLE");
    refresh_system_health(NULL);
}

static void add_header(const char *step)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_t *brand = add_label(screen, "MISSION CONTROL",
                                &lv_font_montserrat_20, 0x52D3FF);
    lv_obj_align(brand, LV_ALIGN_TOP_LEFT, 4, 0);
    lv_obj_t *step_label = add_label(screen, step,
                                     &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_align(step_label, LV_ALIGN_TOP_MID, 90, 3);
    add_settings_wifi_button();
}

static void update_selection_status(const char *noun, uint32_t mask)
{
    unsigned count = __builtin_popcount(mask);
    char text[128];
    snprintf(text, sizeof(text), "%u %s%s selected", count, noun,
             count == 1 ? "" : "s");
    lv_label_set_text(selection_status, text);
    lv_obj_set_style_text_color(selection_status,
        count ? lv_color_hex(0x39D98A) : lv_color_hex(0x91A4BC), 0);
}

static void sport_toggled(lv_event_t *event)
{
    unsigned index = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    lv_obj_t *button = lv_event_get_target_obj(event);
    if (lv_obj_has_state(button, LV_STATE_CHECKED)) selected_sports |= 1U << index;
    else selected_sports &= ~(1U << index);
    update_selection_status("sport", selected_sports);
}

static void team_toggled(lv_event_t *event)
{
    unsigned index = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    lv_obj_t *button = lv_event_get_target_obj(event);
    if (lv_obj_has_state(button, LV_STATE_CHECKED)) league_team_masks[current_league] |= 1U << index;
    else league_team_masks[current_league] &= ~(1U << index);
    uint32_t total = 0;
    for (unsigned i = 0; i < 6; ++i) total += __builtin_popcount(league_team_masks[i]);
    char text[64];
    snprintf(text, sizeof(text), "%lu favorite team%s selected",
             (unsigned long)total, total == 1 ? "" : "s");
    lv_label_set_text(selection_status, text);
    lv_obj_set_style_text_color(selection_status,
        total ? lv_color_hex(0x39D98A) : lv_color_hex(0x91A4BC), 0);
}

static lv_obj_t *selection_card(const char *title, const char *subtitle,
                                int x, int y, bool checked)
{
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_set_size(button, 300, 145);
    lv_obj_set_pos(button, x, y);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x15243A), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x174766), LV_STATE_CHECKED);
    lv_obj_set_style_border_color(button, lv_color_hex(0x29415F), 0);
    lv_obj_set_style_border_color(button, lv_color_hex(0x52D3FF), LV_STATE_CHECKED);
    lv_obj_set_style_border_width(button, 2, 0);
    lv_obj_set_style_radius(button, 18, 0);
    if (checked) lv_obj_add_state(button, LV_STATE_CHECKED);
    ui_theme_adopt_control(button);
    lv_obj_t *name = add_label(button, title, &lv_font_montserrat_20, 0xF5F9FF);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, 5, 12);
    ui_theme_adopt_control(button);
    lv_obj_t *detail = add_label(button, subtitle, &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_align(detail, LV_ALIGN_BOTTOM_LEFT, 5, -12);
    return button;
}

static void add_continue_button(const char *text, lv_event_cb_t callback)
{
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_set_size(button, 255, 58);
    lv_obj_align(button, LV_ALIGN_BOTTOM_RIGHT, -4, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xFF6B35), 0);
    lv_obj_set_style_radius(button, 18, 0);
    lv_obj_t *label = add_label(button, text, &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(label);
    lv_obj_add_event_cb(button, callback, LV_EVENT_PRESSED, NULL);
}

static void create_sports_screen(lv_event_t *event)
{
    (void)event;
    prepare_screen();
    add_header("STEP 2 OF 3  /  SPORTS");
    lv_obj_t *heading = add_label(lv_screen_active(), "What do you follow?",
                                  &lv_font_montserrat_32, 0xF5F9FF);
    lv_obj_set_pos(heading, 4, 55);
    lv_obj_t *sub = add_label(lv_screen_active(),
        "Pick as many as you like. You can change these later.",
        &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_set_pos(sub, 4, 100);
    const char *names[] = {"FOOTBALL", "HOCKEY", "BASEBALL",
                           "BASKETBALL", "SOCCER", "COLLEGE SPORTS"};
    const char *details[] = {"NFL", "NHL", "MLB", "NBA / WNBA",
                             "MLS / NWSL", "NCAA"};
    for (unsigned i = 0; i < 6; ++i) {
        lv_obj_t *card = selection_card(names[i], details[i],
            (i % 3) * 324, 140 + (i / 3) * 160,
            (selected_sports & (1U << i)) != 0);
        lv_obj_add_event_cb(card, sport_toggled, LV_EVENT_VALUE_CHANGED,
                            (void *)(uintptr_t)i);
    }
    selection_status = add_label(lv_screen_active(), "0 sports selected",
                                  &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_align(selection_status, LV_ALIGN_BOTTOM_LEFT, 4, -18);
    update_selection_status("sport", selected_sports);
    add_continue_button("CONTINUE TO TEAMS", create_teams_screen);
}

static void render_team_grid(void)
{
    lv_obj_clean(team_grid);
    const char *const *teams = team_catalogs[current_league];
    unsigned count = team_catalog_counts[current_league];
    for (unsigned i = 0; i < count; ++i) {
        lv_obj_t *button = lv_button_create(team_grid);
        lv_obj_set_size(button, 440, 58);
        lv_obj_set_pos(button, (i % 2) * 454, (i / 2) * 68);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CHECKABLE);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x15243A), 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x174766), LV_STATE_CHECKED);
        lv_obj_set_style_border_color(button, lv_color_hex(0x29415F), 0);
        lv_obj_set_style_border_color(button, lv_color_hex(0x52D3FF), LV_STATE_CHECKED);
        lv_obj_set_style_border_width(button, 2, 0);
        lv_obj_set_style_radius(button, 12, 0);
        if (league_team_masks[current_league] & (1U << i))
            lv_obj_add_state(button, LV_STATE_CHECKED);
        ui_theme_adopt_control(button);
        lv_obj_t *label = add_label(button, teams[i], &lv_font_montserrat_16, 0xF5F9FF);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 8, 0);
        lv_obj_add_event_cb(button, team_toggled, LV_EVENT_VALUE_CHANGED,
                            (void *)(uintptr_t)i);
    }
    lv_obj_set_height(team_grid, 330);
    lv_obj_set_scroll_dir(team_grid, LV_DIR_VER);
}

static void league_changed(lv_event_t *event)
{
    (void)event;
    char selected[12];
    lv_dropdown_get_selected_str(league_dropdown, selected, sizeof(selected));
    for (unsigned i = 0; i < 6; ++i) {
        if (strcmp(selected, league_names[i]) == 0) {
            current_league = i;
            break;
        }
    }
    render_team_grid();
}

static void create_teams_screen(lv_event_t *event)
{
    (void)event;
    if (!selected_sports) return;
    app_state.sports_mask = selected_sports;
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
    prepare_screen();
    add_header("STEP 3 OF 3  /  TEAMS");
    lv_obj_t *heading = add_label(lv_screen_active(), "Pick every team you follow",
                                  &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(heading, 4, 52);

    char options[48] = "";
    current_league = 0;
    bool first = true;
    for (unsigned i = 0; i < 6; ++i) {
        if (selected_sports & (1U << i)) {
            if (first) current_league = i;
            if (!first) strlcat(options, "\n", sizeof(options));
            strlcat(options, league_names[i], sizeof(options));
            first = false;
        }
    }
    league_dropdown = lv_dropdown_create(lv_screen_active());
    lv_obj_set_size(league_dropdown, 210, 54);
    lv_obj_set_pos(league_dropdown, 0, 102);
    lv_dropdown_set_options(league_dropdown, options);
    lv_obj_set_style_text_font(league_dropdown, &lv_font_montserrat_16, 0);
    lv_obj_add_event_cb(league_dropdown, league_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *hint = add_label(lv_screen_active(),
        "Choose a league, then select multiple teams. Scroll for the full list.",
        &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_set_pos(hint, 235, 118);

    team_grid = lv_obj_create(lv_screen_active());
    lv_obj_set_size(team_grid, 968, 330);
    lv_obj_set_pos(team_grid, 0, 168);
    lv_obj_set_style_bg_opa(team_grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(team_grid, 0, 0);
    lv_obj_set_style_pad_all(team_grid, 5, 0);
    render_team_grid();

    selection_status = add_label(lv_screen_active(), "0 favorite teams selected",
                                  &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_align(selection_status, LV_ALIGN_BOTTOM_LEFT, 4, -18);
    uint32_t total = 0;
    for (unsigned i = 0; i < 6; ++i) total += __builtin_popcount(league_team_masks[i]);
    char status[64];
    snprintf(status, sizeof(status), "%lu favorite team%s selected",
             (unsigned long)total, total == 1 ? "" : "s");
    lv_label_set_text(selection_status, status);
    add_continue_button("FINISH SETUP", create_mission_dashboard);
}

static lv_obj_t *maritime_card(const char *title, const char *value,
                               const char *detail, int x, int y, int width)
{
    lv_obj_t *card = lv_obj_create(lv_screen_active());
    lv_obj_set_size(card, width, 145); lv_obj_set_pos(card, x, y);
    style_card(card);
    add_label(card, title, &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *main_value = add_label(card, value, &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(main_value, 0, 42);
    lv_obj_t *copy = add_label(card, detail, &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_set_pos(copy, 0, 86);
    add_status_lamp(card, width - 58, 1, 0x3F6D8F);
    return card;
}

static void build_vessel_roster(lv_obj_t *parent, size_t capacity, int row_height)
{
    maritime_roster_capacity = capacity > 9 ? 9 : capacity;
    for (size_t i = 0; i < maritime_roster_capacity; ++i) {
        lv_obj_t *row = lv_button_create(parent);
        maritime_roster_rows[i] = row;
        maritime_roster_indices[i] = SIZE_MAX;
        lv_obj_set_size(row, LV_PCT(100), row_height - 3);
        lv_obj_set_pos(row, 0, 34 + (int)i * row_height);
        lv_obj_set_style_bg_color(row, lv_color_hex(i % 2 ? 0x10263B : 0x0D2133), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x176B87), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_radius(row, 6, 0);
        lv_obj_set_style_pad_all(row, 5, 0);
        lv_obj_set_style_shadow_width(row, 0, 0);
        ui_theme_adopt_panel(row);
        maritime_roster_row_labels[i] = add_label(row, "", &lv_font_montserrat_14, 0xD6E7F5);
        lv_obj_align(maritime_roster_row_labels[i], LV_ALIGN_LEFT_MID, 2, 0);
        lv_obj_add_event_cb(row, show_roster_vessel, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)i);
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }
}

static void add_maritime_header(const char *title, const char *status)
{
    add_hamburger(show_maritime_menu);
    lv_obj_t *heading = add_label(lv_screen_active(), title, &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 0);
    maritime_source_label = add_label(lv_screen_active(), status, &lv_font_montserrat_16, 0xFFB84D);
    lv_obj_align(maritime_source_label, LV_ALIGN_TOP_MID, 0, 38);
    maritime_status_lamp = add_status_lamp(lv_screen_active(), 314, 45, 0xFFB84D);
    add_settings_wifi_button();
}

static void build_detroit_map(lv_obj_t *map)
{
    lv_obj_t *basemap = lv_image_create(map);
    lv_image_set_src(basemap, maritime_detroit_map_image());
    lv_obj_set_pos(basemap, 0, 28);
    maritime_map_layer = lv_obj_create(map);
    lv_obj_remove_style_all(maritime_map_layer);
    lv_obj_set_size(maritime_map_layer, 593, 210);
    lv_obj_set_pos(maritime_map_layer, 0, 28);
    lv_obj_clear_flag(maritime_map_layer, LV_OBJ_FLAG_SCROLLABLE);
    for (int i = 1; i < 4; ++i) {
        lv_obj_t *vertical = lv_obj_create(maritime_map_layer);
        lv_obj_remove_style_all(vertical); lv_obj_set_size(vertical, 1, 190);
        lv_obj_set_pos(vertical, i * 573 / 4, 0);
        lv_obj_set_style_bg_color(vertical, lv_color_hex(0x64D8FF), 0);
        lv_obj_set_style_bg_opa(vertical, LV_OPA_20, 0);
        lv_obj_t *horizontal = lv_obj_create(maritime_map_layer);
        lv_obj_remove_style_all(horizontal); lv_obj_set_size(horizontal, 573, 1);
        lv_obj_set_pos(horizontal, 0, i * 190 / 4);
        lv_obj_set_style_bg_color(horizontal, lv_color_hex(0x64D8FF), 0);
        lv_obj_set_style_bg_opa(horizontal, LV_OPA_20, 0);
    }
    for (size_t i = 0; i < MARITIME_MAX_VESSELS; ++i) {
        lv_obj_t *marker = lv_button_create(maritime_map_layer);
        maritime_markers[i] = marker;
        lv_obj_set_size(marker, 20, 20);
        lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_color(marker, lv_color_white(), 0);
        lv_obj_set_style_border_width(marker, 2, 0);
        lv_obj_set_style_shadow_width(marker, 8, 0);
        lv_obj_set_style_shadow_color(marker, lv_color_hex(0x52D3FF), 0);
        maritime_marker_heading_icons[i] = add_label(marker, LV_SYMBOL_UP,
                                                       &lv_font_montserrat_14, 0x081522);
        lv_obj_center(maritime_marker_heading_icons[i]);
        lv_obj_add_event_cb(marker, show_vessel_details, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)i);
        lv_obj_add_flag(marker, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_t *attribution = add_label(map, "© OpenStreetMap contributors",
                                      &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_align(attribution, LV_ALIGN_BOTTOM_RIGHT, 0, 2);
}

static void create_maritime_dashboard(lv_event_t *event)
{
    navigation_current=NAV_MARITIME;
    (void)event;
    active_maritime_page = MARITIME_OVERVIEW;
    prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_MARITIME);
    ESP_ERROR_CHECK_WITHOUT_ABORT(maritime_service_set_region("great-lakes"));
    lv_obj_set_style_pad_all(lv_screen_active(),12,0);
    maritime_source_label=maritime_live_header(lv_screen_active(),show_maritime_menu,app_state.wifi_ready);maritime_status_lamp=NULL;
    maritime_live_create(lv_screen_active(), maritime_source_label, maritime_status_lamp);
    maritime_source_label = NULL; /* The new view owns its source banner. */
    maritime_status_lamp = NULL;
    if (maritime_service_copy_latest(&maritime_latest_result))
        maritime_live_update(&maritime_latest_result, time(NULL));
}



static void create_live_maritime_page(maritime_page_t page, const char *title,
                                      const char *map_caption)
{
    active_maritime_page = page;
    ESP_ERROR_CHECK_WITHOUT_ABORT(maritime_service_set_region("detroit"));
    prepare_screen();
    add_maritime_header(title, "REGIONAL AIS  /  CONNECTING");
    lv_obj_t *map = lv_obj_create(lv_screen_active());
    lv_obj_set_size(map, 637, 295); lv_obj_set_pos(map, 0, 82); style_card(map);
    add_label(map, map_caption, &lv_font_montserrat_16, 0x67D7FF);
    build_detroit_map(map);
    if (page == MARITIME_DETROIT) {
        lv_obj_t *camera = lv_button_create(map);
        lv_obj_set_size(camera, 44, 44); lv_obj_align(camera, LV_ALIGN_TOP_RIGHT, 4, -10);
        lv_obj_set_style_radius(camera, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(camera, lv_color_hex(0x17334B), 0);
        lv_obj_set_style_bg_color(camera, lv_color_hex(0x245A78), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(camera, 0, 0);
        lv_obj_set_style_shadow_width(camera, 0, 0);
        lv_obj_center(add_label(camera, LV_SYMBOL_VIDEO, &lv_font_montserrat_20, 0x67D7FF));
        lv_obj_add_event_cb(camera, show_detroit_webcam, LV_EVENT_PRESSED, NULL);
    }
    lv_obj_t *traffic = lv_obj_create(lv_screen_active());
    lv_obj_set_size(traffic, 637, 142); lv_obj_set_pos(traffic, 0, 395); style_card(traffic);
    add_label(traffic, "TRAFFIC FLOW", &lv_font_montserrat_16, 0x67D7FF);
    maritime_direction_label = add_label(traffic, "WAITING FOR LIVE POSITIONS",
                                          &lv_font_montserrat_20, 0xF5F9FF);
    lv_obj_set_pos(maritime_direction_label, 0, 42);
    lv_obj_t *roster = lv_obj_create(lv_screen_active());
    lv_obj_set_size(roster, 306, 455); lv_obj_set_pos(roster, 662, 82); style_card(roster);
    add_label(roster, "ACTIVE VESSELS", &lv_font_montserrat_16, 0x67D7FF);
    maritime_roster_label = add_label(roster, "WAITING FOR AIS...",
                                      &lv_font_montserrat_16, 0xB8C9DA);
    lv_obj_set_pos(maritime_roster_label, 0, 42);
    lv_obj_set_width(maritime_roster_label, 265);
    lv_obj_set_style_text_line_space(maritime_roster_label, 8, 0);
    build_vessel_roster(roster, 9, 40);
}

static void create_detroit_river_page(lv_event_t *event) { (void)event;
    create_live_maritime_page(MARITIME_DETROIT, "DETROIT RIVER",
                              "LIVE DETROIT–WINDSOR CORRIDOR"); }
static void create_vessel_map_page(lv_event_t *event) { (void)event;
    active_maritime_page = MARITIME_MAP; prepare_screen();
    add_maritime_header("GLOBAL MARITIME TRAFFIC", "REGIONAL AIS  /  CONNECTING");
    maritime_region_dropdown = lv_dropdown_create(lv_screen_active());
    lv_obj_set_size(maritime_region_dropdown, 400, 54);
    lv_obj_set_pos(maritime_region_dropdown, 0, 76);
    lv_dropdown_set_options(maritime_region_dropdown,
        "Detroit River\nLake Superior\nLake Michigan\nLake Huron\nLake Erie\nLake America / Ontario\nAll Great Lakes\n"
        "Strait of Hormuz\nPanama Canal\nEnglish Channel\nSingapore Strait\nSuez Canal\nBosporus Strait");
    lv_obj_set_style_text_font(maritime_region_dropdown, &lv_font_montserrat_16, 0);
    lv_obj_add_event_cb(maritime_region_dropdown, maritime_region_changed,
                        LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *count = maritime_card("ACTIVE IN REGION", "--", "Fresh AIS targets", 0, 151, 306);
    maritime_count_label = lv_obj_get_child(count, 1);
    lv_obj_t *closest = maritime_card("NEAREST TARGET", "WAITING", "Distance from saved home", 331, 151, 306);
    maritime_closest_label = lv_obj_get_child(closest, 1);
    maritime_card("SOURCE", "AISSTREAM", "Gateway-normalized feed", 662, 151, 306);
    lv_obj_t *roster = lv_obj_create(lv_screen_active());
    lv_obj_set_size(roster, 968, 220); lv_obj_set_pos(roster, 0, 316); style_card(roster);
    add_label(roster, "REGIONAL VESSEL BOARD  /  NAME - DIRECTION - SPEED",
              &lv_font_montserrat_16, 0x67D7FF);
    maritime_roster_label = add_label(roster, "WAITING FOR AIS...",
                                      &lv_font_montserrat_16, 0xB8C9DA);
    lv_obj_set_pos(maritime_roster_label, 0, 40);
    lv_obj_set_width(maritime_roster_label, 920);
    lv_obj_set_style_text_line_space(maritime_roster_label, 5, 0);
    build_vessel_roster(roster, 7, 23);
    ESP_ERROR_CHECK_WITHOUT_ABORT(maritime_service_set_region("detroit"));
}

static bool vessel_is_favorite(uint32_t mmsi)
{
    for (size_t i = 0; i < APP_MARITIME_FAVORITES_MAX; ++i)
        if (app_state.favorite_vessel_mmsi[i] == mmsi) return true;
    return false;
}

static size_t favorite_vessel_slot(uint32_t mmsi)
{
    for (size_t i = 0; i < APP_MARITIME_FAVORITES_MAX; ++i)
        if (app_state.favorite_vessel_mmsi[i] == mmsi) return i;
    return APP_MARITIME_FAVORITES_MAX;
}

static void close_vessel_search(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    vessel_search_status_label = NULL; vessel_search_keyboard = NULL;
    memset(vessel_search_rows, 0, sizeof(vessel_search_rows));
    memset(vessel_search_row_labels, 0, sizeof(vessel_search_row_labels));
    lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(button)));
}

static void open_vessel_search_result(lv_event_t *event)
{
    size_t index = (size_t)(uintptr_t)lv_event_get_user_data(event);
    if (index >= vessel_search_snapshot.count) return;
    lv_obj_t *row = lv_event_get_target_obj(event);
    lv_obj_t *scrim = lv_obj_get_parent(lv_obj_get_parent(row));
    maritime_vessel_t vessel = vessel_search_snapshot.vessels[index];
    vessel_search_status_label = NULL; vessel_search_keyboard = NULL;
    memset(vessel_search_rows, 0, sizeof(vessel_search_rows));
    lv_obj_delete(scrim);
    show_vessel_dossier_record(&vessel);
}

static void submit_vessel_search(lv_event_t *event)
{
    lv_obj_t *textarea = lv_event_get_target_obj(event);
    const char *query = lv_textarea_get_text(textarea);
    if (!query || !query[0]) return;
    char encoded[100] = "";
    for (size_t i = 0; query[i] && strlen(encoded) + 4 < sizeof(encoded); ++i) {
        unsigned char c = (unsigned char)query[i]; char part[4];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_') {
            part[0] = (char)c; part[1] = 0;
        } else snprintf(part, sizeof(part), "%%%02X", c);
        strlcat(encoded, part, sizeof(encoded));
    }
    char url[320]; strlcpy(url, CONFIG_MARITIME_FEED_URL, sizeof(url));
    char *path = strstr(url, "/v1/maritime"); if (path) *path = 0;
    strlcat(url, "/v1/vessels/search?q=", sizeof(url)); strlcat(url, encoded, sizeof(url));
    vessel_search_version = 0;
    ESP_ERROR_CHECK_WITHOUT_ABORT(vessel_search_service_request(url));
    if (vessel_search_keyboard) lv_obj_add_flag(vessel_search_keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(vessel_search_status_label, "SEARCHING GATEWAY HISTORY...");
}

static void show_vessel_search(lv_event_t *event)
{
    (void)event;
    lv_obj_t *scrim = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0); lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 940, 540);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "FIND A VESSEL  /  GATEWAY ARCHIVE", &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *input = lv_textarea_create(card); lv_obj_set_size(input, 820, 52);
    lv_obj_set_pos(input, 0, 38); lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, 40);
    lv_textarea_set_placeholder_text(input, "Name, MMSI, IMO or call sign");
    lv_obj_set_style_text_font(input, &lv_font_montserrat_20, 0);
    lv_obj_add_event_cb(input, submit_vessel_search, LV_EVENT_READY, NULL);
    vessel_search_status_label = add_label(card,
        "ENTER A VESSEL IDENTIFIER, THEN PRESS ENTER", &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_set_pos(vessel_search_status_label, 0, 100);
    for (size_t i = 0; i < VESSEL_SEARCH_MAX_RESULTS; ++i) {
        vessel_search_rows[i] = lv_button_create(card); lv_obj_set_size(vessel_search_rows[i], 820, 45);
        lv_obj_set_pos(vessel_search_rows[i], 0, 130 + (int)i * 47);
        lv_obj_set_style_bg_color(vessel_search_rows[i], lv_color_hex(i % 2 ? 0x10263B : 0x0D2133), 0);
        lv_obj_set_style_bg_color(vessel_search_rows[i], lv_color_hex(0x176B87), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(vessel_search_rows[i], 0, 0);
        vessel_search_row_labels[i] = add_label(vessel_search_rows[i], "", &lv_font_montserrat_14, 0xDDEBFA);
        lv_obj_align(vessel_search_row_labels[i], LV_ALIGN_LEFT_MID, 4, 0);
        lv_obj_add_event_cb(vessel_search_rows[i], open_vessel_search_result, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)i);
        lv_obj_add_flag(vessel_search_rows[i], LV_OBJ_FLAG_HIDDEN);
    }
    vessel_search_keyboard = lv_keyboard_create(card); lv_obj_set_size(vessel_search_keyboard, 890, 320);
    lv_obj_align(vessel_search_keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(vessel_search_keyboard, input);
    add_modal_close(card, close_vessel_search);
}

static void create_favorite_vessels_page(lv_event_t *event)
{
    (void)event; active_maritime_page = MARITIME_FAVORITES;
    ESP_ERROR_CHECK_WITHOUT_ABORT(maritime_service_set_favorites(
        "great-lakes", app_state.favorite_vessel_mmsi, APP_MARITIME_FAVORITES_MAX));
    prepare_screen();
    add_maritime_header("FLEET WATCH", "PERSONAL FLEET  /  ALL GREAT LAKES");
    maritime_favorites_status = add_label(lv_screen_active(),
        "Loading saved vessels and current AIS positions...",
        &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_set_pos(maritime_favorites_status, 0, 72);
    lv_obj_t *search = lv_button_create(lv_screen_active());
    lv_obj_set_size(search, 180, 42); lv_obj_set_pos(search, 788, 62);
    lv_obj_set_style_bg_color(search, lv_color_hex(0x176B87), 0);
    lv_obj_set_style_bg_color(search, lv_color_hex(0x245A78), LV_STATE_PRESSED);
    lv_obj_set_style_radius(search, 10, 0); lv_obj_set_style_shadow_width(search, 0, 0);
    lv_obj_center(add_label(search, "FIND A VESSEL", &lv_font_montserrat_14, 0xFFFFFF));
    lv_obj_add_event_cb(search, show_vessel_search, LV_EVENT_PRESSED, NULL);
    for (size_t i = 0; i < 8; ++i) {
        lv_obj_t *button = lv_button_create(lv_screen_active());
        maritime_favorite_buttons[i] = button;
        lv_obj_set_size(button, 466, 92);
        lv_obj_set_pos(button, (i % 2) * 502, 112 + (i / 2) * 105);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x10263B), 0);
        lv_obj_set_style_border_color(button, lv_color_hex(0x29415F), 0);
        lv_obj_set_style_border_width(button, 1, 0);
        lv_obj_set_style_radius(button, 16, 0);
        ui_theme_adopt_control(button);
        lv_obj_t *label = add_label(button, "WAITING FOR LIVE VESSEL",
                                    &lv_font_montserrat_16, 0xB8C9DA);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 8, 0);
        maritime_favorite_snapshot_indices[i] = SIZE_MAX;
        lv_obj_add_event_cb(button, show_favorite_vessel, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)i);
    }
}

static void create_passage_board_page(lv_event_t *event)
{
    (void)event; active_maritime_page = MARITIME_PASSAGES;
    ESP_ERROR_CHECK_WITHOUT_ABORT(maritime_service_set_region("great-lakes"));
    prepare_screen();
    add_maritime_header("PASSAGE BOARD", "ROUTE HISTORY & CHECKPOINT QUEUE  /  GREAT LAKES");

    lv_obj_t *confirmed = maritime_card("CONFIRMED / 24H", "--", "Named checkpoint crossings",
                                        0, 76, 306);
    passage_count_label = lv_obj_get_child(confirmed, 1);
    maritime_card("EVENT MEMORY", "30 DAYS", "Locally retained by gateway", 331, 76, 306);
    maritime_card("DETECTION", "0.7 NM", "Two-hour duplicate suppression", 662, 76, 306);

    lv_obj_t *events = lv_obj_create(lv_screen_active());
    lv_obj_set_size(events, 600, 300); lv_obj_set_pos(events, 0, 236); style_card(events);
    add_label(events, "PASSAGE ARCHIVE", &lv_font_montserrat_16, 0x67D7FF);
    passage_filter_dropdown = lv_dropdown_create(events);
    lv_obj_set_size(passage_filter_dropdown, 205, 42); lv_obj_set_pos(passage_filter_dropdown, 345, -10);
    lv_dropdown_set_options(passage_filter_dropdown,
        "All waterways\nFavorites only\nDetroit River\nSoo Locks\nWelland Canal\nSt. Lawrence");
    lv_obj_set_style_text_font(passage_filter_dropdown, &lv_font_montserrat_14, 0);
    lv_obj_add_event_cb(passage_filter_dropdown, passage_filter_changed, LV_EVENT_VALUE_CHANGED, NULL);
    passage_event_label = add_label(events, "BUILDING PASSAGE HISTORY...",
                                    &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_set_pos(passage_event_label, 0, 52);
    for (size_t i = 0; i < 5; ++i) {
        lv_obj_t *row = lv_button_create(events); passage_event_rows[i] = row;
        lv_obj_set_size(row, 550, 43); lv_obj_set_pos(row, 0, 38 + (int)i * 46);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x0D2133), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x176B87), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(row, 0, 0); lv_obj_set_style_radius(row, 7, 0);
        ui_theme_adopt_panel(row);
        passage_event_row_labels[i] = add_label(row, "", &lv_font_montserrat_14, 0xB8C9DA);
        lv_obj_align(passage_event_row_labels[i], LV_ALIGN_LEFT_MID, 2, 0);
        lv_obj_add_event_cb(row, open_passage_row, LV_EVENT_PRESSED, (void *)(uintptr_t)i);
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }

    lv_obj_t *approaches = lv_obj_create(lv_screen_active());
    lv_obj_set_size(approaches, 343, 300); lv_obj_set_pos(approaches, 625, 236); style_card(approaches);
    add_label(approaches, "CHECKPOINT ROUTE QUEUE", &lv_font_montserrat_16, 0xFFB84D);
    passage_approach_label = add_label(approaches, "SCANNING LIVE AIS...",
                                       &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_set_pos(passage_approach_label, 0, 52);
    for (size_t i = 0; i < 4; ++i) {
        lv_obj_t *row = lv_button_create(approaches); passage_approach_rows[i] = row;
        lv_obj_set_size(row, 295, 52); lv_obj_set_pos(row, 0, 38 + (int)i * 57);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x182B3D), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x176B87), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(row, 0, 0); lv_obj_set_style_radius(row, 7, 0);
        ui_theme_adopt_panel(row);
        passage_approach_row_labels[i] = add_label(row, "", &lv_font_montserrat_14, 0xDDEBFA);
        lv_obj_align(passage_approach_row_labels[i], LV_ALIGN_LEFT_MID, 2, 0);
        lv_obj_add_event_cb(row, open_passage_row, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)(i | 0x100));
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }
}

static void open_event_center_row(lv_event_t *event)
{
    size_t row = (size_t)(uintptr_t)lv_event_get_user_data(event);
    if (row < 8 && event_center_dossier_valid[row])
        show_vessel_dossier_record(&event_center_dossier[row]);
}

static void create_event_center_page(lv_event_t *event)
{
    (void)event; active_maritime_page = MARITIME_EVENTS;
    ESP_ERROR_CHECK_WITHOUT_ABORT(maritime_service_set_region("great-lakes"));
    prepare_screen();
    add_maritime_header("EVENT CENTER", "PREDICTIVE OPERATIONS  /  GREAT LAKES");
    lv_obj_t *approaches = maritime_card("ACTIVE APPROACHES", "--", "ETA inside 60 minutes",
                                         0, 76, 306);
    event_center_status_labels[0] = lv_obj_get_child(approaches, 1);
    lv_obj_t *favorites = maritime_card("FLEET ACTIVITY", "--", "Favorite vessel movements",
                                        331, 76, 306);
    event_center_status_labels[1] = lv_obj_get_child(favorites, 1);
    lv_obj_t *confirmed = maritime_card("CONFIRMED / 24H", "--", "Recorded checkpoint events",
                                        662, 76, 306);
    event_center_status_labels[2] = lv_obj_get_child(confirmed, 1);

    lv_obj_t *board = lv_obj_create(lv_screen_active());
    lv_obj_set_size(board, 600, 300); lv_obj_set_pos(board, 0, 236); style_card(board);
    add_label(board, "OPERATIONS TIMELINE  /  TAP FOR DOSSIER",
              &lv_font_montserrat_16, 0x67D7FF);
    for (size_t i = 0; i < 5; ++i) {
        lv_obj_t *row = lv_button_create(board); event_center_rows[i] = row;
        lv_obj_set_size(row, 550, 43); lv_obj_set_pos(row, 0, 38 + (int)i * 46);
        lv_obj_set_style_bg_color(row, lv_color_hex(i % 2 ? 0x10263B : 0x0D2133), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x176B87), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(row, 0, 0); lv_obj_set_style_radius(row, 5, 0);
        lv_obj_set_style_pad_all(row, 4, 0);
        ui_theme_adopt_panel(row);
        event_center_row_labels[i] = add_label(row, "", &lv_font_montserrat_14, 0xD6E7F5);
        lv_obj_align(event_center_row_labels[i], LV_ALIGN_LEFT_MID, 4, 0);
        lv_obj_add_event_cb(row, open_event_center_row, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)i);
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_t *pulse = lv_obj_create(lv_screen_active());
    lv_obj_set_size(pulse, 343, 300); lv_obj_set_pos(pulse, 625, 236); style_card(pulse);
    add_label(pulse, "OPERATIONS PULSE", &lv_font_montserrat_16, 0xFFB84D);
    event_center_pulse_label = add_label(pulse, "ANALYZING REGIONAL TRAFFIC...",
                                          &lv_font_montserrat_16, 0xB8C9DA);
    lv_obj_set_pos(event_center_pulse_label, 0, 48);
    lv_obj_set_width(event_center_pulse_label, 295);
    lv_obj_set_style_text_line_space(event_center_pulse_label, 9, 0);
}

static void create_locks_page(lv_event_t *event)
{
    (void)event; active_maritime_page = MARITIME_LOCKS;
    ESP_ERROR_CHECK_WITHOUT_ABORT(maritime_service_set_region("great-lakes"));
    prepare_screen();
    add_maritime_header("LOCKS & WATERWAYS", "GREAT LAKES NETWORK  /  LIVE AIS");
    for (size_t i = 0; i < 3; ++i) {
        lv_obj_t *item = maritime_card(waterway_resources[i].title, "-- VESSELS",
            waterway_resources[i].detail, (int)i * 331, 82, 306);
        waterway_count_labels[i] = lv_obj_get_child(item, 1);
        waterway_detail_labels[i] = lv_obj_get_child(item, 2);
        waterway_status_lamps[i] = lv_obj_get_child(item, 3);
        lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(item, lv_color_hex(0x10283B), LV_STATE_PRESSED);
        lv_obj_add_event_cb(item, show_waterway_detail, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)i);
    }
    lv_obj_t *card = lv_obj_create(lv_screen_active());
    lv_obj_set_size(card, 968, 295); lv_obj_set_pos(card, 0, 252); style_card(card);
    add_label(card, "NETWORK TRAFFIC BOARD  /  LIVE APPROACHES", &lv_font_montserrat_16, 0x67D7FF);
    waterway_traffic_label = add_label(card, "WAITING FOR GREAT LAKES AIS...",
                                       &lv_font_montserrat_16, 0xB8C9DA);
    lv_obj_set_pos(waterway_traffic_label, 0, 44);
    for (size_t i = 0; i < 7; ++i) {
        lv_obj_t *row = lv_button_create(card);
        waterway_traffic_rows[i] = row;
        lv_obj_set_size(row, 920, 29); lv_obj_set_pos(row, 0, 34 + (int)i * 31);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x0D2133), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x176B87), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(row, i % 2 ? LV_OPA_40 : LV_OPA_20, 0);
        lv_obj_set_style_border_width(row, 0, 0); lv_obj_set_style_radius(row, 4, 0);
        lv_obj_set_style_pad_all(row, 4, 0);
        ui_theme_adopt_panel(row);
        waterway_traffic_row_labels[i] = add_label(row, "", &lv_font_montserrat_14, 0xD6E7F5);
        lv_obj_align(waterway_traffic_row_labels[i], LV_ALIGN_LEFT_MID, 4, 0);
        lv_obj_add_event_cb(row, show_waterway_vessel, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)i);
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }
}

static bool vessel_in_waterway(const maritime_vessel_t *vessel, size_t index)
{
    if (index >= 3) return false;
    const waterway_resource_t *resource = &waterway_resources[index];
    return vessel->latitude >= resource->min_lat && vessel->latitude <= resource->max_lat &&
           vessel->longitude >= resource->min_lon && vessel->longitude <= resource->max_lon;
}

static const char *waterway_direction(const maritime_vessel_t *vessel, size_t index)
{
    float course = vessel->course;
    if (index == 2) {
        if (course >= 45.0f && course < 135.0f) return "EASTBOUND";
        if (course >= 225.0f && course < 315.0f) return "WESTBOUND";
    } else {
        if (course < 90.0f || course >= 270.0f) return "NORTHBOUND";
        if (course >= 90.0f && course < 270.0f) return "SOUTHBOUND";
    }
    return "MANEUVERING";
}

static int waterway_eta_minutes(const maritime_vessel_t *vessel, size_t index)
{
    if (index >= 3 || vessel->speed_knots < 1.0f) return -1;
    const waterway_resource_t *resource = &waterway_resources[index];
    double lat_nm = (vessel->latitude - resource->control_lat) * 60.0;
    double lon_nm = (vessel->longitude - resource->control_lon) * 60.0 *
                    cos(resource->control_lat * M_PI / 180.0);
    double minutes = sqrt(lat_nm * lat_nm + lon_nm * lon_nm) /
                     vessel->speed_knots * 60.0;
    return minutes > 999.0 ? 999 : (int)lround(minutes);
}

static void show_waterway_detail(lv_event_t *event)
{
    size_t index = (size_t)(uintptr_t)lv_event_get_user_data(event);
    if (index >= 3) return;
    const waterway_resource_t *resource = &waterway_resources[index];
    lv_obj_t *scrim = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(scrim); lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 900, 470);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "LOCKS & WATERWAYS", &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *title = add_label(card, resource->title, &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(title, 0, 34);
    char roster[500] = "";
    unsigned count = 0;
    for (size_t i = 0; i < maritime_render_snapshot.vessel_count && count < 6; ++i) {
        const maritime_vessel_t *v = &maritime_render_snapshot.vessels[i];
        if (!vessel_in_waterway(v, index)) continue;
        char line[120];
        int eta = waterway_eta_minutes(v, index);
        char eta_text[20];
        if (eta >= 0) snprintf(eta_text, sizeof(eta_text), "ETA %d MIN", eta);
        else strlcpy(eta_text, "ETA --", sizeof(eta_text));
        snprintf(line, sizeof(line), "%s%-22.22s / %-10s / %s\n",
                 vessel_is_favorite(v->mmsi) ? "* " : "",
                 v->name[0] ? v->name : "UNKNOWN VESSEL",
                 waterway_direction(v, index), eta_text);
        strlcat(roster, line, sizeof(roster)); count++;
    }
    char level[100];
    const maritime_waterway_t *water = &maritime_render_snapshot.waterways[index];
    if (water->valid) snprintf(level, sizeof(level), "WATER LEVEL  %.3f m IGLD85  /  %s",
                               water->level_m_igld85,
                               water->station_name[0] ? water->station_name : "NOAA STATION");
    else strlcpy(level, "WATER LEVEL  UNAVAILABLE", sizeof(level));
    char conditions[150];
    if (water->conditions_valid)
        snprintf(conditions, sizeof(conditions), "CONDITIONS  %.1f C  /  WIND %.1f kn @ %.0f deg  /  %s",
                 water->temperature_c, water->wind_knots, water->wind_direction_deg,
                 water->conditions[0] ? water->conditions : "OBSERVED");
    else strlcpy(conditions, "CONDITIONS  UNAVAILABLE", sizeof(conditions));
    char summary[900];
    snprintf(summary, sizeof(summary), "%s\n%s\n%s\n\nLIVE APPROACH TRAFFIC  %u\n%s",
             resource->facts, level, conditions, count,
             roster[0] ? roster : "No current AIS targets in the approach zone.");
    lv_obj_t *details = add_label(card, summary, &lv_font_montserrat_16, 0xB8C9DA);
    lv_obj_set_pos(details, 0, 86); lv_obj_set_width(details, 610);
    lv_obj_set_style_text_line_space(details, 7, 0);
    lv_obj_t *qr = lv_qrcode_create(card); lv_qrcode_set_size(qr, 235);
    lv_qrcode_set_dark_color(qr, lv_color_hex(0x081321));
    lv_qrcode_set_light_color(qr, lv_color_hex(0xF5F9FF));
    lv_qrcode_set_data(qr, resource->url); lv_obj_set_pos(qr, 620, 86);
    lv_obj_t *hint = add_label(card, index == 0 ? "SCAN FOR LIVE LOCK CAMERAS" :
                               "SCAN FOR CURRENT OFFICIAL NOTICES",
                               &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_set_width(hint, 235); lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(hint, 620, 335);
    add_modal_close(card, close_vessel_details);
}

static void create_marine_radio_page(lv_event_t *event)
{
    (void)event; active_maritime_page = MARITIME_RADIO; prepare_screen();
    add_maritime_header("MARINE RADIO", "DETROIT REGION  /  LISTENING REFERENCE");
    maritime_card("CHANNEL 16", "156.800 MHz", "Distress, safety and calling", 0, 92, 306);
    maritime_card("CHANNEL 13", "156.650 MHz", "Bridge-to-bridge navigation", 331, 92, 306);
    maritime_card("CHANNEL 12", "156.600 MHz", "Port operations / traffic", 662, 92, 306);
    lv_obj_t *card = lv_obj_create(lv_screen_active());
    lv_obj_set_size(card, 968, 265); lv_obj_set_pos(card, 0, 262); style_card(card);
    add_label(card, "REGIONAL MONITORING GUIDE", &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *copy = add_label(card,
        "VESSEL SAFETY\nMonitor Ch 16 for distress traffic and Ch 13 for vessel navigation coordination.\n\nWEATHER\nNOAA Weather Radio carries continuous forecasts and urgent marine warnings.\n\nMissionControl is currently a reference display—not a transmitter or certified safety receiver.",
        &lv_font_montserrat_20, 0xB8C9DA);
    lv_obj_set_pos(copy, 0, 45); lv_obj_set_style_text_line_space(copy, 9, 0);
}

static void close_vessel_details(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    vessel_track_panel = NULL; vessel_track_summary_label = NULL; vessel_passage_label = NULL;
    vessel_camera_button = NULL; vessel_camera_button_label = NULL;
    vessel_alert_button = NULL; vessel_favorite_button = NULL;
    vessel_favorite_button_label = NULL; vessel_track_mmsi = 0;
    lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(button)));
}

static void close_detroit_camera(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    detroit_camera_image = NULL;
    detroit_camera_status = NULL;
    lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(button)));
}

static void show_detroit_webcam(lv_event_t *event)
{
    (void)event;
    static const char public_url[] = "https://www.youtube.com/watch?v=nhEL83_UPpo";
    lv_obj_t *scrim = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(scrim); lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 940, 520);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "DETROIT RIVER WATCH", &lv_font_montserrat_20, 0x67D7FF);
    lv_obj_t *divider = lv_obj_create(card); lv_obj_remove_style_all(divider);
    lv_obj_set_size(divider, 1, 370); lv_obj_set_pos(divider, 635, 52);
    lv_obj_set_style_bg_color(divider, lv_color_hex(0x29415F), 0);
    ui_theme_separator(divider);
    detroit_camera_image = lv_image_create(card);
    lv_obj_set_pos(detroit_camera_image, 0, 62);
    /* 800 x 450 source -> 588 x 331, contained entirely in the media pane. */
    lv_image_set_scale(detroit_camera_image, 188);
    lv_obj_add_flag(detroit_camera_image, LV_OBJ_FLAG_HIDDEN);
    detroit_camera_status = add_label(card, "LOADING CURRENT DOSSIN CAMERA FRAME...",
                                      &lv_font_montserrat_20, 0xFFB84D);
    lv_obj_set_width(detroit_camera_status, 590);
    lv_obj_set_style_text_align(detroit_camera_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(detroit_camera_status, 0, 205);
    lv_obj_t *qr = lv_qrcode_create(card);
    lv_qrcode_set_size(qr, 128);
    lv_qrcode_set_dark_color(qr, lv_color_hex(0x081321));
    lv_qrcode_set_light_color(qr, lv_color_hex(0xF5F9FF));
    lv_qrcode_set_data(qr, public_url);
    lv_obj_set_pos(qr, 688, 55);
    lv_obj_t *copy = add_label(card,
        "DOSSIN MUSEUM\nBELLE ISLE, DETROIT\n\nCAMERA POSITION\n42.33461 N\n82.98545 W\n\nSCAN FOR LIVE VIDEO\nAND CAMERA AUDIO\n\nFrame refreshes when reopened.",
        &lv_font_montserrat_14, 0xB8C9DA);
    lv_obj_set_pos(copy, 650, 207); lv_obj_set_width(copy, 205);
    lv_obj_set_style_text_align(copy, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(copy, 5, 0);
    add_modal_close(card, close_detroit_camera);
    char frame_url[280];
    strlcpy(frame_url, CONFIG_MARITIME_FEED_URL, sizeof(frame_url));
    char *path = strstr(frame_url, "/v1/maritime");
    if (path) *path = '\0';
    strlcat(frame_url, "/v1/camera/detroit.jpg", sizeof(frame_url));
    detroit_camera_version = 0;
    ESP_ERROR_CHECK_WITHOUT_ABORT(camera_service_request(frame_url));
}

static void test_ship_horn(lv_event_t *event)
{
    (void)event;
    ESP_ERROR_CHECK_WITHOUT_ABORT(audio_alert_play_horn());
}

static void open_passage_camera(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(button)));
    show_detroit_webcam(NULL);
}

static void show_vessel_passage_alert(const maritime_vessel_t *vessel, bool camera_allowed)
{
    lv_obj_t *scrim = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(scrim); lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 760, 390);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "FAVORITE VESSEL APPROACHING", &lv_font_montserrat_16, 0xFFB84D);
    lv_obj_t *name = add_label(card, vessel->name[0] ? vessel->name : "UNKNOWN VESSEL",
                               &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(name, 0, 42);
    char details[300];
    snprintf(details, sizeof(details),
             "%s in approximately %d minutes\n\nCOURSE  %.0f deg     SPEED  %.1f kn\n%s\n\nOpen the river camera to watch the passage.",
             vessel->next_checkpoint, vessel->checkpoint_eta_minutes,
             vessel->course, vessel->speed_knots,
             vessel->course < 90.0f || vessel->course >= 270.0f ? "UPBOUND" : "DOWNBOUND");
    lv_obj_t *copy = add_label(card, details, &lv_font_montserrat_20, 0xB8C9DA);
    lv_obj_set_pos(copy, 0, 94); lv_obj_set_style_text_line_space(copy, 8, 0);
    if (camera_allowed && strcmp(vessel->region, "detroit") == 0) {
        lv_obj_t *camera = lv_button_create(card); lv_obj_set_size(camera, 230, 54);
        lv_obj_align(camera, LV_ALIGN_BOTTOM_LEFT, 0, 0);
        lv_obj_set_style_bg_color(camera, lv_color_hex(0x176B87), 0);
        lv_obj_center(add_label(camera, "OPEN CAMERA", &lv_font_montserrat_16, 0xFFFFFF));
        lv_obj_add_event_cb(camera, open_passage_camera, LV_EVENT_PRESSED, NULL);
    }
    add_modal_close(card, close_vessel_details);
}

static void vessel_alert_switch_changed(lv_event_t *event)
{
    uintptr_t encoded = (uintptr_t)lv_event_get_user_data(event);
    size_t slot = encoded >> 8; unsigned setting = encoded & 0xff;
    if (slot >= APP_MARITIME_FAVORITES_MAX || setting > 2) return;
    uint16_t *mask = setting == 0 ? &app_state.favorite_alert_mask :
                     (setting == 1 ? &app_state.favorite_horn_mask :
                                     &app_state.favorite_camera_mask);
    uint16_t bit = (uint16_t)(1U << slot);
    if (lv_obj_has_state(lv_event_get_target_obj(event), LV_STATE_CHECKED)) *mask |= bit;
    else *mask &= (uint16_t)~bit;
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
}

static void vessel_alert_lead_changed(lv_event_t *event)
{
    static const uint8_t minutes[] = {5, 10, 15, 30, 60};
    size_t slot = (size_t)(uintptr_t)lv_event_get_user_data(event);
    uint32_t selected = lv_dropdown_get_selected(lv_event_get_target_obj(event));
    if (slot >= APP_MARITIME_FAVORITES_MAX || selected >= 5) return;
    app_state.favorite_alert_lead_minutes[slot] = minutes[selected];
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
}

static void show_vessel_alert_controls(lv_event_t *event)
{
    uint32_t mmsi = (uint32_t)(uintptr_t)lv_event_get_user_data(event);
    if (!mmsi || selected_vessel_snapshot.mmsi != mmsi) return;
    const maritime_vessel_t *v = &selected_vessel_snapshot;
    size_t slot = favorite_vessel_slot(mmsi);
    if (slot >= APP_MARITIME_FAVORITES_MAX) return;
    lv_obj_t *scrim = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0); lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 760, 430);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "VESSEL ALERT PROFILE", &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *name = add_label(card, v->name, &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(name, 0, 38); add_modal_close(card, close_vessel_details);
    static const char *const titles[] = {"PASSAGE NOTIFICATION", "SHIP HORN", "CAMERA SUGGESTION"};
    static const char *const captions[] = {
        "Show an alert when this vessel nears a checkpoint",
        "Play the configured horn with this vessel's alert",
        "Offer a camera when a matching view is available"};
    uint16_t masks[] = {app_state.favorite_alert_mask, app_state.favorite_horn_mask,
                        app_state.favorite_camera_mask};
    for (unsigned i = 0; i < 3; ++i) {
        int y = 100 + (int)i * 72;
        lv_obj_t *title = add_label(card, titles[i], &lv_font_montserrat_16, 0xDDEBFA);
        lv_obj_set_pos(title, 0, y);
        lv_obj_t *caption = add_label(card, captions[i], &lv_font_montserrat_14, 0x91A4BC);
        lv_obj_set_pos(caption, 0, y + 27);
        lv_obj_t *toggle = lv_switch_create(card); lv_obj_set_size(toggle, 72, 38);
        lv_obj_set_pos(toggle, 620, y + 3);
        if (masks[i] & (1U << slot)) lv_obj_add_state(toggle, LV_STATE_CHECKED);
        lv_obj_add_event_cb(toggle, vessel_alert_switch_changed, LV_EVENT_VALUE_CHANGED,
                            (void *)(uintptr_t)((slot << 8) | i));
    }
    add_label(card, "ALERT LEAD TIME", &lv_font_montserrat_16, 0xDDEBFA);
    lv_obj_t *lead_title = lv_obj_get_child(card, lv_obj_get_child_count(card) - 1);
    lv_obj_set_pos(lead_title, 0, 322);
    lv_obj_t *lead = lv_dropdown_create(card); lv_obj_set_size(lead, 190, 48);
    lv_obj_set_pos(lead, 500, 312); lv_dropdown_set_options(lead, "5 minutes\n10 minutes\n15 minutes\n30 minutes\n60 minutes");
    uint8_t configured = app_state.favorite_alert_lead_minutes[slot];
    uint16_t selected = configured == 5 ? 0 : configured == 10 ? 1 :
                        configured == 30 ? 3 : configured == 60 ? 4 : 2;
    lv_dropdown_set_selected(lead, selected);
    lv_obj_add_event_cb(lead, vessel_alert_lead_changed, LV_EVENT_VALUE_CHANGED,
                        (void *)(uintptr_t)slot);
}

static void close_child_overlay(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    vessel_track_chart = NULL;
    vessel_track_metrics = NULL;
    lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(button)));
}

static void render_vessel_track_chart(void)
{
    if (!vessel_track_chart || !vessel_track_metrics || !vessel_track_mmsi) return;
    vessel_detail_result_t detail;
    if (!vessel_detail_service_copy_latest(&detail) || detail.mmsi != vessel_track_mmsi ||
        detail.status != VESSEL_DETAIL_READY) {
        lv_obj_clean(vessel_track_chart);
        lv_obj_t *waiting = add_label(vessel_track_chart,
            "TRACK DATA IS STILL BEING ACQUIRED", &lv_font_montserrat_16, 0xFFB84D);
        lv_obj_center(waiting);
        lv_label_set_text(vessel_track_metrics, "WAITING FOR AIS HISTORY");
        return;
    }

    lv_obj_clean(vessel_track_chart);
    if (detail.track_count < 2) {
        lv_obj_t *empty = add_label(vessel_track_chart,
            "MORE POSITION REPORTS ARE NEEDED\nTO BUILD A VESSEL TRACK",
            &lv_font_montserrat_16, 0x91A4BC);
        lv_obj_center(empty); lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(vessel_track_metrics, "INSUFFICIENT TRACK HISTORY");
        return;
    }

    int64_t newest = detail.track[detail.track_count - 1].observed_at_utc;
    int64_t cutoff = newest - (int64_t)vessel_track_range_hours * 3600;
    size_t first = 0;
    while (first + 1 < detail.track_count && detail.track[first].observed_at_utc < cutoff) first++;
    if (detail.track_count - first < 2) first = detail.track_count - 2;

    double min_lat = detail.track[first].latitude, max_lat = min_lat;
    double min_lon = detail.track[first].longitude, max_lon = min_lon;
    for (size_t i = first + 1; i < detail.track_count; ++i) {
        min_lat = fmin(min_lat, detail.track[i].latitude); max_lat = fmax(max_lat, detail.track[i].latitude);
        min_lon = fmin(min_lon, detail.track[i].longitude); max_lon = fmax(max_lon, detail.track[i].longitude);
    }
    double raw_lat_span = max_lat - min_lat, raw_lon_span = max_lon - min_lon;
    double center_lat = (min_lat + max_lat) * 0.5, center_lon = (min_lon + max_lon) * 0.5;
    double lat_span = fmax(raw_lat_span * 1.20, 0.00020);
    double lon_span = fmax(raw_lon_span * 1.20, 0.00020);
    min_lat = center_lat - lat_span * 0.5; max_lat = center_lat + lat_span * 0.5;
    min_lon = center_lon - lon_span * 0.5; max_lon = center_lon + lon_span * 0.5;
    for (int i = 1; i < 4; ++i) {
        lv_obj_t *vline = lv_obj_create(vessel_track_chart); lv_obj_remove_style_all(vline);
        lv_obj_set_size(vline, 1, 294); lv_obj_set_pos(vline, i * 166, 8);
        lv_obj_set_style_bg_color(vline, lv_color_hex(0x29415F), 0);
        lv_obj_set_style_bg_opa(vline, LV_OPA_50, 0);
        lv_obj_t *hline = lv_obj_create(vessel_track_chart); lv_obj_remove_style_all(hline);
        lv_obj_set_size(hline, 664, 1); lv_obj_set_pos(hline, 8, i * 74);
        lv_obj_set_style_bg_color(hline, lv_color_hex(0x29415F), 0);
        lv_obj_set_style_bg_opa(hline, LV_OPA_50, 0);
    }
    char context[100];
    snprintf(context, sizeof(context), "%s  /  %.4f N TO %.4f N",
             selected_vessel_snapshot.region[0] ? selected_vessel_snapshot.region : "GREAT LAKES",
             min_lat, max_lat);
    lv_obj_t *context_label = add_label(vessel_track_chart, context,
                                         &lv_font_montserrat_14, 0x71869F);
    lv_obj_set_pos(context_label, 10, 2);
    char longitude_scale[80];
    snprintf(longitude_scale, sizeof(longitude_scale), "%.4f W                         %.4f W",
             fabs(min_lon), fabs(max_lon));
    lv_obj_t *longitude_label = add_label(vessel_track_chart, longitude_scale,
                                           &lv_font_montserrat_14, 0x71869F);
    lv_obj_align(longitude_label, LV_ALIGN_BOTTOM_MID, 0, -2);

    double distance_nm = 0.0;
    for (size_t i = first; i < detail.track_count; ++i) {
        int x = 12 + (int)lround((detail.track[i].longitude - min_lon) / lon_span * 650.0);
        int y = 296 - (int)lround((detail.track[i].latitude - min_lat) / lat_span * 280.0);
        if (i > first) {
            int px = 12 + (int)lround((detail.track[i - 1].longitude - min_lon) / lon_span * 650.0);
            int py = 296 - (int)lround((detail.track[i - 1].latitude - min_lat) / lat_span * 280.0);
            vessel_track_segments[i][0] = (lv_point_precise_t){px, py};
            vessel_track_segments[i][1] = (lv_point_precise_t){x, y};
            lv_obj_t *line = lv_line_create(vessel_track_chart);
            lv_line_set_points(line, vessel_track_segments[i], 2);
            int64_t seconds = detail.track[i].observed_at_utc - detail.track[i - 1].observed_at_utc;
            double mean_lat = (detail.track[i - 1].latitude + detail.track[i].latitude) * 0.5;
            double dy = (detail.track[i].latitude - detail.track[i - 1].latitude) * 60.0;
            double dx = (detail.track[i].longitude - detail.track[i - 1].longitude) * 60.0 *
                        cos(mean_lat * M_PI / 180.0);
            double segment_nm = sqrt(dx * dx + dy * dy);
            double knots = seconds > 0 ? segment_nm / ((double)seconds / 3600.0) : 0.0;
            distance_nm += segment_nm;
            lv_obj_set_style_line_width(line, 4, 0);
            lv_obj_set_style_line_rounded(line, true, 0);
            lv_obj_set_style_line_color(line, lv_color_hex(knots < 2.0 ? 0x6F849D :
                (knots < 8.0 ? 0x52D3FF : 0x39D98A)), 0);
        }
        lv_obj_t *dot = lv_obj_create(vessel_track_chart); lv_obj_remove_style_all(dot);
        int diameter = i + 1 == detail.track_count ? 14 : 7;
        lv_obj_set_size(dot, diameter, diameter); lv_obj_set_pos(dot, x - diameter / 2, y - diameter / 2);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(i + 1 == detail.track_count ? 0xFFB84D : 0xBCEFFF), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    }
    int64_t minutes = (newest - detail.track[first].observed_at_utc) / 60;
    double average = minutes > 0 ? distance_nm / ((double)minutes / 60.0) : 0.0;
    char metrics[300];
    snprintf(metrics, sizeof(metrics),
        "TRACK WINDOW  %uH\nFIXES  %u\nELAPSED  %lld MIN\nDISTANCE  %.2f NM\nAVERAGE  %.1f kn\n\nLATEST POSITION\n%.5f\n%.5f\n\nCOLOR KEY\nGRAY  <2 kn\nCYAN  2–8 kn\nGREEN  >8 kn",
        vessel_track_range_hours, (unsigned)(detail.track_count - first),
        (long long)minutes, distance_nm, average,
        detail.track[detail.track_count - 1].latitude,
        detail.track[detail.track_count - 1].longitude);
    lv_label_set_text(vessel_track_metrics, metrics);
}

static void vessel_track_range_changed(lv_event_t *event)
{
    vessel_track_range_hours = (uint16_t)(uintptr_t)lv_event_get_user_data(event);
    render_vessel_track_chart();
}

static void show_vessel_track_page(lv_event_t *event)
{
    (void)event;
    lv_obj_t *scrim = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0); lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 970, 540);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "VESSEL TRACK  /  AIS HISTORY", &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *name = add_label(card, selected_vessel_snapshot.name,
                               &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(name, 0, 33);

    static const uint16_t hours[] = {1, 6, 24, 168};
    static const char *const names[] = {"1H", "6H", "24H", "7D"};
    for (size_t i = 0; i < 4; ++i) {
        lv_obj_t *button = lv_button_create(card); lv_obj_set_size(button, 64, 38);
        lv_obj_set_pos(button, 560 + (int)i * 72, 24);
        lv_obj_set_style_bg_color(button, lv_color_hex(hours[i] == vessel_track_range_hours ?
                                                       0x176B87 : 0x1D3855), 0);
        lv_obj_set_style_radius(button, 9, 0);
        lv_obj_center(add_label(button, names[i], &lv_font_montserrat_14, 0xFFFFFF));
        lv_obj_add_event_cb(button, vessel_track_range_changed, LV_EVENT_PRESSED,
                            (void *)(uintptr_t)hours[i]);
    }
    add_modal_close(card, close_child_overlay);
    vessel_track_chart = lv_obj_create(card); lv_obj_set_size(vessel_track_chart, 700, 380);
    lv_obj_set_pos(vessel_track_chart, 0, 82); style_card(vessel_track_chart);
    lv_obj_set_style_bg_color(vessel_track_chart, lv_color_hex(0x091D30), 0);
    lv_obj_clear_flag(vessel_track_chart, LV_OBJ_FLAG_SCROLLABLE);
    vessel_track_metrics = add_label(card, "LOADING TRACK...", &lv_font_montserrat_14, 0xB8C9DA);
    lv_obj_set_pos(vessel_track_metrics, 730, 91);
    lv_obj_set_style_text_line_space(vessel_track_metrics, 6, 0);
    render_vessel_track_chart();
}

static void show_vessel_route_plan(lv_event_t *event)
{
    (void)event;
    vessel_detail_result_t detail;
    if (!vessel_detail_service_copy_latest(&detail) || detail.mmsi != vessel_track_mmsi ||
        detail.status != VESSEL_DETAIL_READY) return;
    lv_obj_t *scrim = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0); lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 820, 510);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "PASSAGE PLAN  /  ROUTE INTELLIGENCE", &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *heading = add_label(card, "CHECKPOINT TIMELINE", &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(heading, 0, 34); add_modal_close(card, close_vessel_details);

    lv_obj_t *scroll = lv_obj_create(card); lv_obj_set_size(scroll, 770, 385);
    lv_obj_set_pos(scroll, 0, 76); lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(scroll, 0, 0); lv_obj_set_style_pad_all(scroll, 0, 0);
    int y = 0;
    for (size_t i = 0; i < detail.passage_count; ++i) {
        const vessel_passage_point_t *point = &detail.passage[i];
        uint32_t color = strcmp(point->status, "passed") == 0 ? 0x71869F :
                         (strcmp(point->status, "current") == 0 ? 0x39D98A : 0x67D7FF);
        const char *state = strcmp(point->status, "passed") == 0 ? "PASSED" :
                            (strcmp(point->status, "current") == 0 ? "CURRENT" : "UPCOMING");
        lv_obj_t *row = lv_obj_create(scroll); lv_obj_set_size(row, 735, 78);
        lv_obj_set_pos(row, 0, y); style_card(row); ui_theme_panel(row,16);
        lv_obj_set_style_border_color(row,lv_color_hex(UI_PANEL_BORDER_COLOR),0);
        lv_obj_t *name = add_label(row, point->name, &lv_font_montserrat_20, 0xF5F9FF);
        lv_obj_set_pos(name, 0, 0);
        lv_obj_t *status = add_label(row, state, &lv_font_montserrat_14, color);
        lv_obj_align(status, LV_ALIGN_TOP_RIGHT, 0, 1);
        char metrics[100];
        if (point->eta_minutes >= 0)
            snprintf(metrics, sizeof(metrics), "DISTANCE  %.1f NM     ETA  %d MIN",
                     point->distance_nm, point->eta_minutes);
        else snprintf(metrics, sizeof(metrics), "DISTANCE FROM CURRENT POSITION  %.1f NM",
                      point->distance_nm);
        lv_obj_t *metric = add_label(row, metrics, &lv_font_montserrat_14, 0x91A4BC);
        lv_obj_set_pos(metric, 0, 34); y += 88;
    }
    if (!detail.passage_count) {
        lv_obj_t *empty = add_label(scroll,
            "NO ROUTE PREDICTION\n\nA course and movement report are required before\nMissionControl can establish travel direction.",
            &lv_font_montserrat_16, 0x91A4BC);
        lv_obj_set_pos(empty, 0, 15); y = 110;
    }
    if (detail.recent_passage_count) {
        lv_obj_t *history = add_label(scroll, "CONFIRMED PASSAGE HISTORY",
                                      &lv_font_montserrat_16, 0xFFB84D);
        lv_obj_set_pos(history, 0, y + 12); y += 48;
        for (size_t i = 0; i < detail.recent_passage_count; ++i) {
            int64_t age_minutes = (maritime_render_snapshot.generated_at_utc -
                                   detail.recent_passages[i].observed_at_utc) / 60;
            if (age_minutes < 0) age_minutes = 0;
            char line[130]; snprintf(line, sizeof(line), "%s  /  %s  /  %lld MIN AGO",
                detail.recent_passages[i].checkpoint,
                detail.recent_passages[i].direction[0] ? detail.recent_passages[i].direction : "PASSAGE",
                (long long)age_minutes);
            lv_obj_t *entry = add_label(scroll, line, &lv_font_montserrat_16, 0xB8C9DA);
            lv_obj_set_pos(entry, 0, y); y += 34;
        }
    }
    lv_obj_set_height(scroll, 385);
    lv_obj_set_content_height(scroll, y + 20);
}

static const char *ais_ship_type_name(uint8_t type)
{
    if (type >= 70 && type <= 79) return "cargo";
    if (type >= 80 && type <= 89) return "tanker";
    if (type >= 60 && type <= 69) return "passenger";
    if (type >= 40 && type <= 49) return "high-speed craft";
    if (type == 30) return "fishing";
    if (type == 31 || type == 32) return "tug / tow";
    if (type == 36 || type == 37) return "pleasure craft";
    return type ? "other vessel" : "not reported";
}

static const char *compass_direction(float course)
{
    static const char *const points[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    int index = ((int)lroundf(course / 45.0f)) & 7;
    return points[index];
}

static void show_vessel_dossier_record(const maritime_vessel_t *source)
{
    if (!source || !source->mmsi) return;
    selected_vessel_snapshot = *source;
    const maritime_vessel_t *v = &selected_vessel_snapshot;
    lv_obj_t *scrim = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(scrim); lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0); lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 970, 540);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "VESSEL DOSSIER  /  LIVE AIS", &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *name = add_label(card, v->name[0] ? v->name : "UNKNOWN VESSEL",
                               &lv_font_montserrat_32, 0xF5F9FF);
    lv_obj_set_pos(name, 0, 42);
    int64_t age_seconds = maritime_render_snapshot.generated_at_utc - v->updated_at_utc;
    if (age_seconds < 0) age_seconds = 0;
    char freshness[40];
    if (age_seconds >= 600) snprintf(freshness, sizeof(freshness), "STALE  /  %lld MIN AGO",
                                      (long long)(age_seconds / 60));
    else if (age_seconds >= 60) snprintf(freshness, sizeof(freshness), "%lld MIN AGO",
                                         (long long)(age_seconds / 60));
    else strlcpy(freshness, "LIVE POSITION", sizeof(freshness));
    lv_obj_t *fresh = add_label(card, freshness, &lv_font_montserrat_16,
                                age_seconds >= 600 ? 0xFFB84D : 0x39D98A);
    lv_obj_set_pos(fresh, 520, 8);
    set_status_lamp(add_status_lamp(card, 495, 12,
                    age_seconds >= 600 ? 0xFFB84D : 0x39D98A),
                    age_seconds >= 600 ? 0xFFB84D : 0x39D98A);
    char text[700], line[180];
    snprintf(text, sizeof(text), "IDENTITY\nMMSI  %lu", (unsigned long)v->mmsi);
    if (v->imo) { snprintf(line, sizeof(line), "     IMO  %lu", (unsigned long)v->imo); strlcat(text, line, sizeof(text)); }
    if (v->call_sign[0] && strcmp(v->call_sign, "NOT BROADCAST") != 0) {
        snprintf(line, sizeof(line), "     CALL SIGN  %.15s", v->call_sign); strlcat(text, line, sizeof(text));
    }
    strlcat(text, "\n", sizeof(text));
    if (v->ship_type) { snprintf(line, sizeof(line), "TYPE  %s", ais_ship_type_name(v->ship_type)); strlcat(text, line, sizeof(text)); }
    if (v->movement[0] && strcmp(v->movement, "unknown") != 0) {
        snprintf(line, sizeof(line), "%sSTATUS  %.15s", v->ship_type ? "     " : "", v->movement); strlcat(text, line, sizeof(text));
    }
    if (v->length_m || v->beam_m || v->draft_m > 0.0f) {
        strlcat(text, "\nDIMENSIONS  ", sizeof(text));
        if (v->length_m) { snprintf(line, sizeof(line), "%u m LENGTH", v->length_m); strlcat(text, line, sizeof(text)); }
        if (v->beam_m) { snprintf(line, sizeof(line), "%s%u m BEAM", v->length_m ? "  /  " : "", v->beam_m); strlcat(text, line, sizeof(text)); }
        if (v->draft_m > 0.0f) { snprintf(line, sizeof(line), "%s%.1f m DRAFT", (v->length_m || v->beam_m) ? "  /  " : "", v->draft_m); strlcat(text, line, sizeof(text)); }
    }
    snprintf(line, sizeof(line), "\n\nPOSITION\n%.5f, %.5f", v->latitude, v->longitude);
    strlcat(text, line, sizeof(text));
    lv_obj_t *details = add_label(card, text, &lv_font_montserrat_16, 0xB8C9DA);
    lv_obj_set_pos(details, 0, 98); lv_obj_set_width(details, 555);
    lv_obj_set_style_text_line_space(details, 6, 0);
    add_vessel_silhouette(card, v, 275, 205, 270);

    vessel_track_panel = lv_obj_create(card); lv_obj_set_size(vessel_track_panel, 555, 120);
    lv_obj_set_pos(vessel_track_panel, 0, 315); style_card(vessel_track_panel);
    add_label(vessel_track_panel, "RECENT AIS TRACK  /  OPEN NAVIGATION VIEW  >",
              &lv_font_montserrat_14, 0x67D7FF);
    vessel_track_summary_label = add_label(vessel_track_panel,
        "REQUESTING VESSEL HISTORY...", &lv_font_montserrat_16, 0xFFB84D);
    lv_obj_set_pos(vessel_track_summary_label, 0, 48);
    lv_obj_add_flag(vessel_track_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(vessel_track_panel, lv_color_hex(0x17334B), LV_STATE_PRESSED);
    lv_obj_add_event_cb(vessel_track_panel, show_vessel_track_page, LV_EVENT_PRESSED, NULL);
    vessel_track_mmsi = v->mmsi; vessel_track_version = 0;
    if (maritime_service_is_direct()) {
        /* Direct AIS mode is standalone: never wait ten seconds for the old
         * Mac gateway just to open a vessel. Use history recorded on-panel. */
        ESP_ERROR_CHECK_WITHOUT_ABORT(vessel_detail_service_request_local(v->mmsi));
    } else {
        char detail_url[280]; strlcpy(detail_url, CONFIG_MARITIME_FEED_URL, sizeof(detail_url));
        char *feed_path = strstr(detail_url, "/v1/maritime");
        if (feed_path) *feed_path = '\0';
        char vessel_path[48]; snprintf(vessel_path, sizeof(vessel_path), "/v1/vessel/%lu",
                                       (unsigned long)v->mmsi);
        strlcat(detail_url, vessel_path, sizeof(detail_url));
        ESP_ERROR_CHECK_WITHOUT_ABORT(vessel_detail_service_request(detail_url, v->mmsi));
    }

    lv_obj_t *speed_dial = create_nautical_dial(card, 585, 78, 150);
    lv_obj_t *speed_arc = lv_arc_create(speed_dial); lv_obj_set_size(speed_arc, 112, 112);
    lv_obj_set_pos(speed_arc, 19, 19); lv_arc_set_range(speed_arc, 0, 300);
    lv_arc_set_bg_angles(speed_arc, 135, 45);
    lv_arc_set_value(speed_arc, (int)lroundf(fminf(v->speed_knots, 30.0f) * 10.0f));
    lv_obj_remove_style(speed_arc, NULL, LV_PART_KNOB); lv_obj_clear_flag(speed_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(speed_arc, lv_color_hex(0x17334B), LV_PART_MAIN);
    lv_obj_set_style_arc_color(speed_arc, lv_color_hex(0x39D98A), LV_PART_INDICATOR);
    lv_obj_t *speed_title = add_label(speed_dial, "SPEED", &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_align(speed_title, LV_ALIGN_TOP_MID, 0, 31);
    char speed[24]; snprintf(speed, sizeof(speed), "%.1f\nkn", v->speed_knots);
    lv_obj_t *speed_label = add_label(speed_dial, speed, &lv_font_montserrat_20, 0xF5F9FF);
    lv_obj_align(speed_label, LV_ALIGN_CENTER, 0, 15);
    lv_obj_set_style_text_align(speed_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t *compass = create_nautical_dial(card, 755, 78, 150);
    lv_obj_t *north = add_label(compass, "N", &lv_font_montserrat_14, 0xFFB84D);
    lv_obj_align(north, LV_ALIGN_TOP_MID, 0, 13);
    lv_obj_t *east = add_label(compass, "E", &lv_font_montserrat_14, 0x6F849D);
    lv_obj_align(east, LV_ALIGN_RIGHT_MID, -13, 0);
    lv_obj_t *south = add_label(compass, "S", &lv_font_montserrat_14, 0x6F849D);
    lv_obj_align(south, LV_ALIGN_BOTTOM_MID, 0, -13);
    lv_obj_t *west = add_label(compass, "W", &lv_font_montserrat_14, 0x6F849D);
    lv_obj_align(west, LV_ALIGN_LEFT_MID, 13, 0);
    lv_obj_t *pointer = add_label(compass, LV_SYMBOL_UP, &lv_font_montserrat_20, 0x39D98A);
    lv_obj_align(pointer, LV_ALIGN_CENTER, 0, -25);
    lv_obj_set_style_transform_pivot_x(pointer, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(pointer, 25, 0);
    lv_obj_set_style_transform_rotation(pointer, (int32_t)lroundf(v->course * 10.0f), 0);
    char course[32]; snprintf(course, sizeof(course), "%.0f°  %s\nCOG", v->course,
                              compass_direction(v->course));
    lv_obj_t *course_label = add_label(compass, course, &lv_font_montserrat_16, 0xF5F9FF);
    lv_obj_align(course_label, LV_ALIGN_CENTER, 0, 17);
    lv_obj_set_style_text_align(course_label, LV_TEXT_ALIGN_CENTER, 0);
    if (v->heading <= 359) {
        char heading_text[55];
        int difference = (int)lroundf(v->course) - (int)v->heading;
        while (difference > 180) difference -= 360;
        while (difference < -180) difference += 360;
        snprintf(heading_text, sizeof(heading_text), "HDG %03u°  /  SET %+d°", v->heading, difference);
        lv_obj_t *heading_label = add_label(card, heading_text, &lv_font_montserrat_14, 0x91A4BC);
        lv_obj_set_pos(heading_label, 755, 226);
    }

    lv_obj_t *profile = lv_obj_create(card); lv_obj_set_size(profile, 320, 180);
    lv_obj_set_pos(profile, 585, 255); style_card(profile);
    vessel_passage_label = add_label(profile, "PASSAGE PLAN  /  REQUESTING...  >",
                                     &lv_font_montserrat_14, 0x67D7FF);
    lv_obj_set_pos(vessel_passage_label, 0, 0);
    lv_obj_set_width(vessel_passage_label, 285);
    lv_obj_add_flag(profile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(profile, lv_color_hex(0x17334B), LV_STATE_PRESSED);
    lv_obj_add_event_cb(profile, show_vessel_route_plan, LV_EVENT_PRESSED, NULL);

    bool favorite = vessel_is_favorite(v->mmsi);
    vessel_favorite_button = add_modal_action_icon(card, "", -160,
        favorite ? 0xFFCF5A : 0xB8C9DA, toggle_favorite_vessel, (void *)(uintptr_t)v->mmsi);
    vessel_favorite_button_label = lv_obj_get_child(vessel_favorite_button, 0);
    vessel_favorite_star = add_vector_star(vessel_favorite_button, favorite);
    vessel_alert_button = add_modal_action_icon(card, LV_SYMBOL_BELL, -106, 0xB8C9DA,
        show_vessel_alert_controls, (void *)(uintptr_t)v->mmsi);
    if (!vessel_is_favorite(v->mmsi)) lv_obj_add_flag(vessel_alert_button, LV_OBJ_FLAG_HIDDEN);
    vessel_camera_button = add_modal_action_icon(card, LV_SYMBOL_VIDEO, -52, 0x67D7FF,
        open_passage_camera, NULL);
    vessel_camera_button_label = lv_obj_get_child(vessel_camera_button, 0);
    lv_obj_add_flag(vessel_camera_button, LV_OBJ_FLAG_HIDDEN);
    add_modal_close(card, close_vessel_details);
}

static void show_vessel_dossier(size_t index)
{
    if (index < maritime_render_snapshot.vessel_count)
        show_vessel_dossier_record(&maritime_render_snapshot.vessels[index]);
}

static void show_vessel_details(lv_event_t *event)
{
    show_vessel_dossier((size_t)(uintptr_t)lv_event_get_user_data(event));
}

static void show_roster_vessel(lv_event_t *event)
{
    size_t row = (size_t)(uintptr_t)lv_event_get_user_data(event);
    if (row < maritime_roster_capacity && maritime_roster_indices[row] != SIZE_MAX)
        show_vessel_dossier(maritime_roster_indices[row]);
}

static void show_waterway_vessel(lv_event_t *event)
{
    size_t row = (size_t)(uintptr_t)lv_event_get_user_data(event);
    if (row < 7 && waterway_traffic_indices[row] != SIZE_MAX)
        show_vessel_dossier(waterway_traffic_indices[row]);
}

static void show_favorite_vessel(lv_event_t *event)
{
    size_t slot = (size_t)(uintptr_t)lv_event_get_user_data(event);
    if (slot < APP_MARITIME_FAVORITES_MAX && maritime_favorite_dossier_valid[slot])
        show_vessel_dossier_record(&maritime_favorite_dossier[slot]);
}

static void open_passage_row(lv_event_t *event)
{
    size_t encoded = (size_t)(uintptr_t)lv_event_get_user_data(event);
    size_t index = SIZE_MAX;
    if (encoded & 0x100) {
        size_t row = encoded & 0xff;
        if (row < 4) index = passage_approach_indices[row];
    } else if (encoded < 5) index = passage_event_indices[encoded];
    if (index != SIZE_MAX) show_vessel_dossier(index);
}

static void passage_filter_changed(lv_event_t *event)
{
    (void)event;
    /* The five-second dashboard refresh reapplies the new local filter. */
    if (passage_event_label) lv_label_set_text(passage_event_label, "APPLYING FILTER...");
}

static bool passage_filter_match(unsigned filter, uint32_t mmsi,
                                 const char *checkpoint, const char *region)
{
    if (filter == 0) return true;
    if (filter == 1) return vessel_is_favorite(mmsi);
    if (filter == 2)
        return (region && strcmp(region, "detroit") == 0) ||
               (checkpoint && (strstr(checkpoint, "Belle") || strstr(checkpoint, "Detroit") ||
                strstr(checkpoint, "Ambassador") || strstr(checkpoint, "Fighting") ||
                strstr(checkpoint, "St. Clair")));
    if (filter == 3) return (checkpoint && (strstr(checkpoint, "Soo") || strstr(checkpoint, "Whitefish"))) ||
                            (region && strcmp(region, "superior") == 0);
    if (filter == 4) return checkpoint && strstr(checkpoint, "Welland");
    if (filter == 5) return checkpoint && (strstr(checkpoint, "St. Lawrence") ||
                                            strstr(checkpoint, "Thousand Islands"));
    return true;
}

static void toggle_favorite_vessel(lv_event_t *event)
{
    uint32_t mmsi = (uint32_t)(uintptr_t)lv_event_get_user_data(event);
    if (!mmsi) return;
    size_t empty = APP_MARITIME_FAVORITES_MAX;
    size_t changed_slot = APP_MARITIME_FAVORITES_MAX;
    bool selected = true;
    for (size_t i = 0; i < APP_MARITIME_FAVORITES_MAX; ++i) {
        if (app_state.favorite_vessel_mmsi[i] == mmsi) {
            app_state.favorite_vessel_mmsi[i] = 0;
            changed_slot = i;
            selected = false;
            empty = APP_MARITIME_FAVORITES_MAX;
            break;
        }
        if (!app_state.favorite_vessel_mmsi[i] && empty == APP_MARITIME_FAVORITES_MAX)
            empty = i;
    }
    if (selected && empty < APP_MARITIME_FAVORITES_MAX) {
        app_state.favorite_vessel_mmsi[empty] = mmsi;
        changed_slot = empty;
    } else if (selected && empty == APP_MARITIME_FAVORITES_MAX) {
        return;
    }
    if (changed_slot < APP_MARITIME_FAVORITES_MAX) {
        uint16_t bit = (uint16_t)(1U << changed_slot);
        if (selected) {
            app_state.favorite_alert_mask |= bit;
            app_state.favorite_camera_mask |= bit;
            if (app_state.maritime_horn_enabled) app_state.favorite_horn_mask |= bit;
            app_state.favorite_alert_lead_minutes[changed_slot] = 15;
            if (vessel_alert_button) lv_obj_clear_flag(vessel_alert_button, LV_OBJ_FLAG_HIDDEN);
        } else {
            app_state.favorite_alert_mask &= (uint16_t)~bit;
            app_state.favorite_horn_mask &= (uint16_t)~bit;
            app_state.favorite_camera_mask &= (uint16_t)~bit;
            if (vessel_alert_button) lv_obj_add_flag(vessel_alert_button, LV_OBJ_FLAG_HIDDEN);
        }
    }
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
    lv_obj_t *button = lv_event_get_target_obj(event);
    if (vessel_favorite_star) {
        if (selected) lv_obj_add_state(vessel_favorite_star, LV_STATE_CHECKED);
        else lv_obj_remove_state(vessel_favorite_star, LV_STATE_CHECKED);
        lv_obj_invalidate(vessel_favorite_star);
    }
    if (button && lv_obj_get_width(button) < 300) {
        lv_obj_t *label = lv_obj_get_child(button, 0);
        if (label) {
            if (lv_obj_get_width(button) > 60)
                lv_label_set_text(label, selected ? "FAVORITE" : "ADD FAVORITE");
        }
    }
}

static void maritime_region_changed(lv_event_t *event)
{
    static const char *const regions[] = {
        "detroit", "superior", "michigan", "huron", "erie", "america", "all",
        "hormuz", "panama", "english", "singapore", "suez", "bosporus"
    };
    lv_obj_t *dropdown = lv_event_get_target_obj(event);
    uint32_t selected = lv_dropdown_get_selected(dropdown);
    if (selected < sizeof(regions) / sizeof(regions[0])) {
        maritime_rendered_at = 0;
        maritime_ui_rendered_at = 0;
        ESP_ERROR_CHECK_WITHOUT_ABORT(maritime_service_set_region(regions[selected]));
        if (maritime_source_label)
            lv_label_set_text(maritime_source_label, "REGIONAL AIS  /  SWITCHING REGION");
    }
}

static void refresh_vessel_track(void)
{
    if (!vessel_track_panel || !vessel_track_mmsi) return;
    vessel_detail_result_t result;
    if (!vessel_detail_service_copy_latest(&result) || result.mmsi != vessel_track_mmsi ||
        result.status == VESSEL_DETAIL_LOADING || result.version == vessel_track_version) return;
    vessel_track_version = result.version;
    if (vessel_track_chart) render_vessel_track_chart();
    if (vessel_passage_label) {
        char passage[220] = "PASSAGE PLAN";
        for (size_t i = 0; i < result.passage_count && i < 2; ++i) {
            char line[68];
            if (result.passage[i].eta_minutes >= 0)
                snprintf(line, sizeof(line), "\n%s  %s  %.1f nm / %d min",
                         strcmp(result.passage[i].status, "passed") == 0 ? "PASSED" :
                         (strcmp(result.passage[i].status, "current") == 0 ? "NOW" : "NEXT"),
                         result.passage[i].name, result.passage[i].distance_nm,
                         result.passage[i].eta_minutes);
            else snprintf(line, sizeof(line), "\nPASSED %s  %.1f nm",
                          result.passage[i].name, result.passage[i].distance_nm);
            strlcat(passage, line, sizeof(passage));
        }
        if (!result.passage_count) strlcat(passage, "\nNO ROUTE PREDICTION", sizeof(passage));
        if (result.recent_passage_count) {
            char recent[80];
            int64_t age_minutes = (maritime_render_snapshot.generated_at_utc -
                                   result.recent_passages[0].observed_at_utc) / 60;
            if (age_minutes < 0) age_minutes = 0;
            snprintf(recent, sizeof(recent), "\nLAST: %.28s  /  %lldm",
                     result.recent_passages[0].checkpoint, (long long)age_minutes);
            strlcat(passage, recent, sizeof(passage));
        }
        lv_label_set_text(vessel_passage_label, passage);
    }
    if (vessel_camera_button) {
        if (result.camera_available) {
            if (vessel_camera_button_label) lv_label_set_text(vessel_camera_button_label, LV_SYMBOL_VIDEO);
            lv_obj_clear_flag(vessel_camera_button, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(vessel_camera_button, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (result.status != VESSEL_DETAIL_READY || result.track_count < 2) {
        if (vessel_track_summary_label) {
            lv_label_set_text(vessel_track_summary_label,
                result.status == VESSEL_DETAIL_ERROR ? "TRACK REQUEST UNAVAILABLE" :
                "BUILDING TRACK  /  MORE POSITION REPORTS NEEDED");
            lv_obj_set_style_text_color(vessel_track_summary_label,
                lv_color_hex(result.status == VESSEL_DETAIL_ERROR ? 0xFF6B6B : 0x91A4BC), 0);
        }
        return;
    }
    int64_t minutes = (result.track[result.track_count - 1].observed_at_utc -
                       result.track[0].observed_at_utc) / 60;
    double distance_nm = 0.0;
    for (size_t i = 1; i < result.track_count; ++i) {
        double mean_lat = (result.track[i - 1].latitude + result.track[i].latitude) * 0.5;
        double dy = (result.track[i].latitude - result.track[i - 1].latitude) * 60.0;
        double dx = (result.track[i].longitude - result.track[i - 1].longitude) * 60.0 *
                    cos(mean_lat * M_PI / 180.0);
        distance_nm += sqrt(dx * dx + dy * dy);
    }
    double average_knots = minutes > 0 ? distance_nm / ((double)minutes / 60.0) : 0.0;
    char caption[150]; snprintf(caption, sizeof(caption),
        "%u FIXES  /  %lld MIN  /  %.2f NM  /  AVG %.1f kn\nTAP FOR FULL TRACK, RANGE AND POSITION DETAIL",
        (unsigned)result.track_count, (long long)minutes, distance_nm, average_knots);
    if (vessel_track_summary_label) {
        lv_label_set_text(vessel_track_summary_label, caption);
        lv_obj_set_style_text_color(vessel_track_summary_label, lv_color_hex(0xB8C9DA), 0);
    }
}

static void refresh_maritime_dashboard(lv_timer_t *timer)
{
    (void)timer;
    refresh_vessel_track();
    if (vessel_search_status_label) {
        vessel_search_result_t search;
        if (vessel_search_service_copy_latest(&search) && search.version != vessel_search_version) {
            vessel_search_version = search.version; vessel_search_snapshot = search;
            for (size_t i = 0; i < VESSEL_SEARCH_MAX_RESULTS; ++i)
                if (vessel_search_rows[i]) lv_obj_add_flag(vessel_search_rows[i], LV_OBJ_FLAG_HIDDEN);
            if (search.status == VESSEL_SEARCH_LOADING)
                lv_label_set_text(vessel_search_status_label, "SEARCHING GATEWAY HISTORY...");
            else if (search.status == VESSEL_SEARCH_ERROR)
                lv_label_set_text(vessel_search_status_label, "SEARCH UNAVAILABLE  /  CHECK GATEWAY");
            else if (!search.count)
                lv_label_set_text(vessel_search_status_label, "NO MATCHES IN THE 30-DAY VESSEL ARCHIVE");
            else {
                char status[64]; snprintf(status, sizeof(status), "%u MATCH%s  /  TAP FOR DOSSIER",
                    (unsigned)search.count, search.count == 1 ? "" : "ES");
                lv_label_set_text(vessel_search_status_label, status);
                for (size_t i = 0; i < search.count && i < VESSEL_SEARCH_MAX_RESULTS; ++i) {
                    const maritime_vessel_t *v = &search.vessels[i]; char line[150];
                    snprintf(line, sizeof(line), "%-28.28s  MMSI %lu%s%s  %s  >",
                        v->name[0] ? v->name : "UNKNOWN VESSEL", (unsigned long)v->mmsi,
                        v->call_sign[0] ? "  CALL " : "", v->call_sign,
                        v->region[0] ? v->region : "GREAT LAKES");
                    lv_label_set_text(vessel_search_row_labels[i], line);
                    lv_obj_clear_flag(vessel_search_rows[i], LV_OBJ_FLAG_HIDDEN);
                }
            }
        }
    }
    if (detroit_camera_image && detroit_camera_status) {
        camera_result_t camera;
        if (camera_service_copy_latest(&camera)) {
            if (camera.status == CAMERA_READY && camera.version != detroit_camera_version) {
                if (detroit_camera_descriptor.data) {
                    lv_image_cache_drop(&detroit_camera_descriptor);
                    lv_image_header_cache_drop(&detroit_camera_descriptor);
                }
                memset(&detroit_camera_descriptor, 0, sizeof(detroit_camera_descriptor));
                detroit_camera_descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
                detroit_camera_descriptor.header.cf = LV_COLOR_FORMAT_RAW;
                detroit_camera_descriptor.header.w = 800;
                detroit_camera_descriptor.header.h = 450;
                detroit_camera_descriptor.data = camera.data;
                detroit_camera_descriptor.data_size = camera.data_size;
                lv_image_set_src(detroit_camera_image, &detroit_camera_descriptor);
                lv_obj_clear_flag(detroit_camera_image, LV_OBJ_FLAG_HIDDEN);
                lv_obj_add_flag(detroit_camera_status, LV_OBJ_FLAG_HIDDEN);
                detroit_camera_version = camera.version;
            } else if (camera.status == CAMERA_ERROR) {
                lv_label_set_text(detroit_camera_status,
                                  "CAMERA FRAME UNAVAILABLE\nUse the QR code for live video.");
                lv_obj_set_style_text_color(detroit_camera_status, lv_color_hex(0xFF6B6B), 0);
            }
        }
    }
    if (!maritime_service_copy_latest(&maritime_latest_result)) return;
    maritime_result_t *result = &maritime_latest_result;
    maritime_live_update(result, time(NULL));
    if (app_state.maritime_alerts_enabled && result->status == MARITIME_CURRENT) {
        const maritime_vessel_t *approaching = NULL;
        size_t approaching_slot = APP_MARITIME_FAVORITES_MAX;
        for (size_t i = 0; i < result->snapshot.vessel_count; ++i) {
            const maritime_vessel_t *v = &result->snapshot.vessels[i];
            size_t slot = favorite_vessel_slot(v->mmsi);
            if (slot >= APP_MARITIME_FAVORITES_MAX ||
                !(app_state.favorite_alert_mask & (1U << slot)) || !v->next_checkpoint[0]) continue;
            uint8_t lead = app_state.favorite_alert_lead_minutes[slot];
            if (!lead) lead = 15;
            if (v->checkpoint_eta_minutes < 1 || v->checkpoint_eta_minutes > lead) continue;
            if (!approaching || v->checkpoint_eta_minutes < approaching->checkpoint_eta_minutes) {
                approaching = v; approaching_slot = slot;
            }
        }
        if (approaching) {
            time_t now = time(NULL);
            int64_t elapsed = (int64_t)now - app_state.last_maritime_alert_utc;
            bool same_recent = app_state.last_maritime_alert_mmsi == approaching->mmsi && elapsed < 3600;
            bool any_recent = app_state.last_maritime_alert_utc > 0 && elapsed < 600;
            if (now > 1704067200 && !same_recent && !any_recent) {
                app_state.last_maritime_alert_mmsi = approaching->mmsi;
                app_state.last_maritime_alert_utc = now;
                ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
                bool camera_allowed = approaching_slot < APP_MARITIME_FAVORITES_MAX &&
                    (app_state.favorite_camera_mask & (1U << approaching_slot));
                show_vessel_passage_alert(approaching, camera_allowed);
                if (app_state.maritime_horn_enabled && approaching_slot < APP_MARITIME_FAVORITES_MAX &&
                    (app_state.favorite_horn_mask & (1U << approaching_slot)))
                    ESP_ERROR_CHECK_WITHOUT_ABORT(audio_alert_play_horn());
            }
        }
    }
    if (!maritime_source_label) return;
    char cached_status[72];
    const char *status = "REGIONAL AIS  /  CONNECTING"; uint32_t color = 0xFFB84D;
    if (result->status == MARITIME_CURRENT) { status = result->snapshot.provider_connected ?
        "REGIONAL AIS  /  LIVE" : "GATEWAY LIVE  /  AIS RECONNECTING";
        color = result->snapshot.provider_connected ? 0x39D98A : 0xFFB84D; }
    else if (result->status == MARITIME_CACHED) {
        format_cached_source("REGIONAL AIS", result->snapshot.generated_at_utc,
                             cached_status, sizeof(cached_status));
        status = cached_status; color = 0xFFB84D;
    }
    else if (result->status == MARITIME_ERROR) { status = "REGIONAL AIS  /  GATEWAY OFFLINE"; color = 0xFF6B6B; }
    if (strcmp(lv_label_get_text(maritime_source_label), status) != 0) {
        lv_label_set_text(maritime_source_label, status);
        lv_obj_set_style_text_color(maritime_source_label, lv_color_hex(color), 0);
        set_status_lamp(maritime_status_lamp, color);
    }
    if (result->status != MARITIME_CURRENT && result->status != MARITIME_CACHED) return;
    maritime_render_snapshot = result->snapshot;
    if (result->snapshot.generated_at_utc == maritime_ui_rendered_at) return;
    maritime_ui_rendered_at = result->snapshot.generated_at_utc;

    if (maritime_overview_stats_label) {
        unsigned underway = 0, stopped = 0, upbound = 0, downbound = 0;
        unsigned fresh = 0, stale = 0, favorite_live = 0, approaches = 0;
        float speed_total = 0.0f, max_speed = 0.0f;
        for (size_t i = 0; i < result->snapshot.vessel_count; ++i) {
            const maritime_vessel_t *v = &result->snapshot.vessels[i];
            int64_t age = result->snapshot.generated_at_utc - v->updated_at_utc;
            if (age <= 600) fresh++; else stale++;
            if (vessel_is_favorite(v->mmsi)) favorite_live++;
            if (v->next_checkpoint[0] && v->checkpoint_eta_minutes >= 0 &&
                v->checkpoint_eta_minutes <= 60) approaches++;
            if (v->speed_knots >= 1.0f) {
                underway++; speed_total += v->speed_knots;
                if (v->speed_knots > max_speed) max_speed = v->speed_knots;
                if (v->course < 90.0f || v->course >= 270.0f) upbound++;
                else downbound++;
            } else stopped++;
        }
        char value[32];
        snprintf(value, sizeof(value), "%u", (unsigned)result->snapshot.vessel_count);
        lv_label_set_text(maritime_count_label, value);
        snprintf(value, sizeof(value), "%u", underway);
        lv_label_set_text(maritime_overview_underway_label, value);
        snprintf(value, sizeof(value), "%u", favorite_live);
        lv_label_set_text(maritime_overview_fleet_label, value);
        const float average_speed = underway ? speed_total / underway : 0.0f;
        char instrument_values[6][32];
        char instrument_details[6][64];
        snprintf(instrument_values[0], sizeof(instrument_values[0]), "%u", upbound);
        snprintf(instrument_values[1], sizeof(instrument_values[1]), "%u", downbound);
        snprintf(instrument_values[2], sizeof(instrument_values[2]), "%u", stopped);
        snprintf(instrument_values[3], sizeof(instrument_values[3]), "%.1f kn", average_speed);
        snprintf(instrument_values[4], sizeof(instrument_values[4]), "%.1f kn", max_speed);
        snprintf(instrument_values[5], sizeof(instrument_values[5]), "%u / %u", fresh, stale);
        strlcpy(instrument_details[0], "NORTH / UPBOUND", sizeof(instrument_details[0]));
        strlcpy(instrument_details[1], "SOUTH / DOWNBOUND", sizeof(instrument_details[1]));
        strlcpy(instrument_details[2], "BELOW 1 KNOT", sizeof(instrument_details[2]));
        snprintf(instrument_details[3], sizeof(instrument_details[3]), "%u MOVING TARGETS", underway);
        strlcpy(instrument_details[4], "FASTEST TARGET", sizeof(instrument_details[4]));
        snprintf(instrument_details[5], sizeof(instrument_details[5]),
                 "%llu MSG  /  %u PASS  /  %u ETA",
                 (unsigned long long)result->snapshot.gateway.messages,
                 result->snapshot.passage_count_24h, approaches);
        for (unsigned i = 0; i < 6; ++i) {
            lv_label_set_text(maritime_overview_instrument_values[i], instrument_values[i]);
            lv_label_set_text(maritime_overview_instrument_details[i], instrument_details[i]);
        }

        for (size_t i = 0; i < 3; ++i) {
            const maritime_waterway_t *water = &result->snapshot.waterways[i];
            char level[32], conditions[64];
            if (water->valid) snprintf(level, sizeof(level), "%.3f m", water->level_m_igld85);
            else strlcpy(level, "--", sizeof(level));
            if (water->valid && water->conditions_valid)
                snprintf(conditions, sizeof(conditions), "%.1f C  /  WIND %.1f kn",
                         water->temperature_c, water->wind_knots);
            else strlcpy(conditions, water->valid ? "CONDITIONS --" : "DATA UNAVAILABLE",
                         sizeof(conditions));
            lv_label_set_text(maritime_overview_waterway_values[i], level);
            lv_label_set_text(maritime_overview_waterway_details[i], conditions);
            lv_obj_align(maritime_overview_waterway_details[i], LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        }
    }

    if (event_center_rows[0]) {
        unsigned approach_count = 0, favorite_count = 0, row_count = 0;
        size_t approach_indices[MARITIME_MAX_VESSELS];
        size_t approach_total = 0;
        for (size_t i = 0; i < result->snapshot.vessel_count; ++i) {
            const maritime_vessel_t *v = &result->snapshot.vessels[i];
            if (vessel_is_favorite(v->mmsi)) favorite_count++;
            if (v->next_checkpoint[0] && v->checkpoint_eta_minutes >= 0 &&
                v->checkpoint_eta_minutes <= 60) {
                approach_indices[approach_total++] = i;
                approach_count++;
            }
        }
        for (size_t i = 1; i < approach_total; ++i) {
            size_t candidate = approach_indices[i], j = i;
            while (j > 0 && result->snapshot.vessels[approach_indices[j - 1]].checkpoint_eta_minutes >
                            result->snapshot.vessels[candidate].checkpoint_eta_minutes) {
                approach_indices[j] = approach_indices[j - 1]; j--;
            }
            approach_indices[j] = candidate;
        }
        char value[32];
        snprintf(value, sizeof(value), "%u", approach_count);
        lv_label_set_text(event_center_status_labels[0], value);
        snprintf(value, sizeof(value), "%u LIVE", favorite_count);
        lv_label_set_text(event_center_status_labels[1], value);
        snprintf(value, sizeof(value), "%u", result->snapshot.passage_count_24h);
        lv_label_set_text(event_center_status_labels[2], value);
        for (size_t i = 0; i < 8; ++i) {
            event_center_dossier_valid[i] = false;
            if (event_center_rows[i]) lv_obj_add_flag(event_center_rows[i], LV_OBJ_FLAG_HIDDEN);
        }
        for (size_t i = 0; i < approach_total && row_count < 3; ++i) {
            const maritime_vessel_t *v = &result->snapshot.vessels[approach_indices[i]];
            char line[180];
            const char *phase = v->checkpoint_eta_minutes <= 5 ? "PASSING NOW" :
                                (v->checkpoint_eta_minutes <= 20 ? "FINAL APPROACH" : "APPROACHING");
            snprintf(line, sizeof(line), "%s  /  %.25s%s\n%.28s  /  ETA %d MIN  /  %.1f kn",
                     phase, v->name, vessel_is_favorite(v->mmsi) ? "  /  FLEET" : "",
                     v->next_checkpoint, v->checkpoint_eta_minutes,
                     v->speed_knots);
            lv_label_set_text(event_center_row_labels[row_count], line);
            lv_obj_set_style_text_color(event_center_row_labels[row_count],
                lv_color_hex(v->checkpoint_eta_minutes <= 5 ? 0xFFB84D : 0xD6E7F5), 0);
            event_center_dossier[row_count] = *v;
            event_center_dossier_valid[row_count] = true;
            lv_obj_clear_flag(event_center_rows[row_count], LV_OBJ_FLAG_HIDDEN);
            row_count++;
        }
        for (size_t i = 0; i < result->snapshot.passage_count && row_count < 5; ++i) {
            const maritime_passage_t *p = &result->snapshot.passages[i];
            int64_t age = (result->snapshot.generated_at_utc - p->observed_at_utc) / 60;
            if (age < 0) age = 0;
            char line[180];
            snprintf(line, sizeof(line), "CONFIRMED  /  %.25s\n%.25s  /  %.11s  /  %lld MIN AGO",
                     p->name, p->checkpoint, p->direction, (long long)age);
            lv_label_set_text(event_center_row_labels[row_count], line);
            lv_obj_set_style_text_color(event_center_row_labels[row_count], lv_color_hex(0x91A4BC), 0);
            maritime_vessel_t *saved = &event_center_dossier[row_count];
            memset(saved, 0, sizeof(*saved));
            saved->mmsi = p->mmsi;
            strlcpy(saved->name, p->name, sizeof(saved->name));
            strlcpy(saved->movement, "CONFIRMED PASSAGE", sizeof(saved->movement));
            strlcpy(saved->next_checkpoint, p->checkpoint, sizeof(saved->next_checkpoint));
            saved->updated_at_utc = p->observed_at_utc;
            saved->heading = 511; saved->checkpoint_eta_minutes = -1;
            for (size_t j = 0; j < result->snapshot.vessel_count; ++j)
                if (result->snapshot.vessels[j].mmsi == p->mmsi) {
                    *saved = result->snapshot.vessels[j]; break;
                }
            event_center_dossier_valid[row_count] = true;
            lv_obj_clear_flag(event_center_rows[row_count], LV_OBJ_FLAG_HIDDEN);
            row_count++;
        }
        if (!row_count) {
            lv_label_set_text(event_center_row_labels[0],
                "QUIET WATCH  /  NO APPROACHES OR CONFIRMED PASSAGES IN THE CURRENT WINDOW");
            lv_obj_set_style_text_color(event_center_row_labels[0], lv_color_hex(0x91A4BC), 0);
            lv_obj_clear_flag(event_center_rows[0], LV_OBJ_FLAG_HIDDEN);
        }
        if (event_center_pulse_label) {
            char pulse[300];
            const maritime_vessel_t *next = approach_total ?
                &result->snapshot.vessels[approach_indices[0]] : NULL;
            snprintf(pulse, sizeof(pulse),
                "NEXT MOVEMENT\n%s\n%s\n\n"
                "FLEET STATUS\n%u FAVORITE%s LIVE\n\n"
                "NETWORK\n%u AIS TARGETS\n%u PASSAGES TODAY",
                next ? next->name : "QUIET WATCH",
                next ? next->next_checkpoint : "NO ETA INSIDE 60 MIN",
                favorite_count, favorite_count == 1 ? "" : "S",
                (unsigned)result->snapshot.vessel_count,
                result->snapshot.passage_count_24h);
            lv_label_set_text(event_center_pulse_label, pulse);
        }
    }

    if (passage_event_label && passage_approach_label) {
        unsigned filter = passage_filter_dropdown ? lv_dropdown_get_selected(passage_filter_dropdown) : 0;
        unsigned event_rows = 0;
        for (size_t row = 0; row < 5; ++row) {
            passage_event_indices[row] = SIZE_MAX;
            if (passage_event_rows[row]) lv_obj_add_flag(passage_event_rows[row], LV_OBJ_FLAG_HIDDEN);
        }
        for (size_t i = 0; i < result->snapshot.passage_count && event_rows < 5; ++i) {
            const maritime_passage_t *p = &result->snapshot.passages[i];
            if (!passage_filter_match(filter, p->mmsi, p->checkpoint, NULL)) continue;
            int64_t age_minutes = (result->snapshot.generated_at_utc - p->observed_at_utc) / 60;
            if (age_minutes < 0) age_minutes = 0;
            char age[24];
            if (age_minutes < 60) snprintf(age, sizeof(age), "%lldm", (long long)age_minutes);
            else if (age_minutes < 1440) snprintf(age, sizeof(age), "%lldh", (long long)(age_minutes / 60));
            else snprintf(age, sizeof(age), "%lldd", (long long)(age_minutes / 1440));
            char line[110];
            snprintf(line, sizeof(line), "%s%-22.22s  %-19.19s\n%-10.10s  /  %s AGO",
                     vessel_is_favorite(p->mmsi) ? "FAV " : "", p->name[0] ? p->name : "UNKNOWN",
                     p->checkpoint, p->direction[0] ? p->direction : "PASSAGE", age);
            size_t live_index = SIZE_MAX;
            for (size_t j = 0; j < result->snapshot.vessel_count; ++j)
                if (result->snapshot.vessels[j].mmsi == p->mmsi) { live_index = j; break; }
            passage_event_indices[event_rows] = live_index;
            lv_label_set_text(passage_event_row_labels[event_rows], line);
            lv_obj_set_style_text_color(passage_event_row_labels[event_rows],
                                        lv_color_hex(live_index == SIZE_MAX ? 0x71869F : 0xDDEBFA), 0);
            lv_obj_clear_flag(passage_event_rows[event_rows], LV_OBJ_FLAG_HIDDEN);
            event_rows++;
        }
        if (event_rows) lv_obj_add_flag(passage_event_label, LV_OBJ_FLAG_HIDDEN);
        else { lv_label_set_text(passage_event_label, "NO CROSSINGS MATCH THIS FILTER");
               lv_obj_clear_flag(passage_event_label, LV_OBJ_FLAG_HIDDEN); }
        char count[20]; snprintf(count, sizeof(count), "%u",
                                 result->snapshot.passage_count_24h);
        if (passage_count_label) lv_label_set_text(passage_count_label, count);

        unsigned shown = 0;
        for (size_t row = 0; row < 4; ++row) {
            passage_approach_indices[row] = SIZE_MAX;
            if (passage_approach_rows[row]) lv_obj_add_flag(passage_approach_rows[row], LV_OBJ_FLAG_HIDDEN);
        }
        for (size_t i = 0; i < result->snapshot.vessel_count && shown < 4; ++i) {
            const maritime_vessel_t *v = &result->snapshot.vessels[i];
            if (!v->next_checkpoint[0] || v->checkpoint_eta_minutes < 1 ||
                v->checkpoint_eta_minutes > 180) continue;
            if (!passage_filter_match(filter, v->mmsi, v->next_checkpoint, v->region)) continue;
            char line[104];
            snprintf(line, sizeof(line), "%s%.24s\n%.24s  /  ~%d MIN",
                     vessel_is_favorite(v->mmsi) ? "FAV " : "",
                     v->name[0] ? v->name : "UNKNOWN", v->next_checkpoint,
                     v->checkpoint_eta_minutes);
            passage_approach_indices[shown] = i;
            lv_label_set_text(passage_approach_row_labels[shown], line);
            lv_obj_clear_flag(passage_approach_rows[shown], LV_OBJ_FLAG_HIDDEN);
            shown++;
        }
        if (shown) lv_obj_add_flag(passage_approach_label, LV_OBJ_FLAG_HIDDEN);
        else { lv_label_set_text(passage_approach_label,
                                 "NO MATCHING VESSELS\nWITHIN THREE HOURS");
               lv_obj_clear_flag(passage_approach_label, LV_OBJ_FLAG_HIDDEN); }
    }

    if (waterway_count_labels[0]) {
        unsigned counts[3] = {0};
        unsigned board_rows = 0;
        for (size_t row = 0; row < 7; ++row) {
            waterway_traffic_indices[row] = SIZE_MAX;
            if (waterway_traffic_rows[row]) lv_obj_add_flag(waterway_traffic_rows[row], LV_OBJ_FLAG_HIDDEN);
        }
        for (size_t i = 0; i < result->snapshot.vessel_count; ++i) {
            const maritime_vessel_t *v = &result->snapshot.vessels[i];
            for (size_t zone = 0; zone < 3; ++zone) {
                if (!vessel_in_waterway(v, zone)) continue;
                counts[zone]++;
                if (board_rows < 7) {
                    char line[128];
                    int64_t age_seconds = result->snapshot.generated_at_utc - v->updated_at_utc;
                    if (age_seconds < 0) age_seconds = 0;
                    unsigned age_minutes = (unsigned)(age_seconds / 60);
                    char age[24];
                    if (age_minutes >= 10) snprintf(age, sizeof(age), "STALE %um", age_minutes);
                    else if (age_minutes > 0) snprintf(age, sizeof(age), "%um ago", age_minutes);
                    else strlcpy(age, "LIVE", sizeof(age));
                    int eta = waterway_eta_minutes(v, zone);
                    char eta_text[16];
                    if (eta >= 0) snprintf(eta_text, sizeof(eta_text), "ETA %dm", eta);
                    else strlcpy(eta_text, "ETA --", sizeof(eta_text));
                    snprintf(line, sizeof(line), "%-13.13s %-21.21s %-10.10s %4.1f kn  %-8s %s",
                             zone == 0 ? "SOO" : (zone == 1 ? "WELLAND" : "ST. LAWRENCE"),
                             v->name[0] ? v->name : "UNKNOWN VESSEL",
                             waterway_direction(v, zone), v->speed_knots, eta_text, age);
                    waterway_traffic_indices[board_rows] = i;
                    if (waterway_traffic_row_labels[board_rows])
                        lv_label_set_text(waterway_traffic_row_labels[board_rows], line);
                    if (waterway_traffic_rows[board_rows])
                        lv_obj_clear_flag(waterway_traffic_rows[board_rows], LV_OBJ_FLAG_HIDDEN);
                    board_rows++;
                }
            }
        }
        for (size_t zone = 0; zone < 3; ++zone) {
            char value[32];
            snprintf(value, sizeof(value), "%u VESSEL%s", counts[zone], counts[zone] == 1 ? "" : "S");
            if (strcmp(lv_label_get_text(waterway_count_labels[zone]), value) != 0)
                lv_label_set_text(waterway_count_labels[zone], value);
            const maritime_waterway_t *water = &result->snapshot.waterways[zone];
            char detail[80];
            if (water->valid && water->conditions_valid)
                snprintf(detail, sizeof(detail), "%.3f m  /  %.1f C  /  WIND %.1f kn",
                         water->level_m_igld85, water->temperature_c, water->wind_knots);
            else if (water->valid) snprintf(detail, sizeof(detail), "LEVEL %.3f m IGLD85  /  NOAA",
                                            water->level_m_igld85);
            else strlcpy(detail, "WATER LEVEL DATA UNAVAILABLE", sizeof(detail));
            if (waterway_detail_labels[zone] &&
                strcmp(lv_label_get_text(waterway_detail_labels[zone]), detail) != 0)
                lv_label_set_text(waterway_detail_labels[zone], detail);
            uint32_t lamp = result->status == MARITIME_CACHED ? 0xFFB84D :
                            (counts[zone] ? 0x39D98A : 0x67D7FF);
            set_status_lamp(waterway_status_lamps[zone], lamp);
        }
        if (waterway_traffic_label) {
            const char *message = board_rows ? "TAP ANY VESSEL FOR FULL DOSSIER" :
                "NO ACTIVE TARGETS INSIDE THE THREE APPROACH ZONES";
            lv_label_set_text(waterway_traffic_label, message);
            if (board_rows) lv_obj_add_flag(waterway_traffic_label, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_clear_flag(waterway_traffic_label, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (maritime_count_label && maritime_closest_label) {
        char text[64];
        snprintf(text, sizeof(text), "%u", (unsigned)result->snapshot.vessel_count);
        if (strcmp(lv_label_get_text(maritime_count_label), text) != 0)
            lv_label_set_text(maritime_count_label, text);
        if (!result->snapshot.vessel_count) {
            if (strcmp(lv_label_get_text(maritime_closest_label), "NO ACTIVE TARGETS") != 0)
                lv_label_set_text(maritime_closest_label, "NO ACTIVE TARGETS");
        } else {
            size_t closest = 0; double closest_distance = 1e9;
            for (size_t i = 0; i < result->snapshot.vessel_count; ++i) {
                double dx = (result->snapshot.vessels[i].longitude - app_state.longitude) *
                            cos(app_state.latitude * 0.01745329252);
                double dy = result->snapshot.vessels[i].latitude - app_state.latitude;
                double distance = sqrt(dx * dx + dy * dy);
                if (distance < closest_distance) { closest_distance = distance; closest = i; }
            }
            const char *name = result->snapshot.vessels[closest].name;
            if (strcmp(lv_label_get_text(maritime_closest_label), name) != 0)
                lv_label_set_text(maritime_closest_label, name);
        }
    }

    if (maritime_direction_label || maritime_roster_label) {
        unsigned upbound = 0, downbound = 0, stopped = 0;
        for (size_t i = 0; i < result->snapshot.vessel_count; ++i) {
            const maritime_vessel_t *v = &result->snapshot.vessels[i];
            const char *direction;
            if (v->speed_knots < 1.0f) { stopped++; direction = "--"; }
            else if (v->course < 90.0f || v->course >= 270.0f) { upbound++; direction = "UP"; }
            else { downbound++; direction = "DN"; }
            if (i < maritime_roster_capacity && maritime_roster_rows[i]) {
                int64_t age_seconds = result->snapshot.generated_at_utc - v->updated_at_utc;
                if (age_seconds < 0) age_seconds = 0;
                char age[32];
                if (age_seconds >= 600) snprintf(age, sizeof(age), "STALE %lldm", (long long)(age_seconds / 60));
                else if (age_seconds >= 60) snprintf(age, sizeof(age), "%lldm", (long long)(age_seconds / 60));
                else strlcpy(age, "LIVE", sizeof(age));
                char line[120];
                if (active_maritime_page == MARITIME_MAP)
                    snprintf(line, sizeof(line), "%-28.28s  %-4s  %4.1f kn  %-8s  >",
                             v->name[0] ? v->name : "UNKNOWN VESSEL", direction,
                             v->speed_knots, age);
                else
                    snprintf(line, sizeof(line), "%-17.17s  %s  %4.1fkn  >",
                             v->name[0] ? v->name : "UNKNOWN", direction, v->speed_knots);
                maritime_roster_indices[i] = i;
                lv_label_set_text(maritime_roster_row_labels[i], line);
                lv_obj_clear_flag(maritime_roster_rows[i], LV_OBJ_FLAG_HIDDEN);
            }
        }
        for (size_t i = result->snapshot.vessel_count; i < maritime_roster_capacity; ++i) {
            maritime_roster_indices[i] = SIZE_MAX;
            if (maritime_roster_rows[i]) lv_obj_add_flag(maritime_roster_rows[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (maritime_direction_label) {
            char flow[100];
            snprintf(flow, sizeof(flow), "UPBOUND  %u     DOWNBOUND  %u     STOPPED  %u",
                     upbound, downbound, stopped);
            if (strcmp(lv_label_get_text(maritime_direction_label), flow) != 0)
                lv_label_set_text(maritime_direction_label, flow);
        }
        if (maritime_roster_label) {
            if (result->snapshot.vessel_count)
                lv_obj_add_flag(maritime_roster_label, LV_OBJ_FLAG_HIDDEN);
            else {
                lv_label_set_text(maritime_roster_label, "NO ACTIVE VESSELS");
                lv_obj_clear_flag(maritime_roster_label, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    if (maritime_watch_label) {
        char watch[420] = "";
        unsigned predictions = 0;
        for (size_t i = 0; i < result->snapshot.vessel_count && predictions < 2; ++i) {
            const maritime_vessel_t *v = &result->snapshot.vessels[i];
            if (!v->next_checkpoint[0] || v->checkpoint_eta_minutes < 0) continue;
            char line[130];
            snprintf(line, sizeof(line), "%s\n%s  /  ~%d MIN\n%s\n",
                     v->name[0] ? v->name : "UNKNOWN VESSEL", v->next_checkpoint,
                     v->checkpoint_eta_minutes,
                     v->course < 90.0f || v->course >= 270.0f ? "UPBOUND" : "DOWNBOUND");
            strlcat(watch, line, sizeof(watch));
            predictions++;
        }
        if (!predictions) strlcpy(watch, "NO ACTIVE CHECKPOINT APPROACHES\n\nWatching Belle Isle, downtown,\nAmbassador Bridge and Fighting Island.", sizeof(watch));
        if (strcmp(lv_label_get_text(maritime_watch_label), watch) != 0)
            lv_label_set_text(maritime_watch_label, watch);
    }

    if (maritime_favorite_buttons[0]) {
        unsigned saved = 0;
        for (size_t i = 0; i < APP_MARITIME_FAVORITES_MAX; ++i)
            if (app_state.favorite_vessel_mmsi[i]) saved++;
        char status_text[96];
        snprintf(status_text, sizeof(status_text),
                 "%u SAVED  •  AIS %s  •  TAP A CARD FOR VESSEL DOSSIER",
                 saved, result->snapshot.provider_connected ? "LIVE" : "OFFLINE");
        if (maritime_favorites_status &&
            strcmp(lv_label_get_text(maritime_favorites_status), status_text) != 0)
            lv_label_set_text(maritime_favorites_status, status_text);
        for (size_t i = 0; i < 8; ++i) {
            lv_obj_t *button = maritime_favorite_buttons[i];
            lv_obj_t *label = lv_obj_get_child(button, 0);
            uint32_t saved_mmsi = app_state.favorite_vessel_mmsi[i];
            maritime_favorite_snapshot_indices[i] = SIZE_MAX;
            maritime_favorite_dossier_valid[i] = false;
            if (!saved_mmsi) {
                if (!lv_obj_has_flag(button, LV_OBJ_FLAG_HIDDEN))
                    lv_obj_add_flag(button, LV_OBJ_FLAG_HIDDEN);
                continue;
            }
            const maritime_vessel_t *v = NULL;
            for (size_t j = 0; j < result->snapshot.vessel_count; ++j) {
                if (result->snapshot.vessels[j].mmsi == saved_mmsi) {
                    v = &result->snapshot.vessels[j];
                    maritime_favorite_snapshot_indices[i] = j;
                    break;
                }
            }
            char button_text[180];
            if (v) {
                maritime_favorite_dossier[i] = *v;
                maritime_favorite_dossier_valid[i] = true;
                int age_minutes = (int)((result->snapshot.generated_at_utc - v->updated_at_utc) / 60);
                if (age_minutes < 0) age_minutes = 0;
                const char *direction = v->speed_knots < 1.0f ? "STOPPED" :
                    (v->course < 90.0f || v->course >= 270.0f ? "UPBOUND" : "DOWNBOUND");
                if (v->next_checkpoint[0] && v->checkpoint_eta_minutes >= 0)
                    snprintf(button_text, sizeof(button_text),
                             "★  %-25.25s   LIVE %dm\n%s  •  %.1f kn  •  %s  ~%d MIN",
                             v->name[0] ? v->name : "UNKNOWN VESSEL", age_minutes,
                             direction, v->speed_knots, v->next_checkpoint,
                             v->checkpoint_eta_minutes);
                else
                    snprintf(button_text, sizeof(button_text),
                             "★  %-25.25s   LIVE %dm\n%s  •  %.1f kn  •  %s",
                             v->name[0] ? v->name : "UNKNOWN VESSEL", age_minutes,
                             direction, v->speed_knots,
                             v->destination[0] ? v->destination : v->region);
            } else {
                const maritime_fleet_vessel_t *history = NULL;
                for (size_t j = 0; j < result->snapshot.fleet_count; ++j)
                    if (result->snapshot.fleet[j].mmsi == saved_mmsi) {
                        history = &result->snapshot.fleet[j]; break;
                    }
                if (history && history->updated_at_utc > 0) {
                    maritime_vessel_t *saved = &maritime_favorite_dossier[i];
                    memset(saved, 0, sizeof(*saved));
                    saved->mmsi = history->mmsi;
                    strlcpy(saved->name, history->name, sizeof(saved->name));
                    strlcpy(saved->region, history->region, sizeof(saved->region));
                    strlcpy(saved->movement, "LAST KNOWN", sizeof(saved->movement));
                    if (history->last_checkpoint[0])
                        strlcpy(saved->next_checkpoint, history->last_checkpoint,
                                sizeof(saved->next_checkpoint));
                    saved->latitude = history->latitude;
                    saved->longitude = history->longitude;
                    saved->speed_knots = history->speed_knots;
                    saved->course = history->course;
                    saved->heading = 511;
                    saved->updated_at_utc = history->updated_at_utc;
                    saved->checkpoint_eta_minutes = -1;
                    maritime_favorite_dossier_valid[i] = true;
                    int64_t age_minutes = (result->snapshot.generated_at_utc - history->updated_at_utc) / 60;
                    if (age_minutes < 0) age_minutes = 0;
                    char age[24];
                    if (age_minutes < 60) snprintf(age, sizeof(age), "%lldm AGO", (long long)age_minutes);
                    else if (age_minutes < 1440) snprintf(age, sizeof(age), "%lldh AGO", (long long)(age_minutes / 60));
                    else snprintf(age, sizeof(age), "%lldd AGO", (long long)(age_minutes / 1440));
                    snprintf(button_text, sizeof(button_text),
                             "★  %-25.25s   LAST SEEN %s\n%.12s  •  %.5f, %.5f%s%s",
                             history->name[0] ? history->name : "UNKNOWN VESSEL", age,
                             history->region[0] ? history->region : "GREAT LAKES",
                             history->latitude, history->longitude,
                             history->last_checkpoint[0] ? "  •  " : "",
                             history->last_checkpoint);
                } else {
                    maritime_vessel_t *saved = &maritime_favorite_dossier[i];
                    memset(saved, 0, sizeof(*saved));
                    saved->mmsi = saved_mmsi;
                    snprintf(saved->name, sizeof(saved->name), "VESSEL %lu",
                             (unsigned long)saved_mmsi);
                    strlcpy(saved->region, "GREAT LAKES", sizeof(saved->region));
                    strlcpy(saved->movement, "AWAITING AIS", sizeof(saved->movement));
                    saved->heading = 511;
                    saved->updated_at_utc = result->snapshot.generated_at_utc;
                    saved->checkpoint_eta_minutes = -1;
                    maritime_favorite_dossier_valid[i] = true;
                    snprintf(button_text, sizeof(button_text),
                             "★  MMSI %lu   OUTSIDE AIS WINDOW\nSAVED TO FLEET  •  AWAITING FIRST POSITION REPORT",
                             (unsigned long)saved_mmsi);
                }
            }
            if (strcmp(lv_label_get_text(label), button_text) != 0) {
                lv_label_set_text(label, button_text);
                lv_obj_set_style_border_color(button,
                    lv_color_hex(UI_PANEL_BORDER_COLOR), 0);
                lv_obj_set_style_text_color(label, lv_color_hex(v ? 0xEAF7FF : 0x91A4BC), 0);
            }
            if (lv_obj_has_flag(button, LV_OBJ_FLAG_HIDDEN))
                lv_obj_clear_flag(button, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (result->snapshot.generated_at_utc == maritime_rendered_at || !maritime_map_layer) return;
    maritime_rendered_at = result->snapshot.generated_at_utc;
    for (size_t i = 0; i < MARITIME_MAX_VESSELS; ++i) {
        lv_obj_t *marker = maritime_markers[i];
        if (!marker || i >= maritime_render_snapshot.vessel_count) {
            if (marker && maritime_marker_state[i] != 0) {
                lv_obj_add_flag(marker, LV_OBJ_FLAG_HIDDEN);
                maritime_marker_state[i] = 0;
            }
            continue;
        }
        const maritime_vessel_t *v = &maritime_render_snapshot.vessels[i];
        int x = (int)((v->longitude + 83.805084) / 1.628723 * 573.0);
        int y = (int)((42.523736 - v->latitude) / 0.426533 * 190.0);
        if (x < 0 || x > 573 || y < 0 || y > 190) {
            if (maritime_marker_state[i] != 0) {
                lv_obj_add_flag(marker, LV_OBJ_FLAG_HIDDEN);
                maritime_marker_state[i] = 0;
            }
            continue;
        }
        uint8_t state = v->speed_knots > 1.0f ? 2 : 1;
        int marker_w = 20, marker_h = 20, radius = LV_RADIUS_CIRCLE;
        if (v->ship_type >= 70 && v->ship_type <= 79) { marker_w = 28; marker_h = 18; radius = 4; }
        else if (v->ship_type >= 80 && v->ship_type <= 89) { marker_w = 28; marker_h = 16; radius = 8; }
        else if (v->ship_type >= 60 && v->ship_type <= 69) { marker_w = 30; marker_h = 18; radius = 6; }
        else if (v->ship_type == 31 || v->ship_type == 32) { marker_w = 20; marker_h = 20; radius = 3; }
        if (maritime_marker_state[i] == 0 || maritime_marker_x[i] != x ||
            maritime_marker_y[i] != y) {
            lv_obj_set_pos(marker, x - marker_w / 2, y - marker_h / 2);
            maritime_marker_x[i] = x;
            maritime_marker_y[i] = y;
        }
        lv_obj_set_size(marker, marker_w, marker_h);
        lv_obj_set_style_radius(marker, radius, 0);
        if (maritime_marker_heading_icons[i]) {
            float bearing = v->heading <= 359 ? v->heading : v->course;
            lv_obj_set_style_transform_pivot_x(maritime_marker_heading_icons[i], 7, 0);
            lv_obj_set_style_transform_pivot_y(maritime_marker_heading_icons[i], 7, 0);
            lv_obj_set_style_transform_rotation(maritime_marker_heading_icons[i],
                                                 (int32_t)lroundf(bearing * 10.0f), 0);
        }
        if (maritime_marker_state[i] != state) {
            lv_obj_set_style_bg_color(marker,
                lv_color_hex(state == 2 ? 0x39D98A : 0xFF6B6B), 0);
        }
        if (maritime_marker_state[i] == 0) {
            lv_obj_clear_flag(marker, LV_OBJ_FLAG_HIDDEN);
        }
        maritime_marker_state[i] = state;
    }
}

static const char *solar_propagation(const solar_snapshot_t *solar)
{
    if(solar->schema_version>=2&&(solar->valid_metrics&7)!=7)return "DATA INCOMPLETE";
    if (solar->kp_index >= 6.0f || solar->radio_blackout >= 3) return "POOR / DISTURBED";
    if (solar->kp_index >= 4.0f || solar->a_index >= 20 || solar->radio_blackout) return "FAIR / VARIABLE";
    if (solar->solar_flux >= 120.0f) return "GOOD / ENHANCED";
    return "NORMAL / STABLE";
}

static uint32_t solar_condition_color(const solar_snapshot_t *solar)
{
    if (solar->kp_index >= 6.0f || solar->radio_blackout >= 3) return UI_EDITORIAL_DANGER;
    if (solar->kp_index >= 4.0f || solar->a_index >= 20 || solar->radio_blackout) return UI_AMBER;
    return UI_MINT;
}

static const char *solar_band_grade(const solar_snapshot_t *solar, size_t band, bool night)
{
    /* A compact operator-oriented model. It deliberately describes likely
     * propagation rather than pretending to be a point-to-point prediction. */
    static const uint8_t day_base[10]   = {0, 1, 2, 2, 2, 2, 1, 1, 0, 0};
    static const uint8_t night_base[10] = {2, 2, 2, 2, 2, 1, 0, 0, 0, 0};
    int grade = night ? night_base[band] : day_base[band];
    if (band >= 5 && solar->solar_flux >= 120.0f) grade++;
    if (band >= 7 && solar->solar_flux >= 150.0f) grade++;
    if (solar->kp_index >= 4.0f || solar->a_index >= 20) grade--;
    if (solar->radio_blackout >= 2) grade--;
    if (solar->kp_index >= 6.0f || solar->radio_blackout >= 4) grade--;
    if (grade < 0) grade = 0;
    if (grade > 2) grade = 2;
    return grade == 2 ? "GOOD" : (grade == 1 ? "FAIR" : "POOR");
}

static uint32_t solar_grade_color(const char *grade)
{
    if (!strcmp(grade, "GOOD")) return UI_MINT;
    if (!strcmp(grade, "FAIR")) return UI_AMBER;
    return UI_EDITORIAL_DANGER;
}

static const char *solar_scale_detail(size_t scale, uint8_t value)
{
    static const char *const descriptions[3][6] = {
        {"NONE", "MINOR", "MODERATE", "STRONG", "SEVERE", "EXTREME"},
        {"NONE", "MINOR", "MODERATE", "STRONG", "SEVERE", "EXTREME"},
        {"NONE", "MINOR", "MODERATE", "STRONG", "SEVERE", "EXTREME"},
    };
    return descriptions[scale][value <= 5 ? value : 5];
}

static uint32_t solar_scale_color(uint8_t value)
{
    if (!value) return UI_MINT;
    if (value <= 2) return UI_AMBER;
    if (value <= 4) return UI_AMBER;
    return UI_EDITORIAL_DANGER;
}

static lv_obj_t *solar_mini_panel(lv_obj_t *parent, int x, int y, int width, int height)
{
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_set_size(panel, width, height); lv_obj_set_pos(panel, x, y);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x091827), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(0x294C65), 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_radius(panel, 8, 0);
    lv_obj_set_style_pad_all(panel, 9, 0);
    lv_obj_set_style_shadow_width(panel, 0, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    ui_theme_adopt_panel(panel);
    return panel;
}

static void close_solar_explanation(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(button)));
}

static void show_solar_explanation(lv_event_t *event)
{
 unsigned index=(unsigned)(uintptr_t)lv_event_get_user_data(event);solar_result_t current={0};solar_service_copy_latest(&current);
 solar_detail_open(index,&current.snapshot,show_ham_menu,create_settings_screen);
}

static void refresh_solar_dashboard(lv_timer_t *timer)
{
    (void)timer;
    if (!solar_source_label) return;
    time_t now = time(NULL);
    if (now > 1704067200 && solar_local_clock_label) {
        struct tm local_time, utc_time;
        localtime_r(&now, &local_time); gmtime_r(&now, &utc_time);
        char local_text[32], utc_text[32], date_text[40];
        strftime(local_text, sizeof(local_text), "%I:%M:%S %p  LOCAL", &local_time);
        if (local_text[0] == '0') memmove(local_text, local_text + 1, strlen(local_text));
        strftime(utc_text, sizeof(utc_text), "%H:%M:%S  UTC", &utc_time);
        strftime(date_text, sizeof(date_text), "%B %d, %Y", &local_time);
        lv_label_set_text(solar_local_clock_label, local_text);
        lv_label_set_text(solar_utc_clock_label, utc_text);
        lv_label_set_text(solar_date_label, date_text);
    }
    if (!solar_started && solar_service_start() == ESP_OK) solar_started = true;
    solar_result_t result;
    if (!solar_service_copy_latest(&result)) return;
    char cached_status[72];
    const char *status = "NOAA SWPC  /  WAITING"; uint32_t color = UI_AMBER;
    if (result.status == SOLAR_CURRENT) { status = "NOAA SWPC  /  LIVE"; color = UI_MINT; }
    else if (result.status == SOLAR_CACHED) {
        format_cached_source("NOAA SWPC", result.snapshot.fetched_at_utc,
                             cached_status, sizeof(cached_status));
        status = cached_status; color = UI_AMBER;
    }
    else if (result.status == SOLAR_LOADING) status = "NOAA SWPC  /  UPDATING";
    else if (result.status == SOLAR_ERROR) { status = "NOAA SWPC  /  OFFLINE"; color = UI_EDITORIAL_DANGER; }
    lv_label_set_text(solar_source_label, status);
    lv_obj_set_style_text_color(solar_source_label, lv_color_hex(color), 0);
    if (result.status != SOLAR_CURRENT && result.status != SOLAR_CACHED) return;
    const solar_snapshot_t *s = &result.snapshot;
    if (solar_metrics_label) {
        int64_t remaining = s->fetched_at_utc + 30 * 60 - (int64_t)now;
        char refresh_text[48];
        if (remaining > 0)
            snprintf(refresh_text, sizeof(refresh_text), "NEXT REFRESH  %02lld:%02lld",
                     (long long)(remaining / 60), (long long)(remaining % 60));
        else strlcpy(refresh_text, "NEXT REFRESH  DUE", sizeof(refresh_text));
        lv_label_set_text(solar_metrics_label, refresh_text);
    }
    if (s->fetched_at_utc == solar_rendered_at) return;
    solar_rendered_at = s->fetched_at_utc;
    lv_label_set_text(solar_propagation_label, solar_propagation(s));
    lv_obj_set_style_text_color(solar_propagation_label,
                                lv_color_hex(solar_condition_color(s)), 0);

    char text[48];
    snprintf(text, sizeof(text), "%.0f", s->solar_flux);
    lv_label_set_text(solar_metric_value_labels[0], text);
    snprintf(text, sizeof(text), "%.1f", s->kp_index);
    lv_label_set_text(solar_metric_value_labels[1], text);
    snprintf(text, sizeof(text), "%d", s->a_index);
    lv_label_set_text(solar_metric_value_labels[2], text);
    snprintf(text, sizeof(text), "%s / %s", s->xray_class[0] ? s->xray_class : "--",
             s->flare_peak_class[0] ? s->flare_peak_class : "--");
    lv_label_set_text(solar_metric_value_labels[3], text);
    snprintf(text, sizeof(text), "%.0f", s->solar_wind_speed);
    lv_label_set_text(solar_metric_value_labels[4], text);
    snprintf(text, sizeof(text), "%.1f", s->magnetic_field);
    lv_label_set_text(solar_metric_value_labels[5], text);
    const uint32_t metric_colors[6] = {
        s->solar_flux >= 120.0f ? UI_MINT : (s->solar_flux >= 90.0f ? UI_TEXT : UI_AMBER),
        s->kp_index < 4.0f ? UI_MINT : (s->kp_index < 6.0f ? UI_AMBER : UI_EDITORIAL_DANGER),
        s->a_index < 20 ? UI_MINT : (s->a_index < 35 ? UI_AMBER : UI_EDITORIAL_DANGER),
        UI_TEXT,
        s->solar_wind_speed < 500.0f ? UI_MINT : (s->solar_wind_speed < 700.0f ? UI_AMBER : UI_EDITORIAL_DANGER),
        s->magnetic_field < 10.0f ? UI_MINT : (s->magnetic_field < 20.0f ? UI_AMBER : UI_EDITORIAL_DANGER),
    };
    for (size_t i = 0; i < 6; ++i)
        lv_obj_set_style_text_color(solar_metric_value_labels[i], lv_color_hex(metric_colors[i]), 0);

    if(s->schema_version>=2)for(unsigned i=0;i<6;i++)if(!(s->valid_metrics&(1U<<i))) {
      lv_label_set_text(solar_metric_value_labels[i],"--");lv_obj_set_style_text_color(solar_metric_value_labels[i],lv_color_hex(UI_MUTED),0);
    }
    const uint8_t scale_values[3] = {s->radio_blackout, s->radiation_storm, s->geomagnetic_storm};
    const char prefixes[3] = {'R', 'S', 'G'};
    for (size_t i = 0; i < 3; ++i) {
        snprintf(text, sizeof(text), "%c%u", prefixes[i], scale_values[i]);
        lv_label_set_text(solar_scale_value_labels[i], text);
        lv_label_set_text(solar_scale_detail_labels[i], solar_scale_detail(i, scale_values[i]));
        uint32_t scale_color = solar_scale_color(scale_values[i]);
        lv_obj_set_style_text_color(solar_scale_value_labels[i], lv_color_hex(scale_color), 0);
        lv_obj_set_style_text_color(solar_scale_detail_labels[i], lv_color_hex(scale_color), 0);
        solar_observatory_scale(&solar_view,i,scale_values[i],scale_color);
        if(s->schema_version>=2&&!(s->valid_metrics&(1U<<(6+i)))){lv_label_set_text(solar_scale_value_labels[i],"--");lv_label_set_text(solar_scale_detail_labels[i],"Unknown");}
    }

    for (size_t i = 0; i < 10; ++i) {
        const char *day = solar_band_grade(s, i, false);
        const char *night = solar_band_grade(s, i, true);
        lv_label_set_text(solar_band_day_labels[i], day);
        lv_label_set_text(solar_band_night_labels[i], night);
        lv_obj_set_style_text_color(solar_band_day_labels[i], lv_color_hex(solar_grade_color(day)), 0);
        lv_obj_set_style_text_color(solar_band_night_labels[i], lv_color_hex(solar_grade_color(night)), 0);
    }
    if(s->schema_version>=2&&(s->valid_metrics&7U)!=7U){
      lv_label_set_text(solar_propagation_label,"DATA INCOMPLETE");lv_obj_set_style_text_color(solar_propagation_label,lv_color_hex(UI_MUTED),0);
      for(unsigned i=0;i<10;i++){lv_label_set_text(solar_band_day_labels[i],"--");lv_label_set_text(solar_band_night_labels[i],"--");}
    }
    solar_observatory_fit(&solar_view);
}

static void create_solar_dashboard(lv_event_t *event)
{
    navigation_current=NAV_SOLAR;
    (void)event; prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_SOLAR);
    if (!solar_started) {
        esp_err_t result = solar_service_start();
        if (result == ESP_OK) solar_started = true;
        else ESP_LOGW(TAG, "Could not start solar service: %s", esp_err_to_name(result));
    }
    char callsign[20] = {0}, station[64];
    radio_spots_service_get_station_callsign(callsign, sizeof(callsign));
    if (callsign[0]) snprintf(station, sizeof(station), "%s  /  RF ENVIRONMENT", callsign);
    else snprintf(station, sizeof(station), "MISSION CONTROL  /  RF ENVIRONMENT");
    solar_observatory_create(&solar_view,station,show_ham_menu,create_settings_screen,show_solar_explanation);
    solar_station_label=solar_view.station;solar_source_label=solar_view.source;
    solar_propagation_label=solar_view.condition;solar_metrics_label=solar_view.refresh;
    solar_local_clock_label=solar_view.local;solar_utc_clock_label=solar_view.utc;solar_date_label=solar_view.date;
    for(unsigned i=0;i<6;i++)solar_metric_value_labels[i]=solar_view.metrics[i];
    for(unsigned i=0;i<10;i++){solar_band_day_labels[i]=solar_view.day[i];solar_band_night_labels[i]=solar_view.night[i];}
    for(unsigned i=0;i<3;i++){solar_scale_value_labels[i]=solar_view.scale_values[i];solar_scale_detail_labels[i]=solar_view.scale_details[i];}
    refresh_solar_dashboard(NULL);
}

static const char *pota_compass(float bearing)
{
    static const char *const points[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return points[((int)lroundf(bearing / 45.0f)) & 7];
}

static void close_pota_detail(lv_event_t *event)
{
    pota_detail_open = false;
    lv_obj_t *button = lv_event_get_target_obj(event);
    lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(button)));
}

static void show_pota_detail(lv_event_t *event)
{
    size_t index = (size_t)(uintptr_t)lv_event_get_user_data(event);
    if (!pota_ui_result || index >= pota_ui_result->snapshot.spot_count) return;
    pota_detail_open = true;
    pota_selected_spot = pota_ui_result->snapshot.spots[index];
    const pota_spot_t *spot = &pota_selected_spot;
    char frequency[24];
    pota_frequency_text(spot->frequency, frequency, sizeof(frequency));

    lv_obj_t *scrim = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 850, 430);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "PARK DOSSIER  /  LIVE POTA", &lv_font_montserrat_16, 0x67D7FF);
    lv_obj_t *reference = add_label(card, spot->reference, &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(reference, 0, 36);
    add_modal_close(card, close_pota_detail);

    lv_obj_t *park_name = add_label(card, spot->park_name[0] ? spot->park_name : "PARK NAME UNAVAILABLE",
                                    &lv_font_montserrat_20, 0x39D98A);
    lv_obj_set_width(park_name, 460); lv_obj_set_pos(park_name, 0, 79);
    char details[480];
    snprintf(details, sizeof(details),
             "ACTIVATOR       %s\nFREQUENCY       %s\nMODE            %s\n\n"
             "DISTANCE        %.1f MI\nBEARING         %03.0f DEG / %s\nLOCATION        %s\n"
             "COORDINATES     %.5f, %.5f",
             spot->activator[0] ? spot->activator : "--", frequency,
             spot->mode[0] ? spot->mode : "--", spot->distance_miles,
             spot->bearing_degrees, pota_compass(spot->bearing_degrees),
             spot->location[0] ? spot->location : "--",
             spot->latitude, spot->longitude);
    lv_obj_t *info = add_label(card, details, &lv_font_montserrat_16, 0xD6E7F5);
    lv_obj_set_pos(info, 0, 124); lv_obj_set_style_text_line_space(info, 7, 0);

    lv_obj_t *locator = lv_obj_create(card); lv_obj_set_size(locator, 280, 280);
    lv_obj_set_pos(locator, 520, 62); style_card(locator);
    lv_obj_set_style_bg_color(locator, lv_color_hex(0x071622), 0);
    add_label(locator, "STATION TO PARK", &lv_font_montserrat_14, 0x67D7FF);
    const int center_x = 118, center_y = 132, radial = 86;
    for (int ring = 1; ring <= 2; ++ring) {
        lv_obj_t *circle = lv_obj_create(locator); lv_obj_remove_style_all(circle);
        int diameter = radial * ring;
        lv_obj_set_size(circle, diameter, diameter);
        lv_obj_set_pos(circle, center_x - diameter / 2, center_y - diameter / 2);
        lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(circle, 1, 0);
        lv_obj_set_style_border_color(circle, lv_color_hex(0x294C65), 0);
    }
    float angle = (spot->bearing_degrees - 90.0f) * (float)M_PI / 180.0f;
    int park_x = center_x + (int)lroundf(cosf(angle) * radial);
    int park_y = center_y + (int)lroundf(sinf(angle) * radial);
    add_track_segment(locator, center_x, center_y, park_x, park_y, 0x39D98A);
    lv_obj_t *home = lv_obj_create(locator); lv_obj_remove_style_all(home);
    lv_obj_set_size(home, 12, 12); lv_obj_set_pos(home, center_x - 6, center_y - 6);
    lv_obj_set_style_bg_color(home, lv_color_hex(0x67D7FF), 0);
    lv_obj_set_style_bg_opa(home, LV_OPA_COVER, 0); lv_obj_set_style_radius(home, LV_RADIUS_CIRCLE, 0);
    lv_obj_t *park = lv_obj_create(locator); lv_obj_remove_style_all(park);
    lv_obj_set_size(park, 14, 14); lv_obj_set_pos(park, park_x - 7, park_y - 7);
    lv_obj_set_style_bg_color(park, lv_color_hex(0x39D98A), 0);
    lv_obj_set_style_bg_opa(park, LV_OPA_COVER, 0); lv_obj_set_style_radius(park, LV_RADIUS_CIRCLE, 0);
    char path[80]; snprintf(path, sizeof(path), "%.1f MI  /  %03.0f DEG %s",
                            spot->distance_miles, spot->bearing_degrees,
                            pota_compass(spot->bearing_degrees));
    lv_obj_t *path_label = add_label(locator, path, &lv_font_montserrat_14, 0xF5F9FF);
    lv_obj_set_width(path_label, 236); lv_obj_set_style_text_align(path_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(path_label, LV_ALIGN_BOTTOM_MID, 0, -2);
    ham_page_style_apply(lv_layer_top(),0x14EF70);
}

static void pota_frequency_text(const char *raw, char *output, size_t size)
{
    double value = raw && raw[0] ? strtod(raw, NULL) : 0.0;
    if (value <= 0.0) strlcpy(output, "--", size);
    else {
        if (value >= 1000.0) value /= 1000.0;
        snprintf(output, size, "%.3f MHz", value);
    }
}

static uint32_t pota_mode_color(const char *mode)
{
    if (!mode || !mode[0]) return 0xA78BFA;
    if (strstr(mode, "CW")) return 0xFFCF5A;
    if (strstr(mode, "SSB") || strstr(mode, "USB") || strstr(mode, "LSB")) return 0x39D98A;
    if (strstr(mode, "FT") || strstr(mode, "DIG") || strstr(mode, "DATA")) return 0x67D7FF;
    return 0xC084FC;
}

/* Tiles live in a background-only layer. Installing a completed generation
 * cannot destroy the page, park controls, navigation drawer or dossier. */
static bool update_pota_map_view(const pota_map_result_t *map)
{
    if (!pota_map_layer || !pota_map_loading_label || !map) return false;
    if (!pota_map_matches(map, app_state.latitude, app_state.longitude, pota_requested_zoom)) return false;
    if (!map->ready) {
        const char *status = map->status[0] ? map->status : "PREPARING REGIONAL MAP...";
        if (strcmp(lv_label_get_text(pota_map_loading_label), status))
            lv_label_set_text(pota_map_loading_label, status);
        lv_obj_set_style_text_color(pota_map_loading_label,
                                    lv_color_hex(map->loading ? 0xB8C9DA : 0xFFB84D), 0);
        /* Leave an already usable map visible during transient loading. */
        if (!pota_map_ready) lv_obj_remove_flag(pota_map_loading_label, LV_OBJ_FLAG_HIDDEN);
        return false;
    }
    pota_map_result_t owned_map;
    pota_map_lease_t *lease = NULL;
    bool styled=aprs_map_style_acquire(map->generation,&owned_map,&lease);
    if(!styled){
        char feedback[80];aprs_map_style_feedback(feedback,sizeof(feedback));
        if(!pota_map_ready){lv_label_set_text(pota_map_loading_label,feedback);lv_obj_remove_flag(pota_map_loading_label,LV_OBJ_FLAG_HIDDEN);}
        return false; /* Never decode regional PNG tiles on the UI task. */
    }
    map = &owned_map;
    if (!pota_map_matches(map, app_state.latitude, app_state.longitude, pota_requested_zoom)) {
        pota_service_release_map(lease);
        return false;
    }
    if (pota_map_ready && map->generation == pota_map_rendered_generation && map->rgb565==pota_map_styled) {
        pota_service_release_map(lease);
        return false;
    }
    size_t count = map->tile_count;
    if (count > POTA_MAP_MAX_TILES) count = POTA_MAP_MAX_TILES;
    for (size_t i = 0; i < POTA_MAP_MAX_TILES; ++i) {
        lv_image_dsc_t *descriptor = &pota_map_descriptors[i];
        lv_image_cache_drop(descriptor);
        lv_image_header_cache_drop(descriptor);
        if (i >= count || !map->tiles[i].data || !map->tiles[i].size) {
            if (pota_map_tiles[i]) {
                lv_image_set_src(pota_map_tiles[i], NULL);
                lv_obj_add_flag(pota_map_tiles[i], LV_OBJ_FLAG_HIDDEN);
            }
            memset(descriptor, 0, sizeof(*descriptor));
            continue;
        }
        /* A descriptor address is a cache key; invalidate both caches before
         * reusing it for another tile payload. All widget work is on LVGL. */
        memset(descriptor, 0, sizeof(*descriptor));
        descriptor->header.magic = LV_IMAGE_HEADER_MAGIC;
        descriptor->header.cf = map->rgb565?LV_COLOR_FORMAT_RGB565:LV_COLOR_FORMAT_RAW_ALPHA;
        if(map->rgb565)descriptor->header.stride=POTA_MAP_TILE_SIZE*2;
        descriptor->header.w = POTA_MAP_TILE_SIZE;
        descriptor->header.h = POTA_MAP_TILE_SIZE;
        descriptor->data = map->tiles[i].data;
        descriptor->data_size = (uint32_t)map->tiles[i].size;
        if (!pota_map_tiles[i]) {
            pota_map_tiles[i] = lv_image_create(pota_map_layer);
            lv_obj_clear_flag(pota_map_tiles[i], LV_OBJ_FLAG_CLICKABLE);
        }
        lv_image_set_src(pota_map_tiles[i], descriptor);
        lv_obj_set_pos(pota_map_tiles[i], map->tiles[i].x, map->tiles[i].y);
        lv_obj_remove_flag(pota_map_tiles[i], LV_OBJ_FLAG_HIDDEN);
    }
    static const int ranges[] = {50, 100, 150};
    for (size_t i = 0; i < 3; ++i) {
        double radius = isfinite(map->miles_per_pixel) && map->miles_per_pixel > 0.01f ?
                        round(ranges[i] / map->miles_per_pixel) : 0;
        if (radius <= 0 || radius * 2 >= POTA_MAP_VIEW_HEIGHT - 8) {
            if (pota_range_rings[i]) lv_obj_add_flag(pota_range_rings[i], LV_OBJ_FLAG_HIDDEN);
            if (pota_range_labels[i]) lv_obj_add_flag(pota_range_labels[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        if (!pota_range_rings[i]) {
            pota_range_rings[i] = lv_obj_create(pota_plot);
            lv_obj_remove_style_all(pota_range_rings[i]);
            lv_obj_clear_flag(pota_range_rings[i], LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_style_radius(pota_range_rings[i], LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_border_width(pota_range_rings[i], ranges[i] == 100 ? 2 : 1, 0);
            lv_obj_set_style_border_color(pota_range_rings[i], lv_color_hex(HAM_PANEL_BORDER_COLOR), 0);
            lv_obj_set_style_border_opa(pota_range_rings[i], ranges[i] == 100 ? LV_OPA_70 : LV_OPA_40, 0);
            char label[16]; snprintf(label, sizeof(label), "%d MI", ranges[i]);
            pota_range_labels[i] = add_label(pota_plot, label, &lv_font_montserrat_14, 0xA3B9CD);
            lv_obj_clear_flag(pota_range_labels[i], LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_color(pota_range_labels[i],lv_color_hex(0x041322),0);
            lv_obj_set_style_bg_opa(pota_range_labels[i],LV_OPA_80,0);
            lv_obj_set_style_pad_hor(pota_range_labels[i],4,0);
            lv_obj_set_style_radius(pota_range_labels[i],3,0);
        }
        int r = (int)radius;
        lv_obj_set_size(pota_range_rings[i], r * 2, r * 2);
        lv_obj_set_pos(pota_range_rings[i], POTA_MAP_VIEW_WIDTH / 2 - r, POTA_MAP_VIEW_HEIGHT / 2 - r);
        lv_obj_set_pos(pota_range_labels[i], POTA_MAP_VIEW_WIDTH / 2 + 8, POTA_MAP_VIEW_HEIGHT / 2 - r + 6);
        lv_obj_remove_flag(pota_range_rings[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(pota_range_labels[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_add_flag(pota_map_loading_label, LV_OBJ_FLAG_HIDDEN);
    pota_map_rendered_generation = map->generation;
    pota_rendered_map = *map;
    pota_map_ready = true;pota_map_styled=map->rgb565;
    pota_service_release_map(pota_tile_lease);
    pota_tile_lease = lease;
    stability_diagnostics_mark_map_install();
    return true;
}

/* The rendered snapshot is also the hit-test snapshot. Do not replace it
 * while a press/dossier is active, even if the service has newer data. */
static void update_pota_dashboard_view(void)
{
    const pota_snapshot_t *snapshot = &pota_ui_result->snapshot;
    size_t count = snapshot->spot_count;
    if (count > POTA_MAX_SPOTS) count = POTA_MAX_SPOTS;
    unsigned within_100 = 0, on_map = 0;
    for (size_t i = 0; i < POTA_MAX_SPOTS; ++i) {
        bool visible = false;
        int16_t x = 0, y = 0;
        const pota_spot_t *spot = i < count ? &snapshot->spots[i] : NULL;
        if (spot) {
            if (spot->distance_miles <= 100.0f) ++within_100;
            if (pota_map_ready && pota_map_project(&pota_rendered_map,
                                                  spot->latitude, spot->longitude, &x, &y)) {
                ++on_map;
                visible = x >= 18 && x <= POTA_MAP_VIEW_WIDTH - 19 &&
                          y >= 18 && y <= POTA_MAP_VIEW_HEIGHT - 19;
            }
        }
        if (!visible) {
            if (pota_markers[i]) lv_obj_add_flag(pota_markers[i], LV_OBJ_FLAG_HIDDEN);
            if (i < 6 && pota_marker_labels[i])
                lv_obj_add_flag(pota_marker_labels[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        uint32_t color = pota_mode_color(spot->mode);
        if (!pota_markers[i]) {
            lv_obj_t *marker = lv_button_create(pota_plot); lv_obj_remove_style_all(marker);
            pota_markers[i] = marker;
            lv_obj_set_size(marker, 38, 38);
            lv_obj_set_style_bg_opa(marker, LV_OPA_TRANSP, 0);
            lv_obj_add_event_cb(marker, show_pota_detail, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)i);
            lv_obj_t *dot = lv_obj_create(marker); lv_obj_remove_style_all(dot);
            pota_marker_dots[i] = dot;
            lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_size(dot, i == 0 ? 14 : 11, i == 0 ? 14 : 11);
            lv_obj_center(dot);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_border_width(dot, 1, 0);
            lv_obj_set_style_border_color(dot, lv_color_hex(0xF5F9FF), 0);
            lv_obj_set_style_shadow_width(dot, 9, 0);
            lv_obj_set_style_shadow_opa(dot, LV_OPA_70, 0);
            if (i < 6) {
                pota_marker_labels[i] = add_label(pota_plot, "", &lv_font_montserrat_14, color);
                lv_obj_clear_flag(pota_marker_labels[i], LV_OBJ_FLAG_CLICKABLE);
                lv_obj_set_style_bg_color(pota_marker_labels[i],lv_color_hex(0x041322),0);
                lv_obj_set_style_bg_opa(pota_marker_labels[i],LV_OPA_80,0);
                lv_obj_set_style_pad_hor(pota_marker_labels[i],4,0);
                lv_obj_set_style_radius(pota_marker_labels[i],3,0);
                lv_label_set_long_mode(pota_marker_labels[i],LV_LABEL_LONG_DOT);
            }
        }
        lv_obj_set_pos(pota_markers[i], x - 19, y - 19);
        lv_obj_remove_flag(pota_markers[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(pota_marker_dots[i], lv_color_hex(color), 0);
        lv_obj_set_style_shadow_color(pota_marker_dots[i], lv_color_hex(color), 0);
        if (i < 6) {
            lv_obj_t *label = pota_marker_labels[i];
            lv_label_set_text(label, spot->reference);
            lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
            lv_point_t text_size;
            lv_text_get_size(&text_size,spot->reference,&lv_font_montserrat_14,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
            int width=text_size.x+8;if(width>164)width=164;
            lv_obj_set_size(label,width,20);
            int label_x=x+10;if(label_x+width>POTA_MAP_VIEW_WIDTH-4)label_x=x-width-10;
            if(label_x<4)label_x=4;
            lv_obj_set_pos(label,label_x,y-10);
            lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
        }
    }
    unsigned values[] = {snapshot->total_active, within_100, on_map};
    parks_observatory_counts(&parks_view,values);
    if (count) lv_obj_add_flag(pota_empty_label, LV_OBJ_FLAG_HIDDEN);
    else {
        lv_label_set_text(pota_empty_label, "NO ACTIVE PARKS REPORTED");
        lv_obj_remove_flag(pota_empty_label, LV_OBJ_FLAG_HIDDEN);
    }
    for (size_t i = 0; i < 5; ++i) {
        if (i >= count) {
            if (pota_park_rows[i]) lv_obj_add_flag(pota_park_rows[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const pota_spot_t *spot = &snapshot->spots[i];
        char frequency[24],name[80],distance[40];
        pota_frequency_text(spot->frequency,frequency,sizeof(frequency));
        snprintf(name,sizeof(name),"%s / %s",spot->reference,spot->activator);
        snprintf(distance,sizeof(distance),"%.0f MI %s",spot->distance_miles,pota_compass(spot->bearing_degrees));
        parks_observatory_row(&parks_view,i,name,distance,spot->mode[0]?spot->mode:"--",frequency,pota_mode_color(spot->mode));
        lv_obj_remove_flag(pota_park_rows[i], LV_OBJ_FLAG_HIDDEN);
    }
    /* Newly allocated markers must not obscure the map's required credit. */
    if (pota_attribution) lv_obj_move_foreground(pota_attribution);
}

static void refresh_pota_dashboard(lv_timer_t *timer)
{
    (void)timer;
    aprs_map_style_maintenance();
    if (pota_source_label && !pota_started &&
        pota_service_start(app_state.latitude, app_state.longitude) == ESP_OK) pota_started = true;
    if (!pota_source_label || !pota_ui_result) return;
    /* Even source-label invalidations can redraw through a translucent drawer.
     * Keep the entire covered POTA view still until dismissal/navigation. */
    if (navigation_drawer) return;
    pota_status_t pota_status;
    int64_t fetched_at;
    uint32_t revision;
    if (!pota_service_peek(&pota_status, &fetched_at, &revision)) return;
    char cached_status[72];
    const char *status = "POTA  /  WAITING"; uint32_t color = 0xFFB84D;
    if (pota_status == POTA_CURRENT) { status = "POTA  /  LIVE"; color = 0x39D98A; }
    else if (pota_status == POTA_CACHED) {
        format_cached_source("POTA", fetched_at,
                             cached_status, sizeof(cached_status));
        status = cached_status; color = 0xFFB84D;
    }
    else if (pota_status == POTA_LOADING) status = "POTA  /  SCANNING";
    else if (pota_status == POTA_ERROR) { status = "POTA  /  OFFLINE"; color = 0xFF6B6B; }
    if (strcmp(lv_label_get_text(pota_source_label), status)) lv_label_set_text(pota_source_label, status);
    lv_obj_set_style_text_color(pota_source_label, lv_color_hex(color), 0);
    if (pota_detail_open || !ui_heavy_refresh_allowed()) return;
    pota_map_result_t map_result = {0};
    bool have_map = pota_service_copy_map(&map_result);
    if (have_map && (!pota_map_matches(&map_result, app_state.latitude, app_state.longitude,
                                     pota_requested_zoom) || (!map_result.ready && !map_result.loading)) &&
        (!pota_map_request_tick || lv_tick_elaps(pota_map_request_tick) >=
            (pota_map_matches(&map_result, app_state.latitude, app_state.longitude, pota_requested_zoom) ?
             60000U : 5000U))) {
        pota_map_request_tick = lv_tick_get();
        pota_service_request_map_zoom(app_state.latitude, app_state.longitude,pota_requested_zoom);
    }
    bool map_changed = have_map && update_pota_map_view(&map_result);
    if (revision != pota_rendered_revision && pota_service_copy_latest(pota_ui_result) &&
        pota_ui_result->snapshot.schema_version) {
        update_pota_dashboard_view();
        pota_rendered_revision = pota_ui_result->snapshot_revision;
    } else if (map_changed && pota_ui_result->snapshot.schema_version) {
        update_pota_dashboard_view();
    }
}

static void pota_zoom_changed(lv_event_t *event)
{
    int step=(int)(intptr_t)lv_event_get_user_data(event);
    uint8_t zoom=(uint8_t)LV_CLAMP(POTA_MAP_MIN_ZOOM,(int)pota_requested_zoom+step,POTA_MAP_MAX_ZOOM);
    if(zoom==pota_requested_zoom)return;
    esp_err_t result=pota_service_request_map_zoom(app_state.latitude,app_state.longitude,zoom);
    if(result!=ESP_OK){lv_label_set_text(pota_map_loading_label,"Map request unavailable · try again");lv_obj_remove_flag(pota_map_loading_label,LV_OBJ_FLAG_HIDDEN);return;}
    pota_requested_zoom=zoom;pota_map_request_tick=lv_tick_get();
    char label[12];snprintf(label,sizeof(label),"Z%u",zoom);lv_label_set_text(parks_view.zoom_label,label);
    lv_obj_set_state(parks_view.zoom_minus,LV_STATE_DISABLED,zoom==POTA_MAP_MIN_ZOOM);
    lv_obj_set_state(parks_view.zoom_plus,LV_STATE_DISABLED,zoom==POTA_MAP_MAX_ZOOM);
}

static void create_pota_dashboard(lv_event_t *event)
{
    navigation_current=NAV_PARKS;
    (void)event; prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_POTA);
    if (!pota_ui_result)
        pota_ui_result = heap_caps_calloc(1, sizeof(*pota_ui_result),
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pota_started) {
        esp_err_t result = pota_service_start(app_state.latitude, app_state.longitude);
        if (result == ESP_OK) pota_started = true;
        else ESP_LOGW(TAG, "Could not start POTA service: %s", esp_err_to_name(result));
    }
    esp_err_t map_request = pota_service_request_map_zoom(app_state.latitude, app_state.longitude,pota_requested_zoom);
    if (map_request != ESP_OK)
        ESP_LOGW(TAG, "Could not start POTA map: %s", esp_err_to_name(map_request));
    pota_map_result_t map_result = {0};
    bool map_available = pota_service_copy_map(&map_result);
    bool available = pota_ui_result && pota_service_copy_latest(pota_ui_result) &&
        pota_ui_result->snapshot.schema_version;
    pota_rendered_revision = available ? pota_ui_result->snapshot_revision : 0;

    parks_observatory_create(&parks_view,show_ham_menu,create_settings_screen,create_my_pota_dashboard,show_pota_detail);
    lv_obj_add_event_cb(parks_view.zoom_minus,pota_zoom_changed,LV_EVENT_SHORT_CLICKED,(void*)(intptr_t)-1);
    lv_obj_add_event_cb(parks_view.zoom_plus,pota_zoom_changed,LV_EVENT_SHORT_CLICKED,(void*)(intptr_t)1);
    char zoom_text[12];snprintf(zoom_text,sizeof(zoom_text),"Z%u",pota_requested_zoom);lv_label_set_text(parks_view.zoom_label,zoom_text);
    pota_source_label=parks_view.source;pota_plot=parks_view.plot;pota_map_layer=parks_view.layer;
    pota_map_loading_label=parks_view.loading;pota_attribution=parks_view.attribution;
    pota_park_list=parks_view.list;pota_empty_label=parks_view.empty;
    for(unsigned i=0;i<3;i++)pota_stat_values[i]=parks_view.stats[i];
    for(unsigned i=0;i<5;i++){pota_park_rows[i]=parks_view.rows[i];pota_park_row_labels[i]=parks_view.names[i];}
    if (map_available) update_pota_map_view(&map_result);
    if (available) update_pota_dashboard_view();
    refresh_pota_dashboard(NULL);
}

static uint32_t aprs_type_color(aprs_station_type_t type)
{
    static const uint32_t colors[]={UI_MUTED,UI_AMBER,UI_MINT,0x98CFE4,0xBDAFCE,0xA7B1CF,0xD5A981};
    return colors[(unsigned)type<=APRS_STATION_OBJECT?type:0];
}

static const char *aprs_type_glyph(aprs_station_type_t type)
{
    switch (type) {
    case APRS_STATION_MOBILE: return "M";
    case APRS_STATION_FIXED: return "H";
    case APRS_STATION_WEATHER: return "W";
    case APRS_STATION_DIGIPEATER: return "D";
    case APRS_STATION_IGATE: return "I";
    case APRS_STATION_OBJECT: return "O";
    default: return "+";
    }
}

static void close_aprs_station_detail(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    lv_obj_delete_async(lv_obj_get_parent(lv_obj_get_parent(button)));
}

static void aprs_favorite_label_deleted(lv_event_t *event)
{
    (void)event; aprs_favorite_button_label = NULL;
    aprs_rendered_revision = UINT32_MAX; aprs_rendered_tick = 0;
}

static void toggle_aprs_favorite(lv_event_t *event)
{
    (void)event;
    esp_err_t result = aprs_service_toggle_favorite(aprs_selected_station.observation.identity);
    if (aprs_favorite_button_label)
        lv_label_set_text(aprs_favorite_button_label, result == ESP_OK ? "SAVING..." :
                          result == ESP_ERR_NO_MEM ? "FAVORITES FULL" : "TRY AGAIN");
    aprs_rendered_revision = UINT32_MAX;
}

static void aprs_trail_deleted(lv_event_t *event)
{
    (void)event; aprs_trail_plot = NULL;
    for (size_t i = 0; i < POTA_MAP_MAX_TILES; ++i) {
        lv_image_cache_drop(&aprs_trail_tiles[i]);
        lv_image_header_cache_drop(&aprs_trail_tiles[i]);
    }
    pota_service_release_map(aprs_trail_lease);
    aprs_trail_lease = NULL;
}

static void focus_aprs_station(lv_event_t *event)
{
    const aprs_observation_t *o=&aprs_selected_station.observation;
    if(!o->has_position||!isfinite(o->latitude)||!isfinite(o->longitude))return;
    aprs_focus_active=true;aprs_focus_latitude=o->latitude;aprs_focus_longitude=o->longitude;
    aprs_map_request_tick=0;aprs_rendered_revision=UINT32_MAX;aprs_rendered_tick=0;
    close_aprs_station_detail(event);
}

static void show_aprs_trail(lv_event_t *event)
{
    (void)event;
    if (aprs_trail_plot) return;
    aprs_track_t track = {0};
    bool found = aprs_service_copy_track(aprs_selected_station.observation.identity, &track);
    aprs_track_t saved={0};
    if(ham_alert_service_track(aprs_selected_station.observation.identity,&saved)) {
        for(unsigned i=0;i<track.count;i++) {
            if(saved.count && track.points[i].heard_at_utc<=saved.points[saved.count-1].heard_at_utc)continue;
            if(saved.count==APRS_TRACK_MAX){memmove(saved.points,saved.points+1,(APRS_TRACK_MAX-1)*sizeof(saved.points[0]));saved.count--;}
            saved.points[saved.count++]=track.points[i];
        }
        track=saved;found=true;
    }
    lv_obj_t *scrim = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0); lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 880, 470);
    lv_obj_center(card); style_card(card); ui_theme_panel(card,22);
    char title[80]; snprintf(title, sizeof(title), "%s / RECENT APRS TRAIL", aprs_selected_station.observation.identity);
    add_label(card, title, &lv_font_montserrat_20, 0x67D7FF);
    add_modal_close(card, close_aprs_station_detail);
    aprs_trail_plot = lv_obj_create(card); lv_obj_remove_style_all(aprs_trail_plot);
    lv_obj_set_size(aprs_trail_plot, POTA_MAP_VIEW_WIDTH, POTA_MAP_VIEW_HEIGHT); lv_obj_set_pos(aprs_trail_plot, 0, 52);
    lv_obj_clear_flag(aprs_trail_plot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(aprs_trail_plot, lv_color_hex(0x071622), 0); lv_obj_set_style_bg_opa(aprs_trail_plot, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(aprs_trail_plot, aprs_trail_deleted, LV_EVENT_DELETE, NULL);
    pota_map_result_t map = {0};
    bool ready = aprs_tile_lease != NULL;
    if (ready) {
        /* The trail must share the visible frame, not a pending zoom target. */
        map = aprs_rendered_map;
        aprs_trail_lease = aprs_tile_lease;
        pota_service_retain_map(aprs_trail_lease);
    }
    if (ready) for (size_t i = 0; i < map.tile_count; ++i) {
        if (!map.tiles[i].data || !map.tiles[i].size) continue;
        aprs_trail_tiles[i] = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_RGB565, .w = POTA_MAP_TILE_SIZE, .h = POTA_MAP_TILE_SIZE},
            .data = map.tiles[i].data, .data_size = map.tiles[i].size};
        lv_obj_t *tile = lv_image_create(aprs_trail_plot); lv_image_set_src(tile, &aprs_trail_tiles[i]);
        lv_obj_set_pos(tile, map.tiles[i].x, map.tiles[i].y);
    }
    unsigned visible = 0;
    bool previous_visible = false;
    for (size_t i = 0; ready && found && i < track.count; ++i) {
        int16_t x, y;
        bool inside = pota_map_project(&map, track.points[i].latitude, track.points[i].longitude, &x, &y) &&
            x >= 0 && y >= 0 && x < POTA_MAP_VIEW_WIDTH && y < POTA_MAP_VIEW_HEIGHT;
        if (!inside) { previous_visible = false; continue; }
        aprs_trail_points[i] = (lv_point_precise_t){x, y};
        if (previous_visible) {
            lv_obj_t *line = lv_line_create(aprs_trail_plot); lv_line_set_points(line, &aprs_trail_points[i - 1], 2);
            lv_obj_set_style_line_width(line, 3, 0); lv_obj_set_style_line_color(line, lv_color_hex(0x39D98A), 0);
        }
        lv_obj_t *dot = lv_obj_create(aprs_trail_plot); lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, i == track.count - 1 ? 12 : 6, i == track.count - 1 ? 12 : 6);
        lv_obj_set_pos(dot, x - (i == track.count - 1 ? 6 : 3), y - (i == track.count - 1 ? 6 : 3));
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0); lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(i == track.count - 1 ? 0xFFCF5A : 0x39D98A), 0);
        previous_visible = true; visible++;
    }
    char details[240]; snprintf(details, sizeof(details),
        "%u POSITION FIXES\n%u ON THIS MAP\n\nUP TO 32 POSITIONS\nFAVORITES INCLUDE SAVED\n\nGREEN / TRAIL\nYELLOW / LATEST\n\n%s",
        found ? track.count : 0, visible, !ready ? "MAP NOT READY" : !visible ? "NO POSITIONS IN VIEW" :
        track.count < 2 ? "WAITING FOR MOVEMENT" : "AVAILABLE OBSERVATION HISTORY");
    lv_obj_t *info = add_label(card, details, &lv_font_montserrat_14, 0xD6E7F5);
    lv_obj_set_width(info, 214); lv_obj_set_pos(info, 614, 64); lv_obj_set_style_text_line_space(info, 5, 0);
    lv_obj_t *credit = add_label(aprs_trail_plot, "(c) OpenStreetMap contributors", &lv_font_montserrat_14, 0xE7EEF6);
    lv_obj_set_style_bg_color(credit, lv_color_hex(0x071622), 0); lv_obj_set_style_bg_opa(credit, LV_OPA_80, 0);
    lv_obj_align(credit, LV_ALIGN_BOTTOM_RIGHT, -4, -3);
    ham_page_style_apply(lv_layer_top(),0x00C5FF);
}

static void show_aprs_station_detail(lv_event_t *event)
{
 size_t encoded=(size_t)(uintptr_t)lv_event_get_user_data(event);size_t row=encoded&0x0FFFU;
 if((encoded&0x1000U)&&row>=APRS_UI_ROWS)return;
 size_t index=encoded&0x1000U?aprs_station_row_indices[row]:encoded;
 if(!aprs_ui_result||index>=aprs_ui_result->snapshot.station_count)return;
 aprs_selected_station=aprs_ui_result->snapshot.stations[index];aprs_track_t track={0};aprs_service_copy_track(aprs_selected_station.observation.identity,&track);
 aprs_dossier_open(&aprs_selected_station,aprs_tile_lease?&aprs_rendered_map:NULL,aprs_tile_lease,&track,close_aprs_station_detail,toggle_aprs_favorite,show_aprs_trail,focus_aprs_station,&aprs_favorite_button_label);
 if(aprs_favorite_button_label){lv_label_set_text(aprs_favorite_button_label,aprs_service_is_favorite(aprs_selected_station.observation.identity)?"Unfavorite":"Favorite");lv_obj_add_event_cb(aprs_favorite_button_label,aprs_favorite_label_deleted,LV_EVENT_DELETE,NULL);}
}

static bool aprs_filter_matches(const aprs_observation_t *observation)
{
    aprs_station_type_t type = observation->type;
    switch (aprs_filter_selection) {
    case 1: return type == APRS_STATION_MOBILE;
    case 2: return type == APRS_STATION_FIXED || (type == APRS_STATION_OBJECT&&!observation->has_speed&&!observation->has_weather);
    case 3: return type == APRS_STATION_WEATHER || observation->has_weather || observation->symbol_code=='_';
    case 4: return type == APRS_STATION_DIGIPEATER || type == APRS_STATION_IGATE;
    case 5: return aprs_service_is_favorite(observation->identity);
    default: return true;
    }
}

static void aprs_filter_changed(lv_event_t *event)
{
    aprs_filter_selection = (int)(uintptr_t)lv_event_get_user_data(event);
    for (size_t i = 0; i < 6; ++i) if (aprs_filter_buttons[i]) {
        if ((int)i == aprs_filter_selection) lv_obj_add_state(aprs_filter_buttons[i], LV_STATE_CHECKED);
        else lv_obj_remove_state(aprs_filter_buttons[i], LV_STATE_CHECKED);
        lv_obj_set_style_text_color(lv_obj_get_child(aprs_filter_buttons[i],0),lv_color_hex((int)i==aprs_filter_selection?UI_MINT:UI_TEXT),0);
    }
    update_aprs_dashboard_objects();
}

static void update_aprs_dashboard_objects(void)
{
    if (!aprs_source_label || !aprs_ui_result) return;
    const aprs_snapshot_t *snapshot = &aprs_ui_result->snapshot;
    char own_call[APRS_CALLSIGN_LENGTH] = {0};
    radio_spots_service_get_station_callsign(own_call, sizeof(own_call));
    size_t own_length = strcspn(own_call, "-");
    char source[96]; uint32_t source_color = 0xFFB84D;
    if (aprs_ui_result->status == APRS_CURRENT) {
        strlcpy(source, aprs_ui_result->connected ? "APRS-IS · Connected" : "APRS-IS · Disconnected", sizeof(source)); source_color = aprs_ui_result->connected?UI_MINT:UI_AMBER;
    } else if (aprs_ui_result->status == APRS_CACHED) {
        int64_t last_heard=0;for(unsigned i=0;i<snapshot->station_count;i++)if(snapshot->stations[i].observation.heard_at_utc>last_heard)last_heard=snapshot->stations[i].observation.heard_at_utc;
        format_cached_source("APRS-IS",last_heard,source,sizeof(source));
    } else if (aprs_ui_result->status == APRS_CONFIG_REQUIRED) {
        strlcpy(source, "APRS-IS  /  CALLSIGN REQUIRED", sizeof(source)); source_color = 0xFF6B6B;
    } else if (aprs_ui_result->status == APRS_ERROR) {
        strlcpy(source, "APRS-IS  /  OFFLINE", sizeof(source)); source_color = 0xFF6B6B;
    } else strlcpy(source, "APRS-IS  /  CONNECTING", sizeof(source));
    aprs_dashboard_source(&aprs_dashboard_view,source,source_color);

    char text[128];
    aprs_dashboard_counts(&aprs_dashboard_view,snapshot->tracked_total,snapshot->packets_received);
    snprintf(text,sizeof(text),"%u mobile · %u fixed · %u WX · %u infra",
        snapshot->mobile_count,snapshot->fixed_count,snapshot->weather_count,snapshot->infrastructure_count);
    label_update_if_changed(aprs_dashboard_view.breakdown,text);
    int64_t packet_age=time(NULL)-aprs_ui_result->last_packet_at_utc;
    if(aprs_ui_result->last_packet_at_utc>0&&packet_age>=0)
        snprintf(text,sizeof(text),"Last decoded packet · %lld %s ago",(long long)(packet_age<60?packet_age:packet_age/60),packet_age<60?"s":"min");
    else strlcpy(text,"Last decoded packet · Unknown",sizeof(text));
    label_update_if_changed(aprs_dashboard_view.receipt,text);
    for (size_t i = 0; i < APRS_UI_MARKERS; ++i) {
        if (!aprs_map_markers[i]) continue;
        if (i >= snapshot->station_count || !snapshot->stations[i].observation.has_position ||
            !aprs_filter_matches(&snapshot->stations[i].observation)) {
            if (aprs_marker_views[i].visible)
                lv_obj_add_flag(aprs_map_markers[i], LV_OBJ_FLAG_HIDDEN);
            aprs_marker_views[i].visible = false;
            if(aprs_map_marker_labels[i])lv_obj_add_flag(aprs_map_marker_labels[i],LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        int16_t x, y;
        const aprs_station_t *station = &snapshot->stations[i];
        if (!pota_map_project(&aprs_rendered_map, station->observation.latitude,
                                         station->observation.longitude, &x, &y) ||
            x < 14 || x > POTA_MAP_VIEW_WIDTH - 15 || y < 14 || y > POTA_MAP_VIEW_HEIGHT - 15) {
            if (aprs_marker_views[i].visible)
                lv_obj_add_flag(aprs_map_markers[i], LV_OBJ_FLAG_HIDDEN);
            aprs_marker_views[i].visible = false;
            if(aprs_map_marker_labels[i])lv_obj_add_flag(aprs_map_marker_labels[i],LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        uint32_t color = aprs_type_color(station->observation.type);
        bool favorite = aprs_service_is_favorite(station->observation.identity);
        bool selected=!strcmp(station->observation.identity,aprs_selected_station.observation.identity);
        if(station->observation.position_at_utc<=0||time(NULL)-station->observation.position_at_utc>300)color=UI_MUTED;
        bool own = own_length && strcspn(station->observation.callsign, "-") == own_length &&
            !strncasecmp(station->observation.callsign, own_call, own_length);
        aprs_marker_view_t next = {.visible = true, .x = x - 16, .y = y - 16,
            .color = color, .border_color = own ? 0x67D7FF : 0xFFCF5A,
            .border_width = selected ? 3 : own || favorite ? 2 : 0, .type = station->observation.type};
        unsigned changes = aprs_marker_changes(&aprs_marker_views[i], &next);
        if (changes & APRS_VIEW_POSITION)
            lv_obj_set_pos(aprs_map_markers[i], next.x, next.y);
        if (changes & APRS_VIEW_APPEARANCE) {
            lv_obj_set_style_bg_color(aprs_map_marker_dots[i], lv_color_hex(next.color), 0);
            lv_obj_set_style_border_width(aprs_map_markers[i], next.border_width, 0);
            lv_obj_set_style_border_color(aprs_map_markers[i], lv_color_hex(next.border_color), 0);
        }
        if (changes & (APRS_VIEW_GLYPH|APRS_VIEW_APPEARANCE))
            aprs_symbol_set(aprs_map_marker_dots[i],station->observation.type,next.color);
        if (changes & APRS_VIEW_VISIBILITY)
            lv_obj_clear_flag(aprs_map_markers[i], LV_OBJ_FLAG_HIDDEN);
        if(aprs_map_marker_labels[i]){
            lv_label_set_text(aprs_map_marker_labels[i],station->observation.identity);
            lv_obj_set_pos(aprs_map_marker_labels[i],next.x+28,next.y+9);
            if(selected||favorite||i<8)lv_obj_remove_flag(aprs_map_marker_labels[i],LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(aprs_map_marker_labels[i],LV_OBJ_FLAG_HIDDEN);
        }
        aprs_marker_views[i] = next;
    }
    if(aprs_home_marker){int16_t hx,hy;
        bool home_visible=aprs_tile_lease&&pota_map_project(&aprs_rendered_map,app_state.latitude,app_state.longitude,&hx,&hy)&&hx>=8&&hy>=8&&hx<POTA_MAP_VIEW_WIDTH-8&&hy<POTA_MAP_VIEW_HEIGHT-8;
        if(home_visible){lv_obj_set_pos(aprs_home_marker,hx-8,hy-8);lv_obj_remove_flag(aprs_home_marker,LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(aprs_dashboard_view.home_label,own_call);lv_obj_set_pos(aprs_dashboard_view.home_label,hx+12,hy-13);lv_obj_remove_flag(aprs_dashboard_view.home_label,LV_OBJ_FLAG_HIDDEN);}else {lv_obj_add_flag(aprs_home_marker,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(aprs_dashboard_view.home_label,LV_OBJ_FLAG_HIDDEN);}
    }
    unsigned visible_stations = 0;
    for (size_t i = 0; i < APRS_UI_MARKERS; ++i)
        if (aprs_map_markers[i] && aprs_marker_views[i].visible) visible_stations++;
    if (aprs_tile_lease)
        snprintf(text,sizeof(text),"North up · %u on map",visible_stations);
    else
        strlcpy(text, "North up · Map pending", sizeof(text));
    label_update_if_changed(aprs_map_coverage_label, text);

    size_t station_index = 0;unsigned shown_rows=0;
    for (size_t i = 0; i < APRS_UI_ROWS; ++i) {
        if (!aprs_station_rows[i]) continue;
        while (station_index < snapshot->station_count &&
               !aprs_filter_matches(&snapshot->stations[station_index].observation))
            station_index++;
        if (station_index >= snapshot->station_count) {
            aprs_station_row_indices[i] = SIZE_MAX;
            lv_obj_add_flag(aprs_station_rows[i], LV_OBJ_FLAG_HIDDEN); continue;
        }
        aprs_station_row_indices[i] = station_index;
        lv_obj_clear_flag(aprs_station_rows[i], LV_OBJ_FLAG_HIDDEN);
        const aprs_station_t *station = &snapshot->stations[station_index++];
        shown_rows++;aprs_dashboard_row(&aprs_dashboard_view,i,station,
            aprs_service_is_favorite(station->observation.identity),time(NULL));
    }
    label_update_if_changed(aprs_dashboard_view.empty,snapshot->station_count?"No matching retained stations":"No retained station reports");
    if(shown_rows)lv_obj_add_flag(aprs_dashboard_view.empty,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(aprs_dashboard_view.empty,LV_OBJ_FLAG_HIDDEN);
    aprs_rendered_revision = snapshot->revision;
    aprs_rendered_status = aprs_ui_result->status;
    aprs_rendered_connected = aprs_ui_result->connected;
    aprs_rendered_tick = lv_tick_get();
}

static uint8_t aprs_home_zoom(void)
{
    aprs_config_t config;
    double radius = aprs_service_get_config(&config) ? config.radius_km : 160;
    uint8_t fitted = pota_map_zoom_for_radius(app_state.latitude, radius);
    /* Operator preference: one closer than the receive-radius fit. Filtering
     * stays unchanged; zoom out to show the full reception area. */
    return fitted < POTA_MAP_MAX_ZOOM ? fitted + 1U : fitted;
}

static void update_aprs_map_scale(void)
{
    if (!aprs_map_scale_label) return;
    for (size_t i = 0; i < 3; ++i) {
        if (!aprs_map_zoom_buttons[i]) continue;
        bool disabled = (i == 0 && aprs_requested_zoom == POTA_MAP_MIN_ZOOM) ||
                        (i == 2 && aprs_requested_zoom == POTA_MAP_MAX_ZOOM);
        if (disabled) lv_obj_add_state(aprs_map_zoom_buttons[i], LV_STATE_DISABLED);
        else lv_obj_remove_state(aprs_map_zoom_buttons[i], LV_STATE_DISABLED);
    }
    char text[96];
    char suffix[40] = "";
    if (aprs_map_feedback == APRS_MAP_LOADING) strlcpy(suffix, " / LOADING...", sizeof(suffix));
    else if (aprs_map_feedback == APRS_MAP_QUEUED) strlcpy(suffix, " / QUEUED", sizeof(suffix));
    else if (aprs_map_feedback == APRS_MAP_RETRY)
        snprintf(suffix, sizeof(suffix), " / RETRY %lus", (unsigned long)aprs_map_retry_seconds);
    if (aprs_tile_lease) {
        snprintf(text, sizeof(text), "~%.0f MI ACROSS%s", (double)aprs_rendered_map.miles_per_pixel *
            POTA_MAP_VIEW_WIDTH, suffix);
    } else snprintf(text, sizeof(text), "MAP / ZOOM %u%s", aprs_requested_zoom, suffix);
    label_update_if_changed(aprs_map_scale_label, text);
    lv_color_t color = lv_color_hex(aprs_map_feedback == APRS_MAP_READY ? 0xE7EEF6 : 0xFFB84D);
    if (!lv_color_eq(lv_obj_get_style_text_color(aprs_map_scale_label, LV_PART_MAIN), color))
        lv_obj_set_style_text_color(aprs_map_scale_label, color, 0);
}

static void aprs_map_zoom_changed(lv_event_t *event)
{
    intptr_t direction = (intptr_t)lv_event_get_user_data(event);
    if(!direction)aprs_focus_active=false;
    int zoom = direction ? (int)aprs_requested_zoom + direction : aprs_fitted_zoom;
    if (zoom < POTA_MAP_MIN_ZOOM) zoom = POTA_MAP_MIN_ZOOM;
    if (zoom > POTA_MAP_MAX_ZOOM) zoom = POTA_MAP_MAX_ZOOM;
    aprs_requested_zoom = (uint8_t)zoom;
    aprs_map_request_tick = 0;
    aprs_map_request_failed = false;
    aprs_map_feedback = aprs_tile_lease && pota_map_matches(&aprs_rendered_map,
        (aprs_focus_active?aprs_focus_latitude:app_state.latitude), (aprs_focus_active?aprs_focus_longitude:app_state.longitude), aprs_requested_zoom) ? APRS_MAP_READY : APRS_MAP_LOADING;
    if(aprs_map_feedback==APRS_MAP_READY&&aprs_dashboard_view.content){aprs_map_offset_x=aprs_map_offset_y=0;lv_obj_set_pos(aprs_dashboard_view.content,0,0);}
    /* Queue only the desired view here; the idle refresh admits map work. */
    update_aprs_map_scale();
}

static bool update_aprs_map_view(const pota_map_result_t *map)
{
    if (!aprs_map_layer || !aprs_map_loading_label || !map) return false;
    if (!pota_map_matches(map, (aprs_focus_active?aprs_focus_latitude:app_state.latitude), (aprs_focus_active?aprs_focus_longitude:app_state.longitude), aprs_requested_zoom)) return false;
    if (!map->ready) {
        const char *status = map->status[0] ? map->status : "PREPARING REGIONAL MAP...";
        if (strcmp(lv_label_get_text(aprs_map_loading_label), status))
            lv_label_set_text(aprs_map_loading_label, status);
        if (!aprs_tile_lease)
            lv_obj_remove_flag(aprs_map_loading_label, LV_OBJ_FLAG_HIDDEN);
        return false;
    }
    if (aprs_tile_lease && map->generation == aprs_map_rendered_generation) return false;
    pota_map_result_t owned_map;
    pota_map_lease_t *lease = NULL;
    if (!aprs_map_style_acquire(map->generation, &owned_map, &lease)) {
        if(!aprs_tile_lease){char status[80];aprs_map_style_feedback(status,sizeof(status));lv_label_set_text(aprs_map_loading_label,status);lv_obj_remove_flag(aprs_map_loading_label,LV_OBJ_FLAG_HIDDEN);}
        return false;
    }
    map = &owned_map;
    if (!pota_map_matches(map, (aprs_focus_active?aprs_focus_latitude:app_state.latitude), (aprs_focus_active?aprs_focus_longitude:app_state.longitude), aprs_requested_zoom)) {
        pota_service_release_map(lease);
        return false;
    }
    if (aprs_tile_lease && map->generation == aprs_map_rendered_generation) {
        pota_service_release_map(lease);
        return false;
    }
    size_t count = map->tile_count;
    if (count > POTA_MAP_MAX_TILES) count = POTA_MAP_MAX_TILES;
    for (size_t i = 0; i < POTA_MAP_MAX_TILES; ++i) {
        lv_image_dsc_t *descriptor = &aprs_map_descriptors[i];
        lv_image_cache_drop(descriptor);
        lv_image_header_cache_drop(descriptor);
        if (i >= count || !map->tiles[i].data || !map->tiles[i].size) {
            if (aprs_map_tiles[i]) {
                lv_image_set_src(aprs_map_tiles[i], NULL);
                lv_obj_add_flag(aprs_map_tiles[i], LV_OBJ_FLAG_HIDDEN);
            }
            memset(descriptor, 0, sizeof(*descriptor));
            continue;
        }
        memset(descriptor, 0, sizeof(*descriptor));
        descriptor->header.magic = LV_IMAGE_HEADER_MAGIC;
        descriptor->header.cf = LV_COLOR_FORMAT_RGB565;
        descriptor->header.w = POTA_MAP_TILE_SIZE;
        descriptor->header.h = POTA_MAP_TILE_SIZE;
        descriptor->data = map->tiles[i].data;
        descriptor->data_size = (uint32_t)map->tiles[i].size;
        if (!aprs_map_tiles[i]) {
            aprs_map_tiles[i] = lv_image_create(aprs_map_layer);
            lv_obj_clear_flag(aprs_map_tiles[i], LV_OBJ_FLAG_CLICKABLE);
        }
        lv_image_set_src(aprs_map_tiles[i], descriptor);
        lv_obj_set_pos(aprs_map_tiles[i], map->tiles[i].x, map->tiles[i].y);
        lv_obj_remove_flag(aprs_map_tiles[i], LV_OBJ_FLAG_HIDDEN);
    }
    /* Tiles stay behind controls. Retire the old payload only after every
     * descriptor/cache has switched, then project markers from this frame. */
    pota_map_lease_t *previous = aprs_tile_lease;
    aprs_tile_lease = lease;
    aprs_rendered_map = *map;
    aprs_map_rendered_generation = map->generation;
    aprs_map_offset_x=aprs_map_offset_y=0;
    if(aprs_dashboard_view.content)lv_obj_set_pos(aprs_dashboard_view.content,0,0);
    lv_obj_add_flag(aprs_map_loading_label, LV_OBJ_FLAG_HIDDEN);
    pota_service_release_map(previous);
    aprs_map_feedback = APRS_MAP_READY;
    aprs_map_request_failed = false;
    update_aprs_map_scale();
    stability_diagnostics_mark_map_install();
    return true;
}

static void refresh_aprs_dashboard(lv_timer_t *timer)
{
    (void)timer;
    if (aprs_favorite_button_label && lv_obj_is_valid(aprs_favorite_button_label)) {
        bool saving; esp_err_t error;
        if (aprs_service_favorite_save_state(&saving, &error)) {
            const char *text = saving ? "SAVING..." : error != ESP_OK ? "SAVE FAILED" :
                aprs_service_is_favorite(aprs_selected_station.observation.identity) ? "UNFAVORITE" : "FAVORITE";
            if (strcmp(lv_label_get_text(aprs_favorite_button_label), text)) lv_label_set_text(aprs_favorite_button_label, text);
        }
        return;
    }
    if (aprs_trail_plot||aprs_map_dragging) return;
    if (!aprs_source_label || !aprs_ui_result) return;
    /* Keep the snapshot behind visible rows fixed through inertial scrolling,
     * not just while the pointer is down. Selection resolves that same copy. */
    if (aprs_traffic_scroll && lv_obj_is_scrolling(aprs_traffic_scroll)) return;
    if (!ui_heavy_refresh_allowed()) return;
    char callsign[APRS_CALLSIGN_LENGTH] = {0};
    if (!aprs_started && radio_spots_service_get_station_callsign(callsign, sizeof(callsign))) {
        if (aprs_service_start(callsign, app_state.latitude, app_state.longitude) == ESP_OK)
            aprs_started = true;
    }
    pota_map_result_t map_result = {0};
    bool have_map = pota_service_copy_map(&map_result);
    bool target_matches = have_map && pota_map_matches(&map_result,
        (aprs_focus_active?aprs_focus_latitude:app_state.latitude), (aprs_focus_active?aprs_focus_longitude:app_state.longitude), aprs_requested_zoom);
    uint32_t retry_ms = target_matches ? 60000U : 5000U;
    if (have_map && (!target_matches || (!map_result.ready && !map_result.loading)) &&
        (!aprs_map_request_tick || lv_tick_elaps(aprs_map_request_tick) >=
            retry_ms)) {
        aprs_map_request_tick = lv_tick_get();
        aprs_map_request_failed = pota_service_request_map_zoom((aprs_focus_active?aprs_focus_latitude:app_state.latitude),
            (aprs_focus_active?aprs_focus_longitude:app_state.longitude), aprs_requested_zoom) != ESP_OK;
        /* The request may have changed shared metadata; do not describe the
         * pre-request frame as a failed target while its worker is loading. */
        if (pota_service_copy_map(&map_result)) {
            target_matches = pota_map_matches(&map_result, (aprs_focus_active?aprs_focus_latitude:app_state.latitude),
                (aprs_focus_active?aprs_focus_longitude:app_state.longitude), aprs_requested_zoom);
            retry_ms = target_matches ? 60000U : 5000U;
        }
    }
    bool map_changed = have_map && update_aprs_map_view(&map_result);
    if (have_map) {
        bool displayed_matches = aprs_tile_lease && pota_map_matches(&aprs_rendered_map,
            (aprs_focus_active?aprs_focus_latitude:app_state.latitude), (aprs_focus_active?aprs_focus_longitude:app_state.longitude), aprs_requested_zoom);
        aprs_map_feedback = aprs_map_feedback_state(displayed_matches, target_matches,
            map_result.loading, map_result.ready, aprs_map_request_failed);
        uint32_t elapsed = aprs_map_request_tick ? lv_tick_elaps(aprs_map_request_tick) : 0;
        aprs_map_retry_seconds = elapsed < retry_ms ? (retry_ms - elapsed + 999U) / 1000U : 0;
    }
    update_aprs_map_scale();
    aprs_status_t status;
    bool connected;
    uint32_t revision;
    if (!aprs_service_peek(&status, &connected, &revision)) {
        if (map_changed) update_aprs_dashboard_objects();
        return;
    }
    bool age_refresh_due = !aprs_rendered_tick ||
        lv_tick_elaps(aprs_rendered_tick) >= 30000;
    bool snapshot_due = age_refresh_due || revision != aprs_rendered_revision ||
        status != aprs_rendered_status || connected != aprs_rendered_connected;
    bool snapshot_changed = snapshot_due && aprs_service_copy_latest(aprs_ui_result);
    if (!map_changed && !snapshot_changed) return;
    int64_t started = esp_timer_get_time();
    update_aprs_dashboard_objects();
    ESP_LOGD(TAG, "APRS retained update: %lld ms",
             (long long)((esp_timer_get_time() - started) / 1000));
}

static void aprs_settings_keyboard_done(lv_event_t *event)
{
    (void)event;
    if (aprs_settings_keyboard && lv_obj_is_valid(aprs_settings_keyboard))
        lv_obj_add_flag(aprs_settings_keyboard, LV_OBJ_FLAG_HIDDEN);
}

static void aprs_settings_focus(lv_event_t *event)
{
    if (!aprs_settings_keyboard || !lv_obj_is_valid(aprs_settings_keyboard)) return;
    lv_keyboard_set_textarea(aprs_settings_keyboard, lv_event_get_target_obj(event));
    lv_obj_clear_flag(aprs_settings_keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(aprs_settings_keyboard);
}

static void save_aprs_settings(lv_event_t *event)
{
    (void)event;
    aprs_config_t config;
    if (!aprs_service_get_config(&config)) return;
    const char *server = lv_textarea_get_text(aprs_server_field);
    unsigned long port = strtoul(lv_textarea_get_text(aprs_port_field), NULL, 10);
    unsigned long radius = strtoul(lv_textarea_get_text(aprs_radius_field), NULL, 10);
    unsigned long expiration = strtoul(lv_textarea_get_text(aprs_expiration_field), NULL, 10);
    bool valid = server[0] && port > 0 && port <= UINT16_MAX &&
        radius >= 10 && radius <= 1000 && expiration >= 15 && expiration <= 1440;
    if (valid) {
        strlcpy(config.server, server, sizeof(config.server));
        config.port = (uint16_t)port;
        config.radius_km = (uint16_t)radius;
        config.expiration_minutes = (uint16_t)expiration;
        config.enabled = lv_obj_has_state(aprs_enabled_switch, LV_STATE_CHECKED);
    }
    esp_err_t result = valid ? aprs_service_set_config(&config) : ESP_ERR_INVALID_ARG;
    if (result == ESP_OK) {
        lv_label_set_text(aprs_settings_status,
            config.enabled ? "APRS SETTINGS SAVED  /  LIVE LINK RECONNECTING" :
                             "APRS SETTINGS SAVED  /  FEED DISABLED");
        lv_obj_set_style_text_color(aprs_settings_status, lv_color_hex(0x39D98A), 0);
    } else {
        lv_label_set_text(aprs_settings_status,
            "CHECK SERVER AND PORT  /  RANGE 10-1000 KM  /  RETENTION 15-1440 MIN");
        lv_obj_set_style_text_color(aprs_settings_status, lv_color_hex(0xFF6B6B), 0);
    }
}

static void show_aprs_settings(lv_event_t *event)
{(void)event;settings_open(SET_APRS);}


static void aprs_map_pointer(lv_event_t *event)
{
    lv_indev_t *input=lv_indev_active();if(!input||!aprs_tile_lease)return;
    lv_point_t point;lv_indev_get_point(input,&point);
    lv_event_code_t code=lv_event_get_code(event);
    if(code==LV_EVENT_PRESSED){aprs_map_press=point;aprs_map_dragging=true;aprs_map_drag_moved=false;
        aprs_map_drag_x=aprs_map_offset_x;aprs_map_drag_y=aprs_map_offset_y;}
    else if(code==LV_EVENT_PRESSING&&aprs_map_dragging){
        int dx=point.x-aprs_map_press.x,dy=point.y-aprs_map_press.y;
        if(abs(dx)>6||abs(dy)>6)aprs_map_drag_moved=true;
        if(aprs_map_drag_moved){aprs_map_offset_x=aprs_map_drag_x+dx;aprs_map_offset_y=aprs_map_drag_y+dy;lv_obj_set_pos(aprs_dashboard_view.content,aprs_map_offset_x,aprs_map_offset_y);}
    }else if((code==LV_EVENT_RELEASED||code==LV_EVENT_PRESS_LOST)&&aprs_map_dragging){
        aprs_map_dragging=false;if(!aprs_map_drag_moved)return;
        double scale=256U<<aprs_rendered_map.zoom;
        double x=aprs_rendered_map.left_world_pixel+POTA_MAP_VIEW_WIDTH/2.-aprs_map_offset_x;
        double y=aprs_rendered_map.top_world_pixel+POTA_MAP_VIEW_HEIGHT/2.-aprs_map_offset_y;
        aprs_focus_longitude=fmod(x/scale*360.+360.,360.)-180.;
        aprs_focus_latitude=atan(sinh(M_PI*(1.-2.*y/scale)))*180./M_PI;
        aprs_focus_latitude=fmax(-85.0511,fmin(85.0511,aprs_focus_latitude));
        aprs_focus_active=true;aprs_map_request_tick=0;aprs_map_request_failed=false;
        aprs_map_feedback=APRS_MAP_LOADING;update_aprs_map_scale();
    }
}
static void aprs_marker_selected(lv_event_t *event)
{
    if(!aprs_map_drag_moved)show_aprs_station_detail(event);
}

static void create_aprs_dashboard(lv_event_t *event)
{
    navigation_current=NAV_APRS;
    (void)event; prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_APRS);
    if (!aprs_ui_result)
        aprs_ui_result = heap_caps_calloc(1, sizeof(*aprs_ui_result),
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    char callsign[APRS_CALLSIGN_LENGTH] = {0};
    bool station_configured = radio_spots_service_get_station_callsign(callsign, sizeof(callsign));
    if (!aprs_started && station_configured &&
        aprs_service_start(callsign, app_state.latitude, app_state.longitude) == ESP_OK)
        aprs_started = true;
    aprs_service_copy_latest(aprs_ui_result);
    aprs_focus_active=false;
    aprs_fitted_zoom = aprs_home_zoom();
    aprs_requested_zoom = aprs_fitted_zoom;
    esp_err_t map_request = pota_service_request_map_zoom(app_state.latitude, app_state.longitude,
                                                        aprs_requested_zoom);
    aprs_map_request_failed = map_request != ESP_OK;
    if (map_request != ESP_OK) ESP_LOGW(TAG, "Could not start APRS map: %s",
                                        esp_err_to_name(map_request));
    pota_map_result_t map_result = {0};
    bool map_available = pota_service_copy_map(&map_result);
    aprs_map_rendered_generation = 0;

    aprs_dashboard_create(&aprs_dashboard_view,aprs_filter_selection,show_ham_menu,
        show_aprs_settings,aprs_filter_changed,aprs_map_zoom_changed,show_aprs_station_detail);
    aprs_source_label=aprs_dashboard_view.source;
    memset(aprs_summary_values,0,sizeof(aprs_summary_values));
    aprs_summary_values[1]=aprs_dashboard_view.packets;
    aprs_summary_values[2]=aprs_dashboard_view.tracked;
    aprs_map_dragging=aprs_map_drag_moved=false;aprs_map_offset_x=aprs_map_offset_y=0;
    aprs_map_layer=aprs_dashboard_view.layer;
    lv_obj_add_event_cb(aprs_dashboard_view.plot,aprs_map_pointer,LV_EVENT_ALL,NULL);
    lv_obj_add_flag(aprs_dashboard_view.content,LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_clear_flag(aprs_dashboard_view.plot,LV_OBJ_FLAG_PRESS_LOCK);
    aprs_map_scale_label=aprs_dashboard_view.map_status;
    aprs_map_coverage_label=aprs_dashboard_view.coverage;
    aprs_traffic_scroll=aprs_dashboard_view.list;
    for(unsigned i=0;i<6;i++)aprs_filter_buttons[i]=aprs_dashboard_view.tabs[i];
    for(unsigned i=0;i<3;i++)aprs_map_zoom_buttons[i]=aprs_dashboard_view.zoom[i];
    for(unsigned i=0;i<APRS_UI_ROWS;i++){
        aprs_station_rows[i]=aprs_dashboard_view.rows[i].box;
        aprs_station_row_labels[i]=aprs_dashboard_view.rows[i].name;
    }
    aprs_map_loading_label=add_label(aprs_dashboard_view.content,"Preparing regional map…",
        &mission_value_font,UI_MUTED);
    lv_obj_set_width(aprs_map_loading_label,540);lv_obj_set_style_text_align(aprs_map_loading_label,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_align(aprs_map_loading_label,LV_ALIGN_CENTER,0,0);
    aprs_home_marker=lv_obj_create(aprs_dashboard_view.content);lv_obj_remove_style_all(aprs_home_marker);
    lv_obj_set_size(aprs_home_marker,16,16);lv_obj_set_style_radius(aprs_home_marker,LV_RADIUS_CIRCLE,0);
    lv_obj_set_style_bg_color(aprs_home_marker,lv_color_hex(UI_MINT),0);lv_obj_set_style_bg_opa(aprs_home_marker,LV_OPA_COVER,0);
    lv_obj_set_style_border_width(aprs_home_marker,2,0);lv_obj_set_style_border_color(aprs_home_marker,lv_color_hex(UI_TEXT),0);
    lv_obj_add_flag(aprs_home_marker,LV_OBJ_FLAG_HIDDEN);
    for(unsigned i=0;i<APRS_UI_MARKERS;i++){
        lv_obj_t *marker=lv_button_create(aprs_dashboard_view.content);lv_obj_remove_style_all(marker);
        lv_obj_set_size(marker,32,32);lv_obj_set_ext_click_area(marker,6);lv_obj_add_flag(marker,LV_OBJ_FLAG_HIDDEN);
        aprs_map_markers[i]=marker;aprs_map_marker_dots[i]=aprs_symbol_create(marker,0,0,32);
        aprs_map_marker_labels[i]=ed_text(aprs_dashboard_view.content,"",UI_TYPE_SMALL,UI_TEXT,0,0,130,23);
        lv_obj_set_style_bg_color(aprs_map_marker_labels[i],lv_color_hex(UI_PAGE_SURFACE),0);
        lv_obj_set_style_bg_opa(aprs_map_marker_labels[i],LV_OPA_70,0);
        lv_obj_add_flag(aprs_map_marker_labels[i],LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(marker,LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_add_event_cb(marker,aprs_marker_selected,LV_EVENT_SHORT_CLICKED,(void*)(uintptr_t)i);
    }
    if(map_available)update_aprs_map_view(&map_result);
    update_aprs_map_scale();update_aprs_dashboard_objects();
}

static void show_pota_profile_metric(lv_event_t *event)
{
    uintptr_t metric = (uintptr_t)lv_event_get_user_data(event);
    char station[20] = {0};
    if (!radio_spots_service_get_station_callsign(station, sizeof(station))) {
        show_ham_station_settings(NULL);
        return;
    }
    if(metric==7 || metric==8){
      pota_dx_open(station,metric==7?PH_HUNTED:PH_ACTIVATED,create_settings_screen);
      return;
    }
    pota_history_open(station, metric, create_settings_screen);
}

static void refresh_my_pota_dashboard(lv_timer_t *timer)
{
    (void)timer;
    if (pota_history_panel_active()) return;
    if (!my_pota_source_label) return;
    pota_account_state_t account={0};bool account_copied=pota_account_copy(&account);
    bool dx_available=account_copied&&account.dx_known&&!strcasecmp(account.station,my_pota_account_station);
    for(unsigned i=0;i<2;i++)if(my_pota_dx_labels[i]){
      char value[24]="--";if(dx_available)snprintf(value,sizeof(value),"%u",i?account.activator_dx:account.hunter_dx);
      if(strcmp(lv_label_get_text(my_pota_dx_labels[i]),value)){lv_label_set_text(my_pota_dx_labels[i],value);ed_fit(my_pota_dx_labels[i]);}
    }
    if(my_pota_account_note){
      char note[160];
      if(dx_available){time_t at=account.updated_at;struct tm utc;gmtime_r(&at,&utc);snprintf(note,sizeof(note),"POTA account DX entities / %s / updated %04d-%02d-%02d %02d:%02d UTC",account.connected?"connected":"saved data",utc.tm_year+1900,utc.tm_mon+1,utc.tm_mday,utc.tm_hour,utc.tm_min);}
      else snprintf(note,sizeof(note),"%s",account.configured?account.message:"Connect POTA Account in Settings for official Hunter DX and Activator DX totals.");
      if(strcmp(lv_label_get_text(my_pota_account_note),note))lv_label_set_text(my_pota_account_note,note);
    }
    pota_profile_result_t result;
    if (!pota_service_copy_profile(&result)) return;
    char cached[80];
    const char *status = "POTA PROFILE  /  WAITING";
    uint32_t color = 0xFFB84D;
    if (result.status == POTA_CURRENT) {
        status = "POTA PROFILE  /  LIVE"; color = UI_MINT;
    } else if (result.status == POTA_CACHED) {
        format_cached_source("POTA PROFILE", result.snapshot.fetched_at_utc,
                             cached, sizeof(cached));
        status = cached;
    } else if (result.status == POTA_LOADING) {
        status = "POTA PROFILE  /  UPDATING";
    } else if (result.status == POTA_ERROR) {
        status = "POTA PROFILE  /  OFFLINE"; color = 0xFF6B6B;
    }
    lv_label_set_text(my_pota_source_label, status);
    lv_obj_set_style_text_color(my_pota_source_label, lv_color_hex(color), 0);
    if ((result.status == POTA_CURRENT || result.status == POTA_CACHED) &&
        !strcasecmp(result.snapshot.callsign,my_pota_account_station) &&
        (result.snapshot.fetched_at_utc != my_pota_rendered_at || result.status != my_pota_rendered_status)) {
        const pota_profile_snapshot_t *p=&result.snapshot;
        uint64_t numbers[11]={p->awards,p->endorsements,p->hunter_qsos,0,p->activator_activations,p->activator_qsos,
            (uint64_t)p->hunter_qsos+p->activator_qsos,0,0,p->hunter_parks,p->activator_parks};
        for(unsigned i=0;i<11;i++)if(i!=7&&i!=8&&my_pota_view.values[i]) {
            char value[32];
            if(i==3)snprintf(value,sizeof(value),"%.1f",p->hunter_parks?(double)p->hunter_qsos/p->hunter_parks:0.0);
            else snprintf(value,sizeof(value),"%llu",(unsigned long long)numbers[i]);
            if(strcmp(lv_label_get_text(my_pota_view.values[i]),value)){lv_label_set_text(my_pota_view.values[i],value);ed_fit(my_pota_view.values[i]);}
        }
        if(my_pota_view.name&&p->name[0])lv_label_set_text(my_pota_view.name,p->name);
        if(my_pota_view.role)lv_label_set_text(my_pota_view.role,p->activator_activations?"HUNTER / ACTIVATOR":"POTA HUNTER");
        my_pota_rendered_at=p->fetched_at_utc;
    }
    my_pota_rendered_status = result.status;
}

static void create_my_pota_dashboard(lv_event_t *event)
{
    navigation_current=NAV_MY_POTA;
    (void)event;
    prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_MY_POTA);
    char station[20] = {0};
    bool configured = radio_spots_service_get_station_callsign(station, sizeof(station));
    if (configured) {
        esp_err_t start = pota_service_start_profile(station);
        if (start != ESP_OK)
            ESP_LOGW(TAG, "Could not start POTA profile: %s", esp_err_to_name(start));
    }
    pota_profile_result_t result = {0};
    bool copied = pota_service_copy_profile(&result);
    bool available = copied && (result.status == POTA_CURRENT || result.status == POTA_CACHED) &&
                     (!configured || strcasecmp(result.snapshot.callsign, station) == 0);
    my_pota_rendered_at = available ? result.snapshot.fetched_at_utc : 0;
    my_pota_rendered_status = copied ? result.status : POTA_IDLE;
    const pota_profile_snapshot_t *profile = available ? &result.snapshot : NULL;

    if (!configured) {
        my_pota_source_label=pota_observatory_unconfigured(show_ham_menu,
            create_settings_screen,create_pota_dashboard,show_ham_station_settings);
        return;
    }

    char hunted[20] = "--", hunter_qsos[20] = "--", activated[20] = "--";
    char activations[20] = "--", activator_qsos[20] = "--", awards[20] = "--";
    char endorsements[20] = "--", attempts[20] = "--", total_qsos[20] = "--";
    char density[16] = "--";
    strlcpy(my_pota_account_station,station,sizeof(my_pota_account_station));

    if (profile) {
        snprintf(hunted, sizeof(hunted), "%lu", (unsigned long)profile->hunter_parks);
        snprintf(hunter_qsos, sizeof(hunter_qsos), "%lu", (unsigned long)profile->hunter_qsos);
        snprintf(activated, sizeof(activated), "%lu", (unsigned long)profile->activator_parks);
        snprintf(activations, sizeof(activations), "%lu", (unsigned long)profile->activator_activations);
        snprintf(activator_qsos, sizeof(activator_qsos), "%lu", (unsigned long)profile->activator_qsos);
        snprintf(awards, sizeof(awards), "%lu", (unsigned long)profile->awards);
        snprintf(endorsements, sizeof(endorsements), "%lu", (unsigned long)profile->endorsements);
        snprintf(attempts, sizeof(attempts), "%lu", (unsigned long)profile->attempted_activations);
        snprintf(total_qsos, sizeof(total_qsos), "%lu",
                 (unsigned long)(profile->hunter_qsos + profile->activator_qsos));
        if (profile->hunter_parks)
            snprintf(density, sizeof(density), "%.1f",
                     (double)profile->hunter_qsos / profile->hunter_parks);
        else strlcpy(density, "0.0", sizeof(density));
    }

    const char *values[11]={awards,endorsements,hunter_qsos,density,activations,
        activator_qsos,total_qsos,"--","--",hunted,activated};
    pota_observatory_t *view=&my_pota_view;
    pota_observatory_create(view,profile?profile->callsign:station,
        profile && profile->name[0]?profile->name:"PROFILE LOADING",
        profile && profile->activator_activations?"HUNTER / ACTIVATOR":"POTA HUNTER",
        values,show_pota_profile_metric,show_ham_menu,create_settings_screen,create_pota_dashboard);
    my_pota_source_label=view->source;
    my_pota_account_note=view->footer_note;
    my_pota_dx_labels[0]=view->values[7];
    my_pota_dx_labels[1]=view->values[8];

    refresh_my_pota_dashboard(NULL);
}

static void satellite_time_text(uint32_t timestamp, char *output, size_t size)
{
    if (!timestamp) { strlcpy(output, "--", size); return; }
    time_t value = timestamp; struct tm local;
    if (!localtime_r(&value, &local)) { strlcpy(output, "--", size); return; }
    strftime(output, size, "%a %I:%M %p", &local);
}

static void refresh_satellite_dossier(void)
{
    if(!satellite_dossier_status||!satellite_dossier_catalog)return;
    const satellite_record_t *sat=NULL;
    for(unsigned i=0;i<SATELLITE_COUNT;i++)
        if(satellite_ui_result.snapshot.satellites[i].catalog_number==satellite_dossier_catalog)sat=&satellite_ui_result.snapshot.satellites[i];
    int64_t age=time(NULL)-satellite_ui_result.snapshot.calculated_at_utc;if(age<0)age=0;
    bool available=sat&&satellite_ui_result.snapshot.calculated_at_utc&&(sat->valid||sat->above_horizon);
    char aos[32]="--",peak[32]="--",los[32]="--";
    if(sat&&sat->valid){satellite_time_text(sat->aos_utc,aos,sizeof(aos));satellite_time_text(sat->max_utc,peak,sizeof(peak));satellite_time_text(sat->los_utc,los,sizeof(los));}
    satellite_dossier_update(&satellite_dossier_view,sat,available,sat&&satellite_pass_in_progress(sat),age,aos,peak,los);
}
static void close_satellite_dossier(lv_event_t *event)
{
    (void)event;satellite_dossier_catalog=0;satellite_dossier_status=NULL;
    lv_obj_t *root=satellite_dossier_view.root;memset(&satellite_dossier_view,0,sizeof(satellite_dossier_view));
    if(root)lv_obj_delete_async(root);
}
static void show_satellite_dossier(lv_event_t *event)
{
    unsigned row=(unsigned)(uintptr_t)lv_event_get_user_data(event);
    if(row>=SATELLITE_COUNT||satellite_dossier_status||!satellite_row_catalog[row])return;
    const satellite_record_t *sat=NULL;
    for(unsigned i=0;i<SATELLITE_COUNT;i++)
        if(satellite_ui_result.snapshot.satellites[i].catalog_number==satellite_row_catalog[row])sat=&satellite_ui_result.snapshot.satellites[i];
    if(!sat)return;
    satellite_dossier_catalog=sat->catalog_number;
    satellite_dossier_create(&satellite_dossier_view,sat,satellite_radio_profile(sat->catalog_number),close_satellite_dossier);
    satellite_dossier_status=satellite_dossier_view.status;
    refresh_satellite_dossier();
}

static void refresh_satellite_dashboard(lv_timer_t *timer)
{
    (void)timer;
    if (satellite_source_label && !satellite_started &&
        satellite_service_start(app_state.latitude, app_state.longitude) == ESP_OK) satellite_started = true;
    if (!satellite_source_label || !satellite_service_copy_latest(&satellite_ui_result)) return;
    refresh_satellite_dossier();
    uint32_t tle_at=satellite_service_tle_fetched_at();time_t age_now=time(NULL);char age_text[64];
    if(tle_at&&age_now>=(time_t)tle_at)snprintf(age_text,sizeof(age_text),"TLE retrieved · %lld h ago",(long long)(age_now-tle_at)/3600);
    else strlcpy(age_text,"TLE age · Unknown",sizeof(age_text));
    label_update_if_changed(satellite_panel.age,age_text);
    char cached_status[72];
    const char *status = "Orbit data · Waiting"; uint32_t color = 0xFFB84D;
    if (satellite_ui_result.status == SATELLITE_CURRENT) { status = "Orbit data · Current"; color = 0x39D98A; }
    else if (satellite_ui_result.status == SATELLITE_CACHED) {
        format_cached_source("AMSAT TLE", satellite_ui_result.snapshot.calculated_at_utc,
                             cached_status, sizeof(cached_status));
        status = "Orbit data · Cached"; color = UI_AMBER;
    }
    else if (satellite_ui_result.status == SATELLITE_LOADING) status = "Orbit data · Updating";
    else if (satellite_ui_result.status == SATELLITE_ERROR) { status = "Orbit data · Offline"; color = 0xFF6B6B; }
    satellite_panel_source(&satellite_panel,status,color);
    bool available = satellite_ui_result.status == SATELLITE_CURRENT ||
                     satellite_ui_result.status == SATELLITE_CACHED ||
                     (satellite_ui_result.status == SATELLITE_LOADING && satellite_ui_result.snapshot.calculated_at_utc);
    if (!available) {satellite_panel_unavailable(&satellite_panel);satellite_rendered_at=0;return;}
    if (satellite_ui_result.snapshot.calculated_at_utc == satellite_rendered_at) return;
    satellite_rendered_at = satellite_ui_result.snapshot.calculated_at_utc;
    uint32_t now=(uint32_t)time(NULL);uint8_t order[SATELLITE_COUNT];
    size_t count=satellite_pass_order(&satellite_ui_result.snapshot,now,order);
    unsigned above=0;
    satellite_panel_sync_colors(&satellite_panel,&satellite_ui_result.snapshot);
    for(unsigned i=0;i<SATELLITE_COUNT;i++) {
        const satellite_record_t *sat=&satellite_ui_result.snapshot.satellites[i];
        satellite_panel_marker(&satellite_panel,i,sat);
        if(satellite_pass_in_progress(sat))above++;
    }
    char text[48];snprintf(text,sizeof(text),"%u above horizon",above);
    label_update_if_changed(satellite_panel.count,text);
    memset(satellite_row_catalog,0,sizeof(satellite_row_catalog));
    for(unsigned row=(unsigned)count;row<SATELLITE_COUNT;row++)lv_obj_add_flag(satellite_panel.rows[row],LV_OBJ_FLAG_HIDDEN);
    bool next_shown=false;
    for(unsigned row=0;row<count;row++) {
        const satellite_record_t *sat=&satellite_ui_result.snapshot.satellites[order[row]];
        satellite_row_catalog[row]=sat->catalog_number;
        bool active=satellite_pass_in_progress(sat),next=!active&&!next_shown;
        if(!active)next_shown=true;
        char when[32];satellite_time_text(sat->aos_utc,when,sizeof(when));
        time_t pass_time=sat->aos_utc,clock_time=now;struct tm pass_local,clock_local;
        if(localtime_r(&pass_time,&pass_local)&&localtime_r(&clock_time,&clock_local)&&pass_local.tm_year==clock_local.tm_year&&pass_local.tm_yday==clock_local.tm_yday){strftime(when,sizeof(when),"%I:%M %p",&pass_local);if(when[0]=='0')memmove(when,when+1,strlen(when));}
        satellite_panel_row(&satellite_panel,row,sat,active,next,when);
    }
    label_update_if_changed(satellite_panel.empty,"NO UPCOMING PASSES");
    if(count)lv_obj_add_flag(satellite_panel.empty,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(satellite_panel.empty,LV_OBJ_FLAG_HIDDEN);
}

static void create_satellite_dashboard(lv_event_t *event)
{
    navigation_current=NAV_SATELLITES;
    (void)event;prepare_screen();stability_diagnostics_set_ui_page(UI_PAGE_SATELLITES);
    if(!satellite_started) {
        esp_err_t result=satellite_service_start(app_state.latitude,app_state.longitude);
        if(result==ESP_OK)satellite_started=true;
        else ESP_LOGW(TAG,"Could not start satellite service: %s",esp_err_to_name(result));
    }
    satellite_panel_create(&satellite_panel,show_main_menu,create_settings_screen,show_satellite_dossier);
    satellite_source_label=satellite_panel.source;
    refresh_satellite_dashboard(NULL);
}

static lv_obj_t *radio_mode_counts[8];
static void radio_mode_changed(lv_event_t *event)
{
    uint8_t bit = (uint8_t)(uintptr_t)lv_event_get_user_data(event);
    uint8_t mask = radio_spots_service_mode_mask();
    if (lv_obj_has_state(lv_event_get_target_obj(event), LV_STATE_CHECKED)) mask |= bit;
    else mask &= (uint8_t)~bit;
    if (!mask) {
        lv_obj_add_state(lv_event_get_target_obj(event), LV_STATE_CHECKED);
        return;
    }
    if(radio_spots_service_set_mode_mask(mask)!=ESP_OK) {
        if(radio_spots_service_mode_mask()&bit)lv_obj_add_state(lv_event_get_target_obj(event),LV_STATE_CHECKED);
        else lv_obj_remove_state(lv_event_get_target_obj(event),LV_STATE_CHECKED);
        return;
    }
    radio_spots_rendered_at = 0;
    refresh_radio_spots_dashboard(NULL);
}


static void refresh_radio_spots_dashboard(lv_timer_t *timer)
{
    (void)timer;
    if (!radio_spots_source_label || !radio_spots_ui_result) return;
    if (!radio_spots_started &&
        radio_spots_service_start(app_state.latitude, app_state.longitude) == ESP_OK) radio_spots_started = true;
    if (!radio_spots_service_copy_latest(radio_spots_ui_result)) return;
    char cached_status[96]; const char *status = "PSK REPORTER / WAITING"; uint32_t color = 0xFFB84D;
    if (radio_spots_ui_result->status == RADIO_SPOTS_CURRENT) { status = "PSK REPORTER / LIVE"; color = 0x39D98A; }
    else if (radio_spots_ui_result->snapshot.fetched_at_utc) {
        format_cached_source("PSK REPORTER", radio_spots_ui_result->snapshot.fetched_at_utc,
                             cached_status, sizeof(cached_status)); status = cached_status;
    } else if (radio_spots_ui_result->status == RADIO_SPOTS_ERROR) { status = "PSK REPORTER / OFFLINE"; color = 0xFF6B6B; }
    else if (radio_spots_ui_result->status == RADIO_SPOTS_LOADING) status = "PSK REPORTER / UPDATING";
    label_update_if_changed(radio_spots_source_label, status);
    if (!lv_color_eq(lv_obj_get_style_text_color(radio_spots_source_label, LV_PART_MAIN), lv_color_hex(color)))
        lv_obj_set_style_text_color(radio_spots_source_label, lv_color_hex(color), 0);
    const radio_spots_snapshot_t *snapshot = &radio_spots_ui_result->snapshot;
    if (!snapshot->fetched_at_utc || snapshot->fetched_at_utc == radio_spots_rendered_at ||
        !ui_heavy_refresh_allowed()) return;
    radio_spots_rendered_at = snapshot->fetched_at_utc;
    for(unsigned m=0;m<RADIO_MODE_COUNT;m++)if(radio_mode_counts[m]) {
        char count[24];snprintf(count,sizeof(count),"%u",snapshot->mode_counts[m]);
        label_update_if_changed(radio_mode_counts[m],count);
    }
    radio_band_activity_t rows[11]; unsigned maximum = 1, total = 0;
    for (unsigned i = 0; i < 11; ++i) {
        radio_band_activity_select(snapshot, i, radio_spots_service_mode_mask(), &rows[i]);
        if (rows[i].reports > maximum) maximum = rows[i].reports;
        total += rows[i].reports;
    }
    for (unsigned i = 0; i < 11; ++i) {
        char text[64];
        snprintf(text, sizeof(text), "%u", rows[i].reports);
        label_update_if_changed(radio_band_counts[i], text);
        if (rows[i].farthest_call[0]) snprintf(text, sizeof(text), "%.0f km %s",
            rows[i].farthest_miles * 1.609344f, rows[i].farthest_call);
        else strlcpy(text, "--", sizeof(text));
        label_update_if_changed(radio_band_farthest[i], text);
        lv_bar_set_value(radio_band_bars[i], (int)(rows[i].reports * 100U / maximum), LV_ANIM_OFF);
    }
    char text[128]; snprintf(text,sizeof(text),"%u",total);
    label_update_if_changed(radio_matching_total,text);
    snprintf(text, sizeof(text), "%u MATCHING SPOTS / %s",
        total, snapshot->activity_complete ? "RETURNED LAST-HOUR FEED (MAX 500)" : "CACHED DETAIL SAMPLE");
    label_update_if_changed(radio_spots_summary_label, text);
}

static void create_radio_spots_dashboard(lv_event_t *event)
{
    navigation_current=NAV_BANDS;
    (void)event; prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_LIVE_SPOTS);
    if (!radio_spots_ui_result)
        radio_spots_ui_result = heap_caps_calloc(1, sizeof(*radio_spots_ui_result), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!radio_spots_ui_result) {
        add_label(lv_screen_active(), "BAND ACTIVITY / NOT ENOUGH MEMORY", &lv_font_montserrat_20, 0xFFB84D);
        add_settings_wifi_button(); ham_page_style_apply(lv_screen_active(),0x00BFFF);return;
    }
    band_observatory_t view;
    band_observatory_create(&view,radio_spots_service_mode_mask(),radio_mode_changed,
        show_ham_menu,create_settings_screen);
    radio_spots_source_label=view.source; radio_spots_summary_label=view.summary;
    radio_matching_total=view.total;
    for(unsigned i=0;i<8;i++)radio_mode_counts[i]=view.mode_counts[i];
    for(unsigned i=0;i<11;i++) {
        radio_band_bars[i]=view.bars[i];radio_band_counts[i]=view.counts[i];
        radio_band_farthest[i]=view.farthest[i];
    }
    radio_spots_rendered_at=0;refresh_radio_spots_dashboard(NULL);
}

static const char *aircraft_identity(const aircraft_target_t *target)
{
    if (target->callsign[0]) return target->callsign;
    if (target->registration[0]) return target->registration;
    return target->hex[0] ? target->hex : "UNKNOWN";
}

static bool text_contains_ci(const char *text, const char *needle)
{
    if (!text || !needle || !needle[0]) return false;
    size_t needle_length = strlen(needle);
    for (size_t i = 0; text[i]; ++i) {
        size_t j = 0;
        while (j < needle_length && text[i + j] &&
               tolower((unsigned char)text[i + j]) == tolower((unsigned char)needle[j])) j++;
        if (j == needle_length) return true;
    }
    return false;
}

typedef enum {
    AIRCRAFT_CLASS_LIGHT,
    AIRCRAFT_CLASS_AIRLINER,
    AIRCRAFT_CLASS_MILITARY,
    AIRCRAFT_CLASS_OTHER,
} aircraft_class_t;

static aircraft_class_t aircraft_class(const aircraft_target_t *target)
{
    static const char *const military_words[] = {
        "air force", "army", "navy", "marine", "coast guard", "military", "national guard"
    };
    static const char *const military_callsigns[] = {
        "RCH", "REACH", "CNV", "PAT", "VEN", "SPAR", "SAM", "EVAC", "BOX", "RFR", "GAF"
    };
    if (target->database_flags & 1U) return AIRCRAFT_CLASS_MILITARY;
    for (size_t i = 0; i < sizeof(military_words) / sizeof(military_words[0]); ++i)
        if (text_contains_ci(target->operator_name, military_words[i]) ||
            text_contains_ci(target->description, military_words[i])) return AIRCRAFT_CLASS_MILITARY;
    for (size_t i = 0; i < sizeof(military_callsigns) / sizeof(military_callsigns[0]); ++i)
        if (!strncasecmp(target->callsign, military_callsigns[i], strlen(military_callsigns[i])))
            return AIRCRAFT_CLASS_MILITARY;

    static const char *const airline_prefixes[] = {
        "AAL", "ACA", "AFR", "ASA", "BAW", "DAL", "DLH", "EDV", "ENY", "FFT",
        "FDX", "GTI", "JBU", "JIA", "KLM", "NKS", "PDT", "QXE", "RPA", "SKW",
        "SWA", "UAL", "UPS", "UCA", "WJA", "AAY", "ABX", "ATN", "CLX"
    };
    for (size_t i = 0; i < sizeof(airline_prefixes) / sizeof(airline_prefixes[0]); ++i)
        if (!strncasecmp(target->callsign, airline_prefixes[i], 3)) return AIRCRAFT_CLASS_AIRLINER;
    bool airline_callsign = isalpha((unsigned char)target->callsign[0]) &&
                            isalpha((unsigned char)target->callsign[1]) &&
                            isalpha((unsigned char)target->callsign[2]) &&
                            isdigit((unsigned char)target->callsign[3]);
    static const char *const airline_types[] = {
        "A3", "B7", "B38M", "B39M", "BCS", "CRJ", "E17", "E19",
        "MD8", "MD9", "DC9", "DC1", "F70", "F10", "AT7", "DH8", "SF3"
    };
    bool airline_type = false;
    for (size_t i = 0; i < sizeof(airline_types) / sizeof(airline_types[0]); ++i)
        if (!strncasecmp(target->type, airline_types[i], strlen(airline_types[i]))) {
            airline_type = true;
            break;
        }
    bool airline_operator = text_contains_ci(target->operator_name, "airline") ||
                            text_contains_ci(target->operator_name, "airways") ||
                            text_contains_ci(target->operator_name, "express") ||
                            text_contains_ci(target->operator_name, "cargo") ||
                            text_contains_ci(target->operator_name, "jetblue") ||
                            text_contains_ci(target->operator_name, "fedex") ||
                            text_contains_ci(target->operator_name, "ups");
    if (airline_callsign || airline_type || airline_operator ||
        !strcasecmp(target->category, "A3") || !strcasecmp(target->category, "A4") ||
        !strcasecmp(target->category, "A5") || text_contains_ci(target->description, "boeing") ||
        text_contains_ci(target->description, "airbus") ||
        text_contains_ci(target->description, "airliner") ||
        text_contains_ci(target->description, "passenger")) return AIRCRAFT_CLASS_AIRLINER;

    static const char *const light_prefixes[] = {
        "C1", "C2", "C3", "C4", "PA", "BE", "SR", "DA", "RV", "AA", "M20", "P28"
    };
    for (size_t i = 0; i < sizeof(light_prefixes) / sizeof(light_prefixes[0]); ++i)
        if (!strncasecmp(target->type, light_prefixes[i], strlen(light_prefixes[i])))
            return AIRCRAFT_CLASS_LIGHT;
    if (text_contains_ci(target->description, "light") ||
        text_contains_ci(target->description, "single engine") ||
        text_contains_ci(target->description, "piston") ||
        !strcasecmp(target->category, "A1") || !strcasecmp(target->category, "A2"))
        return AIRCRAFT_CLASS_LIGHT;
    return AIRCRAFT_CLASS_OTHER;
}

static const char *aircraft_class_name(const aircraft_target_t *target)
{
    static const char *const names[] = {"LIGHT", "AIRLINER", "MILITARY", "OTHER"};
    return names[aircraft_class(target)];
}

static uint32_t aircraft_state_color(const aircraft_target_t *target)
{
    static const uint32_t colors[] = {0x8FCCDF, UI_MINT, 0xBDA3D0, UI_AMBER};
    return colors[aircraft_class(target)];
}

static const char *aircraft_motion_text(const aircraft_target_t *target)
{
    if (target->emergency[0] && strcmp(target->emergency, "none") != 0) return "EMERGENCY";
    if (target->on_ground) return "GROUND";
    if (target->vertical_rate_fpm > 300) return "CLIMBING";
    if (target->vertical_rate_fpm < -300) return "DESCENDING";
    return "LEVEL";
}

static void close_aircraft_detail(lv_event_t *event)
{
    (void)event;
    aircraft_detail_open=false;aircraft_view_dirty=true;aircraft_route_label=NULL;
    lv_obj_t *root=aircraft_dossier_view.root;memset(&aircraft_dossier_view,0,sizeof(aircraft_dossier_view));
    if(root)lv_obj_delete_async(root);
}

static void close_aircraft_alias_modal(lv_event_t *event)
{
    aircraft_alias_field = NULL;
    aircraft_alias_star = NULL;
    lv_obj_t *card = lv_obj_get_parent(lv_event_get_target_obj(event));
    lv_obj_delete_async(lv_obj_get_parent(card));
}

static void save_aircraft_alias(lv_event_t *event)
{
    (void)event;
    const char *name = aircraft_alias_field && lv_obj_is_valid(aircraft_alias_field) ?
        lv_textarea_get_text(aircraft_alias_field) : "";
    if (aircraft_service_set_favorite_target(&aircraft_alias_target, true) != ESP_OK) return;
    aircraft_service_set_favorite_label(aircraft_alias_target.hex, name);
    if (aircraft_alias_star && lv_obj_is_valid(aircraft_alias_star)) {
        lv_obj_add_state(aircraft_alias_star, LV_STATE_CHECKED);
        lv_obj_invalidate(aircraft_alias_star);
    }
    aircraft_alias_field = NULL; aircraft_alias_star = NULL;
    lv_obj_t *card = lv_obj_get_parent(lv_event_get_target_obj(event));
    lv_obj_delete_async(lv_obj_get_parent(card));
}

static void remove_aircraft_alias(lv_event_t *event)
{
    (void)event;
    if (aircraft_alias_target.hex[0])
        aircraft_service_set_favorite(aircraft_alias_target.hex, false);
    if (aircraft_alias_star && lv_obj_is_valid(aircraft_alias_star)) {
        lv_obj_remove_state(aircraft_alias_star, LV_STATE_CHECKED);
        lv_obj_invalidate(aircraft_alias_star);
    }
    aircraft_alias_field = NULL; aircraft_alias_star = NULL;
    lv_obj_t *card = lv_obj_get_parent(lv_event_get_target_obj(event));
    lv_obj_delete_async(lv_obj_get_parent(card));
}

static void toggle_favorite_aircraft(lv_event_t *event)
{
    if (!aircraft_selected_valid) return;
    const char *hex = aircraft_selected_target.hex;
    if (!hex[0]) return;
    lv_obj_t *button = lv_event_get_target_obj(event);
    aircraft_alias_star = lv_obj_get_child(button, 0);
    aircraft_alias_target = aircraft_selected_target;
    bool favorite = aircraft_service_is_favorite(hex);
    char existing_name[28] = {0};
    aircraft_favorite_t records[AIRCRAFT_FAVORITES_MAX] = {0};
    size_t count = aircraft_service_copy_favorite_records(records, AIRCRAFT_FAVORITES_MAX);
    for (size_t i = 0; i < count; ++i) if (!strcmp(records[i].hex, hex)) {
        strlcpy(existing_name, records[i].friendly_name, sizeof(existing_name)); break;
    }
    lv_obj_t *scrim = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 760, 252);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 20); style_card(card);
    add_label(card, favorite ? "EDIT FAVORITE AIRCRAFT" : "SAVE FAVORITE AIRCRAFT",
              &lv_font_montserrat_16, 0xFFCF5A);
    add_modal_close(card, close_aircraft_alias_modal);
    char identity[96];
    snprintf(identity, sizeof(identity), "%s  /  %s",
             aircraft_identity(&aircraft_alias_target), aircraft_alias_target.hex);
    lv_obj_t *identity_label = add_label(card, identity, &lv_font_montserrat_24, 0xF5F9FF);
    lv_obj_set_pos(identity_label, 0, 38);
    aircraft_alias_field = lv_textarea_create(card);
    lv_obj_set_size(aircraft_alias_field, 500, 56); lv_obj_set_pos(aircraft_alias_field, 0, 86);
    lv_textarea_set_one_line(aircraft_alias_field, true);
    lv_textarea_set_max_length(aircraft_alias_field, 27);
    lv_textarea_set_accepted_chars(aircraft_alias_field,
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -'&.");
    lv_textarea_set_placeholder_text(aircraft_alias_field, "FRIENDLY NAME  (OPTIONAL)");
    lv_textarea_set_text(aircraft_alias_field, existing_name);
    lv_obj_set_style_text_font(aircraft_alias_field, &lv_font_montserrat_20, 0);
    lv_obj_t *save = lv_button_create(card); lv_obj_set_size(save, 190, 56);
    lv_obj_set_pos(save, 514, 86); lv_obj_set_style_bg_color(save, lv_color_hex(0x176B87), 0);
    lv_obj_set_style_radius(save, 12, 0);
    lv_obj_center(add_label(save, favorite ? "SAVE CHANGES" : "SAVE FAVORITE",
                            &lv_font_montserrat_14, 0xFFFFFF));
    lv_obj_add_event_cb(save, save_aircraft_alias, LV_EVENT_PRESSED, NULL);
    lv_obj_t *note = add_label(card,
        "Give the aircraft a name such as DAD'S PLANE, CLUB 172 or COMPANY JET.",
        &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_set_pos(note, 0, 158);
    if (favorite) {
        lv_obj_t *remove = lv_button_create(card); lv_obj_set_size(remove, 190, 42);
        lv_obj_set_pos(remove, 514, 154); lv_obj_set_style_bg_color(remove, lv_color_hex(0x482536), 0);
        lv_obj_set_style_radius(remove, 12, 0);
        lv_obj_center(add_label(remove, "REMOVE FAVORITE", &lv_font_montserrat_14, 0xFF879C));
        lv_obj_add_event_cb(remove, remove_aircraft_alias, LV_EVENT_PRESSED, NULL);
    }
    lv_obj_t *keyboard = lv_keyboard_create(scrim);
    lv_obj_set_size(keyboard, 968, 260); lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(keyboard, aircraft_alias_field);
    lv_obj_move_foreground(keyboard);
}

static void open_aircraft_track(lv_event_t *event)
{
    aircraft_selected_index = (size_t)(uintptr_t)lv_event_get_user_data(event);
    /* create_aircraft_track_page() calls prepare_screen(), which synchronously
     * cleans the top layer.  Queuing an async delete here used to delete the
     * already-cleaned modal a second time and corrupt LVGL's heap. */
    aircraft_detail_open = false;
    aircraft_route_label = NULL;
    create_aircraft_track_page(NULL);
}

static void refresh_aircraft_route_label(void)
{
    if(!aircraft_route_label||!aircraft_detail_open||!aircraft_selected_valid)return;
    const char *operator_name=aircraft_selected_target.operator_name;
    const char *airline=operator_name,*route_text="LOOKING UP FLIGHT ROUTE...",*cities="";
    char route_codes[80],city_text[120];aircraft_route_result_t route;
    if(!aircraft_selected_target.callsign[0])route_text="ROUTE NOT BROADCAST";
    else if(aircraft_service_copy_route(&route)) {
        if(strcasecmp(route.callsign,aircraft_selected_target.callsign))route_text="AWAITING SELECTED FLIGHT ROUTE";
        else if(route.status==AIRCRAFT_ROUTE_CURRENT) {
            if(route.airline[0])airline=route.airline;
            snprintf(route_codes,sizeof(route_codes),"%s  >  %s",route.origin_code,route.destination_code);route_text=route_codes;
            snprintf(city_text,sizeof(city_text),"%s / %s",route.origin_city,route.destination_city);cities=city_text;
        }else if(route.status==AIRCRAFT_ROUTE_ERROR)route_text=route.message[0]?route.message:"ROUTE LOOKUP UNAVAILABLE";
    }
    aircraft_dossier_route(&aircraft_dossier_view,airline,route_text,cities);
}

static void show_aircraft_detail_index(size_t index)
{
    if(!aircraft_ui_result||index>=aircraft_ui_result->snapshot.target_count) return;
    aircraft_selected_index=index;aircraft_selected_target=aircraft_ui_result->snapshot.targets[index];
    aircraft_selected_valid=true;aircraft_detail_open=true;
    const aircraft_target_t *target=&aircraft_selected_target;
    if(target->callsign[0])aircraft_service_request_route(target->callsign);
    aircraft_dossier_create(&aircraft_dossier_view,target,aircraft_identity(target),aircraft_motion_text(target),
        close_aircraft_detail,toggle_favorite_aircraft,open_aircraft_track,index);
    if(aircraft_dossier_view.favorite)
        add_vector_star(aircraft_dossier_view.favorite,aircraft_service_is_favorite(target->hex));
    aircraft_route_label=aircraft_dossier_view.route;
    refresh_aircraft_route_label();
}

static void show_aircraft_detail(lv_event_t *event)
{
    show_aircraft_detail_index((size_t)(uintptr_t)lv_event_get_user_data(event));
}

static void show_bound_aircraft_detail(lv_event_t *event)
{
    size_t index = aircraft_view_resolve(lv_event_get_user_data(event), aircraft_ui_result);
    if (index != SIZE_MAX) show_aircraft_detail_index(index);
}

static void update_aircraft_marker(aircraft_marker_view_t *view,
                                    const aircraft_target_t *target, int x, int y)
{
    uint32_t color = aircraft_state_color(target);
    aircraft_class_t class_id = aircraft_class(target);
    int glyph_width = class_id == AIRCRAFT_CLASS_LIGHT ? 18 :
                      (class_id == AIRCRAFT_CLASS_AIRLINER ? 32 :
                       (class_id == AIRCRAFT_CLASS_MILITARY ? 28 : 23));
    int glyph_height = class_id == AIRCRAFT_CLASS_LIGHT ? 21 :
                       (class_id == AIRCRAFT_CLASS_AIRLINER ? 34 :
                        (class_id == AIRCRAFT_CLASS_MILITARY ? 31 : 26));
    lv_obj_t *marker = view->button;
    lv_obj_set_size(marker, 40, 40); lv_obj_set_pos(marker, x - 20, y - 20);
    lv_obj_set_style_bg_opa(marker, LV_OPA_TRANSP, 0);
    bool favorite = target->hex[0] && aircraft_service_is_favorite(target->hex);
    lv_obj_set_style_border_width(marker, favorite ? 1 : 0, 0);
    lv_obj_set_style_border_color(marker, lv_color_hex(0xFFCF5A), 0);
    lv_obj_set_style_border_opa(marker, favorite ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(marker, 0, 0);
    lv_obj_set_style_pad_all(marker, 0, 0);

    lv_obj_t *glyph = view->glyph;
    lv_obj_set_size(glyph, glyph_width, glyph_height); lv_obj_center(glyph);
    lv_obj_set_style_transform_pivot_x(glyph, glyph_width / 2, 0);
    lv_obj_set_style_transform_pivot_y(glyph, glyph_height / 2, 0);
    lv_obj_set_style_transform_rotation(glyph, isfinite(target->track_degrees) ? (int32_t)lroundf(target->track_degrees * 10.0f) : 0, 0);
    aircraft_panel_glyph_set(glyph, (unsigned)class_id, color);
}

static lv_obj_t *add_aircraft_marker(lv_obj_t *scope, const aircraft_target_t *target,
                                     size_t index, int x, int y, aircraft_marker_view_t *retained)
{
    aircraft_marker_view_t temporary = {0};
    aircraft_marker_view_t *view = retained ? retained : &temporary;
    view->button = lv_button_create(scope);
    view->glyph = aircraft_panel_glyph_create(view->button);
    update_aircraft_marker(view, target, x, y);
    if (retained) {
        aircraft_view_bind(&view->binding, aircraft_ui_result, index);
        lv_obj_add_event_cb(view->button, show_bound_aircraft_detail, LV_EVENT_SHORT_CLICKED,
                            &view->binding);
    } else {
        lv_obj_add_event_cb(view->button, show_aircraft_detail, LV_EVENT_SHORT_CLICKED,
                            (void *)(uintptr_t)index);
    }
    return view->button;
}

static uint32_t altitude_track_color(float altitude_feet)
{
    if (altitude_feet < 1500.0f) return 0xFFB84D;
    if (altitude_feet < 5000.0f) return 0x39D98A;
    if (altitude_feet < 15000.0f) return 0x67D7FF;
    return 0xB98CFF;
}

static void add_track_segment(lv_obj_t *parent, int x1, int y1, int x2, int y2,
                              uint32_t color)
{
    float dx = (float)(x2 - x1), dy = (float)(y2 - y1);
    int length = (int)lroundf(sqrtf(dx * dx + dy * dy));
    if (length < 2) return;
    lv_obj_t *segment = lv_obj_create(parent); lv_obj_remove_style_all(segment);
    lv_obj_set_size(segment, length, 3); lv_obj_set_pos(segment, x1, y1 - 1);
    lv_obj_set_style_bg_opa(segment, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(segment, lv_color_hex(color), 0);
    lv_obj_set_style_radius(segment, 2, 0);
    lv_obj_set_style_transform_pivot_x(segment, 0, 0);
    lv_obj_set_style_transform_pivot_y(segment, 1, 0);
    lv_obj_set_style_transform_rotation(segment,
        (int32_t)lroundf(atan2f(dy, dx) * 1800.0f / (float)M_PI), 0);
}

static void track_profile(lv_event_t *event)
{
    (void)event;
    aircraft_track_panel_target(&aircraft_selected_target);
    if(!aircraft_selected_valid)return;
    aircraft_detail_open=true;
    aircraft_dossier_create(&aircraft_dossier_view,&aircraft_selected_target,aircraft_identity(&aircraft_selected_target),
        "OBSERVED IDENTITY / POSITION MAY BE HISTORICAL",close_aircraft_detail,toggle_favorite_aircraft,open_aircraft_track,0);
}
static void create_aircraft_track_page(lv_event_t *event)
{
    (void)event;
    if(!aircraft_selected_valid){create_aircraft_dashboard(NULL);return;}
    aircraft_track_point_t points[AIRCRAFT_TRACK_POINTS];
    size_t count=aircraft_service_copy_track(aircraft_selected_target.hex,points,AIRCRAFT_TRACK_POINTS);
    if(!count)aircraft_history_request(aircraft_selected_target.hex,0);
    prepare_screen();
    aircraft_track_panel_create(&aircraft_selected_target,points,count,app_state.latitude,app_state.longitude,
        show_main_menu,create_settings_screen,create_aircraft_dashboard,track_profile);
}

static void aircraft_start_task(void *argument)
{
    (void)argument;
    esp_err_t result = aircraft_service_start(app_state.latitude, app_state.longitude);
    if (result == ESP_OK) aircraft_started = true;
    else ESP_LOGW(TAG, "Could not start aircraft service: %s", esp_err_to_name(result));
    aircraft_start_pending = false;
    vTaskDelete(NULL);
}

static void request_aircraft_start(void)
{
    if (aircraft_started || aircraft_start_pending) return;
    aircraft_start_pending = true;
    if (xTaskCreate(aircraft_start_task, "aircraft_start", 6144, NULL, 2, NULL) != pdPASS) {
        aircraft_start_pending = false;
        ESP_LOGW(TAG, "Could not schedule aircraft service startup");
    }
}

static void create_aircraft_dashboard(lv_event_t *event)
{
    navigation_current=NAV_AIRCRAFT;
    (void)event;
    int64_t started_us = esp_timer_get_time();
    prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_AIRCRAFT);
    int64_t prepared_us = esp_timer_get_time();
    if (!aircraft_ui_result) {
        aircraft_ui_result = heap_caps_calloc(1, sizeof(*aircraft_ui_result),
                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    /* Initialization restores SD-card history and cached traffic.  Never do
     * that work in this touch callback; let a worker perform it while the
     * responsive WAITING page is already visible. */
    request_aircraft_start();
    aircraft_panel_widgets_t panel;
    aircraft_panel_create(&panel,show_main_menu,create_settings_screen,create_aircraft_favorites_page);
    aircraft_source_label=panel.source;aircraft_count_label=panel.count;
    aircraft_nearest_label=panel.nearest;aircraft_nearest_detail_label=panel.nearest_detail;
    aircraft_roster_label=panel.empty;aircraft_scope=panel.scope;aircraft_traffic_list=panel.list;
    refresh_aircraft_dashboard(NULL);
    ESP_LOGI(TAG, "Aircraft dashboard UI: cleanup %lld ms, create %lld ms",
             (long long)((prepared_us - started_us) / 1000),
             (long long)((esp_timer_get_time() - prepared_us) / 1000));
    aircraft_page_draw_started_us = esp_timer_get_time();
}

/* Retain the radar, animation and scroll container across feed updates. Pools
 * grow only as needed and are bounded by the service's target limit. */
static void update_aircraft_dashboard_view(void)
{
    const aircraft_snapshot_t *snapshot = &aircraft_ui_result->snapshot;
    size_t count = snapshot->target_count;
    if (count > AIRCRAFT_MAX_TARGETS) count = AIRCRAFT_MAX_TARGETS;
    char text[110];
    snprintf(text, sizeof(text), "%u", (unsigned)count);
    label_update_if_changed(aircraft_count_label, text);
    if (count) {
        const aircraft_target_t *nearest = &snapshot->targets[0];
        label_update_if_changed(aircraft_nearest_label,aircraft_identity(nearest));
        snprintf(text,sizeof(text),"Nearest · %.1f NM",nearest->distance_nm);
        label_update_if_changed(aircraft_nearest_detail_label,text);
        lv_obj_add_flag(aircraft_roster_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        label_update_if_changed(aircraft_nearest_label, "NO TARGETS");
        label_update_if_changed(aircraft_nearest_detail_label, "");
        label_update_if_changed(aircraft_roster_label, "NO POSITIONED AIRCRAFT IN RANGE");
        lv_obj_remove_flag(aircraft_roster_label, LV_OBJ_FLAG_HIDDEN);
    }
    for (size_t i = 0; i < AIRCRAFT_MAX_TARGETS; ++i) {
        aircraft_marker_view_t *view = &aircraft_marker_views[i];
        if (i >= count) {
            if (view->button) lv_obj_add_flag(view->button, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const aircraft_target_t *target = &snapshot->targets[i];
        int x,y;
        if (!aircraft_panel_project(aircraft_scope,target->distance_nm,target->bearing_degrees,&x,&y)) {
            if(view->button) lv_obj_add_flag(view->button,LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        if (!view->button) add_aircraft_marker(aircraft_scope, target, i, x, y, view);
        else update_aircraft_marker(view, target, x, y);
        aircraft_view_bind(&view->binding, aircraft_ui_result, i);
        lv_obj_remove_flag(view->button, LV_OBJ_FLAG_HIDDEN);
    }
    for (size_t i = 0; i < AIRCRAFT_ROSTER_ROWS; ++i) {
        aircraft_row_view_t *view = &aircraft_row_views[i];
        if (i >= count) {
            if (view->button) lv_obj_add_flag(view->button, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const aircraft_target_t *target = &snapshot->targets[i];
        if (!view->button) {
            aircraft_panel_row_t row;
            aircraft_panel_create_row(aircraft_traffic_list,(unsigned)i,&row);
            view->button=row.button;view->identity=row.identity;
            view->detail=row.detail;view->favorite=row.favorite;
            view->classification=row.classification;view->glyph=row.glyph;
            lv_obj_add_event_cb(view->button, show_bound_aircraft_detail,
                                LV_EVENT_SHORT_CLICKED, &view->binding);
        }
        aircraft_view_bind(&view->binding, aircraft_ui_result, i);
        lv_obj_remove_flag(view->button, LV_OBJ_FLAG_HIDDEN);
        char altitude[20];
        if (target->on_ground) strlcpy(altitude, "GROUND", sizeof(altitude));
        else if(target->altitude_valid&&isfinite(target->altitude_feet))snprintf(altitude,sizeof(altitude),"%.0f ft",target->altitude_feet);
        else strlcpy(altitude,"-- ft",sizeof(altitude));
        aircraft_panel_row_t row={.button=view->button,.identity=view->identity,.detail=view->detail,
            .favorite=view->favorite,.classification=view->classification,.glyph=view->glyph};
        aircraft_panel_update_row(&row,aircraft_identity(target),aircraft_class_name(target),
            (unsigned)aircraft_class(target),aircraft_state_color(target),target->distance_nm,
            altitude,target->speed_valid?target->ground_speed_knots:NAN,target->hex[0] && aircraft_service_is_favorite(target->hex));
    }
}

static void refresh_aircraft_dashboard(lv_timer_t *timer)
{
    (void)timer;
    refresh_aircraft_route_label();
    if (aircraft_source_label && !aircraft_started) request_aircraft_start();
    if (!aircraft_source_label || !aircraft_ui_result) return;
    aircraft_status_t aircraft_status;
    int64_t fetched_at_utc;
    uint32_t revision;
    if (!aircraft_service_peek(&aircraft_status, &fetched_at_utc, &revision)) return;
    char cached_status[72];
    const char *status = "ADS-B  /  WAITING"; uint32_t color = 0xFFB84D;
    if (aircraft_status == AIRCRAFT_CURRENT) {
        time_t received_now=time(NULL);
        if(fetched_at_utc>0&&received_now>=fetched_at_utc)snprintf(cached_status,sizeof(cached_status),"ADS-B · Updated %lld s ago",(long long)(received_now-fetched_at_utc));
        else strlcpy(cached_status,"ADS-B · Current / age unknown",sizeof(cached_status));
        status=cached_status;color=UI_MUTED;
    }
    else if (aircraft_status == AIRCRAFT_CACHED) {
        format_cached_source("ADS-B", fetched_at_utc,
                             cached_status, sizeof(cached_status));
        status = cached_status; color = 0xFFB84D;
    }
    else if (aircraft_status == AIRCRAFT_LOADING) status = "ADS-B  /  SCANNING";
    else if (aircraft_status == AIRCRAFT_ERROR) { status = "ADS-B  /  OFFLINE"; color = 0xFF6B6B; }
    if (strcmp(lv_label_get_text(aircraft_source_label), status) != 0)
        lv_label_set_text(aircraft_source_label, status);
    if(lv_color_to_u32(lv_obj_get_style_text_color(aircraft_source_label,0))!=lv_color_to_u32(lv_color_hex(color)))lv_obj_set_style_text_color(aircraft_source_label,lv_color_hex(color),0);
    if (!aircraft_detail_open && aircraft_scope && aircraft_traffic_list &&
        !lv_obj_is_scrolling(aircraft_traffic_list) &&
        (aircraft_view_dirty || revision != aircraft_rendered_revision) &&
        ui_heavy_refresh_allowed() && aircraft_service_copy_latest(aircraft_ui_result) &&
        aircraft_ui_result->snapshot.schema_version) {
        int64_t started = esp_timer_get_time();
        update_aircraft_dashboard_view();
        aircraft_rendered_revision = aircraft_ui_result->snapshot_revision;
        aircraft_view_dirty = false;
        ESP_LOGD(TAG, "Aircraft retained update: %lld ms",
                 (long long)((esp_timer_get_time() - started) / 1000));
    }
}

static void aircraft_search_keyboard_done(lv_event_t *event)
{
    (void)event;
    if (aircraft_search_keyboard && lv_obj_is_valid(aircraft_search_keyboard))
        lv_obj_add_flag(aircraft_search_keyboard, LV_OBJ_FLAG_HIDDEN);
    if (aircraft_search_field && lv_obj_is_valid(aircraft_search_field))
        lv_obj_clear_state(aircraft_search_field, LV_STATE_FOCUSED);
}

static void aircraft_search_focus(lv_event_t *event)
{
    if (!aircraft_search_keyboard || !lv_obj_is_valid(aircraft_search_keyboard)) return;
    lv_keyboard_set_textarea(aircraft_search_keyboard, lv_event_get_target_obj(event));
    lv_obj_clear_flag(aircraft_search_keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(aircraft_search_keyboard);
}

static void start_aircraft_search(lv_event_t *event)
{
    (void)event;
    if (!aircraft_search_field || !lv_obj_is_valid(aircraft_search_field)) return;
    const char *query = lv_textarea_get_text(aircraft_search_field);
    esp_err_t result = aircraft_service_request_lookup(query);
    if (aircraft_search_keyboard && lv_obj_is_valid(aircraft_search_keyboard))
        lv_obj_add_flag(aircraft_search_keyboard, LV_OBJ_FLAG_HIDDEN);
    if (!aircraft_lookup_status_label) return;
    if (result == ESP_OK) {
        lv_label_set_text(aircraft_lookup_status_label, "SEARCHING GLOBAL AIRCRAFT NETWORK...");
        lv_obj_set_style_text_color(aircraft_lookup_status_label, lv_color_hex(0xFFB84D), 0);
        if (aircraft_lookup_detail_label)
            lv_label_set_text(aircraft_lookup_detail_label,
                              "Resolving registration, aircraft identity and live ADS-B position.");
    } else {
        lv_label_set_text(aircraft_lookup_status_label, "ENTER A VALID TAIL NUMBER OR ICAO HEX");
        lv_obj_set_style_text_color(aircraft_lookup_status_label, lv_color_hex(0xFF6B6B), 0);
    }
}

static void locate_favorite_aircraft(lv_event_t *event)
{
    size_t index = (size_t)(uintptr_t)lv_event_get_user_data(event);
    if (index >= aircraft_favorite_record_count) return;
    const aircraft_favorite_t *favorite = &aircraft_favorite_records[index];
    const char *query = favorite->registration[0] ? favorite->registration : favorite->hex;
    if (aircraft_search_field && lv_obj_is_valid(aircraft_search_field))
        lv_textarea_set_text(aircraft_search_field, query);
    if (aircraft_friendly_field && lv_obj_is_valid(aircraft_friendly_field))
        lv_textarea_set_text(aircraft_friendly_field, favorite->friendly_name);
    esp_err_t result = aircraft_service_request_lookup(query);
    if (aircraft_lookup_status_label && result == ESP_OK) {
        lv_label_set_text(aircraft_lookup_status_label, "LOCATING FAVORITE AIRCRAFT...");
        lv_obj_set_style_text_color(aircraft_lookup_status_label, lv_color_hex(0xFFB84D), 0);
    }
}

static void remove_favorite_aircraft_async(void *data)
{
    size_t index = (size_t)(uintptr_t)data;
    if (index < aircraft_favorite_record_count)
        aircraft_service_set_favorite(aircraft_favorite_records[index].hex, false);
    create_aircraft_favorites_page(NULL);
}

static void confirm_remove_favorite_aircraft(lv_event_t *event)
{
    void *data = lv_event_get_user_data(event);
    lv_obj_add_flag(lv_obj_get_parent(lv_obj_get_parent(lv_event_get_target_obj(event))),
                    LV_OBJ_FLAG_HIDDEN);
    lv_async_call(remove_favorite_aircraft_async, data);
}

static void remove_favorite_aircraft_with_index(size_t index)
{
    if (index >= aircraft_favorite_record_count) return;
    const aircraft_favorite_t *favorite = &aircraft_favorite_records[index];
    const char *identity = favorite->friendly_name[0] ? favorite->friendly_name :
        (favorite->registration[0] ? favorite->registration : favorite->hex);
    lv_obj_t *scrim = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(scrim);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 630, 260);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    add_label(card, "REMOVE FAVORITE?", &lv_font_montserrat_20, 0xFF879C);
    char message[160];
    snprintf(message, sizeof(message),
        "%s will be removed from Fleet Watch.\nThis does not affect live aircraft tracking.", identity);
    lv_obj_t *copy = add_label(card, message, &lv_font_montserrat_16, 0xF5F9FF);
    lv_obj_set_width(copy, 560); lv_obj_set_pos(copy, 0, 55);
    lv_obj_t *cancel = lv_button_create(card); lv_obj_set_size(cancel, 220, 56);
    lv_obj_set_pos(cancel, 35, 150); lv_obj_set_style_bg_color(cancel, lv_color_hex(0x29415F), 0);
    lv_obj_set_style_radius(cancel, 12, 0);
    lv_obj_center(add_label(cancel, "KEEP FAVORITE", &lv_font_montserrat_14, 0xF5F9FF));
    lv_obj_add_event_cb(cancel, close_pota_detail, LV_EVENT_PRESSED, NULL);
    lv_obj_t *remove = lv_button_create(card); lv_obj_set_size(remove, 220, 56);
    lv_obj_set_pos(remove, 285, 150); lv_obj_set_style_bg_color(remove, lv_color_hex(0x6C2638), 0);
    lv_obj_set_style_radius(remove, 12, 0);
    lv_obj_center(add_label(remove, "REMOVE", &lv_font_montserrat_14, 0xFFFFFF));
    lv_obj_add_event_cb(remove, confirm_remove_favorite_aircraft, LV_EVENT_PRESSED,
                        (void *)(uintptr_t)index);
}

static void toggle_lookup_favorite(lv_event_t *event)
{
    (void)event;
    if (aircraft_lookup_ui_result.status != AIRCRAFT_LOOKUP_CURRENT ||
        !aircraft_lookup_ui_result.target.hex[0]) return;
    const char *friendly_name = aircraft_friendly_field && lv_obj_is_valid(aircraft_friendly_field) ?
        lv_textarea_get_text(aircraft_friendly_field) : "";
    char saved_hex[9];strlcpy(saved_hex,aircraft_lookup_ui_result.target.hex,sizeof(saved_hex));
    esp_err_t result=aircraft_service_set_favorite_target(&aircraft_lookup_ui_result.target,true);
    if(result==ESP_OK)result=aircraft_service_set_favorite_label(saved_hex,friendly_name);
    if(result!=ESP_OK){if(fleet_view.root)lv_label_set_text(fleet_view.state,"Could not save favorite / retry");return;}
    create_aircraft_favorites_page(NULL);
    for(unsigned i=0;i<aircraft_favorite_record_count;i++)if(!strcasecmp(aircraft_favorite_records[i].hex,saved_hex)){fleet_action(FLEET_SELECT_BASE+i);break;}
}

static bool fleet_year_history;
static void request_fleet_history(void){if(!fleet_hex[0])return;esp_err_t error=fleet_year_history?aircraft_history_request_year(fleet_hex,fleet_history_page):aircraft_history_request(fleet_hex,fleet_history_page);if(error!=ESP_OK&&fleet_view.root)lv_label_set_text(fleet_view.archive,"History unavailable · Tap Recent or Year to retry");}
static void create_aircraft_favorites_page(lv_event_t *event)
{(void)event;navigation_current=NAV_FLEET;prepare_screen();aircraft_favorite_record_count=aircraft_service_copy_favorite_records(aircraft_favorite_records,8);fleet_watch_create(&fleet_view,aircraft_favorite_records,aircraft_favorite_record_count,show_main_menu,create_aircraft_dashboard,fleet_action);aircraft_search_field=fleet_view.query;aircraft_friendly_field=fleet_view.friendly;aircraft_search_keyboard=fleet_view.keyboard;aircraft_lookup_status_label=fleet_view.state;aircraft_lookup_detail_label=fleet_view.attributes;aircraft_lookup_favorite_button=fleet_view.save;fleet_manual_lookup=false;fleet_hex[0]=0;fleet_history_revision=0;fleet_history_page=0;fleet_watch_history_mode(&fleet_view,fleet_year_history);if(aircraft_favorite_record_count)fleet_action(FLEET_SELECT_BASE);}


static void refresh_aircraft_lookup(lv_timer_t *timer)
{(void)timer;if(!fleet_view.root)return;
 aircraft_history_result_t h;aircraft_history_status_t st={0};aircraft_history_status(&st);
 aircraft_fleet_watch_status_t watch;if(aircraft_service_fleet_watch_status(&watch)){char label[128],next[24]="Waiting";if(watch.next_check_utc>1704067200){time_t at=watch.next_check_utc;struct tm tm;gmtime_r(&at,&tm);strftime(next,sizeof(next),"%H:%M UTC",&tm);}char last[24]="Not yet";if(watch.last_check_utc>1704067200){time_t at=watch.last_check_utc;struct tm utc;gmtime_r(&at,&utc);strftime(last,sizeof(last),"%H:%M UTC",&utc);}snprintf(label,sizeof(label),"30 min watch · Last %s · Next %s · %lu positions",last,next,(unsigned long)watch.positions);if(!watch.next_check_utc)snprintf(label,sizeof(label),"%.55s",watch.message);lv_label_set_text(fleet_view.background,label);}

 if(fleet_hex[0]&&aircraft_history_copy(&h)&&h.year_archive==fleet_year_history&&!strcmp(h.hex,fleet_hex)&&h.page==fleet_history_page&&!h.loading&&h.revision!=fleet_history_revision){fleet_history_revision=h.revision;fleet_watch_history(&fleet_view,&h,&st);if(aircraft_lookup_ui_result.live_position&&aircraft_lookup_ui_result.target.position_valid&&time(NULL)-aircraft_lookup_ui_result.fetched_at_utc<60)fleet_watch_position(&fleet_view,&aircraft_lookup_ui_result.target,aircraft_lookup_ui_result.fetched_at_utc,aircraft_lookup_ui_result.target.position_age_valid&&aircraft_lookup_ui_result.target.seen_seconds<120);else if(h.last.flags&AH_POSITION){aircraft_target_t *t=&aircraft_lookup_ui_result.target;t->latitude=h.last.latitude;t->longitude=h.last.longitude;t->position_valid=true;t->altitude_feet=h.last.altitude;t->ground_speed_knots=h.last.speed;t->altitude_valid=(h.last.flags&AH_ALTITUDE)!=0;t->speed_valid=(h.last.flags&AH_SPEED)!=0;}}
 if(aircraft_lookup_ui_result.live_position&&aircraft_lookup_ui_result.target.position_valid){const aircraft_target_t *t=&aircraft_lookup_ui_result.target;int64_t elapsed=time(NULL)-aircraft_lookup_ui_result.fetched_at_utc;fleet_watch_position(&fleet_view,t,aircraft_lookup_ui_result.fetched_at_utc,t->position_age_valid&&elapsed>=0&&elapsed<120&&t->seen_seconds+elapsed<120);}
 if(!fleet_manual_lookup)return;
 aircraft_lookup_result_t query;if(!aircraft_service_copy_lookup(&query)||strcasecmp(query.query,fleet_query))return;
 if(query.status==AIRCRAFT_LOOKUP_LOADING){lv_label_set_text(fleet_view.state,"Searching provider coverage…");return;}
 if(query.status==AIRCRAFT_LOOKUP_IDLE)return;
 fleet_manual_lookup=false;
 if(query.status!=AIRCRAFT_LOOKUP_CURRENT){lv_label_set_text(fleet_view.state,query.message);return;}
 aircraft_lookup_ui_result=query;fleet_selected=SIZE_MAX;
 for(unsigned i=0;i<aircraft_favorite_record_count;i++)if(!strcasecmp(aircraft_favorite_records[i].hex,query.target.hex)){fleet_selected=i;lv_textarea_set_text(fleet_view.friendly,aircraft_favorite_records[i].friendly_name);break;}
 fleet_watch_select(&fleet_view,fleet_selected,&query.target,lv_textarea_get_text(fleet_view.friendly));
 if(ah_normalize(query.target.hex,fleet_hex)){fleet_history_page=0;fleet_history_revision=0;request_fleet_history();}
 if(query.live_position)fleet_watch_position(&fleet_view,&query.target,query.fetched_at_utc,query.target.position_age_valid&&query.target.seen_seconds<=120&&time(NULL)-query.fetched_at_utc<60);
 else lv_label_set_text(fleet_view.state,"Identified / no current position");
}
static void fleet_action(unsigned action)
{
 if(!fleet_view.root)return;
 if(action>=FLEET_SELECT_BASE&&action<FLEET_SELECT_BASE+aircraft_favorite_record_count){fleet_selected=action-FLEET_SELECT_BASE;const aircraft_favorite_t *f=&aircraft_favorite_records[fleet_selected];aircraft_lookup_ui_result=(aircraft_lookup_result_t){.status=AIRCRAFT_LOOKUP_CURRENT};aircraft_target_t *t=&aircraft_lookup_ui_result.target;strlcpy(t->hex,f->hex,sizeof(t->hex));strlcpy(t->registration,f->registration,sizeof(t->registration));strlcpy(t->type,f->type,sizeof(t->type));strlcpy(t->operator_name,f->operator_name,sizeof(t->operator_name));lv_textarea_set_text(fleet_view.query,f->registration[0]?f->registration:f->hex);lv_textarea_set_text(fleet_view.friendly,f->friendly_name);fleet_watch_select(&fleet_view,fleet_selected,t,f->friendly_name);fleet_manual_lookup=false;fleet_history_page=fleet_history_revision=0;if(ah_normalize(f->hex,fleet_hex))request_fleet_history();return;}
 if(action==FLEET_HISTORY_MODE||action==FLEET_HISTORY_RECENT){fleet_year_history=action==FLEET_HISTORY_MODE;fleet_history_page=fleet_history_revision=0;fleet_watch_history_mode(&fleet_view,fleet_year_history);request_fleet_history();return;}
 if(action==FLEET_SEARCH||action==FLEET_LOCATE){snprintf(fleet_query,sizeof(fleet_query),"%s",action==FLEET_LOCATE&&fleet_hex[0]?fleet_hex:lv_textarea_get_text(fleet_view.query));for(unsigned i=0;fleet_query[i];i++)fleet_query[i]=toupper((unsigned char)fleet_query[i]);if(aircraft_service_request_lookup(fleet_query)==ESP_OK){fleet_manual_lookup=true;lv_label_set_text(fleet_view.state,"Searching provider coverage…");}else lv_label_set_text(fleet_view.state,"Enter a tail number or ICAO hex");lv_obj_add_flag(fleet_view.keyboard,LV_OBJ_FLAG_HIDDEN);return;}
 if(action==FLEET_EDIT){lv_obj_send_event(fleet_view.friendly,LV_EVENT_SHORT_CLICKED,NULL);return;}
 if(action==FLEET_SAVE){toggle_lookup_favorite(NULL);return;}
 if(action==FLEET_REMOVE){if(fleet_selected<aircraft_favorite_record_count){lv_obj_t *b=fleet_view.favorites[fleet_selected];lv_obj_send_event(b,LV_EVENT_CANCEL,NULL);/* Explicit existing confirmation flow, bound to selected saved identity. */
 remove_favorite_aircraft_with_index(fleet_selected);}return;}
 if(action==FLEET_NEWER||action==FLEET_OLDER){if(!fleet_hex[0])return;if(action==FLEET_NEWER){if(fleet_history_page)fleet_history_page--;}else fleet_history_page++;fleet_history_revision=0;request_fleet_history();return;}
 if(action==FLEET_PROFILE||action==FLEET_TRACK){if(!aircraft_lookup_ui_result.target.hex[0])return;aircraft_selected_target=aircraft_lookup_ui_result.target;aircraft_selected_valid=true;if(action==FLEET_TRACK)create_aircraft_track_page(NULL);else{aircraft_detail_open=true;aircraft_dossier_create(&aircraft_dossier_view,&aircraft_selected_target,aircraft_identity(&aircraft_selected_target),"SAVED IDENTITY / POSITION MAY BE HISTORICAL",close_aircraft_detail,toggle_favorite_aircraft,create_aircraft_track_page,0);}return;}
}


static void create_mission_dashboard(lv_event_t *event)
{
    navigation_current=NAV_HOME;
    (void)event;
    if(!app_state.setup_complete) {
        app_state.setup_complete=true;ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
    }
    prepare_screen();stability_diagnostics_set_ui_page(UI_PAGE_HOME);
    char call[20]={0},grid[9]={0};
    radio_spots_service_get_station_callsign(call,sizeof(call));
    radio_spots_service_get_station_grid(grid,sizeof(grid));
    const lv_event_cb_t actions[]={create_dashboard,create_maritime_dashboard,create_aircraft_dashboard,create_satellite_dashboard,create_ham_dashboard};
    mission_overview_create(actions,call,grid,show_main_menu,create_settings_screen);
    if(!mission_weather_result)mission_weather_result=heap_caps_calloc(1,sizeof(*mission_weather_result),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!aircraft_ui_result)aircraft_ui_result=heap_caps_calloc(1,sizeof(*aircraft_ui_result),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    refresh_mission_overview(NULL);
}

static void refresh_mission_overview(lv_timer_t *timer)
{
    if(!mission_overview_active())return;
    time_t now=time(NULL);struct tm local,utc;char lc[16],uc[16],ld[32],ud[32],text[96];
    if(now>1577836800&&localtime_r(&now,&local)&&gmtime_r(&now,&utc)) {
        strftime(lc,sizeof(lc),"%H:%M:%S",&local);strftime(uc,sizeof(uc),"%H:%M:%S",&utc);
        char month[16];strftime(month,sizeof(month),"%B",&local);snprintf(ld,sizeof(ld),"%s %d, %d",month,local.tm_mday,local.tm_year+1900);strftime(ud,sizeof(ud),"%Y-%m-%d",&utc);
        ham_overview_clock(lc,ld,uc,ud);
    }
    if(!ui_heavy_refresh_allowed())return;
    static int64_t next_update;int64_t tick=esp_timer_get_time();
    if(timer&&tick<next_update)return;
    next_update=tick+5000000;
    if(mission_weather_result&&weather_service_copy_latest(mission_weather_result)&&mission_weather_result->snapshot.schema_version) {
        mission_editorial_weather(&mission_weather_result->snapshot,app_state.use_fahrenheit,mission_weather_result->status);
    } else mission_editorial_weather(NULL,app_state.use_fahrenheit,mission_weather_result&&mission_weather_result->status==WEATHER_ERROR?WEATHER_ERROR:mission_weather_result&&mission_weather_result->status==WEATHER_LOADING?WEATHER_LOADING:WEATHER_DISABLED);
    if(maritime_service_copy_latest(&maritime_latest_result)&&maritime_latest_result.snapshot.schema_version) {
        const maritime_snapshot_t *s=&maritime_latest_result.snapshot;
        ham_overview_status(MISSION_MARITIME,maritime_latest_result.status==MARITIME_CURRENT&&s->provider_connected?"LIVE":maritime_latest_result.status==MARITIME_CACHED?"SAVED":maritime_latest_result.status==MARITIME_LOADING?"UPDATING":maritime_latest_result.status==MARITIME_DISABLED?"DISABLED":"OFFLINE");
        snprintf(text,sizeof(text),"%u",(unsigned)s->vessel_count);ham_overview_row(MISSION_MARITIME,0,"Vessels:",text,0x00BFFF);
        unsigned moving=0;for(unsigned i=0;i<s->vessel_count&&i<MARITIME_MAX_VESSELS;i++)moving+=s->vessels[i].speed_knots>.5f;
        snprintf(text,sizeof(text),"%u",moving);ham_overview_row(MISSION_MARITIME,1,"Moving:",text,0x00BFFF);
        if(maritime_service_is_direct())strlcpy(text,"—",sizeof(text));else snprintf(text,sizeof(text),"%u",s->passage_count_24h);ham_overview_row(MISSION_MARITIME,2,"Passages/24h:",text,0x00BFFF);
        ham_overview_row(MISSION_MARITIME,3,"Region:",s->region[0]?s->region:"--",0x00BFFF);
    } else mission_editorial_clear(MISSION_MARITIME,maritime_latest_result.status==MARITIME_ERROR?"OFFLINE":maritime_latest_result.status==MARITIME_DISABLED?"DISABLED":maritime_latest_result.status==MARITIME_LOADING?"UPDATING":"WAITING");
    if(aircraft_ui_result&&aircraft_service_copy_latest(aircraft_ui_result)&&aircraft_ui_result->snapshot.schema_version) {
        const aircraft_snapshot_t *s=&aircraft_ui_result->snapshot;
        ham_overview_status(MISSION_AIRCRAFT,aircraft_ui_result->status==AIRCRAFT_CURRENT?"LIVE":aircraft_ui_result->status==AIRCRAFT_CACHED?"SAVED":aircraft_ui_result->status==AIRCRAFT_LOADING?"UPDATING":aircraft_ui_result->status==AIRCRAFT_ERROR?"OFFLINE":"WAITING");
        snprintf(text,sizeof(text),"%u",s->reported_count?s->reported_count:s->target_count);ham_overview_row(MISSION_AIRCRAFT,0,"In range:",text,0x14EF70);
        snprintf(text,sizeof(text),"%u",s->target_count);ham_overview_row(MISSION_AIRCRAFT,1,"Listed:",text,0x14EF70);
        const aircraft_target_t *nearest=NULL;
        for(unsigned i=0;i<s->target_count&&i<AIRCRAFT_MAX_TARGETS;i++)if(s->targets[i].position_valid&&isfinite(s->targets[i].distance_nm)&&s->targets[i].distance_nm>=0&&(!nearest||s->targets[i].distance_nm<nearest->distance_nm))nearest=&s->targets[i];
        ham_overview_row(MISSION_AIRCRAFT,2,"Nearest:",nearest?(nearest->registration[0]?nearest->registration:nearest->callsign[0]?nearest->callsign:nearest->hex):"--",0x14EF70);
        if(nearest)snprintf(text,sizeof(text),"%g %s",round(nearest->distance_nm*(app_state.use_fahrenheit?1.150779448:1.852)*10)/10,app_state.use_fahrenheit?"mi":"km");else strlcpy(text,"--",sizeof(text));
        ham_overview_row(MISSION_AIRCRAFT,3,"Distance:",text,0x14EF70);
    } else mission_editorial_clear(MISSION_AIRCRAFT,aircraft_ui_result&&aircraft_ui_result->status==AIRCRAFT_ERROR?"OFFLINE":aircraft_ui_result&&aircraft_ui_result->status==AIRCRAFT_LOADING?"UPDATING":"WAITING");
    if(satellite_service_copy_latest(&satellite_ui_result)&&satellite_ui_result.snapshot.schema_version) {
        const satellite_snapshot_t *s=&satellite_ui_result.snapshot;
        satellite_overview_t view=satellite_overview_collect(s,(uint32_t)now);
        const satellite_record_t *active=view.active_index>=0?&s->satellites[view.active_index]:NULL;
        const satellite_record_t *next=view.next_index>=0?&s->satellites[view.next_index]:NULL;
        ham_overview_status(MISSION_SATELLITES,satellite_ui_result.status==SATELLITE_CURRENT?"CURRENT":satellite_ui_result.status==SATELLITE_CACHED?"SAVED":satellite_ui_result.status==SATELLITE_LOADING?"UPDATING":satellite_ui_result.status==SATELLITE_ERROR?"OFFLINE":"WAITING");
        snprintf(text,sizeof(text),"%u",view.overhead);ham_overview_row(MISSION_SATELLITES,0,"Overhead:",text,0xBE55FF);
        snprintf(text,sizeof(text),"%u",s->valid_count);ham_overview_row(MISSION_SATELLITES,1,"Tracking:",text,0xBE55FF);
        ham_overview_row(MISSION_SATELLITES,2,"In pass:",active?active->name:"NONE",active?0x14EF70:0xBE55FF);
        if(next) { time_t aos=next->aos_utc;struct tm pass;if(gmtime_r(&aos,&pass))strftime(text,sizeof(text),aos-(now-now%86400)<86400?"%H:%M":"%b %e %H:%M",&pass);else strlcpy(text,"--",sizeof(text)); }
        else strlcpy(text,"--",sizeof(text));
        ham_overview_row(MISSION_SATELLITES,3,"Next UTC:",text,0xBE55FF);
    } else mission_editorial_clear(MISSION_SATELLITES,satellite_ui_result.status==SATELLITE_ERROR?"OFFLINE":satellite_ui_result.status==SATELLITE_LOADING?"UPDATING":"WAITING");
    solar_result_t solar={0};
    if(solar_service_copy_latest(&solar)&&solar.snapshot.schema_version&&(solar.snapshot.schema_version<2||(solar.snapshot.valid_metrics&7)==7)&&isfinite(solar.snapshot.solar_flux)&&solar.snapshot.solar_flux>0&&isfinite(solar.snapshot.kp_index)&&solar.snapshot.kp_index>=0&&solar.snapshot.kp_index<=9&&solar.snapshot.a_index>=0) {
        const solar_snapshot_t *s=&solar.snapshot;ham_overview_status(MISSION_HAM,solar.status==SOLAR_CURRENT?"LIVE":solar.status==SOLAR_CACHED?"SAVED":solar.status==SOLAR_LOADING?"UPDATING":solar.status==SOLAR_ERROR?"OFFLINE":"WAITING");
        const char *outlook=solar_propagation(s);
        snprintf(text,sizeof(text),"%.*s",(int)strcspn(outlook," /"),outlook);ham_overview_row(MISSION_HAM,0,"HF outlook:",text,solar_condition_color(s));
        snprintf(text,sizeof(text),"%.0f",s->solar_flux);ham_overview_row(MISSION_HAM,1,"Solar flux:",text,0x00E1EC);
        snprintf(text,sizeof(text),"%.1f",s->kp_index);ham_overview_row(MISSION_HAM,2,"Kp-index:",text,0x00E1EC);
        snprintf(text,sizeof(text),"%d",s->a_index);ham_overview_row(MISSION_HAM,3,"A-index:",text,0x00E1EC);
    } else mission_editorial_clear(MISSION_HAM,solar.status==SOLAR_ERROR?"OFFLINE":"WAITING");
}

static void create_ham_dashboard(lv_event_t *event)
{
    navigation_current=NAV_RF;
    (void)event;
    int64_t started_us = esp_timer_get_time();
    prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_HAM);
    int64_t prepared_us = esp_timer_get_time();
    char call[20]={0},grid[9]={0};
    radio_spots_service_get_station_callsign(call,sizeof(call));radio_spots_service_get_station_grid(grid,sizeof(grid));
    const lv_event_cb_t actions[]={create_solar_dashboard,create_radio_spots_dashboard,create_pota_dashboard,create_logbook_dashboard,create_signal_reach_dashboard,create_spotting_dashboard,create_contact_lookup_placeholder,create_aprs_dashboard};
    ham_overview_create(actions,call,grid,show_ham_menu,create_settings_screen);
    ham_overview_alert_action(show_opportunity_inbox);
    /* Existing local loader only: no ADIF import, QRZ fetch or HF calculation. */
    start_local_logbook();
    if(!radio_spots_ui_result)radio_spots_ui_result=heap_caps_calloc(1,sizeof(*radio_spots_ui_result),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!pota_ui_result)pota_ui_result=heap_caps_calloc(1,sizeof(*pota_ui_result),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!logbook_ui_stats)logbook_ui_stats=heap_caps_calloc(1,sizeof(*logbook_ui_stats),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    refresh_ham_overview(NULL);
    ESP_LOGI(TAG, "Ham dashboard UI: cleanup %lld ms, create %lld ms",
             (long long)((prepared_us - started_us) / 1000),
             (long long)((esp_timer_get_time() - prepared_us) / 1000));
    ham_page_draw_started_us = esp_timer_get_time();
}

static void refresh_ham_overview(lv_timer_t *timer)
{
    (void)timer;
    if(!ham_overview_active()) {
        return;
    }
    time_t now=time(NULL);struct tm local,utc;char lc[16],uc[16],ld[32],ud[32],text[64];
    if(now>1577836800 && localtime_r(&now,&local) && gmtime_r(&now,&utc)) {
        strftime(lc,sizeof(lc),"%H:%M:%S",&local);strftime(uc,sizeof(uc),"%H:%M:%S",&utc);
        char month[16];strftime(month,sizeof(month),"%B",&local);snprintf(ld,sizeof(ld),"%s %d, %d",month,local.tm_mday,local.tm_year+1900);strftime(ud,sizeof(ud),"%a, %b %e, %Y",&utc);
        ham_overview_clock(lc,ld,uc,ud);
    }
    if(!ui_heavy_refresh_allowed())return;
    static int64_t next_update;int64_t tick=esp_timer_get_time();
    if(timer && tick<next_update)return;
    next_update=tick+5000000;
    solar_result_t solar={0};
    if(solar_service_copy_latest(&solar)&&solar.snapshot.schema_version&&(solar.snapshot.schema_version<2||(solar.snapshot.valid_metrics&7)==7)&&isfinite(solar.snapshot.solar_flux)&&solar.snapshot.solar_flux>0&&isfinite(solar.snapshot.kp_index)&&solar.snapshot.kp_index>=0&&solar.snapshot.a_index>=0) {
        ham_overview_status(HAM_SOLAR,solar.status==SOLAR_CURRENT?"LIVE":"SAVED");
        snprintf(text,sizeof(text),"%.0f",solar.snapshot.solar_flux);ham_overview_row(HAM_SOLAR,0,"SFI:",text,0xFFCA18);
        snprintf(text,sizeof(text),"%d",solar.snapshot.a_index);ham_overview_row(HAM_SOLAR,1,"A-index:",text,0xFFCA18);
        snprintf(text,sizeof(text),"%.1f",solar.snapshot.kp_index);ham_overview_row(HAM_SOLAR,2,"Kp-index:",text,0xFFCA18);
        char condition[16];snprintf(condition,sizeof(condition),"%.*s",(int)strcspn(solar_propagation(&solar.snapshot)," /"),solar_propagation(&solar.snapshot));
        ham_overview_row(HAM_SOLAR,3,"Outlook:",condition,solar_condition_color(&solar.snapshot));
    } else ham_overview_clear(HAM_SOLAR);
    if(radio_spots_ui_result&&radio_spots_service_copy_latest(radio_spots_ui_result)&&radio_spots_ui_result->snapshot.schema_version) {
        const radio_spots_snapshot_t *s=&radio_spots_ui_result->snapshot;
        ham_overview_status(HAM_BANDS,radio_spots_ui_result->status==RADIO_SPOTS_CURRENT?"LIVE":"SAVED");
        const unsigned bands[]={5,3,1};const char *captions[]={"20m reports:","40m reports:","80m reports:"};
        for(unsigned i=0;i<3;i++){snprintf(text,sizeof(text),"%u",s->band_counts[bands[i]]);ham_overview_row(HAM_BANDS,i,captions[i],text,0x00BFFF);}
        snprintf(text,sizeof(text),"%u",s->total_reports);ham_overview_row(HAM_BANDS,3,"All reports:",text,0x00BFFF);
    } else ham_overview_clear(HAM_BANDS);
    if(pota_ui_result&&pota_service_copy_latest(pota_ui_result)&&pota_ui_result->snapshot.schema_version) {
        const pota_snapshot_t *s=&pota_ui_result->snapshot;ham_overview_status(HAM_POTA,pota_ui_result->status==POTA_CURRENT?"LIVE":"SAVED");
        snprintf(text,sizeof(text),"%u",s->total_active);ham_overview_row(HAM_POTA,0,"Active spots:",text,0x14EF70);
        snprintf(text,sizeof(text),"%u",s->spot_count);ham_overview_row(HAM_POTA,1,"Listed:",text,0x14EF70);
        const pota_spot_t *nearest=NULL;
        for(unsigned i=0;i<s->spot_count&&i<POTA_MAX_SPOTS;i++)if(s->spots[i].latitude!=0&&(!nearest||s->spots[i].distance_miles<nearest->distance_miles))nearest=&s->spots[i];
        ham_overview_row(HAM_POTA,2,"Nearest:",nearest?nearest->reference:"--",0x14EF70);
        if(nearest)snprintf(text,sizeof(text),"%.0f mi",nearest->distance_miles);else strlcpy(text,"--",sizeof(text));
        ham_overview_row(HAM_POTA,3,"Distance:",text,0x14EF70);
    } else ham_overview_clear(HAM_POTA);
    logbook_state_t bookstate;
    if(logbook_ui_stats&&logbook_service_copy_state(&bookstate)&&bookstate.status==LOGBOOK_READY&&logbook_service_copy_stats(logbook_ui_stats)) {
        const logbook_stats_t *s=logbook_ui_stats;ham_overview_status(HAM_LOGBOOK,"LOCAL");
        snprintf(text,sizeof(text),"%lu",(unsigned long)s->total_qsos);ham_overview_row(HAM_LOGBOOK,0,"Total QSOs:",text,0xBE55FF);
        snprintf(text,sizeof(text),"%lu",(unsigned long)s->unique_callsigns);ham_overview_row(HAM_LOGBOOK,1,"Callsigns:",text,0xBE55FF);
        snprintf(text,sizeof(text),"%lu",(unsigned long)s->unique_dxcc);ham_overview_row(HAM_LOGBOOK,2,"DXCC:",text,0xBE55FF);
        ham_overview_row(HAM_LOGBOOK,3,"Last QSO:",s->recent_count?s->recent[0].call:"--",0xBE55FF);
    } else ham_overview_clear(HAM_LOGBOOK);
    reach_summary_t reach={0};
    if(radio_spots_service_copy_reach_summary(&reach)&&reach.has_snapshot){
        ham_overview_status(HAM_REACH,reach.status==RADIO_SPOTS_CURRENT?"LIVE":"SAVED");
        snprintf(text,sizeof(text),"%u%s",reach.receivers,reach.limited?"+":"");ham_overview_row(HAM_REACH,0,"Receivers:",text,0xFF493C);
        snprintf(text,sizeof(text),"%u",reach.reports);ham_overview_row(HAM_REACH,1,"Reports:",text,0xFF493C);
        if(reach.distance_valid)snprintf(text,sizeof(text),"%.0f mi",reach.farthest_miles);else strlcpy(text,"--",sizeof(text));ham_overview_row(HAM_REACH,2,"Farthest:",text,0xFF493C);
        unsigned bands=0;for(unsigned i=0;i<11;i++)bands+=reach.bands[i]>0;
        snprintf(text,sizeof(text),"%u",bands);ham_overview_row(HAM_REACH,3,"Bands heard:",text,0xFF493C);
    }else ham_overview_clear(HAM_REACH);
    static sp_view_t *spots;if(!spots)spots=heap_caps_calloc(1,sizeof(*spots),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);sp_filter_t filter;sp_filter_default(&filter);
    if(spots&&spotting_service_view(&filter,0,false,NULL,0,spots)){
      ham_overview_status(HAM_SPOTTING,spots->sources[0].state==SP_CONNECTED?"CONNECTED":"LIMITED");
      snprintf(text,sizeof(text),"%u",spots->matched);ham_overview_row(HAM_SPOTTING,0,"Reports/15m:",text,UI_MINT);
      snprintf(text,sizeof(text),"%u",spots->stations);ham_overview_row(HAM_SPOTTING,1,"Stations/15m:",text,UI_MINT);
      snprintf(text,sizeof(text),"%u",spots->watches);ham_overview_row(HAM_SPOTTING,2,"Saved watches:",text,UI_AMBER);
      ham_overview_row(HAM_SPOTTING,3,"Latest:",spots->rows?spots->reports[0].call:"NO RECENT MATCH",UI_MINT);
    } else ham_overview_clear(HAM_SPOTTING);
    wsjtx_result_t contact={0};if(wsjtx_service_copy_latest(&contact)) {
        ham_overview_contact_country(contact.callbook_valid?contact.callbook_country:NULL);
        ham_overview_status(HAM_CONTACT,contact.status==WSJTX_LIVE?"LIVE":"LISTENER");
        ham_overview_row(HAM_CONTACT,0,"Callsign:",contact.callsign[0]?contact.callsign:"--",0xFFE119);
        ham_overview_row(HAM_CONTACT,1,"Name:",contact.callbook_valid?contact.callbook_name:"--",0xD7E5ED);
        ham_overview_row(HAM_CONTACT,2,"Grid:",contact.callbook_valid&&contact.callbook_grid[0]?contact.callbook_grid:contact.grid[0]?contact.grid:"--",0xD7E5ED);
        ham_overview_row(HAM_CONTACT,3,"Lookup:",contact.callbook_valid?"Ready":contact.callsign[0]?"Pending":"--",contact.callbook_valid?0x14EF70:0x8AADB8);
    } else ham_overview_clear(HAM_CONTACT);
    aprs_overview_t aprs;
    if(aprs_service_copy_overview(&aprs)) {
        ham_overview_status(HAM_APRS,aprs.connected&&aprs.status==APRS_CURRENT?"LIVE":aprs.tracked?"SAVED":"WAITING");
        snprintf(text,sizeof(text),"%u",aprs.tracked);ham_overview_row(HAM_APRS,0,"Stations:",text,0x00C5FF);
        snprintf(text,sizeof(text),"%u",aprs.mobile);ham_overview_row(HAM_APRS,1,"Mobile:",text,0x00C5FF);
        ham_overview_row(HAM_APRS,2,"Last heard:",aprs.last_call[0]?aprs.last_call:"--",0x00C5FF);
        ham_overview_row(HAM_APRS,3,"Source:","APRS-IS",0x00C5FF);
    } else ham_overview_clear(HAM_APRS);
    refresh_grid_opportunities();

}

static lv_obj_t *logbook_card(lv_obj_t *parent, int x, int y, int width, int height,
                              const char *heading, uint32_t accent)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_size(card, width, height); lv_obj_set_pos(card, x, y); style_card(card);
    ui_theme_panel(card,14);
    add_label(card, heading, &lv_font_montserrat_14, accent);
    return card;
}

static void logbook_date_text(uint32_t date, uint32_t clock, char *output, size_t size)
{
    if (!date) { strlcpy(output, "--", size); return; }
    snprintf(output, size, "%04lu-%02lu-%02lu  %02lu:%02lu UTC",
             (unsigned long)(date / 10000U), (unsigned long)((date / 100U) % 100U),
             (unsigned long)(date % 100U), (unsigned long)(clock / 10000U),
             (unsigned long)((clock / 100U) % 100U));
}

static void logbook_continent_selected(lv_event_t *event)
{
    unsigned continent = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    logbook_state_t status;
    if (continent >= LOGBOOK_CONTINENT_COUNT || !logbook_service_copy_state(&status) || status.status != LOGBOOK_READY) return;
    memset(&logbook_browser_scope, 0, sizeof(logbook_browser_scope));
    strlcpy(logbook_browser_scope.continent, logbook_continent_code(continent), sizeof(logbook_browser_scope.continent));
    snprintf(logbook_browser_title, sizeof(logbook_browser_title), "%s / CONTACTS", logbook_continent_name(continent));
    logbook_browser_initial_date = 0;
    create_logbook_search(NULL);
}

static void refresh_logbook_dashboard(lv_timer_t *timer)
{
    (void)timer;
    if (logbook_source_label) {
        logbook_state_t service;
        if (logbook_service_copy_state(&service)) {
            const char *status = "SD LOGBOOK  /  STANDBY"; uint32_t color = 0xFFB84D;
            char sync_status[160];
            if (service.status == LOGBOOK_READY) { status = "SD LOGBOOK  /  ONLINE"; color = UI_MINT; }
            else if (service.status == LOGBOOK_LOADING) status = "SD LOGBOOK  /  OPENING";
            else if (service.status == LOGBOOK_IMPORTING) status = "SD LOGBOOK  /  IMPORTING ADIF";
            else if (service.status == LOGBOOK_NO_SD) { status = "SD LOGBOOK  /  CARD REQUIRED"; color = 0xFF6B6B; }
            else if (service.status == LOGBOOK_ERROR) { status = "SD LOGBOOK  /  STORAGE ERROR"; color = 0xFF6B6B; }
            qrz_sync_state_t sync;
            if (service.status == LOGBOOK_READY && qrz_service_copy_state(&sync) && sync.last_sync_utc > 0) {
                char last[40]; struct tm local; localtime_r(&sync.last_sync_utc, &local);
                strftime(last, sizeof(last), "%b %d %I:%M %p", &local);
                time_t remaining = sync.next_sync_utc - time(NULL);
                if (remaining < 0) remaining = 0;
                if (sync.status == QRZ_SYNC_CURRENT)
                    snprintf(sync_status, sizeof(sync_status), "SD ONLINE / SYNC %s / +%lu QSOs / NEXT %lu:%02lu",
                             last, (unsigned long)sync.imported,
                             (unsigned long)remaining / 60, (unsigned long)remaining % 60);
                else snprintf(sync_status, sizeof(sync_status), "SD ONLINE / LAST SYNC %s / %s", last,
                              sync.status == QRZ_SYNC_ERROR ? "QRZ RETRY PENDING" : "QRZ SYNCING");
                status = sync_status;
            }
            if (strcmp(lv_label_get_text(logbook_source_label), status)) lv_label_set_text(logbook_source_label, status);
            lv_obj_set_style_text_color(logbook_source_label, lv_color_hex(color), 0);
        }
        uint32_t generation = 0;
        if (logbook_service_peek_stats(&generation) && generation &&
            generation != logbook_rendered_generation && ui_heavy_refresh_allowed() &&
            logbook_service_copy_stats(logbook_ui_stats)) {
            logbook_rendered_generation = generation;
            logbook_observatory_update(&book_view,logbook_ui_stats);
        }
    }
    if (logbook_import_status_label) {
        logbook_state_t service;
        if (logbook_service_copy_state(&service) &&
            service.revision != logbook_import_rendered_revision) {
            logbook_import_rendered_revision = service.revision;
            const char *status = "READY TO CHECK SD CARD";
            uint32_t color = UI_AMBER;
            char detail[400];
            if (service.status == LOGBOOK_LOADING || service.status == LOGBOOK_IMPORTING) {
                status = "IMPORT IN PROGRESS"; color = 0xFFB84D;
                snprintf(detail, sizeof(detail),
                         "Reading import.adi as a stream. The full log is never loaded into memory.\n\n"
                         "You can leave this page while the import continues.");
            } else if (service.status == LOGBOOK_NO_SD) {
                status = "SD CARD NOT AVAILABLE"; color = 0xFF6B6B;
                snprintf(detail, sizeof(detail),
                         "Insert a FAT32 SD card, then tap CHECK & IMPORT again.\n\n"
                         "Mission Control will create the required folders automatically.");
            } else if (service.status == LOGBOOK_ERROR) {
                status = "IMPORT OR INDEX ERROR"; color = 0xFF6B6B;
                snprintf(detail, sizeof(detail), "Storage error: %s\n\nThe rest of Mission Control remains available.",
                         esp_err_to_name(service.last_error));
            } else if (!service.import_checked) {
                snprintf(detail, sizeof(detail),
                         "Copy an ADIF file named import.adi to:\n"
                         "/missioncontrol/logbook/import/import.adi\n\n"
                         "Then tap CHECK & IMPORT. Existing QSOs are detected and skipped.");
            } else if (service.last_import_error == ESP_ERR_NOT_FOUND) {
                status = "NO IMPORT FILE FOUND"; color = 0x91A4BC;
                snprintf(detail, sizeof(detail),
                         "No import.adi is waiting on the SD card.\n\n"
                         "Copy it to /missioncontrol/logbook/import/ and tap CHECK & IMPORT.");
            } else if (service.last_import_error == ESP_OK) {
                status = "LAST IMPORT COMPLETE"; color = UI_MINT;
                snprintf(detail, sizeof(detail),
                         "PARSED        %lu\nIMPORTED      %lu\nDUPLICATES    %lu\nREJECTED      %lu\n\n"
                         "The processed source file was moved to /missioncontrol/logbook/backup/.",
                         (unsigned long)service.last_import_parsed,
                         (unsigned long)service.last_imported,
                         (unsigned long)service.last_duplicates,
                         (unsigned long)service.last_rejected);
            } else {
                status = "LAST IMPORT FAILED"; color = 0xFF6B6B;
                snprintf(detail, sizeof(detail), "Import error: %s\n\nThe original file remains available for correction.",
                         esp_err_to_name(service.last_import_error));
            }
            lv_label_set_text(logbook_import_status_label, status);
            lv_obj_set_style_text_color(logbook_import_status_label, lv_color_hex(color), 0);
            lv_label_set_text(logbook_import_detail_label, detail);
        }
    }
    if (qrz_logbook_status_label) {
        qrz_sync_state_t sync;
        if (qrz_service_copy_state(&sync)) {
            const char *status = sync.message[0] ? sync.message : "QRZ LOGBOOK STANDBY";
            uint32_t color = 0x91A4BC;
            if (sync.status == QRZ_SYNC_CURRENT) color = UI_MINT;
            else if (sync.status == QRZ_SYNC_CONNECTING || sync.status == QRZ_SYNC_FETCHING ||
                     sync.status == QRZ_SYNC_IMPORTING) color = 0xFFB84D;
            else if (sync.status == QRZ_SYNC_AUTH_REQUIRED || sync.status == QRZ_SYNC_ERROR)
                color = 0xFF6B6B;
            if (strcmp(lv_label_get_text(qrz_logbook_status_label), status))
                lv_label_set_text(qrz_logbook_status_label, status);
            lv_obj_set_style_text_color(qrz_logbook_status_label, lv_color_hex(color), 0);
            char last[48] = "NEVER", next[48] = "--";
            if (sync.last_sync_utc > 0) {
                struct tm local; localtime_r(&sync.last_sync_utc, &local);
                strftime(last, sizeof(last), "%b %d  %I:%M:%S %p", &local);
            }
            time_t now = time(NULL);
            if (sync.next_sync_utc > now) {
                unsigned remaining = (unsigned)(sync.next_sync_utc - now);
                snprintf(next, sizeof(next), "%u:%02u", remaining / 60U, remaining % 60U);
            } else if (sync.status == QRZ_SYNC_CURRENT) strlcpy(next, "DUE", sizeof(next));
            char detail[600];
            snprintf(detail, sizeof(detail),
                     "LAST SYNC       %s\nNEXT REFRESH    %s\n\n"
                     "PAGES           %lu\nFETCHED         %lu\nIMPORTED        %lu\nDUPLICATES      %lu\nREJECTED        %lu\n\n"
                     "QRZ CURSOR      %llu",
                     last, next, (unsigned long)sync.pages, (unsigned long)sync.fetched,
                     (unsigned long)sync.imported, (unsigned long)sync.duplicates,
                     (unsigned long)sync.rejected, (unsigned long long)sync.last_log_id);
            if (strcmp(lv_label_get_text(qrz_logbook_detail_label), detail))
                lv_label_set_text(qrz_logbook_detail_label, detail);
        }
    }
    if (logbook_search_status_label) {
        if (!logbook_search_results) return;
        if (!logbook_service_copy_search(logbook_search_results) || logbook_search_results->revision == logbook_search_rendered_revision) return;
        logbook_search_rendered_revision = logbook_search_results->revision;
        if (logbook_search_results->loading) { lv_label_set_text(logbook_search_status_label, "SEARCHING LOCAL SD LOGBOOK..."); return; }
        if (logbook_browser_pending) {
            logbook_query_t query = logbook_browser_pending_query;
            logbook_browser_pending = false; submit_logbook_query(query); return;
        }
        if (logbook_search_results->request_id != logbook_browser_active_query.request_id) return;
        lv_obj_remove_state(logbook_search_history_label, LV_STATE_DISABLED);
        for (unsigned i = 0; i < 3; ++i) lv_obj_add_state(logbook_page_buttons[i], LV_STATE_DISABLED);
        if (!logbook_search_results->failed) {
            if (logbook_search_results->has_newer) lv_obj_remove_state(logbook_page_buttons[0], LV_STATE_DISABLED);
            if (logbook_search_results->has_older) lv_obj_remove_state(logbook_page_buttons[1], LV_STATE_DISABLED);
            if (logbook_search_results->has_newer) lv_obj_remove_state(logbook_page_buttons[2], LV_STATE_DISABLED);
        }
        lv_obj_clean(logbook_search_history_label);
        lv_obj_scroll_to_y(logbook_search_history_label, 0, LV_ANIM_OFF);
        if (logbook_search_results->failed) {
            lv_label_set_text(logbook_search_status_label, "LOCAL LOGBOOK UNAVAILABLE / TRY AGAIN");
            lv_label_set_text(logbook_search_summary_label, "Search could not finish. Tap SEARCH to retry."); return;
        }
        if (!logbook_search_results->found) {
            lv_label_set_text(logbook_search_status_label, "NO PREVIOUS QSOS FOUND");
            lv_label_set_text(logbook_search_summary_label, "No contacts match these filters.");
            add_label(logbook_search_history_label, "No matching contacts", &lv_font_montserrat_14, 0x91A4BC); return;
        }
        lv_label_set_text(logbook_search_summary_label, "NEWEST FIRST  /  SCROLL FOR MORE  /  TAP A CONTACT FOR DETAILS");
        for (uint8_t i = 0; i < logbook_search_results->record_count; ++i) {
            const logbook_qso_summary_t *qso = &logbook_search_results->records[i];
            char when[32];
            if (qso->qso_date) snprintf(when, sizeof(when), "%04lu-%02lu-%02lu  %02lu:%02lu",
                (unsigned long)(qso->qso_date / 10000U), (unsigned long)((qso->qso_date / 100U) % 100U),
                (unsigned long)(qso->qso_date % 100U), (unsigned long)(qso->time_on / 10000U),
                (unsigned long)((qso->time_on / 100U) % 100U));
            else strlcpy(when, "--", sizeof(when));
            lv_obj_t *button=editorial_hit(logbook_search_history_label,0,i*43,978,43,NULL);editorial_rule(button,0,42,978,1);
            const logbook_qso_t *full=&logbook_search_results->details[i];bool confirmed=full->lotw_received=='Y'||full->eqsl_received=='Y';
            const char *values[]={when,qso->call,qso->band,qso->mode,qso->country,confirmed?"Confirmed":"Logged"};const int columns[]={0,254,411,485,566,806},widths[]={248,151,68,75,234,174};
            for(unsigned column=0;column<6;column++)ed_text(button,values[column],UI_TYPE_BODY,column==5?(confirmed?UI_MINT:UI_MUTED):column==1?UI_TEXT:UI_MUTED,columns[column],9,widths[column],28);
            lv_obj_add_event_cb(button, show_logbook_contact, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        }
        char count[100]; snprintf(count, sizeof(count), "%lu CONTACTS / %u ON THIS PAGE",
                                 (unsigned long)logbook_search_results->qso_count, logbook_search_results->record_count);
        lv_label_set_text(logbook_search_status_label, "");
        snprintf(count,sizeof(count),"%lu",(unsigned long)logbook_search_results->qso_count);lv_label_set_text(logbook_browser_totals[0],count);ed_fit(logbook_browser_totals[0]);snprintf(count,sizeof(count),"%u",logbook_search_results->record_count);lv_label_set_text(logbook_browser_totals[1],count);ed_fit(logbook_browser_totals[1]);
    }
}

static void start_local_logbook(void)
{
    if(!logbook_started && logbook_service_start_history()==ESP_OK) logbook_started=true;
}
static void create_logbook_dashboard(lv_event_t *event)
{
    navigation_current=NAV_LOGBOOK;
    (void)event; prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_LOGBOOK);
    if (!logbook_ui_stats) logbook_ui_stats = heap_caps_calloc(1, sizeof(*logbook_ui_stats),
                                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if(!logbook_started && logbook_service_start()==ESP_OK) logbook_started=true;
    ESP_ERROR_CHECK_WITHOUT_ABORT(qrz_service_start());
    logbook_rendered_generation = UINT32_MAX;
    logbook_observatory_create(&book_view,show_ham_menu,create_settings_screen,create_qrz_logbook,
        create_logbook_search,create_logbook_metric,logbook_continent_selected);
    logbook_source_label=book_view.source;
    for(unsigned i=0;i<5;i++)logbook_metric_values[i]=book_view.metrics[i];
    for(unsigned i=0;i<LOGBOOK_CONTINENT_COUNT;i++)logbook_continent_values[i]=book_view.region_counts[i];
    logbook_band_label=book_view.band_message;logbook_mode_label=book_view.mode_message;logbook_recent_label=book_view.recent_message;
    refresh_logbook_dashboard(NULL);
}

static void start_logbook_import(lv_event_t *event)
{
    (void)event;
    esp_err_t result = logbook_service_request_import();
    if (result == ESP_OK) {
        lv_label_set_text(logbook_import_status_label, "STARTING SD IMPORT...");
        lv_obj_set_style_text_color(logbook_import_status_label, lv_color_hex(0xFFB84D), 0);
        lv_label_set_text(logbook_import_detail_label,
                          "Checking /missioncontrol/logbook/import/import.adi");
    } else if (result == ESP_ERR_INVALID_STATE) {
        lv_label_set_text(logbook_import_status_label, "IMPORT ALREADY RUNNING");
    } else {
        lv_label_set_text(logbook_import_status_label, "COULD NOT START IMPORT");
        lv_obj_set_style_text_color(logbook_import_status_label, lv_color_hex(0xFF6B6B), 0);
    }
}

static void create_logbook_import(lv_event_t *event)
{
    (void)event; prepare_screen(); add_hamburger(show_ham_menu); add_settings_wifi_button();
    add_screen_close(create_logbook_dashboard);
    lv_obj_t *title = add_label(lv_screen_active(), "ADIF IMPORT CONTROL",
                                &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);
    logbook_import_status_label = add_label(lv_screen_active(), "READY TO CHECK SD CARD",
                                            &lv_font_montserrat_14, 0xFFCF5A);
    lv_obj_align(logbook_import_status_label, LV_ALIGN_TOP_MID, 0, 38);

    lv_obj_t *instructions = logbook_card(lv_screen_active(), 0, 76, 540, 428,
                                          "SD CARD / STREAMING ADIF", 0x67D7FF);
    logbook_import_detail_label = add_label(instructions,
        "Copy an ADIF file named import.adi to:\n"
        "/missioncontrol/logbook/import/import.adi\n\n"
        "Then tap CHECK & IMPORT. Existing QSOs are detected and skipped.",
        &lv_font_montserrat_20, 0xD6E7F5);
    lv_obj_set_width(logbook_import_detail_label, 500);
    lv_obj_set_pos(logbook_import_detail_label, 0, 50);
    lv_obj_set_style_text_line_space(logbook_import_detail_label, 8, 0);

    lv_obj_t *control = logbook_card(lv_screen_active(), 554, 76, 414, 428,
                                     "IMPORT OPERATIONS", 0xFFCF5A);
    lv_obj_t *button = lv_button_create(control); lv_obj_set_size(button, 350, 74);
    lv_obj_align(button, LV_ALIGN_TOP_MID, 0, 62);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x174B5D), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x236F82), LV_STATE_PRESSED);
    lv_obj_set_style_radius(button, 16, 0);
    lv_obj_center(add_label(button, "CHECK & IMPORT", &lv_font_montserrat_20, 0xFFCF5A));
    lv_obj_add_event_cb(button, start_logbook_import, LV_EVENT_PRESSED, NULL);
    lv_obj_t *note = add_label(control,
        "POWER-SAFE METADATA\n"
        "Statistics use temporary files and atomic replacement.\n\n"
        "LOW-MEMORY DESIGN\n"
        "Records are parsed and written one at a time.\n\n"
        "DUPLICATE PROTECTION\n"
        "Call, date, time, band/frequency and mode form the QSO identity.",
        &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_set_width(note, 350); lv_obj_set_pos(note, 18, 170);
    lv_obj_set_style_text_line_space(note, 4, 0);
    logbook_import_rendered_revision = UINT32_MAX;
    refresh_logbook_dashboard(NULL);
    ham_page_style_apply(lv_screen_active(),0xBE55FF);
}

static void qrz_logbook_keyboard_done(lv_event_t *event)
{
    (void)event;
    if (qrz_logbook_keyboard && lv_obj_is_valid(qrz_logbook_keyboard))
        lv_obj_add_flag(qrz_logbook_keyboard, LV_OBJ_FLAG_HIDDEN);
    if (qrz_logbook_key_field && lv_obj_is_valid(qrz_logbook_key_field))
        lv_obj_clear_state(qrz_logbook_key_field, LV_STATE_FOCUSED);
}

static void qrz_logbook_key_focus(lv_event_t *event)
{
    if (!qrz_logbook_keyboard || !lv_obj_is_valid(qrz_logbook_keyboard)) return;
    lv_keyboard_set_textarea(qrz_logbook_keyboard, lv_event_get_target_obj(event));
    lv_obj_clear_flag(qrz_logbook_keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(qrz_logbook_keyboard);
}

static unsigned qrz_key_character_count(const char *text)
{
    unsigned count = 0;
    for (size_t i = 0; text && text[i]; ++i)
        if (isalnum((unsigned char)text[i])) count++;
    return count;
}

static void qrz_logbook_key_changed(lv_event_t *event)
{
    (void)event;
    if (!qrz_logbook_key_count_label || !qrz_logbook_key_field) return;
    char status[80];
    snprintf(status, sizeof(status), "KEY ENTRY  %u CHARACTERS  /  DASHES OPTIONAL",
             qrz_key_character_count(lv_textarea_get_text(qrz_logbook_key_field)));
    lv_label_set_text(qrz_logbook_key_count_label, status);
}

static void toggle_qrz_logbook_key(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    bool hidden = lv_textarea_get_password_mode(qrz_logbook_key_field);
    lv_textarea_set_password_mode(qrz_logbook_key_field, !hidden);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label) lv_label_set_text(label, hidden ? "HIDE" : "SHOW");
}

static void save_qrz_logbook_key(lv_event_t *event)
{
    (void)event;
    const char *entered = qrz_logbook_key_field ? lv_textarea_get_text(qrz_logbook_key_field) : "";
    qrz_service_config_t config = {0};
    qrz_service_get_config(&config);
    esp_err_t result;
    if (entered[0]) result = qrz_service_set_api_key(entered);
    else if (config.api_key_saved) result = ESP_OK;
    else result = ESP_ERR_INVALID_ARG;
    if (result == ESP_OK) {
        result = qrz_service_request_sync();
    }
    if (result == ESP_OK) {
        lv_textarea_set_text(qrz_logbook_key_field, "");
        lv_textarea_set_placeholder_text(qrz_logbook_key_field,
                                         "API KEY SAVED  /  TYPE TO REPLACE");
        qrz_service_get_config(&config);
        char saved[80];
        snprintf(saved, sizeof(saved), "KEY STORED LOCALLY  /  %u CHARACTERS  /  VERIFYING",
                 config.api_key_length);
        lv_label_set_text(qrz_logbook_status_label, saved);
        if (qrz_logbook_key_count_label) {
            snprintf(saved, sizeof(saved), "SAVED KEY  %u CHARACTERS  /  DASHES OPTIONAL",
                     config.api_key_length);
            lv_label_set_text(qrz_logbook_key_count_label, saved);
        }
        lv_obj_set_style_text_color(qrz_logbook_status_label, lv_color_hex(0xFFB84D), 0);
    } else {
        lv_label_set_text(qrz_logbook_status_label, result == ESP_ERR_INVALID_STATE ?
                          "SYNC IN PROGRESS  /  CHANGE KEY WHEN COMPLETE" :
                          "ENTER THE QRZ LOGBOOK API KEY");
        lv_obj_set_style_text_color(qrz_logbook_status_label, lv_color_hex(0xFF6B6B), 0);
    }
    qrz_logbook_keyboard_done(NULL);
}

static void sync_qrz_logbook_now(lv_event_t *event)
{
    (void)event;
    if (qrz_service_request_sync() == ESP_OK) {
        lv_label_set_text(qrz_logbook_status_label, "QRZ SYNC REQUESTED");
        lv_obj_set_style_text_color(qrz_logbook_status_label, lv_color_hex(0xFFB84D), 0);
    } else {
        qrz_service_config_t config = {0}; qrz_service_get_config(&config);
        lv_label_set_text(qrz_logbook_status_label, config.api_key_saved ?
                          "SYNC IN PROGRESS  /  FULL RESYNC QUEUED LATER" :
                          "SAVE A QRZ API KEY FIRST");
        lv_obj_set_style_text_color(qrz_logbook_status_label, lv_color_hex(0xFF6B6B), 0);
    }
}

static void full_sync_qrz_logbook(lv_event_t *event)
{
    (void)event;
    esp_err_t result = qrz_service_request_full_sync();
    if (result == ESP_OK) {
        lv_label_set_text(qrz_logbook_status_label, "FULL QRZ RESYNC REQUESTED");
        lv_obj_set_style_text_color(qrz_logbook_status_label, lv_color_hex(0xFFB84D), 0);
    } else {
        qrz_service_config_t config = {0};
        qrz_sync_state_t sync = {0};
        qrz_service_get_config(&config);
        qrz_service_copy_state(&sync);
        const char *message;
        if (!config.api_key_saved) message = "NO KEY STORED  /  ENTER KEY THEN SAVE & VERIFY";
        else if (sync.status == QRZ_SYNC_CONNECTING || sync.status == QRZ_SYNC_FETCHING ||
                 sync.status == QRZ_SYNC_IMPORTING)
            message = "KEY IS SAVED  /  CURRENT SYNC STILL IN PROGRESS";
        else if (sync.status == QRZ_SYNC_AUTH_REQUIRED)
            message = "KEY IS SAVED BUT QRZ REJECTED IT  /  REPLACE AND VERIFY";
        else message = "KEY IS SAVED  /  FULL RESYNC COULD NOT START  /  TRY AGAIN";
        lv_label_set_text(qrz_logbook_status_label, message);
        lv_obj_set_style_text_color(qrz_logbook_status_label, lv_color_hex(0xFF6B6B), 0);
    }
}

static lv_obj_t *qrz_action_button(lv_obj_t *parent, const char *text, int x, int y,
                                   int width, lv_event_cb_t callback, uint32_t color)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, width, 56); lv_obj_set_pos(button, x, y);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x174B5D), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x236F82), LV_STATE_PRESSED);
    lv_obj_set_style_radius(button, 14, 0);
    lv_obj_center(add_label(button, text, &lv_font_montserrat_14, color));
    lv_obj_add_event_cb(button, callback, LV_EVENT_PRESSED, NULL);
    return button;
}

static void create_qrz_logbook(lv_event_t *event)
{(void)event;settings_open(SET_LOGBOOK);}


static void logbook_search_keyboard_done(lv_event_t *event)
{
    (void)event;
    if (logbook_search_keyboard) lv_obj_add_flag(logbook_search_keyboard, LV_OBJ_FLAG_HIDDEN);
    if (logbook_search_field) lv_obj_clear_state(logbook_search_field, LV_STATE_FOCUSED);
}

static void logbook_search_focus(lv_event_t *event)
{
    if (!logbook_search_keyboard) return;
    lv_keyboard_set_textarea(logbook_search_keyboard, lv_event_get_target_obj(event));
    lv_obj_clear_flag(logbook_search_keyboard, LV_OBJ_FLAG_HIDDEN); lv_obj_move_foreground(logbook_search_keyboard);
}

static void start_logbook_search(lv_event_t *event)
{
    (void)event; if (!logbook_search_field) return;
    const char *callsign = lv_textarea_get_text(logbook_search_field);
    logbook_query_t query = logbook_browser_scope; strlcpy(query.callsign, callsign, sizeof(query.callsign));
    if (lv_dropdown_get_selected(logbook_search_band))
        lv_dropdown_get_selected_str(logbook_search_band, query.band, sizeof(query.band));
    if (lv_dropdown_get_selected(logbook_search_mode))
        lv_dropdown_get_selected_str(logbook_search_mode, query.mode, sizeof(query.mode));
    unsigned date = lv_dropdown_get_selected(logbook_search_date);
    unsigned filter_count = (lv_dropdown_get_selected(logbook_search_band) != 0) +
                            (lv_dropdown_get_selected(logbook_search_mode) != 0) + (date != 0);
    char filter_caption[24];
    if (filter_count) snprintf(filter_caption, sizeof(filter_caption), "FILTERS (%u)", filter_count);
    else strlcpy(filter_caption, "FILTERS", sizeof(filter_caption));
    lv_label_set_text(logbook_browser_filter_label, filter_caption);
    if (date) {
        time_t cutoff = time(NULL) - (time_t)(date == 3 ? 0 : date == 1 ? 30 : 365) * 86400;
        struct tm utc; gmtime_r(&cutoff, &utc);
        query.since_date = (utc.tm_year + 1900) * 10000 + (utc.tm_mon + 1) * 100 + utc.tm_mday;
        if (date == 3) query.until_date = query.since_date;
    }
    query.page_direction = 0; query.cursor_stamp = 0; query.cursor_key = 0;
    submit_logbook_query(query);
    logbook_search_keyboard_done(NULL);
}

static void submit_logbook_query(logbook_query_t query)
{
    query.request_id = ++logbook_browser_request_serial;
    esp_err_t result = logbook_service_request_query(&query);
    if (result == ESP_OK || result == ESP_ERR_INVALID_STATE) {
        logbook_browser_pending = result == ESP_ERR_INVALID_STATE;
        if (logbook_browser_pending) logbook_browser_pending_query = query;
        else logbook_browser_active_query = query;
        lv_label_set_text(logbook_search_status_label, "SEARCHING LOCAL SD LOGBOOK...");
        lv_label_set_text(logbook_search_summary_label, "Reading matching contacts from SD...");
        lv_obj_add_state(logbook_search_history_label, LV_STATE_DISABLED);
        for (unsigned i = 0; i < 3; ++i) lv_obj_add_state(logbook_page_buttons[i], LV_STATE_DISABLED);
        /* Remove clickable old rows while their backing result is being replaced. */
        lv_obj_clean(logbook_search_history_label);
        logbook_search_rendered_revision = UINT32_MAX;
    } else {
        logbook_browser_pending = false;
        lv_label_set_text(logbook_search_status_label, "SEARCH UNAVAILABLE / TRY AGAIN");
        lv_label_set_text(logbook_search_summary_label, "Tap SEARCH to retry.");
    }
}

static void change_logbook_page(lv_event_t *event)
{
    if (!logbook_search_results || logbook_search_results->loading || logbook_browser_pending) return;
    int direction = (int)(intptr_t)lv_event_get_user_data(event);
    if (direction && !logbook_search_results->record_count) return;
    logbook_query_t query = logbook_browser_active_query;
    query.page_direction = direction;
    if (direction) {
        unsigned index = direction < 0 ? logbook_search_results->record_count - 1 : 0;
        const logbook_qso_t *qso = &logbook_search_results->details[index];
        query.cursor_stamp = (uint64_t)qso->qso_date * 1000000ULL + qso->time_on;
        query.cursor_key = qso->unique_key;
    } else { query.cursor_stamp = 0; query.cursor_key = 0; }
    submit_logbook_query(query);
}

static void close_logbook_contact(lv_event_t *event)
{
    clear_logbook_profile();
    lv_obj_delete(lv_event_get_user_data(event));
}

static void show_logbook_contact(lv_event_t *event)
{
    unsigned index = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    if (!logbook_search_results || index >= logbook_search_results->record_count) return;
    const logbook_qso_t *qso = &logbook_search_results->details[index];
    lv_obj_t *overlay = lv_obj_create(lv_screen_active());
    lv_obj_set_size(overlay, 968, 504); lv_obj_center(overlay);
    lv_obj_set_style_bg_color(overlay, lv_color_hex(0x071622), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_90, 0); lv_obj_set_style_pad_all(overlay, 0, 0);
    lv_obj_clear_flag(overlay, LV_OBJ_FLAG_SCROLLABLE);
    ui_theme_adopt_panel(overlay);
    lv_obj_t *card = logbook_card(overlay, 44, 16, 880, 472, "CONTACT / QSO DOSSIER", 0x67D7FF);
    lv_obj_t *close = add_modal_close(card, close_logbook_contact);
    lv_obj_remove_event_cb(close, close_logbook_contact);
    lv_obj_add_event_cb(close, close_logbook_contact, LV_EVENT_CLICKED, overlay);
    lv_obj_t *call = add_label(card, qso->call, &lv_font_montserrat_32, 0xFFCF5A);
    lv_obj_set_pos(call, 0, 38);
    lv_obj_t *flag = lv_obj_create(card); lv_obj_set_size(flag, 150, 86);
    lv_obj_set_pos(flag, 630, 28); lv_obj_set_style_pad_all(flag, 2, 0);
    lv_obj_clear_flag(flag, LV_OBJ_FLAG_SCROLLABLE);ui_theme_graphic(flag); render_country_flag(flag, qso->country);
    lv_obj_t *country = add_label(card, qso->country[0] ? qso->country : "COUNTRY NOT RECORDED",
                                  &lv_font_montserrat_20, 0xD6E7F5);
    lv_obj_set_pos(country, 0, 82); lv_obj_set_width(country, 610);
    char when[40], text[1200]; logbook_date_text(qso->qso_date, qso->time_on, when, sizeof(when));
    snprintf(text, sizeof(text),
             "%s\n\nBAND  %s     MODE  %s     FREQUENCY  %s MHz\n"
             "RST SENT  %s     RECEIVED  %s\n\nOPERATOR  %s\nLOCATION  %s\nGRID  %s     STATE  %s\n\n"
             "CONFIRMATIONS   LoTW %s   /   eQSL %s\n\n%s",
             when, qso->band[0] ? qso->band : "--", qso->submode[0] ? qso->submode : qso->mode,
             qso->frequency[0] ? qso->frequency : "--", qso->rst_sent[0] ? qso->rst_sent : "--",
             qso->rst_received[0] ? qso->rst_received : "--", qso->name[0] ? qso->name : "--",
             qso->qth[0] ? qso->qth : "--", qso->grid[0] ? qso->grid : "--", qso->state[0] ? qso->state : "--",
             qso->lotw_received == 'Y' ? "CONFIRMED" : "NOT RECORDED",
             qso->eqsl_received == 'Y' ? "CONFIRMED" : "NOT RECORDED", qso->comment);
    logbook_profile_panel = lv_obj_create(card);
    lv_obj_set_size(logbook_profile_panel, 220, 134); lv_obj_set_pos(logbook_profile_panel, 600, 130);
    lv_obj_set_style_pad_all(logbook_profile_panel, 0, 0);
    lv_obj_clear_flag(logbook_profile_panel, LV_OBJ_FLAG_SCROLLABLE);ui_theme_surface(logbook_profile_panel,UI_INNER_SURFACE,0);
    lv_obj_t *pending = add_label(logbook_profile_panel, "QRZ PROFILE\nPHOTO PENDING", &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_center(pending);
    logbook_profile_label = add_label(card, "PROFILE QUEUED", &lv_font_montserrat_14, 0x67D7FF);
    lv_obj_set_width(logbook_profile_label, 220); lv_obj_set_pos(logbook_profile_label, 600, 274);
    strlcpy(logbook_profile_call, qso->call, sizeof(logbook_profile_call));
    wsjtx_service_set_location(app_state.latitude, app_state.longitude);
    if (wsjtx_service_request_profile(qso->call) != ESP_OK)
        lv_label_set_text(logbook_profile_label, "PROFILE UNAVAILABLE / QSO RETAINED");
    lv_obj_t *scroll = lv_obj_create(card); lv_obj_remove_style_all(scroll);
    lv_obj_set_size(scroll, 580, 304); lv_obj_set_pos(scroll, 0, 116);
    lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *label = add_label(scroll, text, &lv_font_montserrat_16, 0xD6E7F5);
    lv_obj_set_width(label, 555); lv_obj_set_style_text_line_space(label, 6, 0);
    ham_page_style_apply(lv_screen_active(),0xBE55FF);
}

static void clear_logbook_profile(void)
{
    wsjtx_service_release_profile();
    if (logbook_profile_panel && lv_obj_is_valid(logbook_profile_panel)) lv_obj_clean(logbook_profile_panel);
    if (logbook_profile_buffer) {
        lv_image_cache_drop(&logbook_profile_descriptor);
        lv_image_header_cache_drop(&logbook_profile_descriptor);
        free(logbook_profile_buffer); logbook_profile_buffer = NULL;
    }
    logbook_profile_panel = logbook_profile_label = NULL;
    logbook_profile_call[0] = 0; logbook_profile_revision = 0;
}

static void refresh_logbook_profile(lv_timer_t *timer)
{
    (void)timer;
    if (!logbook_profile_label || !lv_obj_is_valid(logbook_profile_label)) return;
    wsjtx_result_t profile;
    if (!wsjtx_service_copy_requested_profile(&profile) || strcmp(profile.callsign, logbook_profile_call)) return;
    char text[360];
    if (profile.callbook_valid) {
        char path[64] = "";
        if (profile.distance_miles >= 0)
            snprintf(path, sizeof(path), "\n%.0f MI / %03.0f DEG", profile.distance_miles, profile.bearing_degrees);
        snprintf(text, sizeof(text), "%s / CURRENT PROFILE\n%.40s\n%.40s\nGRID %s%s",
                 profile.callbook_provider, profile.callbook_name, profile.callbook_location,
                 profile.callbook_grid[0] ? profile.callbook_grid : "--", path);
    } else strlcpy(text, profile.lookup_status, sizeof(text));
    if (strcmp(lv_label_get_text(logbook_profile_label), text)) lv_label_set_text(logbook_profile_label, text);
    wsjtx_profile_image_info_t image;
    if (wsjtx_service_get_profile_image_info(&image) && !strcmp(image.callsign, logbook_profile_call) &&
        image.revision != logbook_profile_revision && ui_heavy_refresh_allowed()) {
        uint8_t *data = heap_caps_malloc(image.data_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!data) return;
        if (wsjtx_service_copy_profile_image(image.revision, data, image.data_size) != ESP_OK) { free(data); return; }
        lv_obj_clean(logbook_profile_panel);
        if (logbook_profile_buffer) {
            lv_image_cache_drop(&logbook_profile_descriptor);
            lv_image_header_cache_drop(&logbook_profile_descriptor);
            free(logbook_profile_buffer);
        }
        logbook_profile_buffer = data;
        logbook_profile_descriptor = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_RAW, .w = image.width, .h = image.height}, .data = data, .data_size = image.data_size};
        lv_obj_t *view = lv_image_create(logbook_profile_panel); lv_image_set_src(view, &logbook_profile_descriptor);
        uint32_t scale_x = 212U * 256U / image.width, scale_y = 126U * 256U / image.height;
        lv_image_set_scale(view, scale_x < scale_y ? scale_x : scale_y); lv_obj_center(view);
        logbook_profile_revision = image.revision;
    } else if (profile.callbook_valid && !logbook_profile_buffer && logbook_profile_revision != UINT32_MAX) {
        lv_obj_clean(logbook_profile_panel);
        lv_obj_t *empty = add_label(logbook_profile_panel, profile.callbook_image_url[0] ? "PHOTO UNAVAILABLE" : "NO PROFILE PHOTO", &lv_font_montserrat_14, 0x91A4BC);
        lv_obj_center(empty); logbook_profile_revision = UINT32_MAX;
    }
}

static void logbook_breakdown_row(lv_event_t *event)
{
    unsigned index = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    if (!logbook_ui_stats) return;
    memset(&logbook_browser_scope, 0, sizeof(logbook_browser_scope));
    logbook_browser_initial_date = 0;
    if (logbook_metric_selection == 2 && index < LOGBOOK_US_STATES) {
        logbook_browser_scope.us_state = index + 1;
        snprintf(logbook_browser_title, sizeof(logbook_browser_title), "%s / CONTACTS", logbook_us_state_name(index));
    } else if (logbook_metric_selection == 1 && index < logbook_ui_stats->entity_count) {
        const logbook_entity_stat_t *entity = &logbook_ui_stats->entities[index];
        if (entity->dxcc > 0) logbook_browser_scope.dxcc = entity->dxcc;
        else strlcpy(logbook_browser_scope.country, entity->country, sizeof(logbook_browser_scope.country));
        snprintf(logbook_browser_title, sizeof(logbook_browser_title), "%.32s / CONTACTS", entity->country);
    } else if (logbook_metric_selection == 3 && index < logbook_ui_stats->grid_count) {
        strlcpy(logbook_browser_scope.grid, logbook_ui_stats->grids[index].name, sizeof(logbook_browser_scope.grid));
        snprintf(logbook_browser_title, sizeof(logbook_browser_title), "%s / CONTACTS", logbook_browser_scope.grid);
    } else return;
    create_logbook_search(NULL);
}

static void logbook_breakdown_page(lv_event_t *event)
{
    logbook_metric_offset = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    create_logbook_metric(NULL);
}

static void create_logbook_metric(lv_event_t *event)
{
    if (event) {
        logbook_state_t status;
        if (!logbook_service_copy_state(&status) || status.status != LOGBOOK_READY) return;
    }
    if (event) { logbook_metric_selection = (unsigned)(uintptr_t)lv_event_get_user_data(event); logbook_metric_offset = 0; }
    if (logbook_metric_selection == 0 || logbook_metric_selection == 4) {
        memset(&logbook_browser_scope, 0, sizeof(logbook_browser_scope));
        logbook_browser_title[0] = 0; logbook_browser_initial_date = logbook_metric_selection == 4 ? 3 : 0;
        create_logbook_search(NULL); return;
    }
    if (!logbook_ui_stats) return;
    uint32_t generation;
    if (logbook_service_peek_stats(&generation) && generation != logbook_ui_stats->generation)
        logbook_service_copy_stats(logbook_ui_stats);
    prepare_screen(); add_hamburger(show_ham_menu); add_settings_wifi_button(); add_screen_close(create_logbook_dashboard);
    const char *name = logbook_metric_selection == 2 ? "US STATES / LOGBOOK" :
        logbook_metric_selection == 1 ? "DXCC / LOGBOOK" : "GRID SQUARES / LOGBOOK";
    lv_obj_t *title = add_label(lv_screen_active(), name, &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 0);
    unsigned count = logbook_metric_selection == 2 ? LOGBOOK_US_STATES :
        logbook_metric_selection == 1 ? logbook_ui_stats->entity_count : logbook_ui_stats->grid_count;
    if (logbook_metric_offset >= count) logbook_metric_offset = 0;
    char summary[160];
    if (logbook_metric_selection == 2)
        snprintf(summary, sizeof(summary), "%lu / 50 STATES WORKED  /  REPORTED US QSOs ONLY",
                 (unsigned long)logbook_ui_stats->unique_states);
    else if (logbook_metric_selection == 1)
        snprintf(summary, sizeof(summary), "%lu DXCC ENTITIES  /  CONTACT COUNTS BY REPORTED ENTITY",
                 (unsigned long)logbook_ui_stats->unique_dxcc);
    else snprintf(summary, sizeof(summary), "%lu UNIQUE GRIDS  /  BREAKDOWN INDEX %u%s",
                  (unsigned long)logbook_ui_stats->unique_grids, count,
                  logbook_ui_stats->unique_grids > count ? " / FIRST 256 GRIDS" : "");
    lv_obj_t *sub = add_label(lv_screen_active(), summary, &lv_font_montserrat_14, 0xFFCF5A);
    lv_obj_align(sub, LV_ALIGN_TOP_MID, 0, 38);
    const unsigned page_size = 24;
    unsigned end = logbook_metric_offset + page_size;
    if (end > count) end = count;
    char page[96]; snprintf(page, sizeof(page), "ROWS %u-%u / %u  /  TAP A ROW FOR CONTACTS",
                             count ? logbook_metric_offset + 1 : 0, end, count);
    lv_obj_t *caption = add_label(lv_screen_active(), page, &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_set_pos(caption, 0, 85);
    if (logbook_metric_offset) {
        lv_obj_t *prev = lv_button_create(lv_screen_active()); lv_obj_set_size(prev, 108, 40); lv_obj_set_pos(prev, 718, 70);
        lv_obj_center(add_label(prev, "PREVIOUS", &lv_font_montserrat_14, 0x67D7FF));
        lv_obj_add_event_cb(prev, logbook_breakdown_page, LV_EVENT_CLICKED, (void *)(uintptr_t)(logbook_metric_offset - page_size));
    }
    if (end < count) {
        lv_obj_t *next = lv_button_create(lv_screen_active()); lv_obj_set_size(next, 108, 40); lv_obj_set_pos(next, 842, 70);
        lv_obj_center(add_label(next, "NEXT", &lv_font_montserrat_14, 0x67D7FF));
        lv_obj_add_event_cb(next, logbook_breakdown_page, LV_EVENT_CLICKED, (void *)(uintptr_t)end);
    }
    lv_obj_t *card = logbook_card(lv_screen_active(), 0, 126, 968, 378, "CONTACT DISTRIBUTION", 0xA78BFA);
    lv_obj_t *scroll = lv_obj_create(card); lv_obj_remove_style_all(scroll); lv_obj_set_pos(scroll, 0, 32);
    lv_obj_set_size(scroll, 924, 300); lv_obj_set_scroll_dir(scroll, LV_DIR_VER); lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLLABLE);
    if (!count) add_label(scroll, "NO BREAKDOWN DATA RECORDED YET", &lv_font_montserrat_16, 0x91A4BC);
    uint32_t max_qsos = 1;
    if (logbook_metric_selection == 2)
        for (unsigned i = 0; i < LOGBOOK_US_STATES; ++i)
            if (logbook_ui_stats->state_qsos[i] > max_qsos) max_qsos = logbook_ui_stats->state_qsos[i];
    for (unsigned i = logbook_metric_offset; i < end; ++i) {
        unsigned row = i - logbook_metric_offset;
        uint32_t qsos; char text[100];
        if (logbook_metric_selection == 2) {
            qsos = logbook_ui_stats->state_qsos[i];
            snprintf(text, sizeof(text), "%s / %s", logbook_us_state_code(i), logbook_us_state_name(i));
        } else if (logbook_metric_selection == 1) {
            qsos = logbook_ui_stats->entities[i].count;
            snprintf(text, sizeof(text), "%.28s / DXCC %d", logbook_ui_stats->entities[i].country, logbook_ui_stats->entities[i].dxcc);
        } else {
            qsos = logbook_ui_stats->grids[i].count; strlcpy(text, logbook_ui_stats->grids[i].name, sizeof(text));
        }
        lv_obj_t *button = lv_button_create(scroll); lv_obj_set_size(button, 448, 66);
        lv_obj_set_pos(button, (row % 2) * 462, (row / 2) * 74);
        lv_obj_set_style_bg_color(button, lv_color_hex(qsos ? 0x142F46 : 0x102033), 0);
        lv_obj_set_style_pad_all(button, 10, 0);
        lv_obj_t *label = add_label(button, text, &lv_font_montserrat_14, qsos ? 0xD6E7F5 : 0x71869F);
        lv_obj_set_width(label, 320); lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(label, 0, 0);
        snprintf(text, sizeof(text), "%lu QSOs", (unsigned long)qsos);
        lv_obj_t *value = add_label(button, text, &lv_font_montserrat_16, qsos ? 0x39D98A : 0x71869F);
        lv_obj_align(value, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
        if (logbook_metric_selection == 2) {
            lv_obj_t *bar = lv_obj_create(button); lv_obj_remove_style_all(bar);
            lv_obj_set_pos(bar, 0, 30); lv_obj_set_size(bar, qsos ? 4 + (uint64_t)qsos * 250 / max_qsos : 2, 5);
            lv_obj_set_style_bg_color(bar, lv_color_hex(qsos ? 0xA78BFA : 0x35516B), 0); lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        }
        lv_obj_add_event_cb(button, logbook_breakdown_row, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
    ham_page_style_apply(lv_screen_active(),0xBE55FF);
}

static void close_logbook_browser(lv_event_t *event)
{
    (void)event;
    if (logbook_browser_scope.us_state || logbook_browser_scope.dxcc > 0 ||
        logbook_browser_scope.country[0] || logbook_browser_scope.grid[0]) create_logbook_metric(NULL);
    else create_logbook_dashboard(NULL);
}

static void toggle_logbook_filters(lv_event_t *event)
{
    (void)event;
    logbook_search_keyboard_done(NULL);
    logbook_browser_filters_visible = !logbook_browser_filters_visible;
    lv_obj_t *filters[] = {logbook_search_band, logbook_search_mode, logbook_search_date};
    for (unsigned i = 0; i < 3; ++i) {
        if (logbook_browser_filters_visible) lv_obj_remove_flag(filters[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(filters[i], LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_y(logbook_browser_columns, logbook_browser_filters_visible ? 164 : 114);
    lv_obj_set_y(logbook_search_history_label, logbook_browser_filters_visible ? 188 : 138);
    lv_obj_set_height(logbook_search_history_label, logbook_browser_filters_visible ? 286 : 336);
}

static void clear_logbook_optional_filters(lv_event_t *event)
{
 (void)event;lv_dropdown_set_selected(logbook_search_band,0);lv_dropdown_set_selected(logbook_search_mode,0);lv_dropdown_set_selected(logbook_search_date,0);start_logbook_search(NULL);
}
static void create_logbook_search(lv_event_t *event)
{
 if(event){memset(&logbook_browser_scope,0,sizeof(logbook_browser_scope));logbook_browser_title[0]=0;logbook_browser_initial_date=0;}
 prepare_screen();lv_obj_t *s=lv_screen_active();ed_page(s);lv_obj_t *wifi=ed_header(s,"Contact History",show_ham_menu,create_settings_screen);lv_obj_set_x(lv_obj_get_parent(wifi),910);ed_icon_button(s,UI_ICON_CLOSE,962,5,close_logbook_browser,NULL);ed_button(s,"Clear filters",800,66,202,48,clear_logbook_optional_filters,NULL);
 if(!logbook_search_results)logbook_search_results=heap_caps_calloc(1,sizeof(*logbook_search_results),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 ed_text(s,logbook_browser_scope.callsign,UI_TYPE_BODY,UI_MUTED,560,13,300,29);
 for(unsigned i=0;i<2;i++){ui_metric_t m=ed_metric(s,22+i*175,62,165,70,i?"ON THIS PAGE":"CONTACTS","--","","",i?UI_TEXT:UI_AMBER,true);logbook_browser_totals[i]=m.value;}
 logbook_search_status_label=ed_text(s,"Local logbook / Ready",UI_TYPE_BODY,UI_MUTED,396,77,390,48);
 logbook_search_field=lv_textarea_create(s);lv_obj_set_pos(logbook_search_field,22,142);lv_obj_set_size(logbook_search_field,300,48);ui_theme_control(logbook_search_field,4);lv_textarea_set_one_line(logbook_search_field,true);lv_textarea_set_max_length(logbook_search_field,18);lv_textarea_set_text(logbook_search_field,logbook_browser_scope.callsign);lv_textarea_set_placeholder_text(logbook_search_field,"Callsign or prefix");lv_obj_set_style_text_font(logbook_search_field,ui_type_font(UI_TYPE_BODY),0);lv_obj_add_event_cb(logbook_search_field,logbook_search_focus,LV_EVENT_PRESSED,NULL);ed_button(s,"Search",330,142,96,48,start_logbook_search,NULL);
 logbook_search_band=lv_dropdown_create(s);lv_dropdown_set_options(logbook_search_band,"All bands\n160m\n80m\n60m\n40m\n30m\n20m\n17m\n15m\n12m\n10m\n6m\n2m\n70cm");logbook_search_mode=lv_dropdown_create(s);lv_dropdown_set_options(logbook_search_mode,"All modes\nFT8\nFT4\nCW\nSSB\nUSB\nLSB\nFM\nAM\nRTTY\nPSK31\nMFSK\nDIGITALVOICE");logbook_search_date=lv_dropdown_create(s);lv_dropdown_set_options(logbook_search_date,"All dates\nLast 30 days\nLast 365 days\nToday / UTC");lv_dropdown_set_selected(logbook_search_date,logbook_browser_initial_date);
 lv_obj_t *filters[]={logbook_search_band,logbook_search_mode,logbook_search_date};for(unsigned i=0;i<3;i++){lv_obj_set_pos(filters[i],438+i*190,142);lv_obj_set_size(filters[i],184,48);ui_theme_control(filters[i],4);lv_obj_set_style_text_font(filters[i],ui_type_font(UI_TYPE_BODY),0);lv_obj_add_event_cb(filters[i],start_logbook_search,LV_EVENT_VALUE_CHANGED,NULL);}logbook_browser_filters_visible=true;logbook_browser_filter_label=ed_text(s,"",UI_TYPE_SMALL,UI_MUTED,0,0,1,1);lv_obj_add_flag(logbook_browser_filter_label,LV_OBJ_FLAG_HIDDEN);
 logbook_browser_columns=ed_box(s,22,206,980,29);const char *heads[]={"UTC DATE / TIME","CALLSIGN","BAND","MODE","COUNTRY","CONFIRMATION"};const int xs[]={0,254,411,485,566,806},ws[]={248,151,68,75,234,174};for(unsigned i=0;i<6;i++)ed_text(logbook_browser_columns,heads[i],UI_TYPE_SMALL,UI_MUTED,xs[i],0,ws[i],25);editorial_rule(s,22,235,980,1);
 logbook_search_history_label=ed_box(s,22,238,980,265);lv_obj_add_flag(logbook_search_history_label,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(logbook_search_history_label,LV_DIR_VER);lv_obj_set_scrollbar_mode(logbook_search_history_label,LV_SCROLLBAR_MODE_AUTO);
 logbook_search_summary_label=ed_text(s,"Searching saved contacts…",UI_TYPE_SMALL,UI_MUTED,22,525,630,30);ed_center(logbook_search_summary_label);const char *titles[]={"Newer","Older","Latest"};const int directions[]={1,-1,0};for(unsigned i=0;i<3;i++){logbook_page_buttons[i]=ed_button(s,titles[i],i==0?665:i==1?780:890,516,i==0?112:112,44,change_logbook_page,(void *)(intptr_t)directions[i]);}
 ed_text(s,"Local logbook · UTC times · Logged does not imply confirmed",UI_TYPE_SMALL,UI_MUTED,25,580,975,20);editorial_rule(s,22,508,980,1);
 logbook_search_keyboard=lv_keyboard_create(s);lv_obj_set_align(logbook_search_keyboard,LV_ALIGN_TOP_LEFT);lv_obj_set_pos(logbook_search_keyboard,22,342);lv_obj_set_size(logbook_search_keyboard,980,258);lv_keyboard_set_textarea(logbook_search_keyboard,logbook_search_field);lv_obj_add_event_cb(logbook_search_keyboard,start_logbook_search,LV_EVENT_READY,NULL);lv_obj_add_event_cb(logbook_search_keyboard,logbook_search_keyboard_done,LV_EVENT_CANCEL,NULL);lv_obj_add_flag(logbook_search_keyboard,LV_OBJ_FLAG_HIDDEN);logbook_search_rendered_revision=UINT32_MAX;logbook_browser_pending=false;start_logbook_search(NULL);
}

/* PSK Reporter provides a locator, not a country. These common prefixes are
 * indicative only; portable calls and special-event calls may differ. */
static const char *reach_country(const char *call)
{
    if (!call || !call[0]) return "--";
    char a = call[0], b = call[1];
    if (a == 'K' || a == 'N' || a == 'W' ||
        (a == 'A' && b >= 'A' && b <= 'L')) return "USA";
    if (a == 'V' && (b == 'E' || b == 'A' || b == 'O' || b == 'Y')) return "Canada";
    if (a == 'G' || a == 'M' || (a == '2' && b == 'E')) return "UK";
    if (a == 'D' && b >= 'A' && b <= 'R') return "Germany";
    if (a == 'F') return "France";
    if (a == 'I') return "Italy";
    if (a == 'E' && b >= 'A' && b <= 'H') return "Spain";
    if (a == 'P' && b >= 'A' && b <= 'I') return "Netherlands";
    if (a == 'O' && b == 'N') return "Belgium";
    if (a == 'H' && b == 'B') return "Switzerland";
    if (a == 'O' && b == 'E') return "Austria";
    if (a == 'S' && b == 'P') return "Poland";
    if (a == 'O' && b == 'K') return "Czechia";
    if (a == 'O' && b == 'M') return "Slovakia";
    if (a == 'H' && b == 'A') return "Hungary";
    if (a == 'O' && b == 'H') return "Finland";
    if (a == 'S' && b == 'M') return "Sweden";
    if (a == 'L' && b == 'A') return "Norway";
    if (a == 'O' && b == 'Z') return "Denmark";
    if (a == 'C' && b == 'T') return "Portugal";
    if (a == 'E' && b == 'I') return "Ireland";
    if (a == 'S' && b == 'V') return "Greece";
    if (a == 'S' && b == '5') return "Slovenia";
    if (a == '9' && b == 'A') return "Croatia";
    if (a == 'Y' && b == 'U') return "Serbia";
    if (a == 'Y' && b == 'O') return "Romania";
    if (a == 'L' && b == 'Z') return "Bulgaria";
    if (a == 'L' && b == 'Y') return "Lithuania";
    if (a == 'Y' && b == 'L') return "Latvia";
    if (a == 'E' && b == 'S') return "Estonia";
    if (a == 'T' && b == 'F') return "Iceland";
    if (a == 'L' && b == 'X') return "Luxembourg";
    if (a == 'E' && b == '7') return "Bosnia";
    if (a == 'T' && b == 'A') return "Turkey";
    if (a == 'U' && b == 'R') return "Ukraine";
    if (a == 'R' || (a == 'U' && b >= 'A' && b <= 'I')) return "Russia";
    if (a == 'J' && b >= 'A' && b <= 'S') return "Japan";
    if (a == 'B' && b >= 'A' && b <= 'G') return "China";
    if (a == 'H' && b == 'L') return "S Korea";
    if (a == '4' && (b == 'X' || b == 'Z')) return "Israel";
    if (a == 'V' && b == 'K') return "Australia";
    if (a == 'Z' && b == 'L') return "NZ";
    if (a == 'P' && b >= 'P' && b <= 'Y') return "Brazil";
    if (a == 'L' && b == 'U') return "Argentina";
    if (a == 'C' && b == 'E') return "Chile";
    if (a == 'X' && b == 'E') return "Mexico";
    if (a == 'T' && b == 'I') return "Costa Rica";
    if (a == 'Z' && b == 'S') return "S Africa";
    if (a == 'V' && b == '5') return "Namibia";
    if (a == 'C' && b == 'N') return "Morocco";
    if (a == 'S' && b == 'U') return "Egypt";
    if (a == 'V' && b == 'U') return "India";
    return "--";
}

/* Broad geographic groupings from the reported Maidenhead grid, not DXCC. */
static unsigned reach_region(const signal_reach_spot_t *spot)
{
    const char *country = reach_country(spot->receiver);
    if (!strcmp(country, "USA") || !strcmp(country, "Canada") ||
        !strcmp(country, "Mexico") || !strcmp(country, "Costa Rica")) return 0;
    if (!strcmp(country, "Brazil") || !strcmp(country, "Argentina") ||
        !strcmp(country, "Chile")) return 3;
    if (!strcmp(country, "S Africa") || !strcmp(country, "Namibia") ||
        !strcmp(country, "Morocco") || !strcmp(country, "Egypt")) return 4;
    if (!strcmp(country, "Australia") || !strcmp(country, "NZ")) return 5;
    if (!strcmp(country, "Japan") || !strcmp(country, "China") ||
        !strcmp(country, "S Korea") || !strcmp(country, "India") ||
        !strcmp(country, "Israel")) return 2;
    if (strcmp(country, "--") && strcmp(country, "Russia") &&
        strcmp(country, "Turkey")) return 1;
    float lat = spot->latitude, lon = spot->longitude;
    if (lon >= -170 && lon < -30) return lat < 12 ? 3 : 0; /* SA / NA */
    if (lon >= -30 && lon < 55) return lat < 35 ? 4 : 1;   /* AF / EU */
    if (lon >= 110 && lat < -10) return 5;                  /* OC */
    return 2;                                               /* AS */
}


static void refresh_signal_reach_dashboard(lv_timer_t *timer)
{
    (void)timer;
    if (!signal_reach_source_label || !lv_obj_is_valid(signal_reach_source_label) ||
        !signal_reach_ui_result) return;
    char current_call[20]={0};radio_spots_service_get_station_callsign(current_call,sizeof(current_call));signal_observatory_identity(&signal_reach_view,current_call);
    radio_spots_status_t reach_status;
    int64_t fetched_at_utc, next_refresh_utc;
    bool has_snapshot;
    if (!radio_spots_service_peek_signal_reach(&reach_status, &fetched_at_utc,
                                                &next_refresh_utc, &has_snapshot)) return;
    signal_observatory_freshness(&signal_reach_view,reach_status,has_snapshot,fetched_at_utc,next_refresh_utc,time(NULL),wifi_events&&(xEventGroupGetBits(wifi_events)&WIFI_CONNECTED_BIT));
    if (!has_snapshot) {
        signal_reach_rendered_at=0;
        if(signal_reach_ui_result->snapshot.schema_version){signal_reach_ui_result->snapshot.schema_version=0;lv_obj_invalidate(signal_reach_map_overlay);}
        lv_label_set_text(signal_reach_receiver_label,"--");lv_label_set_text(signal_reach_view.reports,"--");signal_observatory_farthest(&signal_reach_view,NAN);
        for(unsigned i=0;i<6;i++)lv_label_set_text(signal_reach_region_values[i],"--");
        for(unsigned i=0;i<11;i++){lv_label_set_text(signal_reach_view.band_counts[i],"--");lv_obj_add_flag(signal_reach_view.bars[i],LV_OBJ_FLAG_HIDDEN);}
        const char *message = reach_status == RADIO_SPOTS_RATE_LIMITED ?
            "NO SAVED RECEPTION DATA\nPSK REPORTER IS RATE LIMITED\nTHE PANEL WILL RETRY AUTOMATICALLY" :
            reach_status == RADIO_SPOTS_ERROR ?
            "NO SAVED RECEPTION DATA\nPSK REPORTER IS UNAVAILABLE\nTHE PANEL WILL RETRY AUTOMATICALLY" :
            "NO SAVED RECEPTION DATA\nWAITING FOR PSK REPORTER";
        if (strcmp(lv_label_get_text(signal_reach_empty_label), message) != 0)
            lv_label_set_text(signal_reach_empty_label, message);
        const char *list_message = "Receiver records will appear here after the first successful update.";
        if (strcmp(lv_label_get_text(signal_reach_list_label), list_message) != 0)
            lv_label_set_text(signal_reach_list_label, list_message);
        lv_obj_remove_flag(signal_reach_list_label, LV_OBJ_FLAG_HIDDEN);
        for (unsigned row = 0; row < SIGNAL_REACH_LIST_ROWS; ++row)
            lv_obj_add_flag(signal_reach_list_rows[row], LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (fetched_at_utc == signal_reach_rendered_at || !ui_heavy_refresh_allowed()) return;
    if (!radio_spots_service_copy_signal_reach(signal_reach_ui_result)) return;
    signal_reach_result_t *result = signal_reach_ui_result;
    signal_reach_rendered_at = result->snapshot.fetched_at_utc;
    signal_reach_snapshot_t *snapshot = &result->snapshot;
    unsigned visible_count = snapshot->receiver_count>SIGNAL_REACH_MAX?SIGNAL_REACH_MAX:snapshot->receiver_count;
    unsigned regions[6] = {0};
    char text[128];
    snprintf(text, sizeof(text), "%u%s", visible_count,
             snapshot->receiver_limit_reached ? "+" : "");
    lv_label_set_text(signal_reach_receiver_label, text);
    unsigned band_activity[11] = {0};
    unsigned peak_activity = 0;
    for (uint16_t i = 0; i < visible_count; ++i) {
        uint8_t band = snapshot->spots[i].band_index;
        if (band < 11 && ++band_activity[band] > peak_activity)
            peak_activity = band_activity[band];
    }
    signal_observatory_histogram(&signal_reach_view,band_activity,peak_activity,snapshot->total_reports);
    for (uint16_t i = 0; i < visible_count; ++i)
        regions[reach_region(&snapshot->spots[i])]++;
    static const uint8_t display_order[] = {0, 3, 1, 2, 4, 5};
    for (unsigned i = 0; i < 6; ++i) {
        if (!signal_reach_region_values[i]) continue;
        unsigned count = regions[display_order[i]];
        snprintf(text, sizeof(text), "%u", count);
        lv_label_set_text(signal_reach_region_values[i], text);
        lv_obj_set_style_text_font(signal_reach_region_values[i],&mission_header_font,0);
        lv_obj_set_style_text_color(signal_reach_region_values[i],lv_color_hex(count?UI_AMBER:UI_MUTED),0);
    }
    if (signal_reach_map_overlay) lv_obj_invalidate(signal_reach_map_overlay);
    if (!visible_count) {
        signal_observatory_farthest(&signal_reach_view,NAN);
        snprintf(text, sizeof(text), "NO %s REPORTS IN THE LAST 30 MINUTES\nTRANSMIT FT8 / FT4 / WSPR TO SEE YOUR REACH",
                 snapshot->callsign);
        lv_label_set_text(signal_reach_empty_label, text);
        lv_label_set_text(signal_reach_list_label, "No stations have reported your signal yet.");
        lv_obj_remove_flag(signal_reach_list_label, LV_OBJ_FLAG_HIDDEN);
        for (unsigned row = 0; row < SIGNAL_REACH_LIST_ROWS; ++row)
            lv_obj_add_flag(signal_reach_list_rows[row], LV_OBJ_FLAG_HIDDEN);
        return;
    }
    float farthest=-1;for(unsigned i=0;i<visible_count;i++){float d=snapshot->spots[i].distance_miles;if(isfinite(d)&&d>=0&&d<=12500&&d>farthest)farthest=d;}
    signal_observatory_farthest(&signal_reach_view,farthest);
    lv_label_set_text(signal_reach_empty_label, "");
    lv_obj_add_flag(signal_reach_list_label, LV_OBJ_FLAG_HIDDEN);
    bool used[SIGNAL_REACH_MAX] = {0};
    for (unsigned row = 0; row < SIGNAL_REACH_LIST_ROWS; ++row) {
        if (row >= visible_count) {
            lv_obj_add_flag(signal_reach_list_rows[row], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        int best = -1;
        for (uint16_t i = 0; i < visible_count; ++i)
            if (!used[i] &&
                (best < 0 || (isfinite(snapshot->spots[i].distance_miles)&&snapshot->spots[i].distance_miles>=0&&snapshot->spots[i].distance_miles<=12500&&(!isfinite(snapshot->spots[best].distance_miles)||snapshot->spots[best].distance_miles<0||snapshot->spots[i].distance_miles>snapshot->spots[best].distance_miles)))) best = i;
        if (best < 0) break;
        used[best] = true;
        signal_reach_spot_t *spot = &snapshot->spots[best];
        char name[32];
        snprintf(name,sizeof(name),"%.19s",spot->receiver[0]?spot->receiver:spot->receiver_grid);
        signal_observatory_row(&signal_reach_view,row,name,reach_country(spot->receiver),
            spot->band,spot->mode,spot->distance_miles,spot->snr,spot->band_index);
    }
    /* Existing row widgets and scroll offset survive ordinary publications. */
}

static void create_signal_reach_dashboard(lv_event_t *event)
{
    navigation_current=NAV_REACH;
    (void)event; prepare_screen();
    stability_diagnostics_set_ui_page(UI_PAGE_SIGNAL_REACH);
    char callsign[20] = {0};
    bool configured = radio_spots_service_get_station_callsign(callsign, sizeof(callsign));
    if (!signal_reach_ui_result)
        signal_reach_ui_result = heap_caps_calloc(1, sizeof(*signal_reach_ui_result), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    signal_observatory_create(&signal_reach_view,callsign,configured,world_map_asset(),
        signal_reach_ui_result ? &signal_reach_ui_result->snapshot : NULL,
        show_ham_menu,create_settings_screen,show_ham_station_settings);
    signal_reach_source_label=signal_reach_view.source;
    signal_reach_receiver_label=signal_reach_view.receivers;
    signal_reach_refresh_label=signal_reach_view.refresh;
    signal_reach_list_label=signal_reach_view.list_message;
    signal_reach_list_scroll=signal_reach_view.list_scroll;
    signal_reach_empty_label=signal_reach_view.empty;
    signal_reach_map_overlay=signal_reach_view.map_overlay;
    for(unsigned i=0;i<6;i++)signal_reach_region_values[i]=signal_reach_view.regions[i];
    for(unsigned i=0;i<SIGNAL_REACH_LIST_ROWS;i++)signal_reach_list_rows[i]=signal_reach_view.rows[i].box;
    if (configured) radio_spots_service_start_signal_reach(callsign, app_state.latitude, app_state.longitude);
    refresh_signal_reach_dashboard(NULL);
}

static lv_obj_t *contact_flag_block(lv_obj_t *parent, int x, int y, int width, int height,
                                    uint32_t color)
{
    lv_obj_t *block = lv_obj_create(parent); lv_obj_remove_style_all(block);
    lv_obj_set_size(block, width, height); lv_obj_set_pos(block, x, y);
    lv_obj_set_style_bg_color(block, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(block, LV_OPA_COVER, 0);
    lv_obj_clear_flag(block, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return block;
}

static void clear_contact_profile_image(void)
{
    if (wsjtx_profile_buffer) {
        lv_image_cache_drop(&wsjtx_profile_descriptor);
        lv_image_header_cache_drop(&wsjtx_profile_descriptor);
        free(wsjtx_profile_buffer);
        wsjtx_profile_buffer = NULL;
        memset(&wsjtx_profile_descriptor, 0, sizeof(wsjtx_profile_descriptor));
    }
    wsjtx_profile_rendered_revision = 0;
    wsjtx_profile_rendered_call[0] = 0;
}

static lv_obj_t *render_country_flag(lv_obj_t *panel, const char *country)
{
    if (!panel || !lv_obj_is_valid(panel)) return NULL;
    lv_obj_clean(panel);
    const int width = 146, height = 60;
    bool usa = country && (strstr(country, "United States") || !strcasecmp(country, "USA"));
    bool canada = country && strstr(country, "Canada");
    bool france = country && strstr(country, "France");
    bool germany = country && strstr(country, "Germany");
    bool italy = country && strstr(country, "Italy");
    bool uk = country && (strstr(country, "United Kingdom") || !strcasecmp(country, "UK") ||
                          strstr(country, "England") || strstr(country, "Scotland"));
    if (usa) {
        for (int stripe = 0; stripe < 7; ++stripe)
            contact_flag_block(panel, 0, stripe * 9, width, 9,
                               stripe % 2 ? 0xF5F5F5 : 0xC93B45);
        contact_flag_block(panel, 0, 0, 62, 36, 0x224A86);
        for (int row = 0; row < 3; ++row) for (int col = 0; col < 5; ++col) {
            lv_obj_t *star = contact_flag_block(panel, 8 + col * 11, 7 + row * 10,
                                                3, 3, 0xFFFFFF);
            lv_obj_set_style_radius(star, LV_RADIUS_CIRCLE, 0);
        }
    } else if (canada) {
        contact_flag_block(panel, 0, 0, 37, height, 0xD52B1E);
        contact_flag_block(panel, 37, 0, 72, height, 0xFFFFFF);
        contact_flag_block(panel, 109, 0, 37, height, 0xD52B1E);
        lv_obj_t *leaf = add_label(panel, "*", &lv_font_montserrat_28, 0xD52B1E);
        lv_obj_align(leaf, LV_ALIGN_CENTER, 0, 0);
    } else if (france || italy) {
        uint32_t left = france ? 0x21468B : 0x169B62;
        uint32_t right = france ? 0xD7374A : 0xD62828;
        contact_flag_block(panel, 0, 0, 49, height, left);
        contact_flag_block(panel, 49, 0, 48, height, 0xFFFFFF);
        contact_flag_block(panel, 97, 0, 49, height, right);
    } else if (germany) {
        contact_flag_block(panel, 0, 0, width, 20, 0x111111);
        contact_flag_block(panel, 0, 20, width, 20, 0xD62828);
        contact_flag_block(panel, 0, 40, width, 20, 0xFFCE32);
    } else if (uk) {
        contact_flag_block(panel, 0, 0, width, height, 0x21468B);
        contact_flag_block(panel, 63, 0, 20, height, 0xFFFFFF);
        contact_flag_block(panel, 0, 20, width, 20, 0xFFFFFF);
        contact_flag_block(panel, 68, 0, 10, height, 0xD7374A);
        contact_flag_block(panel, 0, 25, width, 10, 0xD7374A);
    } else {
        contact_flag_block(panel, 0, 0, width, height, 0x11263A);
        lv_obj_t *dx = add_label(panel, "DX", &lv_font_montserrat_32, 0x67D7FF);
        lv_obj_align(dx, LV_ALIGN_CENTER, 0, -1);
    }
    lv_obj_t *caption = add_label(panel,
        country && country[0] ? country : "COUNTRY PENDING", &lv_font_montserrat_14, 0xF5F9FF);
    lv_obj_set_width(caption, 146);
    lv_label_set_long_mode(caption, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(caption, lv_color_hex(0x071622), 0);
    lv_obj_set_style_bg_opa(caption, LV_OPA_80, 0);
    lv_obj_align(caption, LV_ALIGN_BOTTOM_MID, 0, 0);
    return caption;
}

static void render_contact_flag(const char *country)
{
    static char fallback_country[48];
    if(wsjtx_flag_panel && !wsjtx_profile_buffer && lv_obj_get_child_count(wsjtx_flag_panel) &&
        !strcmp(fallback_country,country?country:"")) return;
    strlcpy(fallback_country,country?country:"",sizeof(fallback_country));
    clear_contact_profile_image();
    if(!wsjtx_flag_panel) return;
    lv_obj_clean(wsjtx_flag_panel);
    wsjtx_flag_caption=add_label(wsjtx_flag_panel,"No profile photo available",&mission_value_font,UI_MUTED);
    lv_obj_set_style_text_align(wsjtx_flag_caption,LV_TEXT_ALIGN_CENTER,0);lv_obj_center(wsjtx_flag_caption);
}

static void render_contact_country_badge(const char *country)
{
    static char rendered[48];
    if(!contact_country_flag_panel) return;
    const char *name=country?country:"";
    if(lv_obj_get_child_count(contact_country_flag_panel) && !strcmp(rendered,name)) return;
    strlcpy(rendered,name,sizeof(rendered));lv_obj_clean(contact_country_flag_panel);
    if(country && (strstr(country,"United States") || !strcasecmp(country,"USA"))) {
        /* Native-size 13-stripe flag, with a 50-star canton. No scaled text. */
        for(unsigned i=0;i<13;i++) {
            int y=(int)(i*34/13),bottom=(int)((i+1)*34/13);
            contact_flag_block(contact_country_flag_panel,0,y,64,bottom-y,i%2?0xFFFFFF:0xB22234);
        }
        contact_flag_block(contact_country_flag_panel,0,0,26,19,0x3C3B6E);
        for(unsigned row=0;row<9;row++) for(unsigned col=0;col<(row%2?5U:6U);col++)
            contact_flag_block(contact_country_flag_panel,2+(int)col*4+(row%2?2:0),1+(int)row*2,1,1,0xFFFFFF);
        return;
    }
    if(!country || !(strstr(country,"Canada")||strstr(country,"France")||strstr(country,"Germany")||strstr(country,"Italy")||strstr(country,"United Kingdom")||!strcasecmp(country,"UK")||strstr(country,"England")||strstr(country,"Scotland")))return;
    lv_obj_t *flag=lv_obj_create(contact_country_flag_panel);lv_obj_remove_style_all(flag);lv_obj_set_size(flag,146,60);lv_obj_set_pos(flag,0,0);
    lv_obj_t *caption=render_country_flag(flag,country);if(caption) lv_obj_delete(caption);
    lv_obj_set_style_transform_pivot_x(flag,0,0);lv_obj_set_style_transform_pivot_y(flag,0,0);
    lv_obj_set_style_transform_scale_x(flag,112,0);lv_obj_set_style_transform_scale_y(flag,144,0);
}

static bool render_contact_profile(const wsjtx_profile_image_info_t *info, const char *country)
{
    (void)country;
    if (!info || !info->revision || !info->data_size || !info->width || !info->height ||
        !wsjtx_flag_panel || !lv_obj_is_valid(wsjtx_flag_panel)) return false;
    if (wsjtx_profile_rendered_revision == info->revision &&
        !strcmp(wsjtx_profile_rendered_call, info->callsign)) return true;
    if (!ui_heavy_refresh_allowed()) return false;
    uint8_t *incoming = heap_caps_malloc(info->data_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!incoming) return false;
    if (wsjtx_service_copy_profile_image(info->revision, incoming, info->data_size) != ESP_OK) {
        free(incoming); return false;
    }
    clear_contact_profile_image();
    wsjtx_profile_buffer = incoming;
    memset(&wsjtx_profile_descriptor, 0, sizeof(wsjtx_profile_descriptor));
    wsjtx_profile_descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
    wsjtx_profile_descriptor.header.cf = LV_COLOR_FORMAT_RAW;
    wsjtx_profile_descriptor.header.w = info->width;
    wsjtx_profile_descriptor.header.h = info->height;
    wsjtx_profile_descriptor.data = wsjtx_profile_buffer;
    wsjtx_profile_descriptor.data_size = info->data_size;
    lv_obj_clean(wsjtx_flag_panel);
    lv_obj_t *image = lv_image_create(wsjtx_flag_panel);
    lv_image_set_src(image, &wsjtx_profile_descriptor);
    /* A cached photo may arrive during construction, before the first frame. */
    lv_obj_update_layout(wsjtx_flag_panel);
    uint32_t scale = contact_observatory_image_scale(info->width,info->height,
        (unsigned)lv_obj_get_width(wsjtx_flag_panel),(unsigned)lv_obj_get_height(wsjtx_flag_panel));
    lv_image_set_scale(image, scale);
    lv_obj_align(image, LV_ALIGN_CENTER, 0, 0);
    wsjtx_flag_caption=NULL;
    wsjtx_profile_rendered_revision = info->revision;
    strlcpy(wsjtx_profile_rendered_call, info->callsign, sizeof(wsjtx_profile_rendered_call));
    return true;
}

static void contact_history_pending(const char *message)
{
    if(contact_qso_scroll&&!contact_history_restore_scroll&&contact_qso_rows[0]&&!lv_obj_has_flag(contact_qso_rows[0],LV_OBJ_FLAG_HIDDEN)){contact_history_saved_scroll=lv_obj_get_scroll_y(contact_qso_scroll);contact_history_restore_scroll=true;}
    label_update_if_changed(contact_history_label,message);
    if(contact_logged_total){label_update_if_changed(contact_logged_total,"--");label_update_if_changed(contact_confirmed_total,"-- confirmed");lv_obj_remove_flag(contact_history_label,LV_OBJ_FLAG_HIDDEN);}
    label_update_if_changed(contact_qso_list_label,contact_logged_total?message:"");
    if(contact_logged_total)label_update_if_changed(contact_history_label,"");
    for(unsigned i=0;i<HAM_CONTACT_RECENT_MAX;i++) if(contact_qso_rows[i]) lv_obj_add_flag(contact_qso_rows[i],LV_OBJ_FLAG_HIDDEN);
}
static void refresh_contact_history(const wsjtx_result_t *contact)
{
    if(!contact_history_label) return;
    if(strcmp(contact_history_displayed_call,contact->callsign)) {
        strlcpy(contact_history_displayed_call,contact->callsign,sizeof(contact_history_displayed_call));
        contact_history_saved_scroll=0;contact_history_restore_scroll=false;
        if(contact_qso_scroll)lv_obj_scroll_to_y(contact_qso_scroll,0,LV_ANIM_OFF);
        contact_history_pending("Checking local history...");
        contact_request_retry=0;contact_request_error=ESP_OK;
        if(contact_qso_scroll) lv_obj_scroll_to_y(contact_qso_scroll,0,LV_ANIM_OFF);
    }
    if(!contact->callsign[0]) { contact_history_pending("Waiting for a contact");return; }
    logbook_state_t state;
    if(!logbook_service_copy_state(&state)) return;
    if(state.status!=LOGBOOK_READY) { contact_history_pending(state.status==LOGBOOK_IDLE || state.status==LOGBOOK_LOADING || state.status==LOGBOOK_IMPORTING?"Loading local logbook...":"Local logbook unavailable\nWorked status unknown");return; }
    ham_contact_query_t query={0};strlcpy(query.call,contact->callsign,sizeof(query.call));
    uint32_t generation=0;bool stats_ready=logbook_service_peek_stats(&generation);
    ham_contact_result_t result={0};bool copied=logbook_service_copy_contact(&result);
    /* A brief snapshot-lock miss is not a new generation or an empty result. */
    if(!stats_ready || !copied) return;
    if(contact_history_needs_request(&query,generation,&contact_requested,contact_requested_generation,&result) && esp_timer_get_time()>=contact_request_retry) {
        contact_request_error=logbook_service_request_contact(&query);
        if(contact_request_error==ESP_OK) {
            contact_requested=query;contact_requested_generation=generation;
            contact_request_started=esp_timer_get_time();
            /* A cache hit may already be complete; do not turn it into busy. */
            if(!logbook_service_copy_contact(&result)) {
                memset(&result,0,sizeof(result));result.query=query;result.busy=true;
            }
        }
        contact_request_retry=esp_timer_get_time()+2000000;
    }
    char text[420];
    const char *pending=contact_history_pending_message(&query,generation,&result,
        contact_request_error==ESP_ERR_NO_MEM,contact_request_started>0 &&
        esp_timer_get_time()-contact_request_started>=35000000);
    if(pending){contact_history_pending(pending);return;}
    {
        snprintf(text,sizeof(text),"%lu QSOs / %lu confirmed",(unsigned long)result.qsos,(unsigned long)result.confirmed);
        label_update_if_changed(contact_history_label,text);
        if(contact_logged_total){snprintf(text,sizeof(text),"%lu",(unsigned long)result.qsos);label_update_if_changed(contact_logged_total,text);snprintf(text,sizeof(text),"%lu confirmed",(unsigned long)result.confirmed);label_update_if_changed(contact_confirmed_total,text);lv_obj_set_style_text_color(contact_confirmed_total,lv_color_hex(result.confirmed?UI_MINT:UI_MUTED),0);lv_obj_add_flag(contact_history_label,LV_OBJ_FLAG_HIDDEN);
          const lv_font_t *counts[]={&mission_hero_font,&mission_header_font,&mission_label_font,&mission_value_font};
          const lv_font_t *chosen=counts[3];for(unsigned k=0;k<4;k++){lv_point_t size;lv_text_get_size(&size,lv_label_get_text(contact_logged_total),counts[k],0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);if(size.x<=75){chosen=counts[k];break;}}
          lv_obj_set_style_text_font(contact_logged_total,chosen,0);lv_obj_set_y(contact_logged_total,173-chosen->line_height+chosen->base_line);lv_obj_set_height(contact_logged_total,chosen->line_height);
        }
    }
    for(unsigned i=0;i<HAM_CONTACT_RECENT_MAX;i++) {
        if(!contact_qso_rows[i]) continue;
        if(i>=result.recent_count) { lv_obj_add_flag(contact_qso_rows[i],LV_OBJ_FLAG_HIDDEN);continue; }
        const ham_contact_qso_t *q=&result.recent[i];
        snprintf(text,sizeof(text),"%04lu-%02lu-%02lu  %02lu:%02lu UTC",
            (unsigned long)(q->date/10000),(unsigned long)(q->date/100%100),(unsigned long)(q->date%100),
            (unsigned long)(q->time/10000),(unsigned long)(q->time/100%100));
        label_update_if_changed(contact_qso_dates[i],text);
        snprintf(text,sizeof(text),"%s / %s",q->band,q->mode);label_update_if_changed(contact_qso_details[i],text);
        label_update_if_changed(contact_qso_reports[i],q->confirmed?"Confirmed":"Logged");
        uint32_t color=q->confirmed?UI_MINT:UI_MUTED;
        if(!lv_color_eq(lv_obj_get_style_text_color(contact_qso_reports[i],LV_PART_MAIN),lv_color_hex(color))) lv_obj_set_style_text_color(contact_qso_reports[i],lv_color_hex(color),0);
        lv_obj_remove_flag(contact_qso_rows[i],LV_OBJ_FLAG_HIDDEN);
    }
    label_update_if_changed(contact_qso_list_label,result.recent_count?"":"No previous QSOs with this callsign in the local logbook.");
    if(contact_history_restore_scroll&&contact_qso_scroll){lv_obj_update_layout(contact_qso_scroll);lv_obj_scroll_to_y(contact_qso_scroll,contact_history_saved_scroll,LV_ANIM_OFF);contact_history_restore_scroll=false;}
}
static void contact_history_open(lv_event_t *event)
{
    (void)event;wsjtx_result_t result;if(!contact_context_copy(&result) || !result.callsign[0]) return;
    memset(&logbook_browser_scope,0,sizeof(logbook_browser_scope));strlcpy(logbook_browser_scope.callsign,result.callsign,sizeof(logbook_browser_scope.callsign));
    snprintf(logbook_browser_title,sizeof(logbook_browser_title),"%s / CONTACT HISTORY",result.callsign);
    logbook_browser_initial_date=0;create_logbook_search(NULL);
    /* Browser construction preserves the scoped callsign and submits once. */
}
static void ham_alert_route(ham_alert_kind_t kind,const char *identity)
{
    (void)identity;
    if(kind==HAM_ALERT_POTA)create_pota_dashboard(NULL);
    else if(kind==HAM_ALERT_SOLAR)create_solar_dashboard(NULL);
    else if(kind==HAM_ALERT_ARRIVAL||kind==HAM_ALERT_DEPARTURE)create_aprs_dashboard(NULL);
    else create_radio_spots_dashboard(NULL);
}
static void show_opportunity_inbox(lv_event_t *event)
{
    (void)event;start_local_logbook();ham_alert_panel_open(ham_alert_route);
}
static void refresh_grid_opportunities(void)
{
    unsigned unread=0;if(ham_alert_service_summary(&unread))ham_overview_alerts(unread,true);
}
static void create_contact_lookup_placeholder(lv_event_t *event)
{
    navigation_current=NAV_CONTACT;
    (void)event; bool from_spot=spotting_contact_pending;spotting_contact_pending=false;prepare_screen();
    spotting_contact_active=from_spot;
    stability_diagnostics_set_ui_page(UI_PAGE_CONTACT);
    start_local_logbook();
    if (!wsjtx_started) {
        esp_err_t result = wsjtx_service_start(app_state.latitude, app_state.longitude);
        if (result == ESP_OK) wsjtx_started = true;
        else ESP_LOGW(TAG, "Could not start WSJT-X listener: %s", esp_err_to_name(result));
    }
    if(from_spot)spotting_contact_error=wsjtx_service_request_profile(spotting_contact_report.call);
    contact_observatory_t view;
    contact_observatory_create(&view,show_ham_menu,create_settings_screen,
        show_contact_lookup_settings,contact_history_open);
    contact_editorial_view=view;contact_logged_total=view.logged;contact_confirmed_total=view.confirmed_total;
    wsjtx_listener_label=view.source;wsjtx_call_label=view.call;contact_name_label=view.name;
    contact_country_label=view.country;contact_city_label=view.city;
    contact_country_flag_panel=view.flag;wsjtx_flag_panel=view.photo;
    wsjtx_state_label=view.activity;contact_state_dot=view.dot;wsjtx_station_label=view.footer;
    contact_history_label=view.history;contact_qso_scroll=view.scroll;contact_qso_list_label=view.message;
    for(unsigned i=0;i<4;i++)contact_radio_values[i]=view.radio[i];
    for(unsigned i=0;i<HAM_CONTACT_RECENT_MAX;i++) {
        contact_qso_rows[i]=view.rows[i];contact_qso_dates[i]=view.dates[i];
        contact_qso_details[i]=view.details[i];contact_qso_reports[i]=view.confirmed[i];
    }
    render_contact_country_badge(NULL);render_contact_flag(NULL);
    refresh_contact_lookup(NULL);
}

static void refresh_contact_lookup(lv_timer_t *timer)
{
    (void)timer;
    if (!wsjtx_listener_label || !lv_obj_is_valid(wsjtx_listener_label)) return;
    wsjtx_result_t result;
    if (!contact_context_copy(&result)) return;
    bool online=wifi_events && (xEventGroupGetBits(wifi_events)&WIFI_CONNECTED_BIT);
    if(contact_editorial_view.wifi)lv_obj_set_style_image_opa(contact_editorial_view.wifi,online?LV_OPA_COVER:LV_OPA_40,0);
    if(contact_editorial_view.history_action){if(result.callsign[0])lv_obj_remove_state(contact_editorial_view.history_action,LV_STATE_DISABLED);else lv_obj_add_state(contact_editorial_view.history_action,LV_STATE_DISABLED);}
    refresh_contact_history(&result);
    wsjtx_profile_image_info_t image_info = {0};
    bool image_matches = wsjtx_service_get_profile_image_info(&image_info) &&
                         result.callsign[0] && !strcmp(image_info.callsign, result.callsign);
    bool image_pending = image_matches &&
                         image_info.revision != wsjtx_profile_rendered_revision;
    if (result.revision == wsjtx_rendered_revision && !image_pending && !strcmp(lv_label_get_text(wsjtx_call_label),result.callsign[0]?result.callsign:"--")) return;
    wsjtx_rendered_revision = result.revision;

    char listener_address[16]; uint16_t listener_port;
    wsjtx_service_get_listener(listener_address, sizeof(listener_address), &listener_port);
    const char *activity=result.status==WSJTX_ERROR?"Retrying":result.status==WSJTX_LISTENING?"Listening":result.transmitting?"Transmitting":result.decoding?"Receiving":result.status==WSJTX_LIVE?"Monitoring":"Starting";
    uint32_t color=result.status==WSJTX_ERROR?UI_EDITORIAL_DANGER:result.status!=WSJTX_LIVE?UI_MUTED:result.transmitting?UI_AMBER:result.decoding?UI_MINT:UI_MUTED;
    char source_text[96];snprintf(source_text,sizeof(source_text),"WSJT-X · %s",activity);
    if(spotting_contact_active){snprintf(source_text,sizeof(source_text),"Spotting · External report");color=UI_AMBER;}
    label_update_if_changed(wsjtx_listener_label,source_text);lv_obj_set_style_text_color(wsjtx_listener_label,lv_color_hex(color),0);
    bool contact = result.callsign[0] != 0;
    contact_observatory_callsign(wsjtx_call_label, contact ? result.callsign : "--");
    label_update_if_changed(contact_name_label,result.callbook_valid && result.callbook_name[0]?result.callbook_name:contact?"Name pending":"Waiting for contact");
    if(contact_name_label){lv_point_t size;lv_text_get_size(&size,lv_label_get_text(contact_name_label),&mission_header_font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);bool compact=size.x>340;lv_obj_set_style_text_font(contact_name_label,compact?&mission_label_font:&mission_header_font,0);lv_obj_set_y(contact_name_label,compact?214:244-mission_header_font.line_height+mission_header_font.base_line);lv_obj_set_height(contact_name_label,compact?54:mission_header_font.line_height);lv_label_set_long_mode(contact_name_label,compact?LV_LABEL_LONG_WRAP:LV_LABEL_LONG_DOT);}
    label_update_if_changed(contact_country_label,result.callbook_valid && result.callbook_country[0]?result.callbook_country:"Country pending");
    label_update_if_changed(contact_city_label,result.callbook_valid?result.callbook_location:"");
    render_contact_country_badge(result.callbook_valid?result.callbook_country:NULL);
    char text[320];
    const char *grid=result.callbook_valid && result.callbook_grid[0]?result.callbook_grid:result.grid;
    label_update_if_changed(contact_radio_values[0],result.mode[0]?result.mode:"--");
    if(result.dial_frequency_hz) snprintf(text,sizeof(text),"%.6f MHz",(double)result.dial_frequency_hz/1000000.0);else strlcpy(text,"--",sizeof(text));
    label_update_if_changed(contact_radio_values[1],text);label_update_if_changed(contact_radio_values[2],grid[0]?grid:"--");
    if(result.distance_miles>=0 && isfinite(result.distance_miles)&&result.distance_miles<=12500){unsigned n=(unsigned)lrintf(result.distance_miles);if(n>=1000)snprintf(text,sizeof(text),"%u,%03u mi",n/1000,n%1000);else snprintf(text,sizeof(text),"%u mi",n);}else strlcpy(text,"--",sizeof(text));label_update_if_changed(contact_radio_values[3],text);
    label_update_if_changed(wsjtx_state_label,activity);set_status_lamp(contact_state_dot,color);
    char station_call[20]={0},station_grid[9]={0};radio_spots_service_get_station_callsign(station_call,sizeof(station_call));radio_spots_service_get_station_grid(station_grid,sizeof(station_grid));
    snprintf(text,sizeof(text),"%s • %s",result.station_callsign[0]?result.station_callsign:station_call[0]?station_call:"--",result.station_grid[0]?result.station_grid:station_grid[0]?station_grid:"--");label_update_if_changed(wsjtx_station_label,text);
    snprintf(text,sizeof(text),"%s:%u",listener_address,listener_port);label_update_if_changed(contact_editorial_view.listener,text);
    if(result.callbook_valid){snprintf(text,sizeof(text),"Profile: %s ·",result.callbook_provider[0]?result.callbook_provider:"--");lv_obj_set_width(contact_editorial_view.profile,152);lv_obj_remove_flag(contact_editorial_view.lookup_ready,LV_OBJ_FLAG_HIDDEN);}
    else{snprintf(text,sizeof(text),"Profile: %s · %s",result.callbook_provider[0]?result.callbook_provider:"--",result.lookup_status[0]?result.lookup_status:"Waiting");lv_obj_set_width(contact_editorial_view.profile,335);lv_obj_add_flag(contact_editorial_view.lookup_ready,LV_OBJ_FLAG_HIDDEN);}
    label_update_if_changed(contact_editorial_view.profile,text);
    label_update_if_changed(contact_editorial_view.frequency_caption,spotting_contact_active?"REPORTED FREQUENCY":"DIAL FREQUENCY");
    const char *context=spotting_contact_active?(result.callbook_valid&&result.callbook_grid[0]?"External report / Grid and distance: profile":"External report / Grid: report / Distance: unknown"):result.callbook_valid&&result.callbook_grid[0]?"Dial: local radio / Grid and distance: profile location":"Dial: local radio / Location: reported grid or unknown";
    label_update_if_changed(contact_editorial_view.provenance,context);
    for(unsigned i=0;i<4;i++){
      const lv_font_t *f=&mission_header_font;lv_point_t extent;lv_text_get_size(&extent,lv_label_get_text(contact_radio_values[i]),f,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
      if(extent.x>lv_obj_get_style_width(contact_radio_values[i],0)){f=&mission_label_font;}
      lv_obj_set_style_text_font(contact_radio_values[i],f,0);lv_obj_set_y(contact_radio_values[i],452-f->line_height+f->base_line);lv_obj_set_height(contact_radio_values[i],f->line_height);
    }
    if(wsjtx_profile_buffer&&strcmp(wsjtx_profile_rendered_call,result.callsign))render_contact_flag(result.callbook_valid?result.callbook_country:NULL);
    if (image_matches) {
        (void)render_contact_profile(&image_info,
            result.callbook_valid ? result.callbook_country : NULL);
    } else if(!wsjtx_profile_buffer || strcmp(wsjtx_profile_rendered_call,result.callsign)) {
        /* A brief image-info mutex miss must not clear this person's photo. */
        render_contact_flag(result.callbook_valid ? result.callbook_country : NULL);
    }
    if(wsjtx_flag_caption){label_update_if_changed(wsjtx_flag_caption,result.callbook_valid?(result.callbook_image_url[0]?"Profile photo pending / unavailable":"No profile photo provided"):"Waiting for profile photo");lv_obj_center(wsjtx_flag_caption);}
}

static void create_dashboard(lv_event_t *event)
{
    navigation_current=NAV_WEATHER;
    (void)event;
    if(!app_state.setup_complete) {
        app_state.setup_complete=true;
        ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
    }
    prepare_screen();stability_diagnostics_set_ui_page(UI_PAGE_WEATHER);
    weather_observatory_create(&weather_view,app_state.location_name,app_state.use_fahrenheit,
        show_main_menu,create_settings_screen,create_hourly_weather_screen,show_weather_alert);
    weather_source_label=weather_view.source;weather_status_lamp=weather_view.lamp;
    weather_temperature_label=weather_view.temperature;weather_condition_label=weather_view.condition;
    weather_wind_label=weather_view.wind;weather_gust_label=weather_view.gust;
    weather_humidity_label=weather_view.humidity;weather_aqi_label=weather_view.aqi;
    weather_aqi_caption=weather_view.category;weather_forecast_label=weather_view.forecast[0];
    weather_tomorrow_label=weather_view.forecast[1];weather_alert_label=weather_view.alerts;
    weather_current_icon=weather_view.icons[0];weather_today_icon=weather_view.icons[1];weather_tomorrow_icon=weather_view.icons[2];
    weather_local_clock_label=weather_view.local;weather_date_label=weather_view.date;weather_utc_clock_label=weather_view.utc;
}

static void show_weather_alert(lv_event_t *event)
{
    (void)event;
    weather_result_t result;
    if (!weather_service_copy_latest(&result) || !result.snapshot.alert_count) return;
    const weather_snapshot_t *weather = &result.snapshot;
    lv_obj_t *scrim = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(scrim); lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(scrim, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_70, 0);
    lv_obj_t *card = lv_obj_create(scrim); lv_obj_set_size(card, 940, 500);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0); style_card(card);
    lv_obj_set_style_border_width(card,1,0);lv_obj_set_style_border_color(card,lv_color_hex(0x00BFFF),0);
    lv_obj_set_style_bg_color(card,lv_color_hex(0x071B2C),0);ui_theme_panel(card,19);
    ui_theme_adopt_panel(card);
    add_label(card,result.status==WEATHER_CACHED?"CACHED WEATHER ALERT":"WEATHER ALERT", &lv_font_montserrat_16, 0xFF6B6B);
    ui_theme_adopt_panel(card);
    lv_obj_t *title = add_label(card, weather->alert, &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(title,0,38);lv_obj_set_size(title,840,66);lv_label_set_long_mode(title,LV_LABEL_LONG_WRAP);
    char metadata[180];
    snprintf(metadata, sizeof(metadata), "SEVERITY  %s     URGENCY  %s     EXPIRES  %.32s",
             weather->alert_severity[0] ? weather->alert_severity : "UNKNOWN",
             weather->alert_urgency[0] ? weather->alert_urgency : "UNKNOWN",
             weather->alert_expires[0] ? weather->alert_expires : "NOT PROVIDED");
    ui_theme_adopt_panel(card);
    lv_obj_t *meta = add_label(card, metadata, &lv_font_montserrat_16, 0xFFB84D);
    lv_obj_set_pos(meta,0,110);lv_obj_set_size(meta,900,52);lv_label_set_long_mode(meta,LV_LABEL_LONG_WRAP);
    char details[950];
    snprintf(details, sizeof(details), "%s%s%s",
             weather->alert_description[0] ? weather->alert_description : "No description provided.",
             weather->alert_instruction[0] ? "\n\nWHAT TO DO\n" : "",
             weather->alert_instruction);
    lv_obj_t *scroll = lv_obj_create(card);
    lv_obj_set_size(scroll, 900, 280); lv_obj_set_pos(scroll, 0, 166);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(scroll, 0, 0);
    lv_obj_set_style_pad_all(scroll, 0, 0);
    lv_obj_t *copy = add_label(scroll, details, &lv_font_montserrat_16, 0xB8C9DA);
    lv_obj_set_width(copy, 876); lv_obj_set_pos(copy, 0, 0);
    lv_obj_set_style_text_line_space(copy, 5, 0);
    add_modal_close(card, close_vessel_details);
}

static void create_hourly_weather_screen(lv_event_t *event)
{
    (void)event;weather_result_t result;
    bool copied=weather_service_copy_latest(&result);
    bool has_weather=copied&&(result.status==WEATHER_CURRENT||result.status==WEATHER_CACHED)&&result.snapshot.hourly_count>0;
    char source[100]="NWS / UPDATING\nLOCAL TIMES";
    if(copied&&result.status==WEATHER_CACHED) {
        char cached[72];format_cached_source("NWS",result.snapshot.fetched_at_utc,cached,sizeof(cached));
        const char *stamp=strstr(cached,"CACHED - ");
        if(stamp)snprintf(source,sizeof(source),"NWS / CACHED\n%s\nLOCAL TIMES",stamp+9);
        else snprintf(source,sizeof(source),"%s\nLOCAL TIMES",cached);
    }else if(copied&&result.status==WEATHER_CURRENT)strlcpy(source,"NWS / FORECAST\nLOCAL TIMES",sizeof(source));
    else if(copied&&result.status==WEATHER_ERROR)strlcpy(source,"NWS / UNAVAILABLE\nLOCAL TIMES",sizeof(source));
    prepare_screen();
    forecast_observatory_create(has_weather?&result.snapshot:NULL,app_state.use_fahrenheit,
        app_state.location_name,source,show_main_menu,create_settings_screen,create_dashboard);
}

static lv_obj_t *add_settings_action(const char *title, const char *detail,
                                     int column, int row, lv_event_cb_t callback)
{
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_set_size(button, 466, 94);
    lv_obj_set_pos(button, column * 492, 112 + row * 104);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x15243A), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x1D3855), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(0x29415F), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_radius(button, 18, 0);
    uint32_t accent = UI_ACCENT_BLUE;
    lv_obj_t *rail = lv_obj_create(button); lv_obj_remove_style_all(rail);
    lv_obj_set_size(rail, 5, 62); lv_obj_align(rail, LV_ALIGN_LEFT_MID, -10, 0);
    lv_obj_set_style_bg_color(rail, lv_color_hex(accent), 0);
    lv_obj_set_style_bg_opa(rail, LV_OPA_COVER, 0); lv_obj_set_style_radius(rail, 3, 0);
    ui_theme_adopt_control(button);
    lv_obj_t *heading = add_label(button, title, &lv_font_montserrat_20, 0xF5F9FF);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 5, 0);
    ui_theme_adopt_control(button);
    lv_obj_t *copy = add_label(button, detail, &lv_font_montserrat_14, 0x91A4BC);
    lv_obj_set_width(copy, 402); lv_obj_align(copy, LV_ALIGN_BOTTOM_LEFT, 5, 0);
    ui_theme_adopt_control(button);
    lv_obj_t *arrow = add_label(button, LV_SYMBOL_RIGHT, &lv_font_montserrat_16, accent);
    lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, 2, 0);
    lv_obj_add_event_cb(button, callback, LV_EVENT_PRESSED, NULL);
    return button;
}

static void maritime_alert_setting_changed(lv_event_t *event)
{
    lv_obj_t *control = lv_event_get_target_obj(event);
    uintptr_t setting = (uintptr_t)lv_event_get_user_data(event);
    bool enabled = lv_obj_has_state(control, LV_STATE_CHECKED);
    if (setting == 0) app_state.maritime_alerts_enabled = enabled;
    else app_state.maritime_horn_enabled = enabled;
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
}

static void speaker_volume_changed(lv_event_t *event)
{
    lv_obj_t *slider = lv_event_get_target_obj(event);
    int volume = lv_slider_get_value(slider);
    app_state.speaker_volume = (uint8_t)volume;
    audio_alert_set_volume(app_state.speaker_volume);
    lv_obj_t *value_label = lv_event_get_user_data(event);
    if (value_label) {
        char text[16];
        snprintf(text, sizeof(text), "%d%%", volume);
        lv_label_set_text(value_label, text);
    }
    if (lv_event_get_code(event) == LV_EVENT_RELEASED)
        ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
}

static void show_maritime_alert_settings(lv_event_t *event)
{(void)event;settings_open(SET_ALERTS);}


static void change_wifi(lv_event_t *event)
{(void)event;settings_open(SET_WIFI);}


static void show_firmware_info(lv_event_t *event)
{(void)event;settings_open(SET_DEVICE);}


static void show_gateway_status(lv_event_t *event)
{
    (void)event;
    /* maritime_result_t contains the full vessel, fleet and passage snapshots.
     * Keep it off LVGL's event-task stack; that stack is intentionally small. */
    bool available = maritime_service_copy_latest(&maritime_latest_result) &&
        (maritime_latest_result.status == MARITIME_CURRENT ||
         maritime_latest_result.status == MARITIME_CACHED);
    prepare_screen(); add_header("SETTINGS  /  MARITIME GATEWAY");
    add_screen_close(create_settings_screen);
    const maritime_snapshot_t *snapshot = available ? &maritime_latest_result.snapshot : NULL;
    char active[24], database[24], state[24];
    snprintf(active, sizeof(active), "%lu", snapshot ? (unsigned long)snapshot->gateway.active_vessels : 0UL);
    if (snapshot && snapshot->gateway.database_bytes >= 1048576)
        snprintf(database, sizeof(database), "%.1f MB", snapshot->gateway.database_bytes / 1048576.0);
    else snprintf(database, sizeof(database), "%.0f KB",
                  snapshot ? snapshot->gateway.database_bytes / 1024.0 : 0.0);
    strlcpy(state, snapshot && snapshot->provider_connected ? "AIS LIVE" :
                    (available ? "RECONNECTING" : "OFFLINE"), sizeof(state));
    maritime_card("FEED STATE", state, available ? "Gateway responding" : "No cached response",
                  0, 86, 306);
    maritime_card("ACTIVE TARGETS", active, "Current in-memory AIS picture", 331, 86, 306);
    maritime_card("HISTORY DATABASE", database, "30-day rolling retention", 662, 86, 306);

    lv_obj_t *card = lv_obj_create(lv_screen_active()); lv_obj_set_size(card, 968, 260);
    lv_obj_set_pos(card, 0, 246); style_card(card);
    add_label(card, "GATEWAY TELEMETRY", &lv_font_montserrat_16, 0x67D7FF);
    char details[520];
    if (snapshot) {
        int64_t age = snapshot->generated_at_utc - snapshot->gateway.last_message_utc;
        if (age < 0) age = 0;
        snprintf(details, sizeof(details),
            "AIS MESSAGES THIS SESSION     %llu\n"
            "UNIQUE VESSELS STORED         %lu\n"
            "POSITION SAMPLES STORED       %lu\n"
            "CONFIRMED PASSAGE EVENTS      %lu\n"
            "LAST AIS MESSAGE              %lld SECONDS AGO\n\n"
            "Feed metrics refresh every 30 seconds. History is retained locally by the gateway.",
            (unsigned long long)snapshot->gateway.messages,
            (unsigned long)snapshot->gateway.stored_vessels,
            (unsigned long)snapshot->gateway.stored_sightings,
            (unsigned long)snapshot->gateway.stored_passages, (long long)age);
    } else strlcpy(details,
        "NO GATEWAY TELEMETRY AVAILABLE\n\nCheck Wi-Fi and confirm the maritime gateway is running.",
        sizeof(details));
    lv_obj_t *copy = add_label(card, details, &lv_font_montserrat_16,
                               available ? 0xB8C9DA : 0xFF6B6B);
    lv_obj_set_pos(copy, 0, 40); lv_obj_set_style_text_line_space(copy, 7, 0);
    lv_obj_t *refresh = lv_button_create(card); lv_obj_set_size(refresh, 150, 46);
    lv_obj_align(refresh, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_set_style_bg_color(refresh, lv_color_hex(0x176B87), 0);
    lv_obj_center(add_label(refresh, "REFRESH", &lv_font_montserrat_14, 0xFFFFFF));
    lv_obj_add_event_cb(refresh, show_gateway_status, LV_EVENT_PRESSED, NULL);
}

static void restart_after_ais_save(void *argument)
{
    (void)argument;
    vTaskDelay(pdMS_TO_TICKS(900));
    esp_restart();
}

static void save_ais_api_key(lv_event_t *event)
{
    (void)event;
    const char *key = ais_key_field && lv_obj_is_valid(ais_key_field) ?
        lv_textarea_get_text(ais_key_field) : "";
    esp_err_t result = maritime_service_set_api_key(key);
    if (result == ESP_OK) {
        lv_label_set_text(ais_key_status, "KEY SAVED  /  RESTARTING DIRECT AIS");
        lv_obj_set_style_text_color(ais_key_status, lv_color_hex(0x39D98A), 0);
        xTaskCreate(restart_after_ais_save, "ais_restart", 2048, NULL, 4, NULL);
    } else {
        lv_label_set_text(ais_key_status,
            "INVALID KEY  /  PASTE THE COMPLETE AISSTREAM KEY");
        lv_obj_set_style_text_color(ais_key_status, lv_color_hex(0xFF6B6B), 0);
    }
}

static void ais_key_text_changed(lv_event_t *event)
{
    (void)event;
    if (!ais_key_count || !lv_obj_is_valid(ais_key_count) ||
        !ais_key_field || !lv_obj_is_valid(ais_key_field)) return;
    char count[24];
    snprintf(count, sizeof(count), "%u / 40", (unsigned)strlen(lv_textarea_get_text(ais_key_field)));
    lv_label_set_text(ais_key_count, count);
}

static void toggle_ais_key_visibility(lv_event_t *event)
{
    (void)event;
    bool masked = lv_textarea_get_password_mode(ais_key_field);
    lv_textarea_set_password_mode(ais_key_field, !masked);
    lv_obj_t *button = lv_event_get_target_obj(event);
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (label) lv_label_set_text(label, masked ? "HIDE" : "SHOW");
}

static void show_ais_key_keyboard(lv_event_t *event)
{
    (void)event;
    if (ais_key_keyboard && lv_obj_is_valid(ais_key_keyboard)) {
        lv_obj_remove_flag(ais_key_keyboard, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(ais_key_keyboard);
    }
}

static void hide_ais_key_keyboard(lv_event_t *event)
{
    (void)event;
    if (ais_key_keyboard && lv_obj_is_valid(ais_key_keyboard))
        lv_obj_add_flag(ais_key_keyboard, LV_OBJ_FLAG_HIDDEN);
}

static void show_ais_provider_settings(lv_event_t *event)
{(void)event;settings_open(SET_AIS);}


static void storage_status_task(void *argument)
{
    (void)argument;
    sd_storage_status_t status;
    esp_err_t result = sd_storage_status(&status);
    char text[320];
    uint32_t color;
    if (result == ESP_OK && status.mounted) {
        double total_gb = status.capacity_bytes / 1000000000.0;
        double free_gb = status.free_bytes / 1000000000.0;
        snprintf(text, sizeof(text),
            "CARD READY  /  FAT FILESYSTEM\n\nCAPACITY     %.1f GB\nAVAILABLE    %.1f GB\nMOUNT POINT  /sdcard\n\nMissionControl can use this card for vessel media, charts,\ntrack history and resilient offline caches.",
            total_gb, free_gb);
        color = 0x39D98A;
    } else {
        snprintf(text, sizeof(text),
            "NO COMPATIBLE CARD MOUNTED\n\nInsert a FAT32 microSD card formatted with an MBR partition map,\nthen tap REFRESH. Cards are never formatted automatically.\n\nSTATUS  %s",
            esp_err_to_name(result));
        color = 0xFFB84D;
    }
    if (bsp_display_lock(2000)) {
        if (sd_status_label && lv_obj_is_valid(sd_status_label)) {
            lv_label_set_text(sd_status_label, text);
            lv_obj_set_style_text_color(sd_status_label, lv_color_hex(color), 0);
        }
        bsp_display_unlock();
    }
    vTaskDelete(NULL);
}

static void refresh_storage_status(lv_event_t *event)
{
    (void)event;
    if (sd_status_label && lv_obj_is_valid(sd_status_label)) {
        lv_label_set_text(sd_status_label, "CHECKING SD CARD...");
        lv_obj_set_style_text_color(sd_status_label, lv_color_hex(0xFFB84D), 0);
    }
    xTaskCreate(storage_status_task, "sd_status", 4096, NULL, 3, NULL);
}

static void show_storage_settings(lv_event_t *event)
{(void)event;settings_open(SET_STORAGE);}


static void sd_format_task(void *argument)
{
    (void)argument;
    esp_err_t result = sd_storage_format();
    if (bsp_display_lock(2000)) {
        if (sd_status_label && lv_obj_is_valid(sd_status_label)) {
            if (result == ESP_OK) {
                lv_label_set_text(sd_status_label,
                    "FORMAT COMPLETE\n\nFAT storage and MissionControl folders are ready.");
                lv_obj_set_style_text_color(sd_status_label, lv_color_hex(0x39D98A), 0);
            } else {
                char text[180];
                snprintf(text, sizeof(text),
                    "FORMAT FAILED  /  %s\n\nVerify the card is inserted and already has an MBR partition.",
                    esp_err_to_name(result));
                lv_label_set_text(sd_status_label, text);
                lv_obj_set_style_text_color(sd_status_label, lv_color_hex(0xFF6B6B), 0);
            }
        }
        bsp_display_unlock();
    }
    vTaskDelete(NULL);
}

static void start_sd_format(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    lv_obj_add_state(button, LV_STATE_DISABLED);
    lv_label_set_text(sd_status_label, "FORMATTING SD CARD...\nDO NOT REMOVE POWER OR THE CARD.");
    if (xTaskCreate(sd_format_task, "sd_format", 6144, NULL, 4, NULL) != pdPASS) {
        lv_obj_clear_state(button, LV_STATE_DISABLED);
        lv_label_set_text(sd_status_label, "COULD NOT START FORMAT TASK");
    }
}

static void confirm_sd_format(lv_event_t *event)
{
    (void)event;
    prepare_screen();
    add_header("SETTINGS  /  FORMAT SD CARD");
    add_screen_close(show_storage_settings);
    sd_status_label = add_label(lv_screen_active(),
        "ERASE ALL FILES ON THE MICROSD CARD?\n\nThis creates a fresh FAT filesystem and MissionControl folders.\nThis action cannot be undone.",
        &lv_font_montserrat_24, 0xF5F9FF);
    lv_obj_set_width(sd_status_label, 820);
    lv_obj_set_style_text_align(sd_status_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(sd_status_label, LV_ALIGN_CENTER, 0, -70);
    lv_obj_t *cancel = lv_button_create(lv_screen_active());
    lv_obj_set_size(cancel, 240, 64); lv_obj_align(cancel, LV_ALIGN_CENTER, -145, 100);
    lv_obj_set_style_bg_color(cancel, lv_color_hex(0x1D3855), 0);
    lv_obj_center(add_label(cancel, "CANCEL", &lv_font_montserrat_16, 0xFFFFFF));
    lv_obj_add_event_cb(cancel, show_storage_settings, LV_EVENT_PRESSED, NULL);
    lv_obj_t *erase = lv_button_create(lv_screen_active());
    lv_obj_set_size(erase, 240, 64); lv_obj_align(erase, LV_ALIGN_CENTER, 145, 100);
    lv_obj_set_style_bg_color(erase, lv_color_hex(0xD64545), 0);
    lv_obj_center(add_label(erase, "ERASE & FORMAT", &lv_font_montserrat_16, 0xFFFFFF));
    lv_obj_add_event_cb(erase, start_sd_format, LV_EVENT_PRESSED, NULL);
}

static void factory_reset_task(void *argument)
{
    (void)argument;
    esp_err_t result = app_state_clear_preferences();
    if (result == ESP_OK) result = initialize_wifi();
    if (result == ESP_OK) result = esp_wifi_restore();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Factory reset failed: %s", esp_err_to_name(result));
    } else {
        vTaskDelay(pdMS_TO_TICKS(500));
        esp_restart();
    }
    vTaskDelete(NULL);
}

static void start_factory_reset(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    lv_obj_add_state(button, LV_STATE_DISABLED);
    if (xTaskCreate(factory_reset_task, "factory_reset", 4096,
                    NULL, 5, NULL) != pdPASS) {
        lv_obj_clear_state(button, LV_STATE_DISABLED);
        ESP_LOGE(TAG, "Could not start factory reset task");
    }
}

static void confirm_factory_reset(lv_event_t *event)
{
    (void)event;
    prepare_screen();
    add_header("SETTINGS  /  FACTORY RESET");
    lv_obj_t *warning = add_label(lv_screen_active(),
        "Erase Wi-Fi, sports and team selections?\nThis cannot be undone.",
        &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_style_text_align(warning, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(warning, LV_ALIGN_CENTER, 0, -60);
    lv_obj_t *cancel = lv_button_create(lv_screen_active());
    lv_obj_set_size(cancel, 240, 64);
    lv_obj_align(cancel, LV_ALIGN_CENTER, -145, 70);
    lv_obj_set_style_bg_color(cancel, lv_color_hex(0x1D3855), 0);
    lv_obj_t *cancel_label = add_label(cancel, "CANCEL", &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(cancel_label);
    lv_obj_add_event_cb(cancel, create_settings_screen, LV_EVENT_PRESSED, NULL);
    lv_obj_t *erase = lv_button_create(lv_screen_active());
    lv_obj_set_size(erase, 240, 64);
    lv_obj_align(erase, LV_ALIGN_CENTER, 145, 70);
    lv_obj_set_style_bg_color(erase, lv_color_hex(0xD64545), 0);
    lv_obj_t *erase_label = add_label(erase, "ERASE EVERYTHING", &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(erase_label);
    lv_obj_add_event_cb(erase, start_factory_reset, LV_EVENT_PRESSED, NULL);
}

static void ham_keyboard_done(lv_event_t *event)
{
    (void)event;
    if (ham_callsign_keyboard && lv_obj_is_valid(ham_callsign_keyboard))
        lv_obj_add_flag(ham_callsign_keyboard, LV_OBJ_FLAG_HIDDEN);
}

static void ham_callsign_focus(lv_event_t *event)
{
    if (ham_callsign_keyboard && lv_obj_is_valid(ham_callsign_keyboard)) {
        lv_keyboard_set_textarea(ham_callsign_keyboard, lv_event_get_target_obj(event));
        lv_obj_clear_flag(ham_callsign_keyboard, LV_OBJ_FLAG_HIDDEN);
    }
}

static void save_ham_station(lv_event_t *event)
{
    (void)event;
    const char *callsign = ham_callsign_field && lv_obj_is_valid(ham_callsign_field) ?
        lv_textarea_get_text(ham_callsign_field) : "";
    const char *grid = ham_grid_field && lv_obj_is_valid(ham_grid_field) ?
        lv_textarea_get_text(ham_grid_field) : "";
    esp_err_t call_result = radio_spots_service_set_station_callsign(callsign);
    esp_err_t grid_result = radio_spots_service_set_station_grid(grid);
    if (call_result == ESP_OK && grid_result == ESP_OK) {
        lv_label_set_text(ham_callsign_status, grid[0] ?
            "STATION SAVED  /  MAIDENHEAD RF HOME" :
            "STATION SAVED  /  ZIP LOCATION FALLBACK");
        lv_obj_set_style_text_color(ham_callsign_status, lv_color_hex(0x39D98A), 0);
        radio_spots_service_start_signal_reach(callsign, app_state.latitude, app_state.longitude);
        if (aprs_service_start(callsign, app_state.latitude, app_state.longitude) == ESP_OK)
            aprs_started = true;
    } else {
        lv_label_set_text(ham_callsign_status, call_result != ESP_OK ?
            "ENTER A VALID CALLSIGN  /  LETTERS, NUMBERS, / OR -" :
            "ENTER A VALID 4 OR 6 CHARACTER MAIDENHEAD GRID");
        lv_obj_set_style_text_color(ham_callsign_status, lv_color_hex(0xFF6B6B), 0);
    }
}

static void show_ham_station_settings(lv_event_t *event)
{(void)event;settings_open(SET_STATION);}


static void contact_settings_keyboard_done(lv_event_t *event)
{
    (void)event;
    if (contact_settings_keyboard && lv_obj_is_valid(contact_settings_keyboard))
        lv_obj_add_flag(contact_settings_keyboard, LV_OBJ_FLAG_HIDDEN);
}

static void contact_settings_focus(lv_event_t *event)
{
    if (!contact_settings_keyboard || !lv_obj_is_valid(contact_settings_keyboard)) return;
    lv_keyboard_set_textarea(contact_settings_keyboard, lv_event_get_target_obj(event));
    lv_obj_clear_flag(contact_settings_keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(contact_settings_keyboard);
}

static void save_contact_lookup_settings(lv_event_t *event)
{
    (void)event;
    const char *address = lv_textarea_get_text(contact_group_field);
    unsigned long port_value = strtoul(lv_textarea_get_text(contact_port_field), NULL, 10);
    char provider[12];
    lv_dropdown_get_selected_str(contact_provider_dropdown, provider, sizeof(provider));
    if (!strcmp(provider, "NONE")) provider[0] = 0;
    const char *username = lv_textarea_get_text(contact_username_field);
    const char *entered_password = lv_textarea_get_text(contact_password_field);
    char saved_provider[12] = {0}, saved_user[48] = {0}, saved_password[64] = {0};
    wsjtx_service_get_callbook(saved_provider, sizeof(saved_provider), saved_user, sizeof(saved_user),
                               saved_password, sizeof(saved_password));
    const char *password = entered_password[0] ? entered_password : saved_password;
    esp_err_t listener_result = port_value <= UINT16_MAX ?
        wsjtx_service_set_listener(address, (uint16_t)port_value) : ESP_ERR_INVALID_ARG;
    esp_err_t callbook_result = listener_result == ESP_OK ?
        wsjtx_service_set_callbook(provider, username, password) : listener_result;
    if (listener_result == ESP_OK && callbook_result == ESP_OK) {
        lv_label_set_text(contact_settings_status,
            "CONTACT LOOKUP SAVED  /  LISTENER REJOINING WITHIN TWO SECONDS");
        lv_obj_set_style_text_color(contact_settings_status, lv_color_hex(0x39D98A), 0);
        lv_textarea_set_text(contact_password_field, "");
        lv_textarea_set_placeholder_text(contact_password_field,
            provider[0] ? "PASSWORD SAVED  /  TYPE TO REPLACE" : "PASSWORD");
    } else {
        lv_label_set_text(contact_settings_status,
            listener_result != ESP_OK ?
            "ENTER A VALID MULTICAST GROUP (224-239.x.x.x) AND UDP PORT" :
            "SELECT A PROVIDER AND ENTER BOTH USERNAME AND PASSWORD");
        lv_obj_set_style_text_color(contact_settings_status, lv_color_hex(0xFF6B6B), 0);
    }
}

static void show_contact_lookup_settings(lv_event_t *event)
{(void)event;settings_open(SET_CONTACT);}


static void create_settings_screen(lv_event_t *event)
{(void)event;settings_open(SET_WIFI);}


typedef struct {
    char postal_code[APP_POSTAL_CODE_LENGTH];
    bool use_fahrenheit;
} location_request_t;

static void location_lookup_task(void *argument)
{
    location_request_t request = *(location_request_t *)argument;
    free(argument);
    char name[APP_LOCATION_NAME_LENGTH] = {0};
    double latitude = 0, longitude = 0;
    esp_err_t result = weather_service_lookup_zip(request.postal_code, name,
                                                   sizeof(name), &latitude, &longitude);
    if (result == ESP_OK) {
        strlcpy(app_state.postal_code, request.postal_code, sizeof(app_state.postal_code));
        strlcpy(app_state.location_name, name, sizeof(app_state.location_name));
        app_state.latitude = latitude;
        app_state.longitude = longitude;
        app_state.use_fahrenheit = request.use_fahrenheit;
        result = app_state_save(&app_state);
        if (result == ESP_OK) {
            weather_service_set_location(latitude, longitude);
            pota_service_set_location(latitude, longitude);
            satellite_service_set_location(latitude, longitude);
            radio_spots_service_set_location(latitude, longitude);
            wsjtx_service_set_location(latitude, longitude);
        }
    }
    if (bsp_display_lock(2000)) {
        if (location_status_label && lv_obj_is_valid(location_status_label)) {
            if (result == ESP_OK) {
                lv_label_set_text(location_status_label, "LOCATION SAVED");
                lv_obj_set_style_text_color(location_status_label, lv_color_hex(0x39D98A), 0);
            } else {
                lv_label_set_text(location_status_label,
                    "ZIP NOT FOUND OR SERVICE UNAVAILABLE  /  TRY AGAIN");
                lv_obj_set_style_text_color(location_status_label, lv_color_hex(0xFF6B6B), 0);
            }
        }
        bsp_display_unlock();
    }
    vTaskDelete(NULL);
}

static void save_location(lv_event_t *event)
{
    (void)event;
    const char *postal_code = lv_textarea_get_text(location_zip_field);
    if (strlen(postal_code) != 5 || strspn(postal_code, "0123456789") != 5) {
        lv_label_set_text(location_status_label, "ENTER A FIVE-DIGIT US ZIP CODE");
        lv_obj_set_style_text_color(location_status_label, lv_color_hex(0xFF6B6B), 0);
        return;
    }
    location_request_t *request = malloc(sizeof(*request));
    if (!request) return;
    strlcpy(request->postal_code, postal_code, sizeof(request->postal_code));
    request->use_fahrenheit = lv_dropdown_get_selected(location_unit_dropdown) == 0;
    lv_label_set_text(location_status_label, "LOOKING UP LOCATION...");
    lv_obj_set_style_text_color(location_status_label, lv_color_hex(0xFFB84D), 0);
    if (xTaskCreate(location_lookup_task, "zip_lookup", 12288, request, 4, NULL) != pdPASS) {
        free(request);
        lv_label_set_text(location_status_label, "COULD NOT START LOCATION LOOKUP");
    }
}

static void zip_key_pressed(lv_event_t *event)
{
    const char *key = lv_event_get_user_data(event);
    if (!location_zip_field || !key) return;
    if (!strcmp(key, "DEL")) {
        lv_textarea_delete_char(location_zip_field);
    } else if (!strcmp(key, "CLR")) {
        lv_textarea_set_text(location_zip_field, "");
    } else if (strlen(lv_textarea_get_text(location_zip_field)) < 5) {
        lv_textarea_add_text(location_zip_field, key);
    }
}

static lv_obj_t *add_zip_key(lv_obj_t *parent, const char *text, int column, int row)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, 92, 50);
    lv_obj_set_pos(button, column * 102, 162 + row * 58);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x1D3855), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x27618A), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(0x3D6688), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    ui_theme_adopt_control(button);
    lv_obj_center(add_label(button, text, &lv_font_montserrat_20, 0xF5F9FF));
    lv_obj_add_event_cb(button, zip_key_pressed, LV_EVENT_PRESSED, (void *)text);
    return button;
}

static void show_location_info(lv_event_t *event)
{(void)event;settings_open(SET_LOCATION);}


static void create_connected_screen(void)
{
    prepare_screen();
    add_header("WI-FI COMPLETE");
    lv_obj_t *card = lv_obj_create(lv_screen_active());
    lv_obj_set_size(card, 800, 390);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 14);
    style_card(card);
    lv_obj_set_style_border_color(card, lv_color_hex(0x39D98A), 0);
    ui_theme_adopt_panel(card);
    lv_obj_t *success = add_label(card, "CONNECTED",
                                  &lv_font_montserrat_20, 0x39D98A);
    lv_obj_align(success, LV_ALIGN_TOP_MID, 0, 22);
    ui_theme_adopt_panel(card);
    lv_obj_t *headline = add_label(card, "You're online.",
                                   &lv_font_montserrat_32, 0xF5F9FF);
    lv_obj_align(headline, LV_ALIGN_TOP_MID, 0, 74);
    char details[160];
    snprintf(details, sizeof(details), "%s\nIP address: %s",
             selected_ssid, assigned_ip);
    ui_theme_adopt_panel(card);
    lv_obj_t *detail = add_label(card, details, &lv_font_montserrat_20, 0xB8C9DA);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(detail, LV_ALIGN_CENTER, 0, 22);
    lv_obj_t *button = lv_button_create(card);
    lv_obj_set_size(button, 330, 62);
    lv_obj_align(button, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xFF6B35), 0);
    lv_obj_set_style_radius(button, 18, 0);
    lv_obj_t *next = add_label(button, "OPEN MISSIONCONTROL  >",
                               &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(next);
    lv_obj_add_event_cb(button, create_mission_dashboard, LV_EVENT_PRESSED, NULL);
}

static void show_connection_result(bool connected)
{
    if (!bsp_display_lock(1000)) return;
    if (connected) {
        create_connected_screen();
    } else {
        lv_label_set_text(wifi_status_label,
                          "Couldn't connect. Check the password and try again.");
        lv_obj_set_style_text_color(wifi_status_label, lv_color_hex(0xFF6B6B), 0);
    }
    bsp_display_unlock();
}

static void start_background_services_task(void *argument)
{
    (void)argument;
    /* Warm every module without making the operator visit each page.  The
     * providers still pass through network_gate, so only one TLS workload is
     * active on the ESP32-C6 transport at a time. Deliberate staging prevents
     * startup cache reads and TLS setup from exhausting the SDIO/DMA pool. */
    vTaskDelay(pdMS_TO_TICKS(10000));
    request_aircraft_start();
    vTaskDelay(pdMS_TO_TICKS(35000));
    if (!satellite_started &&
        satellite_service_start(app_state.latitude, app_state.longitude) == ESP_OK)
        satellite_started = true;
    vTaskDelay(pdMS_TO_TICKS(45000));
    if (solar_service_start() == ESP_OK) solar_started = true;
    pota_service_background_deadline(esp_timer_get_time()/1000 + 30000);
    vTaskDelay(pdMS_TO_TICKS(30000));
    if (
        pota_service_start(app_state.latitude, app_state.longitude) == ESP_OK)
        pota_started = true;
    radio_spots_service_background_deadline(esp_timer_get_time()/1000 + 30000);
    vTaskDelay(pdMS_TO_TICKS(30000));
    if (
        radio_spots_service_start(app_state.latitude, app_state.longitude) == ESP_OK)
        radio_spots_started = true;
    char station[20];
    if (radio_spots_service_get_station_callsign(station, sizeof(station)))
        radio_spots_service_start_signal_reach(station, app_state.latitude, app_state.longitude);
    ESP_LOGI(TAG, "Background data services warmed; slow feeds now run as one-shot jobs");

    unsigned elapsed_seconds = 0;
    while (true) {
        /* Publish the launch plan from this scheduler, not from UI constants
         * or the Spotting adapter's local cache scans. Request cadence is unchanged. */
        uint64_t sampled_ms = esp_timer_get_time()/1000;
        radio_spots_service_background_deadline(sampled_ms + (600 - elapsed_seconds % 600)*1000ULL);
        pota_service_background_deadline(sampled_ms + (900 - elapsed_seconds % 900)*1000ULL);
        vTaskDelay(pdMS_TO_TICKS(30000));
        elapsed_seconds += 30;
        /* Solar owns a monotonic 30-minute success / 90-second failure budget.
         * Polling admission lets failures retry without duplicate warm-up pulls. */
        solar_service_start();
        qrz_service_config_t qrz_config={0};
        if(qrz_service_get_config(&qrz_config)&&qrz_config.api_key_saved)qrz_service_start();
        char callsign[20]={0};
        if (radio_spots_service_get_station_callsign(callsign, sizeof(callsign)))
            radio_spots_service_start_signal_reach(callsign, app_state.latitude, app_state.longitude);
        if(callsign[0]&&qrz_config.api_key_saved)pota_metadata_schedule(callsign);
        if(callsign[0])pota_account_schedule(callsign);
        if (elapsed_seconds % 600 == 0) {
            radio_spots_service_start(app_state.latitude, app_state.longitude);
        }
        if (elapsed_seconds % 900 == 0)
            pota_service_start(app_state.latitude, app_state.longitude);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    (void)arg;
    if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        spotting_service_wifi_ready(true);
        ip_event_got_ip_t *event = event_data;
        snprintf(assigned_ip, sizeof(assigned_ip), IPSTR,
                 IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
        connection_pending = false;
        if (!time_sync_started) {
            esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("time.cloudflare.com");
            esp_err_t sntp_result = esp_netif_sntp_init(&sntp);
            if (sntp_result == ESP_OK || sntp_result == ESP_ERR_INVALID_STATE)
                time_sync_started = true;
            else ESP_LOGW(TAG, "Could not start network time: %s",
                          esp_err_to_name(sntp_result));
        }
        if (!weather_started) {
            esp_err_t weather_result = weather_service_start(
                app_state.latitude, app_state.longitude);
            if (weather_result == ESP_OK) weather_started = true;
            else ESP_LOGW(TAG, "Could not start weather service: %s",
                          esp_err_to_name(weather_result));
        }
        if (!maritime_started) {
            esp_err_t maritime_result = maritime_service_start(CONFIG_MARITIME_FEED_URL);
            if (maritime_result == ESP_OK) maritime_started = true;
            else ESP_LOGW(TAG, "Could not start maritime service: %s",
                          esp_err_to_name(maritime_result));
        }
        if (!wsjtx_started) {
            esp_err_t wsjtx_result = wsjtx_service_start(app_state.latitude, app_state.longitude);
            if (wsjtx_result == ESP_OK) wsjtx_started = true;
            else ESP_LOGW(TAG, "Could not start WSJT-X listener: %s",
                          esp_err_to_name(wsjtx_result));
        }
#ifdef MC_POTA_CONNECTION_PROBE
        pota_account_start_network_probe();
#endif
        if (!background_services_task_started) {
            background_services_task_started =
                xTaskCreateWithCaps(start_background_services_task, "service_warmup",
                                    4096, NULL, 2, NULL,
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
            if (!background_services_task_started)
                ESP_LOGW(TAG, "Could not schedule background data services");
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        spotting_service_wifi_ready(false);
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
        if (connection_pending) xEventGroupSetBits(wifi_events, WIFI_FAILED_BIT);
    }
}

static esp_err_t initialize_wifi(void)
{
    if (wifi_initialized) return ESP_OK;
    wifi_events = xEventGroupCreate();
    if (!wifi_events) return ESP_ERR_NO_MEM;
    esp_err_t result = esp_netif_init();
    if (result != ESP_OK) return result;
    result = esp_event_loop_create_default();
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) return result;
    if (!esp_netif_create_default_wifi_sta()) return ESP_FAIL;
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    if ((result = esp_wifi_init(&cfg)) != ESP_OK) return result;
    if ((result = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
            wifi_event_handler, NULL)) != ESP_OK) return result;
    if ((result = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
            wifi_event_handler, NULL)) != ESP_OK) return result;
    if ((result = esp_wifi_set_storage(WIFI_STORAGE_FLASH)) != ESP_OK) return result;
    if ((result = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) return result;
    if ((result = esp_wifi_start()) != ESP_OK) return result;
    wifi_initialized = true;
    return ESP_OK;
}

static void connect_task(void *argument)
{
    (void)argument;
    wifi_config_t config = {0};
    strlcpy((char *)config.sta.ssid, selected_ssid, sizeof(config.sta.ssid));
    strlcpy((char *)config.sta.password, selected_password, sizeof(config.sta.password));
    config.sta.threshold.authmode = strlen(selected_password) == 0
        ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    connection_pending = false;
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(100));
    xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT | WIFI_FAILED_BIT);
    esp_err_t result = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (result == ESP_OK) {
        connection_pending = true;
        result = esp_wifi_connect();
    }
    bool connected = false;
    if (result == ESP_OK) {
        EventBits_t bits = xEventGroupWaitBits(wifi_events,
            WIFI_CONNECTED_BIT | WIFI_FAILED_BIT, pdTRUE, pdFALSE,
            pdMS_TO_TICKS(20000));
        connected = (bits & WIFI_CONNECTED_BIT) != 0;
    }
    connection_pending = false;
    if (connected) {
        app_state.wifi_ready = true;
        ESP_ERROR_CHECK_WITHOUT_ABORT(app_state_save(&app_state));
        ESP_LOGI(TAG, "Connected to %s with IP %s", selected_ssid, assigned_ip);
    } else {
        ESP_LOGW(TAG, "Connection to %s failed", selected_ssid);
    }
    show_connection_result(connected);
    vTaskDelete(NULL);
}

static void connect_pressed(lv_event_t *event)
{
    (void)event;
    strlcpy(selected_password, lv_textarea_get_text(password_field),
            sizeof(selected_password));
    lv_label_set_text(wifi_status_label, "Connecting...");
    lv_obj_set_style_text_color(wifi_status_label, lv_color_hex(0xFFB84D), 0);
    xTaskCreate(connect_task, "wifi_connect", 6144, NULL, 5, NULL);
}

static void back_to_networks(lv_event_t *event)
{
    (void)event;
    selected_ssid[0] = '\0';
    selected_password[0] = '\0';
    render_networks();
}

static void create_password_screen(lv_event_t *event)
{
    wifi_ap_record_t *record = lv_event_get_user_data(event);
    strlcpy(selected_ssid, (const char *)record->ssid, sizeof(selected_ssid));
    selected_password[0] = '\0';
    prepare_screen();
    add_header("STEP 1 OF 3  /  WI-FI");
    lv_obj_t *back = lv_button_create(lv_screen_active());
    lv_obj_set_size(back, 185, 48);
    lv_obj_set_pos(back, 0, 48);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x29415F), 0);
    lv_obj_set_style_radius(back, 14, 0);
    lv_obj_t *back_text = add_label(back, "<  NETWORKS",
                                    &lv_font_montserrat_16, 0xFFFFFF);
    lv_obj_center(back_text);
    lv_obj_add_event_cb(back, back_to_networks, LV_EVENT_PRESSED, NULL);
    if (app_state.setup_complete) add_screen_close(cancel_wifi_change);
    char title[100];
    snprintf(title, sizeof(title), "Connect to %s", selected_ssid);
    lv_obj_t *heading = add_label(lv_screen_active(), title,
                                  &lv_font_montserrat_28, 0xF5F9FF);
    lv_obj_set_pos(heading, 210, 58);
    password_field = lv_textarea_create(lv_screen_active());
    lv_obj_set_size(password_field, 690, 64);
    lv_obj_set_pos(password_field, 0, 105);
    lv_textarea_set_one_line(password_field, true);
    lv_textarea_set_password_mode(password_field, true);
    lv_textarea_set_placeholder_text(password_field, "Wi-Fi password");
    lv_obj_set_style_text_font(password_field, &lv_font_montserrat_20, 0);
    lv_obj_t *button = lv_button_create(lv_screen_active());
    lv_obj_set_size(button, 245, 64);
    lv_obj_set_pos(button, 715, 105);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xFF6B35), 0);
    lv_obj_set_style_radius(button, 16, 0);
    lv_obj_t *button_text = add_label(button, "CONNECT", &lv_font_montserrat_20,
                                      0xFFFFFF);
    lv_obj_center(button_text);
    lv_obj_add_event_cb(button, connect_pressed, LV_EVENT_PRESSED, NULL);
    wifi_status_label = add_label(lv_screen_active(),
        record->authmode == WIFI_AUTH_OPEN
            ? "Open network - no password is required"
            : "Enter the network password, then tap Connect",
        &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_set_pos(wifi_status_label, 4, 178);
    lv_obj_t *keyboard = lv_keyboard_create(lv_screen_active());
    lv_obj_set_size(keyboard, 968, 340);
    lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_textarea(keyboard, password_field);
}

static const char *security_text(wifi_auth_mode_t authmode)
{
    return authmode == WIFI_AUTH_OPEN ? "OPEN" : "SECURED";
}

static void render_networks(void)
{
    prepare_screen();
    add_header("STEP 1 OF 3  /  WI-FI");
    lv_obj_t *heading = add_label(lv_screen_active(), "Choose your network",
                                  &lv_font_montserrat_32, 0xF5F9FF);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 4, 55);
    if (app_state.setup_complete) add_screen_close(cancel_wifi_change);
    lv_obj_t *sub = add_label(lv_screen_active(),
        "MissionControl needs internet access for weather and live information.",
        &lv_font_montserrat_16, 0x91A4BC);
    lv_obj_align(sub, LV_ALIGN_TOP_LEFT, 4, 103);
    if (ap_count == 0) {
        lv_obj_t *none = add_label(lv_screen_active(),
            "No networks found. Restart the panel to scan again.",
            &lv_font_montserrat_20, 0xFFB84D);
        lv_obj_align(none, LV_ALIGN_CENTER, 0, 20);
        return;
    }
    for (uint16_t i = 0; i < ap_count; ++i) {
        lv_obj_t *button = lv_button_create(lv_screen_active());
        int column = i % 2;
        int row = i / 2;
        lv_obj_set_size(button, 466, 88);
        lv_obj_set_pos(button, column * 492, 145 + row * 100);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x15243A), 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x1D3855), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(button, lv_color_hex(0x29415F), 0);
        lv_obj_set_style_border_width(button, 1, 0);
        lv_obj_set_style_radius(button, 14, 0);
        lv_obj_add_event_cb(button, create_password_screen, LV_EVENT_PRESSED,
                            &ap_records[i]);
        char line[96];
        snprintf(line, sizeof(line), "%s\n%d dBm  |  %s",
                 ap_records[i].ssid, ap_records[i].rssi,
                 security_text(ap_records[i].authmode));
        ui_theme_adopt_control(button);
        lv_obj_t *label = add_label(button, line, &lv_font_montserrat_16, 0xF5F9FF);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 8, 0);
        lv_obj_set_style_text_line_space(label, 7, 0);
    }
}

static void wifi_scan_task(void *argument)
{
    (void)argument;
    esp_err_t result = initialize_wifi();
    if (result == ESP_OK) {
        wifi_scan_config_t scan_config = {
            .show_hidden = false,
            .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        };
        result = esp_wifi_scan_start(&scan_config, true);
    }
    ap_count = MAX_APS;
    if (result == ESP_OK) result = esp_wifi_scan_get_ap_records(&ap_count, ap_records);
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi scan failed: %s", esp_err_to_name(result));
        ap_count = 0;
    } else {
        ESP_LOGI(TAG, "Wi-Fi scan found %u visible networks", ap_count);
    }
    if (bsp_display_lock(1000)) {
        if (wifi_scan_screen_active) render_networks();
        bsp_display_unlock();
    }
    vTaskDelete(NULL);
}

static void begin_setup(lv_event_t *event)
{
    lv_obj_t *button_label = lv_event_get_user_data(event);
    if (setup_started) return;
    setup_started = true;
    wifi_scan_screen_active = true;
    lv_label_set_text(button_label, "SCANNING WI-FI...");
    lv_label_set_text(status_label, "TOUCH CONFIRMED  |  STARTING WI-FI");
    lv_obj_set_style_text_color(status_label, lv_color_hex(0x52D3FF), 0);
    ESP_LOGI(TAG, "Touch confirmed; scanning Wi-Fi");
    xTaskCreate(wifi_scan_task, "wifi_scan", 7168, NULL, 5, NULL);
}

static void create_welcome_screen(void)
{
    prepare_screen();
    add_header("FIRST BOOT");
    lv_obj_t *hero = lv_obj_create(lv_screen_active());
    lv_obj_set_size(hero, 968, 252);
    lv_obj_align(hero, LV_ALIGN_TOP_MID, 0, 48);
    style_card(hero);
    lv_obj_set_style_bg_color(hero, lv_color_hex(0x102D46), 0);
    lv_obj_set_style_border_color(hero, lv_color_hex(0x35BFF2), 0);
    ui_theme_adopt_panel(hero);
    lv_obj_t *eyebrow = add_label(hero, "YOUR WINDOW INTO THE MOVING WORLD.",
                                  &lv_font_montserrat_16, 0xFFB84D);
    lv_obj_align(eyebrow, LV_ALIGN_TOP_LEFT, 4, 3);
    ui_theme_adopt_panel(hero);
    lv_obj_t *headline = add_label(hero,
        "Weather and movement,\nbeautifully in view.",
        &lv_font_montserrat_32, 0xF5F9FF);
    lv_obj_align(headline, LV_ALIGN_LEFT_MID, 4, 4);
    lv_obj_set_style_text_line_space(headline, 8, 0);
    ui_theme_adopt_panel(hero);
    lv_obj_t *description = add_label(hero,
        "Weather  |  Aircraft  |  Ships  |  Trains\n"
        "Start with live conditions for your location",
        &lv_font_montserrat_16, 0xB8C9DA);
    lv_obj_align(description, LV_ALIGN_BOTTOM_LEFT, 4, -2);
    lv_obj_t *button = lv_button_create(hero);
    lv_obj_set_size(button, 238, 72);
    lv_obj_align(button, LV_ALIGN_RIGHT_MID, -4, 14);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xFF6B35), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0xE95724), LV_STATE_PRESSED);
    lv_obj_set_style_radius(button, 36, 0);
    lv_obj_t *button_label = add_label(button, "GET STARTED  >",
                                       &lv_font_montserrat_20, 0xFFFFFF);
    lv_obj_center(button_label);
    lv_obj_add_event_cb(button, begin_setup, LV_EVENT_PRESSED, button_label);
    const char *titles[] = {"LIVE WEATHER", "SEVERE ALERTS", "MOVING WORLD"};
    const char *copy[] = {
        "Conditions and forecasts\nfrom the National Weather Service.",
        "Important local warnings\ntake priority automatically.",
        "Aircraft, ships and trains\nwill join this modular dashboard."
    };
    const char *numbers[] = {"01", "02", "03"};
    for (int i = 0; i < 3; ++i) {
        lv_obj_t *card = lv_obj_create(lv_screen_active());
        lv_obj_set_size(card, 306, 172);
        lv_obj_set_pos(card, i * 331, 325);
        style_card(card);
        lv_obj_t *number = add_label(card, numbers[i], &lv_font_montserrat_16, 0x52D3FF);
        lv_obj_align(number, LV_ALIGN_TOP_RIGHT, 0, 0);
        lv_obj_t *title = add_label(card, titles[i], &lv_font_montserrat_20, 0xF5F9FF);
        lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 3);
        lv_obj_t *body = add_label(card, copy[i], &lv_font_montserrat_16, 0x91A4BC);
        lv_obj_align(body, LV_ALIGN_BOTTOM_LEFT, 0, -2);
    }
    status_label = add_label(lv_screen_active(),
        "DISPLAY ONLINE  |  TOUCH READY  |  REV 1.3",
        &lv_font_montserrat_16, 0x6F849D);
    lv_obj_align(status_label, LV_ALIGN_BOTTOM_MID, 0, 2);
}

static void confirm_ota_after_health_window(void *argument)
{
    (void)argument;
    /* Leave enough time for display/touch tasks and delayed faults to surface.
     * A crash or watchdog reset before this point lets the bootloader roll back. */
    vTaskDelay(pdMS_TO_TICKS(30000));
    esp_err_t result = ota_service_confirm_running_image();
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Could not confirm running OTA image: %s",
                 esp_err_to_name(result));
    }
    vTaskDelete(NULL);
}

static void refresh_dashboard_feed(lv_timer_t *timer)
{
    (void)timer;
    if (!dashboard_score_label || !dashboard_story_label || !dashboard_feed_label) return;
    feed_service_result_t result;
    if (!feed_service_copy_latest(&result)) return;
    const char *status = "PREVIEW DATA";
    uint32_t color = 0x6F849D;
    if (result.status == FEED_SERVICE_LOADING) status = "UPDATING...";
    else if (result.status == FEED_SERVICE_CURRENT) {
        status = "LIVE FEED";
        color = 0x39D98A;
    } else if (result.status == FEED_SERVICE_CACHED) {
        status = "CACHED / OFFLINE";
        color = 0xFFB84D;
    } else if (result.status == FEED_SERVICE_ERROR) {
        status = "FEED UNAVAILABLE";
        color = 0xFF6B6B;
    }
    lv_label_set_text(dashboard_feed_label, status);
    lv_obj_set_style_text_color(dashboard_feed_label, lv_color_hex(color), 0);
    if ((result.status != FEED_SERVICE_CURRENT && result.status != FEED_SERVICE_CACHED) ||
        result.snapshot.fetched_at_utc == displayed_feed_time ||
        result.snapshot.game_count == 0 || result.snapshot.story_count == 0) return;
    sports_view_decision_t previous = sports_data_choose_view(
        &sports_snapshot, sports_snapshot.fetched_at_utc,
        result.status == FEED_SERVICE_CURRENT);
    sports_snapshot = result.snapshot;
    displayed_feed_time = sports_snapshot.fetched_at_utc;
    sports_view_decision_t decision = sports_data_choose_view(
        &sports_snapshot, sports_snapshot.fetched_at_utc,
        result.status == FEED_SERVICE_CURRENT);
    size_t next_index = decision.primary_game_index != SIZE_MAX
        ? decision.primary_game_index : 0;
    if (decision.mode != previous.mode || decision.mode != rendered_view_mode ||
        sports_snapshot.game_count != rendered_game_count ||
        sports_snapshot.games[next_index].status != rendered_game_status) {
        create_dashboard(NULL);
        return;
    }
    const sports_game_t *game = &sports_snapshot.games[next_index];
    char score[128];
    snprintf(score, sizeof(score), "%s  %d     %s     %d  %s",
             game->home_team, game->home_score, game->clock,
             game->away_score, game->away_team);
    lv_label_set_text(dashboard_score_label, score);
    lv_label_set_text(dashboard_story_label, sports_snapshot.stories[0].headline);
}

static void refresh_weather_dashboard(lv_timer_t *timer)
{
    (void)timer;
    if (!weather_temperature_label || !weather_source_label) return;
    time_t now=time(NULL);
    if(now>1704067200&&weather_local_clock_label){
        struct tm local,utc;localtime_r(&now,&local);gmtime_r(&now,&utc);
        int offset=local.tm_isdst>0?-4:-5;char sunrise[16],sunset[16];
        format_hour(solar_event_hour(local.tm_yday+1,app_state.latitude,app_state.longitude,true,offset),sunrise,sizeof(sunrise));
        format_hour(solar_event_hour(local.tm_yday+1,app_state.latitude,app_state.longitude,false,offset),sunset,sizeof(sunset));
        weather_observatory_time(&weather_view,&local,&utc,sunrise,sunset,moon_phase_name(now));
    }
    weather_result_t result;
    if(!weather_service_copy_latest(&result))return;
    const char *source="NWS • Waiting";char source_buffer[96];uint32_t color=WX_SECONDARY;
    if(result.status==WEATHER_LOADING){source="NWS • Updating";color=WX_WARM;}
    else if(result.status==WEATHER_CURRENT){source="NWS • Live";color=WX_POSITIVE;}
    else if(result.status==WEATHER_CACHED){
        char when[40]="Time unknown";time_t at=result.snapshot.fetched_at_utc;struct tm saved;
        if(at>0&&localtime_r(&at,&saved))strftime(when,sizeof(when),"%b %d %I:%M %p",&saved);
        snprintf(source_buffer,sizeof(source_buffer),"NWS • Cached\n%s",when);source=source_buffer;color=WX_WARM;
    }else if(result.status==WEATHER_ERROR){source="NWS • Offline";color=WX_DANGER;}
    weather_observatory_source(&weather_view,source,color);
    weather_observatory_alerts(&weather_view,&result.snapshot,result.status);
    if(result.status!=WEATHER_CURRENT&&result.status!=WEATHER_CACHED){weather_rendered_at=0;return;}
    const weather_snapshot_t*w=&result.snapshot;
    if(w->fetched_at_utc==weather_rendered_at)return;
    if(!ui_heavy_refresh_allowed())return;
    weather_rendered_at=w->fetched_at_utc;
    weather_observatory_data(&weather_view,w,app_state.use_fahrenheit,result.status);
}

static void restore_wifi_task(void *argument)
{
    (void)argument;
    esp_err_t result = initialize_wifi();
    if (result == ESP_OK) result = esp_wifi_connect();
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Restoring saved Wi-Fi connection");
    } else {
        ESP_LOGW(TAG, "Saved Wi-Fi reconnect could not start: %s",
                 esp_err_to_name(result));
    }
    vTaskDelete(NULL);
}

static void create_startup_splash(void)
{
    stability_diagnostics_set_ui_page(UI_PAGE_SPLASH);
    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);
    lv_obj_set_style_pad_all(screen, 0, 0);
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *art = lv_image_create(screen);
    lv_image_set_src(art, mission_control_splash_image());
    lv_obj_align(art, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *status_panel = lv_obj_create(screen);
    lv_obj_remove_style_all(status_panel);
    lv_obj_set_size(status_panel, 420, 46);
    lv_obj_align(status_panel, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_obj_set_style_radius(status_panel, 23, 0);
    lv_obj_set_style_bg_color(status_panel, lv_color_hex(0x061525), 0);
    lv_obj_set_style_bg_opa(status_panel, LV_OPA_80, 0);
    lv_obj_set_style_border_color(status_panel, lv_color_hex(0x52D3FF), 0);
    lv_obj_set_style_border_width(status_panel, 1, 0);
    ui_theme_adopt_panel(status_panel);
    startup_splash_status = add_label(status_panel, "INITIALIZING MISSION SYSTEMS",
                                      &lv_font_montserrat_16, 0xDDF6FF);
    lv_obj_center(startup_splash_status);
    startup_splash_active = true;
}

static void startup_splash_tick(lv_timer_t *timer)
{
    (void)timer;
    if (!startup_splash_active || !startup_splash_status) return;
    uint32_t elapsed = lv_tick_elaps(startup_splash_started_ms);

    if (!app_state.setup_complete) {
        label_update_if_changed(startup_splash_status, "DISPLAY ONLINE  /  READY FOR SETUP");
        if (startup_splash_can_finish(elapsed,false,app_state.wifi_ready,false,false)) {
            ESP_LOGI(TAG,"Splash complete: visible_ms=%u / setup",(unsigned)elapsed);
            startup_splash_active = false;
            startup_splash_status = NULL;
            create_welcome_screen();
        }
        return;
    }
    if (!app_state.wifi_ready) {
        label_update_if_changed(startup_splash_status, "DISPLAY ONLINE  /  OPENING CONTROL PANEL");
        if (startup_splash_can_finish(elapsed,true,false,false,false)) {
            ESP_LOGI(TAG,"Splash complete: visible_ms=%u / offline dashboard",(unsigned)elapsed);
            startup_splash_active = false;
            startup_splash_status = NULL;
            create_mission_dashboard(NULL);
        }
        return;
    }

    EventBits_t bits = wifi_events ? xEventGroupGetBits(wifi_events) : 0;
    bool network_ready = (bits & WIFI_CONNECTED_BIT) != 0;
    weather_result_t weather;
    bool weather_ready = weather_service_copy_latest(&weather) &&
        (weather.status == WEATHER_CURRENT || weather.status == WEATHER_CACHED);
    bool maritime_ready = maritime_service_copy_latest(&maritime_latest_result) &&
        (maritime_latest_result.status == MARITIME_CURRENT ||
         maritime_latest_result.status == MARITIME_CACHED);

    if (!network_ready)
        label_update_if_changed(startup_splash_status, "CONNECTING TO SECURE NETWORK");
    else if (!weather_ready)
        label_update_if_changed(startup_splash_status, "SYNCING WEATHER INTELLIGENCE");
    else if (!maritime_ready)
        label_update_if_changed(startup_splash_status, "ESTABLISHING MARITIME LINK");
    else
        label_update_if_changed(startup_splash_status, "ALL SYSTEMS READY");

    /* Never strand the operator on the splash if a remote provider is down. */
    if (startup_splash_can_finish(elapsed,true,true,weather_ready,maritime_ready)) {
        ESP_LOGI(TAG,"Splash complete: visible_ms=%u / %s",(unsigned)elapsed,
                 weather_ready && maritime_ready?"services ready":"provider timeout");
        startup_splash_active = false;
        startup_splash_status = NULL;
        create_mission_dashboard(NULL);
    }
}

#include "settings_integration.inc"
#include "spotting_integration.inc"

void app_main(void)
{
    stability_diagnostics_log_boot();
    json_memory_init();
    ESP_LOGI(TAG, "JSON documents use PSRAM; internal transport reserve protected");
    setenv("TZ", "EST5EDT,M3.2.0/2,M11.1.0/2", 1);
    tzset();
    ESP_ERROR_CHECK(app_state_init());
    ESP_ERROR_CHECK(app_state_load(&app_state));
    selected_sports = app_state.sports_mask;
    memcpy(league_team_masks, app_state.team_masks, sizeof(league_team_masks));
    ESP_LOGI(TAG, "Starting display and touch");
    bsp_display_cfg_t cfg = {
        .lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG(),
        .rotation = ESP_LV_ADAPTER_ROTATE_0,
#ifdef MC_DISPLAY_DIRECT_TRIAL
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_DOUBLE_DIRECT,
#else
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL,
#endif
        .touch_flags = {.swap_xy = 0, .mirror_x = 1, .mirror_y = 1},
    };
    /* This board has no wired touch interrupt, so LVGL must poll the GT911.
     * Give that task enough priority and a short maximum sleep to keep rapid
     * keyboard taps responsive while TLS and radio feeds are busy. */
    cfg.lv_adapter_cfg.task_priority = 8;
    cfg.lv_adapter_cfg.task_max_delay_ms = 5;
#ifdef MC_DISPLAY_DIRECT_TRIAL
    ESP_LOGI(TAG,"Display mode: DOUBLE_DIRECT trial (timing/brightness unchanged)");
#else
    ESP_LOGI(TAG,"Display mode: TRIPLE_PARTIAL baseline");
#endif
    lv_display_t *display = bsp_display_start_with_config(&cfg);
    ESP_ERROR_CHECK(display != NULL ? ESP_OK : ESP_FAIL);
    stability_diagnostics_log_memory("DISPLAY_READY");
    lv_display_add_event_cb(display, log_ham_page_draw, LV_EVENT_REFR_READY, NULL);
    /* The DSI driver owns the largest contiguous internal allocation.  Bring
     * every network/data subsystem up only after that DMA block is secured. */
    maritime_latest_storage = heap_caps_calloc(1, sizeof(*maritime_latest_storage),
                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    maritime_render_storage = heap_caps_calloc(1, sizeof(*maritime_render_storage),
                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(maritime_latest_storage && maritime_render_storage ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_LOGI(TAG, "Maritime UI snapshots use %u PSRAM bytes",
             (unsigned)(sizeof(*maritime_latest_storage) + sizeof(*maritime_render_storage)));
    ESP_ERROR_CHECK(network_gate_init());
    ESP_ERROR_CHECK(sd_storage_init());
    waterway_assets_start();
    ESP_ERROR_CHECK_WITHOUT_ABORT(aircraft_history_init());
    audio_alert_set_volume(app_state.speaker_volume);
    ESP_ERROR_CHECK(feed_service_init());
    ESP_ERROR_CHECK(weather_service_init());
    ESP_ERROR_CHECK_WITHOUT_ABORT(weather_service_set_location(app_state.latitude, app_state.longitude));
    ESP_ERROR_CHECK(maritime_service_init());
    ESP_ERROR_CHECK(solar_service_init());
    ESP_ERROR_CHECK(pota_service_init());
    pota_account_init();
    ESP_ERROR_CHECK(satellite_service_init());
    ESP_ERROR_CHECK(camera_service_init());
    ESP_ERROR_CHECK(vessel_detail_service_init());
    ESP_ERROR_CHECK(vessel_search_service_init());
    sports_data_make_preview(&sports_snapshot);
    ESP_ERROR_CHECK(feed_service_set_favorites(league_team_masks));
    ESP_ERROR_CHECK(radio_spots_service_init());
    ESP_ERROR_CHECK(wsjtx_service_init());
    ESP_ERROR_CHECK(aprs_service_init());
    ESP_ERROR_CHECK(logbook_service_init());
    ESP_ERROR_CHECK(qrz_service_init());
    ESP_ERROR_CHECK_WITHOUT_ABORT(ham_alert_service_start());
    ESP_ERROR_CHECK_WITHOUT_ABORT(spotting_service_start());
    ham_alert_panel_set_spotting(open_spotting_alert);
    stability_diagnostics_log_memory("SERVICES_INITIALIZED");
    /* The BSP starts LVGL, but compressed in-memory PNG assets require the
     * Espressif decoder to be registered before any image objects are drawn. */
    ESP_ERROR_CHECK(esp_lv_decoder_init(&image_decoder));
    ESP_LOGI(TAG, "Weather image decoder ready");
    ESP_ERROR_CHECK(bsp_display_lock(-1) ? ESP_OK : ESP_ERR_TIMEOUT);
    /* Compressed tiles can be reused across marker redraws. Decoded pixels
     * use the installed decoder's PSRAM-first allocator; this is lazy eviction
     * capacity, not a 6 MiB startup reservation. Dynamic descriptors must keep
     * invalidating cached images before payload replacement/release. */
    lv_image_cache_resize(6U * 1024U * 1024U, false);
    ESP_LOGI(TAG, "Decoded image cache enabled: 6 MiB budget (PSRAM-first)");
    stability_diagnostics_start();
    create_startup_splash();
    /* Draw a complete first frame while the backlight is still dark. This
     * avoids exposing panel initialization and intermediate LVGL redraws. */
    lv_refr_now(display);
    stability_diagnostics_log_memory("FIRST_FRAME_DRAWN");
    ESP_ERROR_CHECK(bsp_display_backlight_on());
    /* Guarantee five visible seconds, excluding hidden first-frame rendering. */
    startup_splash_started_ms = lv_tick_get();
    ESP_LOGI(TAG,"Splash visible: minimum=%u ms",STARTUP_SPLASH_MIN_MS);
    lv_timer_create(refresh_dashboard_feed, 2000, NULL);
    lv_timer_create(refresh_weather_dashboard, 1000, NULL);
    lv_timer_create(refresh_maritime_dashboard, 1000, NULL);
    lv_timer_create(refresh_solar_dashboard, 1000, NULL);
    lv_timer_create(refresh_aircraft_dashboard, 1000, NULL);
    lv_timer_create(refresh_aircraft_lookup, 500, NULL);
    lv_timer_create(refresh_pota_dashboard, 1000, NULL);
    lv_timer_create(refresh_my_pota_dashboard, 1000, NULL);
    lv_timer_create(refresh_satellite_dashboard, 1000, NULL);
    lv_timer_create(refresh_radio_spots_dashboard, 1000, NULL);
    lv_timer_create(refresh_signal_reach_dashboard, 1000, NULL);
    lv_timer_create(refresh_contact_lookup, 500, NULL);
    lv_timer_create(refresh_ham_overview, 1000, NULL);
    lv_timer_create(refresh_mission_overview, 1000, NULL);
    lv_timer_create(refresh_aprs_dashboard, 1000, NULL);
    lv_timer_create(refresh_logbook_dashboard, 1000, NULL);
    lv_timer_create(refresh_logbook_profile, 1000, NULL);
    lv_timer_create(refresh_system_health, 2000, NULL);
    lv_timer_create(startup_splash_tick, 250, NULL);
    lv_timer_create(settings_poll,250,NULL);
    lv_timer_create(spotting_notice_timer,250,NULL);
    bsp_display_unlock();
    if (app_state.setup_complete && app_state.wifi_ready) {
        BaseType_t wifi_task = xTaskCreate(restore_wifi_task, "wifi_restore",
                                           6144, NULL, 4, NULL);
        if (wifi_task != pdPASS) {
            ESP_LOGE(TAG, "Could not start saved Wi-Fi reconnect task");
        }
    }
    BaseType_t health_task = xTaskCreate(confirm_ota_after_health_window,
                                         "ota_health", 3072, NULL, 2, NULL);
    if (health_task != pdPASS) {
        ESP_LOGE(TAG, "Could not start OTA health confirmation task");
    }
    ESP_LOGI(TAG, "Startup splash ready");
}
