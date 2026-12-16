# Waterway rollout — 10 November 2026

Implemented for the ESP32-P4 at 1024×600. **Not flashed.** Screenshots are actual native LVGL renders with test-only observations; the real service and its 40-contact partial AIS sample remain unchanged.

## Delivered

All five waterways now share the accepted Soo composition, typography, summary counts, four-row roster, ship markers, profile/Close, Traffic/Conditions/Notices, Refresh, zoom and Reset. Regional counts remain independent of the viewport. No network subscription, reporting window, source freshness, NOAA-station mapping or lock/queue meaning changed.

Entry views: Soo 1×; Welland 2× near the northern locks; Detroit 4× near downtown/Belle Isle; St. Clair 1× including the delta; St. Lawrence 2× around Ogdensburg. Minus returns to the prepared regional extent. Reset returns to the entry view. Pan limits now follow the scaled map edges, preventing exposed blank space. Zoom preserves the center location.

Maps use real OpenStreetMap water/island/canal geometry. Dense official map extracts were split below the public API node cap; complete boundary relations and source hashes are retained. St. Lawrence boundary gaps were filled from additional local sections instead of drawing invented connecting shorelines. Natural Earth provides wider lake context. Welland’s highlighted canal route is a cartographic line, not a width or clearance claim.

Three bounded high-resolution entry-view images keep detailed views sharper. The renderer chooses one background image per frame and falls back to regional imagery when panning beyond an entry tile. Each regional/focus image decodes to at most 3,363,840 bytes; the existing 6 MiB image-cache cap is unchanged. Map files are embedded, so no SD copy or Mac runtime is needed. Existing SD data/history/preferences are untouched.

Great Lakes Overview now uses matching land/water fills, clearer shorelines, lake/country labels and city labels at closer zoom. Its prepared image and vessel projection were changed together to Web Mercator. The 1128×528 image retains a 564×264 logical canvas with exact even scaling; marker pooling, selection/tie handling and layout are preserved.

## Validation

All 15 native UI/controller regression suites pass. Added/extended checks cover source-centered selections in all five entry views, Reset/zoom-out, profile/Close, tab preservation, Refresh counts, source hashes, required connected boundary sections and registration of regional/focus imagery. The retained Soo centroid test passes. The ASan/UBSan store/map suite passes (12,000 history records plus Mercator corners/zoom/pan/clipping/identity checks); theme/removal and display ISR-placement audits pass. The full ESP-IDF firmware build passes.

The placement audit does not prove indirect runtime/data behavior. Physical touch latency, first-open decode time, long concurrent service operation and display behavior remain untested in this pass. The previous accepted firmware remains on the panel.

## Data and visual limits

Static map preparation is a dated geography snapshot, not a navigation chart, surveyed depth, current construction state or official lock status. No waits, queues, berth occupancy or operational coverage are inferred. Minor unrelated lake relations referenced by context extracts were incomplete and skipped; complete detailed river/canal sections are listed in each provenance file. Broader lake context remains regional Natural Earth data. City labels use readable geographic anchors rather than surveyed city-center precision. At higher zoom outside entry tiles, regional raster detail remains finite.

OpenStreetMap data: © OpenStreetMap contributors / [ODbL and attribution](https://www.openstreetmap.org/copyright). Source extracts and preparation metadata are retained under `main/assets/waterways/`. Natural Earth [terms](https://www.naturalearthdata.com/about/terms-of-use/) establish public-domain reuse. Nothing is fetched from these preparation services by the running panel.

## Actual previews

### Great Lakes overview
![Great Lakes overview](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/waterways-rollout/previews/maritime-live.png)

### Soo Locks
![Soo Locks](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/waterways-rollout/previews/maritime-live.png-detailed-0.png)

### Welland Canal
![Welland Canal](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/waterways-rollout/previews/maritime-live.png-detailed-1.png)

### Detroit River
![Detroit River](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/waterways-rollout/previews/maritime-live.png-detailed-2.png)

### St. Clair River
![St. Clair River](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/waterways-rollout/previews/maritime-live.png-detailed-3.png)

### St. Lawrence
![St. Lawrence](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/waterways-rollout/previews/maritime-live.png-detailed-4.png)

Final application: **5,689,360 bytes**, within the 6 MiB partition (10% free). SHA-256 `96dfeff5f36ad83874e684a838c8588fabde55fddd5f65810cdf3e5f203353f2`.

[Artifact/source manifest](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/waterways-rollout/manifest.json)

Next: flash after review, exercise all waterways and Great Lakes zoom/pan/selection, and verify first-open responsiveness and memory while other services remain active.

## Authorized flash follow-up

User requested flash. The archived app was written at 0x20000 at 230400 baud, esptool hash verified, and reset successfully. The 40-second capture contains one POWERON, expected ELF prefix `746463dfb`, cache-safe display enabled, a 5007 ms splash, Wi-Fi and an NWS update. No panic, assertion, watchdog or brownout was logged. One startup white-candidate probe event is not evidence of an observed physical flash. Physical map/first-open/touch checks remain pending.
