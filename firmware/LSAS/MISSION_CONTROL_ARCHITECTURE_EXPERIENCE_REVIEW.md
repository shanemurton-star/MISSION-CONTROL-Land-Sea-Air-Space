# LAND • SEA • AIR • SPACE
## Mission Control — Architecture & Experience Review

Review date: October 7, 2026  
Scope: current ESP-IDF panel firmware, legacy firmware, supporting maritime backend, configuration, persistence, navigation, and service boundaries.  
Method: read-only source/configuration review, supplied screenshots and development history. No firmware changes, hardware tests, commits, or flashes were performed for this review. This report is the only new artifact.

**Evidence labels:** Observed means present in inspected code/configuration or previously captured runtime evidence. Proposed means a recommendation, not existing functionality. Optional means useful only after the foundations are sound. Uncertain means hardware/provider validation remains necessary. Complexity estimates are relative engineering effort, not delivery promises.

## 1. Executive Summary

Mission Control already has the ingredients of a compelling instrument: genuinely different live data sources, local satellite calculations, receive-only APRS, useful vessel and aircraft dossiers, a working QRZ-backed logbook, SD persistence, and a distinctive visual identity. It should not be rewritten into a fashionable new architecture.

The strongest next step is to make the existing system trustworthy and coherent. The primary risks are ownership/lifetime defects, inconsistent freshness handling, competing service scheduling, expensive screen reconstruction, and fragmented navigation/settings. These are architectural seams—not evidence that an ESP32 cannot support the product.

The most important distinction: the existing `network_gate` is a mutual-exclusion mechanism with a recovery delay, not a complete network scheduler. Likewise, a shared color palette is not yet a shared interaction system. The project has good local solutions, but coordination remains uneven.

Recommended direction:

1. Capture and eliminate reboot causes; establish touch-latency and memory measurements.
2. Make every displayed record explain its source, age, and coverage without reverting to older cache data.
3. Extract a small screen lifecycle/navigation layer and update existing widgets incrementally.
4. Introduce a bounded request scheduler around existing services, retaining safe transport serialization initially.
5. Turn Mission Overview into a live operational summary, then connect modules through watchlists and a bounded event feed.

Do not start with another major module, a universal object database, 3D rendering, or a wholesale rewrite. The next release should feel faster and more reliable before it feels larger.

## 2. Current System Architecture

### Two generations, one active product

Observed: the workspace contains legacy Arduino/PlatformIO ESP32-S3 firmware under `src/`, and the active ESP-IDF ESP32-P4 firmware under `SportsTracker/`. The latter uses a Waveshare 1024×600 DSI display, GT911 touch, an ESP32-C6 Wi-Fi coprocessor over ESP-Hosted SDIO, LVGL 9, PSRAM, and SD storage. Legacy LVGL 8 components are useful design references, not drop-in replacements.

The active application's largest integration point is [main.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/main.c), approximately 10,900 lines combining page construction, navigation, timers, settings, input, callbacks, background-work coordination, and application startup. Domain services are mostly separate from LVGL, which is a valuable existing boundary.

| Area | Actual implementation | Important boundary/limitation |
|---|---|---|
| Weather | NWS observations/forecasts/alerts, additional AQ/UV inputs, NVS cache | ZIP/location workflow and NWS coverage are US-oriented |
| Maritime | Direct AISStream WebSocket or optional HTTP gateway; bounded vessel roster | Gateway history/search/checkpoints are not equivalent to direct AIS capabilities |
| Aircraft | ADS-B providers, route/identity enrichment, tracks, favorites, artwork | Bounded roster; metadata and geographic coverage vary by provider |
| Satellites | Downloaded TLEs and local SGP4 predictions for a configured set | Predicted position freshness differs from TLE freshness |
| Solar | NOAA SWPC metrics and modeled propagation presentation | Several sequential requests; model is not a propagation guarantee |
| Live Spots / Signal Reach | PSK Reporter queries, bounded observations, regional summaries | Shared provider limits and incomplete samples matter |
| POTA | Live activators, account statistics, SD-backed map tiles | Counts do not necessarily include detailed award records |
| Contact Lookup | WSJT-X multicast status receiver; QRZ XML/HamQTH enrichment | Current contact is not proof that a QSO was logged |
| APRS | Receive-only filtered APRS-IS TCP, parser, bounded store/trails | RF source support is reserved in the model, not implemented |
| Logbook | ADIF, SD records, QRZ sync, derived stats, paged queries | Storage scans and indexing costs grow with contact count |
| Infrastructure | Network gate, NVS configuration, SD lock, OTA, audio | Contracts are distributed across modules |

The maritime backend is an optional capability extender, not a requirement that a Mac must always run for basic panel operation. A permanently hosted gateway could provide those extra capabilities; direct sources should remain first-class.

Documentation needs reconciliation: the root README describes an older target; `SportsTracker/ARCHITECTURE.md` remains sports-centric; the APRS document includes proposed components not all implemented. Actual code/configuration must remain the review's source of truth.

### Evidence map

Key inspection anchors, provided so recommendations can be checked against implementation:

- Coordination: [network_gate.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/network_gate.c), [app_state.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/app_state.c), [ota_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/ota_service.c).
- Freshness/providers: [weather_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/weather_service.c), [radio_spots_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/radio_spots_service.c), [solar_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/solar_service.c).
- Traffic/streaming: [aircraft_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/aircraft_service.c), [maritime_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/maritime_service.c), [vessel_search_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/vessel_search_service.c), [aprs_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/aprs_service.c).
- Maps/images/calculation: [pota_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/pota_service.c), [camera_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/camera_service.c), [satellite_service.cpp](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/satellite_service.cpp).
- Durable history/contact enrichment: [sd_storage.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/sd_storage.c), [logbook_storage.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/logbook_storage.c), [logbook_query.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/logbook_query.c), [qrz_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/qrz_service.c), [wsjtx_service.c](/Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/main/wsjtx_service.c).

The supplied screenshots span development iterations. Visual judgments combine those references with current constructors; pixel-perfect alignment and present-day touch behavior still require a hardware walkthrough. This review does not claim every historical screenshot shows the current build.

## 3. What Is Working Well

- **Separate service models:** most network/parsing logic already lives outside LVGL.
- **Bounded collections:** aircraft, vessels, APRS stations/trails, favorites, and query results have explicit caps. Preserve this discipline.
- **Local computation:** satellite propagation does not need a network request for each displayed position.
- **Direct connectivity:** the panel has useful operation without a compulsory desktop process.
- **SD-backed logbook:** streaming ADIF and bounded query pages are better than loading every QSO into RAM.
- **Recent logbook interaction:** compact, full-width contact rows and direct continent drill-downs are a strong pattern to reuse.
- **APRS incremental presentation:** revision-based updates to existing rows/markers offer a better precedent than rebuilding whole screens.
- **First-frame startup handling:** displaying a prepared frame before enabling the backlight is worth preserving.
- **Visual direction:** instrument cards, restrained cyan/green accents, regional reach styling, familiar radar motion, and dossiers give the product personality.
- **Existing test foothold:** host tests cover APRS storage and logbook statistics/query behavior. Extend these rather than replace the test approach.

## 4. Major Problems and Risks

### Reliability must be measured, not inferred

Observed runtime history includes a heap assertion reporting a block already freed. Its root cause has not been established. A later clean boot is not proof of a fix, nor does the assertion prove that PSRAM capacity, a particular page, or the display driver is responsible.

Observed configuration disables core dumps despite having a core-dump partition. This makes rare failures unnecessarily difficult to diagnose. Development builds need useful crash capture, build identity, symbol matching, and repeatable soak scenarios.

### Freshness is not a single enum

Several retry paths load saved data without a common comparison against newer RAM data. That can regress the display after a successful live update if the newest snapshot was not persisted. Source time, fetch time, connection state, and cache origin are not consistently distinguished.

### UI lifetime and work duration are not uniformly bounded

Global widget pointers and worker callbacks share a large lifecycle surface. Some screen refreshes rebuild the entire page. Borrowed image/map pointers need explicit lifetime contracts. These are audit targets—not a demonstrated explanation for every reboot.

### Transport coordination is incomplete

The gate serializes many requests, but camera, vessel search, and OTA do not use the same path. Vessel detail releases the gate before HTTP cleanup. Direct AIS deliberately disconnects to yield to pending work. Long multi-request refreshes can hold up unrelated jobs.

### Geographic and capability promises need care

Global maritime regions exist, including Hormuz, Panama, the English Channel, Singapore, Suez, and the Bosporus. Other modules still assume a US ZIP, local station location, or specific provider coverage. Global navigation must not imply that every service, historical search, or alert feature works globally.

## 5. UX Assessment

The interface is evolving from a collection of pages into an instrument panel. Its remaining friction comes from inconsistent rules more than insufficient decoration.

| Interaction | Assessment | Recommended contract |
|---|---|---|
| Overview | Attractive launcher, but tile values sampled on entry | Live, low-cost summaries with consistent age/status |
| Lists | New logbook browser uses space effectively; other lists vary | Dense readable rows; persistent header; clear selected state |
| Dossiers | Valuable depth, occasionally duplicated/empty fields | Identity → live instruments → context/actions → history |
| Navigation | Direct page calls and contextual back behavior vary | Explicit navigation stack; Back distinct from Home |
| Search | Different coverage and capabilities hidden behind similar actions | Say what is searched and what can be located |
| Settings | Added module-by-module; long mixed forms | Grouped categories and shared input/validation patterns |
| Status | LIVE/CACHED/CONNECTING can imply contradictory things | Separate connection, content age, next attempt, and coverage |
| Icons | Compact and attractive, but meaning sometimes unclear | Consistent symbols, selected state, adequate touch area |
| Maps | Useful shared pieces, but ownership and framing are inconsistent | Common coordinate transform, bounds, attribution, selection |

Do not force every page into identical geometry. A contact table, a radar, and a forecast have different information structures. Share interaction rules, typography, padding, headers, and status—not every layout.

## 6. Mission Control Experience Vision

The panel should answer three questions immediately:

1. **What is happening around my station and in places I watch?**
2. **What deserves attention now?**
3. **What can I learn or investigate with one tap?**

Use three distinct contexts:

- **Physical station:** panel/site location, local weather, nearby aircraft/APRS.
- **RF home:** callsign and preferred grid, signal reach, radio context.
- **Watched regions:** remote waterways, ports, parks, or other explicitly selected interests.

These can share defaults but should not silently overwrite one another. A person monitoring Hormuz from Michigan should not move their local weather or ham grid to Hormuz.

The visual result should resemble an operational console: concise readings, purposeful motion, clear source age, and details on demand. Avoid turning every observation into an alarm.

## 7. Navigation Recommendations

Tap counts below are proposed, measured from Mission Overview. They describe interaction paths, not implemented behavior.

| Alternative | Typical detail path | Strength | Cost/scaling |
|---|---|---|---|
| A. Overview → domain dashboard → detail | 2–3 taps | Clearest hierarchy; preserves most current pages | Repeated dashboard visits can feel slow |
| B. Persistent domain rail + contextual tabs | 2–3 taps initially; 1 tap between domains | Strong desktop-console feel | Consumes width; poor fit if every ham tool becomes a rail item |
| C. Overview + compact drawer + pinned tools | 1 tap to pinned tool, 2–3 otherwise | Fits 1024×600; scales without permanent width loss | Requires disciplined drawer/pin organization |

**Recommend C, with A's domain hierarchy.** Keep Overview as Home; use a compact, always-consistent drawer for Weather, Maritime, Aircraft, Space, Ham Radio, Watchlist, Events, and Settings. Ham's dashboard links to Solar, Live Spots, POTA, Signal Reach, Contact Lookup, APRS, and Logbook. Allow a small set of pinned tools, not unlimited home tiles.

Detail pages inherit their origin through a navigation stack. Closing a dossier returns to the same selected list/filter/scroll position. Wi-Fi consistently opens Connectivity settings; it is not the only route to all settings. For future smaller displays, collapse the drawer and reduce visible columns rather than shrink touch targets.

## 8. Unified Dashboard Concept

Proposed Mission Overview is a live summary, not a miniature copy of six dashboards:

| Tile | Primary reading | Secondary context | Tap |
|---|---|---|---|
| Weather | Temperature + condition icon | Wind / active alert count | Weather |
| Maritime | Tracked vessels in selected region | Moving count / next watched passage | Maritime |
| Aircraft | Aircraft in current coverage | Nearest or favorite currently observed | Air Traffic |
| Space | Satellites above horizon | Next selected pass countdown | Satellite Operations |
| Ham Radio | Modeled propagation condition | Active contact or recent reach summary | Ham dashboard |
| Watchlist / Attention | Important recent event | Age, entity, and reason | Relevant detail |

Show honest qualifiers: “24 displayed” is not “24 total aircraft” unless the provider supplies a trustworthy total. No fresh data should produce an explicit empty/unknown state, not an invented zero.

A small attention strip can show two or three ranked events. Refresh overview readings from service revisions without reconstructing the page. Keep large enough targets, subtle motion, and no blocking startup requirement that every provider be online.

## 9. Cross-Module Opportunities

Ranked by practical value:

| Opportunity | Value | Dependencies | Priority |
|---|---|---|---|
| Shared station/location context | Correct maps and searches across modules | Validated configuration updates | Foundation |
| Cross-domain watchlist | One place to manage vessel/aircraft/APRS favorites | Domain identity adapters | High |
| Contact Lookup ↔ Logbook | See prior QSOs while viewing current station | Callsign matching, asynchronous query | High |
| Solar ↔ Signal Reach | Conditions beside actual observed reception | Time-aligned snapshots and honest labeling | High |
| POTA ↔ Logbook | Prior contacts with a park/operator | Reliable park references in ADIF; provenance | Medium |
| Events ↔ Dossiers | Tap an event to investigate the object | Stable entity references | High |
| Satellite pass ↔ station horizon | Better pass context and countdowns | Accurate location/time/TLE age | Medium |
| Vessel ↔ camera | Open a nearby relevant camera | Maintained camera coverage metadata | Medium |
| Shared regional map engine | Consistent rendering/selection without duplicated transforms | Tile ownership, attribution, projection tests | Foundation |

Do not correlate an aircraft and vessel merely because they share similar text. Do not infer QSO completion from WSJT-X status, awards from contact counts, or a precise current location from an old observation.

## 10. Common Object and Event Architecture

### Shallow common references, domain-owned records

Proposed `entity_ref` contains domain, stable identity, and optional display label. Actual domain records remain separate. Aircraft may use ICAO hex plus registration aliases; vessels use MMSI; APRS includes SSID and distinguishes objects/items; QSOs retain their own record identity. Callsign normalization must not erase meaningful portable/SSID differences.

A small summary adapter can expose label, optional location, observation time, availability/capabilities, and favorite state. It should not create a giant union of every maritime, aviation, and radio field.

### Bounded events

Proposed event envelope: event ID, domain/type, entity reference, occurrence/receipt times, severity, expiry, deduplication key, and short payload. Begin with a fixed ring—e.g., 64 entries—with defined coalescing and overflow behavior. Persist only selected important events under a storage quota.

Useful initial events: favorite observed, predicted pass approaching, provider recovered, logbook sync completed, active weather alert, and watched checkpoint passage. Raw APRS packets, every aircraft position, and every signal report must not become events.

Separate facts from notification policy. Quiet hours, audio choice, suppression, and acknowledgement belong to a notification layer. A predicted pass reminder is not a safety-critical alarm.

## 11. Data and Service Architecture

Keep existing service APIs and migrate their coordination gradually.

### Freshness contract

Each snapshot should carry:

- Context key: provider, region/location/grid, query/filter, schema.
- Source observation time where available; otherwise explicitly unknown.
- Successful fetch time, last attempt, last error, and next eligible attempt.
- Revision/generation and persistence generation.
- Coverage/truncation metadata and connection state separately.

Never replace a newer matching RAM generation with older disk content on retry. Load cache at initialization or explicit context change; failed refreshes retain the best known matching snapshot. Handle unknown wall-clock time explicitly using boot-relative ages until synchronized.

Suggested UI: `LIVE · updated 14:32` for data within its expected freshness window; `CACHED · Oct 7 14:32` when stale/offline; a separate subtle reason such as rate limited. Streaming links may say reconnecting while their recent content remains usable. Satellite pages need both prediction time and orbital-element age.

### Request scheduling

| Service | Observed cadence/behavior | Recommended treatment |
|---|---|---|
| Weather | About 10 minutes, failure backoff | Preserve cadence; stale-first presentation; bounded retry |
| Aircraft | About 60 seconds | Prioritize visible/favorite detail without unbounded enrichment |
| AIS | Persistent stream yields by disconnecting when gate waiters exist | Instrument missed/yield time; explicitly arbitrate stream vs finite jobs |
| Solar | About 30 minutes | Low-priority refresh; release transport before derived CPU work |
| POTA | About 15 minutes; profile about hourly | Preserve conservative background cadence |
| Live Spots | About 10 minutes | Share PSK provider budget with Signal Reach |
| Signal Reach | About 5 minutes; longer rate-limit backoff | Respect next eligible pull across both features |
| Satellites | TLE fetch about 12 hours; predictions about 30 seconds | Separate fetch, prediction, and next-pass scheduling |
| QRZ Logbook | About 5 minutes | Background, cancellable UI request, visible sync progress |
| APRS | Persistent stream; reconnect backoff | Bound ingestion and UI publication; add retry jitter |

PSK Reporter asks consumers not to retrieve more often than once every five minutes. Independent timers for two features, or two panels, can still exceed a shared provider/IP budget. A shared on-panel budget is necessary; an optional hosted cache can coordinate multiple panels but must not become a mandatory Mac dependency. [PSK Reporter developer guidance](https://pskreporter.info/pskdev.html).

Proposed scheduler tracks deadline, priority, provider budget, timeout, cancellation/context generation, and last outcome. Keep the existing gate underneath initially. Do not immediately allow several TLS transactions just because scheduling becomes centralized. Network callbacks publish results; UI consumes snapshots. Offline providers must not delay opening a screen.

## 12. Storage and SD Architecture

Treat storage as three classes:

1. **Durable user data:** logbook, favorites, aliases, configuration exports. Protect against interruption; never evict as cache.
2. **Recoverable snapshots:** weather, traffic, reach, TLEs. Version, validate, and associate with context.
3. **Disposable assets:** map tiles and profile pictures. Apply byte/file quotas and least-recently-used eviction.

Observed strengths include bounded readers, cache headers in several modules, and checksummed logbook records. Weaknesses include mixed raw-structure formats, inconsistent context validation, no common asset quota, and a global SD lock held through complete logbook scans.

The temporary/backup rename scheme should recover the last valid generation after a power interruption—not merely roll back errors detected during the write. Test interruption between every rename boundary. Future durable formats should use explicit serialized fields instead of compiler-dependent structure layouts, with migration support rather than abruptly invalidating user data.

Map/photo cache directories need ownership, maximum size, integrity validation, and clear maintenance controls. SD capacity does not solve internal RAM fragmentation or a dangling LVGL image pointer.

For OSM-derived maps retain attribution, an identifying User-Agent, and compliant caching. Do not implement bulk regional offline downloads against the standard public tile service; use an appropriately licensed provider, self-hosted tiles, or prepared map assets with suitable rights. [OSM tile usage policy](https://operations.osmfoundation.org/policies/tiles/).

## 13. Performance and ESP32 Considerations

### Highest-value changes

- Replace whole-screen aircraft/POTA refresh reconstruction with updates to retained widgets.
- Read a small revision/status value before copying large snapshots or scanning data.
- Keep SD iteration, JSON parsing, image decoding, sorting, and provider work off the LVGL execution path.
- Add screen generation checks so a completed worker cannot update a page that has been replaced.
- Establish who owns each image/tile buffer and when LVGL stops referencing it before freeing it.
- Serialize satellite predictor mutation with calculation; the public snapshot mutex alone does not protect predictor objects.
- Release network resources before expensive next-pass calculation and other local processing.

The P4/PSRAM platform has useful headroom, but free PSRAM is not a proxy for usable internal/DMA memory. Large photo dimensions may consume far more decoded memory than their JPEG file size suggests. Measure allocations by capability, largest free block, task stack high-water marks, peak decode cost, and frame/input latency.

Proposed acceptance targets: visible press feedback under 100 ms at the 95th percentile; normal navigation under 300 ms with loading content allowed afterward; no multi-second input stalls; no reboot or downward memory trend during a 24-hour mixed-module soak. These are targets to measure on hardware, not results achieved by this review.

Radar animation should remain cosmetic, time-based, and cheap. It must not imply that the panel actively interrogates aircraft or satellites. Stop animation when hidden and reduce effects if rendering causes missed input budgets.

## 14. Search, Watchlist, and Alerts

Use a shared search entry point with explicit domain tabs—not an expensive universal provider fan-out on every keystroke.

- Immediate local search covers current observations, saved favorites, aliases, recent history, and logbook indexes.
- An explicit online action performs a supported provider lookup after submit/debounce.
- Show coverage: “current coverage,” “gateway archive,” “saved last seen,” or “provider lookup.”
- Distinguish searching an identity from locating a current transmission.

Observed vessel search explicitly queries the gateway archive. It is not a direct AISStream global identity search. Aircraft lookup can resolve identity without guaranteeing live position. A saved last-seen location needs timestamp/source and must never look current.

Provide one Watchlist with domain filters, friendly-name editing, current/last-seen state, and confirmation or undo for deletion. Preserve existing per-domain IDs and capacities behind adapters during migration. Do not migrate all favorites destructively in one release.

Begin alerts with a few user-selected conditions, deduplication, cool-downs, and a quiet-hours policy. Maintain a bounded event history so users can see why something happened.

## 15. Logbook Integration

The logbook is durable user history, not another transient feed. Preserve streaming import, QRZ cursors, deduplication, compact contact browsing, and drill-down semantics.

Recommended next improvements:

- Current Contact Lookup shows prior QSOs with that station, asynchronously.
- Logbook detail can request the existing profile lookup/photo service without blocking the list.
- States count only the 50 US states; show territory/country distinctions separately if useful.
- Explain unique totals versus contacts, and whether a total is complete or bounded.
- Refresh “Today” at UTC date rollover even without a new import; currently statistics rebuilding drives that count.
- Add lightweight indexes/checkpoints for frequent callsign/time/region queries as measurements justify them.
- Reduce deduplication write-time allocation: the current large spare-capacity allocation can consume substantial PSRAM despite streaming records.
- Expose sync progress, last successful sync, last cursor, and actionable errors without logging credentials.

Do not automatically log a QSO from WSJT-X status packets. Automatic logging needs an explicit completed-QSO protocol event, validation, duplicate handling, and user-approved behavior. Likewise, a POTA worked/hunted claim needs trustworthy park references and account/logbook semantics.

## 16. Lightweight LVGL Design System

Proposed shared components:

| Component | Contract |
|---|---|
| Page header | Stable title/context, Home/Back behavior, Wi-Fi/settings target, source status |
| Instrument card | Label, primary value, units, secondary context, optional drill-down |
| Status chip | Connection/content age distinction; no color-only meaning |
| Data row | Common padding, selection, age, optional secondary line |
| Dossier shell | Identity/actions, live measurements, context/history, stable close |
| Map viewport | Projection/bounds, selection, scale, attribution, tile lifetime |
| Modal/input sheet | Keyboard-aware layout, visible save/result, validation, cancel |
| Empty/error/loading state | Explain no observations vs unavailable vs not configured |

Start with spacing tokens around 4/8/12/16 px, three primary type levels, shared card padding, and minimum approximately 44 px interactive targets. Small visible icons can sit inside larger touch targets. Validate these on the actual display rather than blindly applying phone conventions.

Use yellow-outline/filled-yellow favorite stars consistently. Keep close, camera, bell, and edit meanings stable. Use custom vectors or established assets where LVGL fonts lack glyphs; do not allow unsupported feed characters to produce placeholder rectangles.

Status colors should have explicit meanings: cyan for selection/information, green for a successful/current state, amber for caution or stale content, red for an error or urgent condition, muted gray for unavailable/unknown. Pair all with text or shapes. Domain marker colors may retain their own legends, but must not silently reuse an alert color to imply severity. Use Info, Advisory, Warning, and Critical notification levels sparingly; data-feed failure is usually advisory, not a critical operational alarm.

Charts should label units, time basis, range, and missing intervals; never join an unknown gap as if it were an observation. Maps should share selected-marker halos, last-seen treatment, scale, and a stable north/orientation convention. Primary actions use one accent style; secondary actions stay quieter; destructive actions require confirmation or undo. Focus/pressed states must appear immediately. Animations are bounded and suspended off-screen; they must not encode information solely through motion.

Gauges should share bezel, tick, label, unit, and value styling. A speed arc and heading compass should be related, not identical. Never replace a useful number with decorative artwork.

Settings categories: Station & Location; Connectivity; Data Providers & Credentials; Display & Sound; Watchlists & Notifications; Storage & Logbook; Diagnostics & Updates. Preserve service-specific namespaces behind a configuration registry rather than growing one enormous settings structure.

## 17. Top 10 Architecture Improvements

Ordered by urgency. Difficulty: S = small/local, M = multi-file, L = staged subsystem change.

| Rank / severity | Area and observed problem | Why it matters | Recommended change | Difficulty |
|---|---|---|---|---|
| 1 · Critical | Unresolved heap double-free assertion; dumps disabled | Intermittent resets cannot be accepted or reliably diagnosed | Enable development crash capture; reproduce; audit ownership; retain exact ELF/build identity | M–L |
| 2 · High | Cache retries can replace newer RAM data | Violates trust after successful live updates | Shared freshness/context rules; monotonic publication; failure keeps best snapshot | M |
| 3 · High | UI workers/global pointers and full-page refreshes | Lifetime risk, keyboard stalls, unnecessary rendering | Screen controller/generations; asynchronous mailbox; retained-widget updates | L |
| 4 · High | Gate is not a scheduler; bypasses and AIS yield disconnects | Long waits, inconsistent transport recovery, missed stream data | Audit all clients; add bounded prioritized scheduler under measured transport limits | L |
| 5 · High | Location propagation incomplete; predictor mutation unprotected | Different modules can use different homes; possible data race | Validated context changes and task-owned satellite commands | M |
| 6 · High | SD lock spans scans; interruption recovery/quotas inconsistent | Touch/background delays and recoverability risk | Shorter storage work units, durable generation recovery, asset quotas | M–L |
| 7 · High | Limited integration/fault/soak tests; health flags overly simplistic | Regressions surface on the panel after release | Replay fixtures, fault matrix, latency/memory telemetry, truthful health state | M |
| 8 · High | NVS initialization can erase all namespaces; credentials unencrypted in development | Configuration loss and production security exposure | Recover/export settings; non-destructive failure handling; staged release security process | M |
| 9 · Medium | Main integration file and architectural documentation drift | Changes require broad fragile knowledge | Incremental UI/config extraction; actual module/capability manifest | M–L |
| 10 · Medium | No shared provider/coverage/capacity vocabulary | Truncated rosters and predictions can appear authoritative | Capability adapters, count semantics, age/provenance metadata | M |

Specific diagnostic correction: the Wi-Fi disconnected path should clear the connected event bit; “task running” should not be presented as “service healthy.” OTA health confirmation based on elapsed time alone is also weaker than a real boot-health policy. Security fuse/encryption changes require a separate controlled rollout, not an incidental stability patch.

## 18. Top 10 UI Improvements

| Rank | Current limitation | Proposal | User benefit | Difficulty |
|---|---|---|---|---|
| 1 | Intermittent input delay disrupts every task | Immediate feedback; no blocking UI work; retained updates | Trustworthy interaction | L |
| 2 | Status can regress or obscure data age | Common source/age/retry presentation | Know what can be trusted | M |
| 3 | Home is primarily a launcher | Live summary readings and attention strip | Situational awareness at a glance | M |
| 4 | Back/close/settings behavior varies | Navigation stack and common header | Predictable exploration | M |
| 5 | Settings/input forms have accumulated | Categories, keyboard-aware sheets, visible save validation | Easier setup and fewer errors | M |
| 6 | Favorites scattered; editing and last-seen vary | Unified watchlist with aliases/edit/undo | Personal relevance | M |
| 7 | List density and drill-down patterns differ | Reuse compact logbook row/selection principles | More information with less tapping | M |
| 8 | Dossiers mix duplicate, missing, and decorative data | Consistent hierarchy; omit unavailable secondary fields | Faster reading | M |
| 9 | Maps/legends/overlays vary | Shared viewport/legend/selection contract | Spatial confidence | M–L |
| 10 | Colors/glyphs/gauges lack one contract | Lightweight tokens/components and supported icons | Cohesive instrument feel | M |

These are ranked by benefit, not by which would produce the most impressive screenshot.

## 19. High-Value “Wow” Features

Optional after reliability gates, in approximate value order:

1. **Mission Brief:** “Two favorites observed, next satellite pass in 8 minutes, HF conditions fair.” Deterministic summaries; no AI service required.
2. **Personal Watch Desk:** friendly names, last-seen cards, and direct domain dossiers.
3. **Current Contact intelligence:** country flag, profile/photo, previous QSOs, bearing/distance, and truthful enrichment status.
4. **Pass countdown instrument:** above-horizon satellites first, next selected pass, local prediction with TLE-age disclosure.
5. **Reception timeline:** compare observed reach with contemporaneous solar metrics without implying causation.
6. **Regional vessel watch presets:** personally selected waterways with capability-aware cameras/checkpoints/history.
7. **Local radio activity map:** APRS symbols, selected station trail, clear observation source and age; receive-only.
8. **Park expedition view:** nearby activations plus reliably matched past park contacts.
9. **Weather time ribbon:** clear hourly icons and temperature curve, expandable wind/precipitation detail.
10. **Ambient instrument mode:** slow, user-selected page rotation that pauses immediately on touch and never navigates over an active modal.

Avoid animated clutter, unbounded image downloads, unavailable-provider promises, or 3D engines as prerequisites. Attractive 2D assets and strong layout will deliver more on this hardware.

## 20. Recommended Target Architecture

```text
 Physical station / RF home / watched regions
                  │ validated configuration revisions
                  ▼
 Existing domain services ── provider adapters / parsers
 Weather · Maritime · Aircraft · Space · Ham · APRS · Logbook
         │                         ▲
         │ snapshots               │ scheduled requests
         ▼                         │
 Freshness + context envelope   Bounded request scheduler
         │                     budgets / priority / cancellation
         │                         │
         │                     Existing transport gate
         │                     HTTP / WS / TCP / UDP
         ▼
 UI controllers + navigation stack
         │ small revision-driven updates
         ▼
 Shared LVGL components / map viewport / input sheets

 Domain adapters ── shallow entity refs ── Watchlist / bounded events
         │
 Storage facade
 ├─ durable: logbook / favorites / aliases
 ├─ snapshots: validated, context-keyed generations
 └─ assets: quotas / eviction / attribution

 Diagnostics span all layers: build ID, timing, memory, errors, provenance
```

This is an evolution of existing code. It does not require an RTOS-wide event bus, a database for every sensor, a desktop gateway, or converting all domain models to a universal schema.

## 21. Incremental Migration Roadmap

Paths below are relative to `SportsTracker/`. New filenames are proposals, not existing components. Every phase retains working domain behavior and avoids simultaneous UI/network/storage rewrites.

### Phase 0 — Establish a reliable baseline

**Work:** enable development crash capture; identify heap corruption; add build identity, input timing, internal/PSRAM and stack telemetry; correct Wi-Fi health flags; test startup/navigation loops; prevent older-cache publication; refresh UTC “Today” on rollover.

**Affected:** `sdkconfig.defaults`/configuration, `main/main.c`, `network_gate.c`, `weather_service.c`, `solar_service.c`, `pota_service.c`, `radio_spots_service.c`, `aircraft_service.c`, `logbook_service.c`/`logbook_stats.c`, host tests. Inspect map/camera/image ownership before assigning a crash cause.

**Dependencies:** reproducible hardware scenarios and matching crash symbols. **Complexity:** M–L. **Risk:** added diagnostics alter timing; capture overhead must be bounded. **Benefit:** fixes can be demonstrated rather than guessed.

**Exit:** repeated cold boots; 24-hour mixed-module soak; no known older-cache regression; measured touch latency; captured and resolved crash cause or an explicitly documented unresolved release blocker.

### Phase 1 — Consistent lifecycle, scheduling, and persistence contracts

**Work:** extract a small screen manager/navigation stack; use screen generations; update aircraft/APRS/POTA widgets in place; consolidate client gate use; add bounded scheduler/provider budgets; separate location contexts; serialize satellite commands; improve cache recovery and asset quotas.

**Affected:** `main/main.c`, proposed `ui/screen_manager.*`, `ui/page_header.*`, `service_scheduler.*`, `snapshot_meta.*`, `app_state.*`, `satellite_service.cpp`, `sd_storage.*`, relevant service adapters. Add map-buffer ownership tests before extracting `regional_map.*` from `pota_service.*`.

**Dependencies:** Phase 0 measurements and freshness tests. **Complexity:** L, delivered in narrow slices. **Risk:** cancellation, stream arbitration, and migration errors. **Benefit:** responsiveness and predictable service startup without replacing parsers/providers.

**Exit:** keyboard input stays responsive during refresh; stale worker completions are ignored; provider budgets respected; power-interruption recovery tested; station location changes consistently propagate.

### Phase 2 — Unified experience

**Work:** live Mission Overview; shared headers/status/settings sheets; unified watchlist; compact list patterns; shallow entity adapters; bounded event feed; Contact Lookup/logbook links.

**Affected:** proposed `ui/overview.*`, `ui/watchlist.*`, `entity_ref.*`, `mission_events.*`, `ui/settings.*`; existing dossier/list constructors in `main.c`; `wsjtx_service.*`, `logbook_query.*`, favorites adapters.

**Dependencies:** stable lifecycle and metadata. **Complexity:** M–L. **Risk:** migration of favorites and misleading cross-domain semantics. **Benefit:** the product begins to feel like one console rather than many apps.

**Exit:** every top-level screen has consistent navigation/status; favorite aliases editable; previous list state preserved; no unavailable lookup presented as current position; event overflow/deduplication behavior tested.

### Phase 3 — Selective depth and polish

**Work:** pick two or three wow features based on use; improve regional imagery and dossiers; add measured logbook indexes; optional multi-panel/provider cache service; production OTA/security release process.

**Affected:** feature-specific UI/service files, map/assets pipeline, logbook storage/index files, optional backend, `ota_service.*`, release documentation.

**Dependencies:** earlier phase acceptance gates, provider licensing/coverage decisions. **Complexity:** variable M–L. **Risk:** scope growth, bandwidth/assets, false precision. **Benefit:** richer features on a foundation that can support them.

**Exit:** feature-specific performance budgets and offline behavior; storage quotas enforced; release manifest/security and rollback tested separately from serial flashing.

## 22. What Not to Change

- Do not rewrite the working services or move everything to a new language/framework.
- Do not require a Mac or cloud backend for basic operation.
- Do not remove bounded collections in pursuit of “all data.” Show limits and add measured pagination/indexing instead.
- Do not conflate station location, RF home, and watched geography.
- Do not discard the compact logbook browser or recent regional-instrument styling.
- Do not port legacy LVGL 8 code blindly; reuse its design and lifecycle ideas.
- Do not remove transport serialization before establishing what concurrency the hosted network stack safely supports.
- Do not make all domain bodies identical or cram every domain onto the overview.
- Do not replace missing measurements with zero, stale positions with live ones, or inferred classifications with certainty.
- Do not add RF transmission, APRS messaging, automatic QSO logging, or security-fuse changes as incidental cleanup.
- Do not expose credentials in diagnostics or erase all settings to hide initialization errors.
- Do not treat SD installation as permission to ignore RAM lifetimes, asset quotas, or licensing.

## 23. Final Recommendation

Proceed with a stabilization-and-unification release. Preserve the architecture's useful service separation and the visual identity already earned. Make the shared seams explicit: lifetime, freshness, scheduling, location, navigation, and storage ownership.

The biggest improvement will not be another tile. It will be a panel that opens immediately, stays responsive, keeps the newest known information, explains its age, and connects a useful observation to its history with one predictable tap.

### First 10 things to do, in order

1. Enable useful development crash capture/build identification and reproduce the heap corruption; resolve the ownership defect before calling stability finished.
2. Add monotonic, context-aware snapshot publication so retries cannot replace newer RAM data with older saved data.
3. Measure touch/render/worker timing and memory; establish boot, navigation, and 24-hour soak acceptance checks.
4. Introduce screen generations and safe asynchronous completion; remove whole-screen aircraft refresh reconstruction first.
5. Audit every network client and add bounded scheduling/provider budgets while retaining the existing transport safety gate.
6. Correct station/RF-home/watched-region propagation and make satellite predictor updates task-owned.
7. Harden SD generation recovery, shorten blocking scans, and add disposable-asset quotas without risking durable logbook data.
8. Extract common navigation/header/status/input components and reorganize Settings around clear categories.
9. Make Mission Overview genuinely live and add a unified editable Watchlist with honest last-seen behavior.
10. Add a bounded cross-module event feed and Contact Lookup ↔ Logbook history, then choose the next two wow features from measured usage.
