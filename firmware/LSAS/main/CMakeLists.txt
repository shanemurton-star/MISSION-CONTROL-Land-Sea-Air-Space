idf_component_register(
    SRCS "aprs_count_font.c" "aprs_dashboard.c" "recovery_art.c" "editorial_widget_fonts.c" "aprs_dossier.c" "editorial_widgets.c" "sharp_map.c" "sharp_map_pack.c" "aprs_map_style.c" "system_health.c" "system_health_collect.c" "pota_dx.c" "pota_dx_service.c" "pota_dx_panel.c" "pota_srp.c" "pota_account.c" "pota_catalogue.c" "pota_public_activity.c" "pota_park_metadata.c" "pota_qrz_link.c" "pota_history.c" "pota_history_service.c" "pota_history_panel.c" "park_us_map.c" "radio_spots_xml.c" "spotting_memory.c" "spotting_footer.c" "spotting_country.c" "spotting_model.c" "spotting_codec.c" "spotting_parser.c" "spotting_service.c" "spotting_panel.c" "ui_icons.c" "ui_navigation.c" "navigation_fonts.c" "settings_shell.c" "ui_theme.c" "mission_home_assets.c" "mission_home_fonts.c" "rf_editorial.c" "rf_editorial_art.c" "mission_editorial.c" "mission_editorial_fonts.c" "mission_editorial_art.c" "json_memory.c" "stability_diagnostics.c" "display_frame_probe.c" "wifi_rx_ownership.c" "aprs_service.c" "aprs_store.c" "aprs_cache.c" "aprs_parser.c" "main.c" "app_state.c" "ota_service.c" "sports_data.c" "feed_service.c"
         "wsjtx_contact_state.c" "ham_overview.c" "ham_page_style.c" "signal_observatory.c" "ham_observatory.c" "aprs_overview.c" "ham_alerts.c" "ham_alert_panel.c" "ham_alert_service.c" "reach_summary.c" "ham_contact.c" "logbook_types.c" "logbook_query.c" "logbook_storage.c" "logbook_stats.c" "logbook_service.c" "adif_service.c" "qrz_service.c"
         "contact_history_index.c" "radio_band_activity.c" "weather_service.c" "weather_icons.c" "weather_observatory.c" "weather_locked_fonts.c" "weather_locked_art.c" "observatory_dossiers.c" "maritime_service.c" "maritime_map.c" "maritime_live.c" "maritime_profile.c" "app_graphics.c" "cargo_profile_art.c" "profile_family_art.c" "soo_map_art.c" "waterway_map_art.c" "waterway_maps.c" "waterway_detail.c" "waterway_assets.c" "waterway_geography.c" "maritime_viewport.c" "maritime_direct_model.c" "great_lakes_basemap.c" "great_lakes_overview.c" "maritime_overview_art.c"
         "audio_alert.c" "camera_service.c" "vessel_detail_service.c" "vessel_search_service.c" "splash_image.c" "satellite_pass_view.c" "satellite_radio.c"
         "vessel_art.c" "aircraft_art.c" "aircraft_panel.c" "satellite_panel.c" "satellite_colors.c" "aircraft_view_model.c" "world_map_asset.c" "sd_storage.c" "solar_service.c" "solar_observations.c" "solar_history.c" "solar_history_service.c" "solar_detail.c" "aircraft_track_panel.c" "aircraft_service.c" "fleet_watch.c" "aircraft_geography.c" "aircraft_history.c" "aircraft_history_model.c" "aircraft_history_store.c" "aircraft_year_store.c" "aircraft_watch_model.c" "pota_service.c" "pota_map_projection.c" "map_tile_owner.c" "satellite_service.cpp" "radio_spots_service.c" "wsjtx_service.c" "network_gate.c"
    INCLUDE_DIRS "."
    LDFRAGMENTS "display_cache_safe.lf"
    REQUIRES
        app_update
        esp_event
        esp_lcd
        esp_http_client
        esp_https_ota
        esp_netif
        esp_wifi
        lwip
        lvgl__lvgl
        mbedtls
        nvs_flash
        fatfs
        sdmmc
        espressif__cjson
        espressif__libpng
        espressif__esp_lv_decoder
        waveshare__esp32_p4_wifi6_touch_lcd_7b
        sgp4
    EMBED_FILES
        "assets/detroit_river_map.png"
        "assets/mission_control_splash.rgb565"
        "assets/vessel_laker.png"
        "assets/vessel_cargo.png"
        "assets/vessel_tanker.png"
        "assets/vessel_tug.png"
        "assets/vessel_passenger.png"
        "assets/vessel_sail.png"
        "assets/world_map_editorial.png"
)

# ESP-IDF 6.1 consumes RX buffers even on rejection; the installed ESP-Hosted
# transport otherwise retries free on that error. Keep compatibility local,
# leaving managed dependency and SDK files untouched.
target_link_options(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=esp_wifi_remote_channel_rx"
    "-Wl,--wrap=transport_drv_add_channel"
    "-Wl,--wrap=esp_lcd_new_panel_dpi"
    "-Wl,--wrap=esp_lcd_panel_draw_bitmap"
    "-Wl,--wrap=nvs_commit"
    "-Wl,--wrap=nvs_set_blob")
idf_component_get_property(hosted_component_lib espressif__esp_hosted COMPONENT_LIB)
idf_component_get_property(hosted_component_dir espressif__esp_hosted COMPONENT_DIR)
file(STRINGS "${hosted_component_dir}/idf_component.yml" hosted_version_line REGEX "^version:")
if(NOT hosted_version_line STREQUAL "version: 1.4.7")
    message(FATAL_ERROR "Re-audit the application Wi-Fi TX adapter for this ESP-Hosted version")
endif()
target_sources(${hosted_component_lib} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/wifi_tx_backpressure.c")

# Preserve the accepted cache-safe display presentation trial.
option(MC_DISPLAY_DIRECT_TRIAL "Trial two-buffer direct presentation for app-wide white flashes" OFF)
if(MC_DISPLAY_DIRECT_TRIAL)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE MC_DISPLAY_DIRECT_TRIAL=1)
endif()

option(MC_POTA_CONNECTION_PROBE "One credential-free startup POTA connectivity check" OFF)
if(MC_POTA_CONNECTION_PROBE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE MC_POTA_CONNECTION_PROBE=1)
endif()
