#include "aprs_store.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_heap_caps.h"

struct aprs_store {
    double home_latitude;
    double home_longitude;
    uint16_t expiration_minutes;
    size_t count;
    aprs_station_t stations[APRS_STATION_CAPACITY];
    aprs_track_t tracks[APRS_STATION_CAPACITY];
    char favorites[APRS_FAVORITES_MAX][APRS_CALLSIGN_LENGTH];
};

static float distance_and_bearing(double lat1, double lon1, double lat2, double lon2,
                                  float *bearing)
{
    const double radians = M_PI / 180.0;
    double phi1 = lat1 * radians, phi2 = lat2 * radians;
    double dphi = (lat2 - lat1) * radians, dlambda = (lon2 - lon1) * radians;
    double a = sin(dphi / 2) * sin(dphi / 2) + cos(phi1) * cos(phi2) *
        sin(dlambda / 2) * sin(dlambda / 2);
    double distance = 3958.7613 * 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
    double y = sin(dlambda) * cos(phi2);
    double x = cos(phi1) * sin(phi2) - sin(phi1) * cos(phi2) * cos(dlambda);
    double degrees = atan2(y, x) / radians;
    if (degrees < 0) degrees += 360.0;
    if (bearing) *bearing = (float)degrees;
    return (float)distance;
}

aprs_store_t *aprs_store_create(double home_latitude, double home_longitude,
                                uint16_t expiration_minutes)
{
    aprs_store_t *store = heap_caps_calloc(1, sizeof(*store),
                                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!store) store = calloc(1, sizeof(*store));
    if (store) {
        store->home_latitude = home_latitude;
        store->home_longitude = home_longitude;
        store->expiration_minutes = expiration_minutes ? expiration_minutes : 120;
    }
    return store;
}

void aprs_store_destroy(aprs_store_t *store) { free(store); }

void aprs_store_set_home(aprs_store_t *store, double latitude, double longitude)
{
    if (!store) return;
    store->home_latitude = latitude; store->home_longitude = longitude;
    for (size_t i = 0; i < store->count; ++i) {
        aprs_observation_t *observation = &store->stations[i].observation;
        if (!observation->has_position) continue;
        store->stations[i].distance_miles = distance_and_bearing(
            latitude, longitude, observation->latitude, observation->longitude,
            &store->stations[i].bearing_degrees);
    }
}

void aprs_store_set_expiration(aprs_store_t *store, uint16_t expiration_minutes)
{
    if (store && expiration_minutes) store->expiration_minutes = expiration_minutes;
}

static size_t find_station(aprs_store_t *store, const char *identity)
{
    for (size_t i = 0; i < store->count; ++i)
        if (!strcasecmp(store->stations[i].observation.identity, identity)) return i;
    return SIZE_MAX;
}

void aprs_store_set_favorites(aprs_store_t *store, const char favorites[APRS_FAVORITES_MAX][APRS_CALLSIGN_LENGTH])
{
    if (store && favorites) memcpy(store->favorites, favorites, sizeof(store->favorites));
}

static size_t oldest_station(aprs_store_t *store)
{
    size_t index = 0;
    for (size_t i = 1; i < store->count; ++i)
        if (store->stations[i].observation.heard_at_utc <
            store->stations[index].observation.heard_at_utc) index = i;
    return index;
}

void aprs_store_apply(aprs_store_t *store, const aprs_observation_t *observation)
{
    if (!store || !observation || !observation->identity[0]) return;
    size_t index = find_station(store, observation->identity);
    if (index == SIZE_MAX) {
        index = store->count < APRS_STATION_CAPACITY ? store->count++ : oldest_station(store);
        memset(&store->stations[index], 0, sizeof(store->stations[index]));
        memset(&store->tracks[index], 0, sizeof(store->tracks[index]));
    }
    aprs_observation_t *previous = &store->stations[index].observation;
    if (observation->heard_at_utc < previous->heard_at_utc) return;
    aprs_track_t *track = &store->tracks[index];
    /* Record real position packets only, not carried-forward positions on
     * status packets. Bound both memory and history to the last two hours. */
    if (observation->has_position && observation->position_at_utc > 0) {
        size_t keep = 0;
        for (size_t i = 0; i < track->count; ++i)
            if (track->points[i].heard_at_utc >= observation->position_at_utc - 7200)
                track->points[keep++] = track->points[i];
        track->count = keep;
        aprs_track_point_t *last = keep ? &track->points[keep - 1] : NULL;
        if (!last || (observation->position_at_utc > last->heard_at_utc &&
            (fabs(observation->latitude - last->latitude) > 0.00001 ||
             fabs(observation->longitude - last->longitude) > 0.00001))) {
            if (track->count == APRS_TRACK_MAX) {
                memmove(track->points, track->points + 1, (APRS_TRACK_MAX - 1) * sizeof(track->points[0]));
                track->count--;
            }
            track->points[track->count++] = (aprs_track_point_t){observation->latitude,
                observation->longitude, observation->position_at_utc};
        }
    }
    aprs_observation_t merged = *observation;
    merged.packet_count = previous->packet_count + 1;
    merged.source_mask |= previous->source_mask;
    if (!merged.has_position && previous->has_position) {
        merged.latitude = previous->latitude; merged.longitude = previous->longitude;
        merged.position_at_utc=previous->position_at_utc;
        merged.has_position = true; merged.symbol_table = previous->symbol_table;
        merged.symbol_code = previous->symbol_code;
    }
    if (!merged.has_speed && previous->has_speed) {
        merged.speed_mph = previous->speed_mph; merged.has_speed = true;
    }
    if (!merged.has_course && previous->has_course) {
        merged.course_degrees = previous->course_degrees; merged.has_course = true;
    }
    if (!merged.has_altitude && previous->has_altitude) {
        merged.altitude_feet = previous->altitude_feet; merged.has_altitude = true;
    }
    if (!merged.comment[0]) strlcpy(merged.comment, previous->comment, sizeof(merged.comment));
    store->stations[index].observation = merged;
    if (merged.has_position) {
        store->stations[index].distance_miles = distance_and_bearing(
            store->home_latitude, store->home_longitude, merged.latitude, merged.longitude,
            &store->stations[index].bearing_degrees);
    } else {
        store->stations[index].distance_miles = NAN;
        store->stations[index].bearing_degrees = NAN;
    }
}

void aprs_store_expire(aprs_store_t *store, int64_t now_utc)
{
    if (!store || now_utc <= 0) return;
    int64_t cutoff = now_utc - (int64_t)store->expiration_minutes * 60;
    size_t output = 0;
    for (size_t i = 0; i < store->count; ++i) {
        if (store->stations[i].observation.heard_at_utc < cutoff) continue;
        aprs_track_t *track = &store->tracks[i];
        size_t kept = 0;
        for (size_t j = 0; j < track->count; ++j)
            if (track->points[j].heard_at_utc >= now_utc - 7200) track->points[kept++] = track->points[j];
        track->count = kept;
        if (output != i) {
            store->stations[output] = store->stations[i];
            store->tracks[output] = store->tracks[i];
        }
        output++;
    }
    store->count = output;
}

bool aprs_store_copy_track(aprs_store_t *store, const char *identity, aprs_track_t *track)
{
    if (!store || !identity || !track) return false;
    size_t index = find_station(store, identity);
    if (index == SIZE_MAX) { memset(track, 0, sizeof(*track)); return false; }
    *track = store->tracks[index]; return true;
}

static int station_order(const void *left, const void *right)
{
    const aprs_station_t *a = left, *b = right;
    if (a->observation.has_position != b->observation.has_position)
        return a->observation.has_position ? -1 : 1;
    if (a->observation.has_position && b->observation.has_position) {
        if (a->distance_miles < b->distance_miles) return -1;
        if (a->distance_miles > b->distance_miles) return 1;
    }
    if (a->observation.heard_at_utc > b->observation.heard_at_utc) return -1;
    if (a->observation.heard_at_utc < b->observation.heard_at_utc) return 1;
    return 0;
}

void aprs_store_snapshot(aprs_store_t *store, uint32_t packets_received,
                         uint32_t revision, int64_t now_utc, aprs_snapshot_t *snapshot)
{
    if (!store || !snapshot) return;
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->schema_version = 2;
    snapshot->revision = revision;
    snapshot->fetched_at_utc = now_utc;
    snapshot->packets_received = packets_received;
    snapshot->tracked_total = (uint16_t)store->count;
    for (size_t i = 0; i < store->count; ++i) {
        switch (store->stations[i].observation.type) {
        case APRS_STATION_MOBILE: snapshot->mobile_count++; break;
        case APRS_STATION_FIXED: snapshot->fixed_count++; break;
        case APRS_STATION_WEATHER: snapshot->weather_count++; break;
        case APRS_STATION_DIGIPEATER: case APRS_STATION_IGATE:
            snapshot->infrastructure_count++; break;
        default: break;
        }
    }
    size_t count = store->count < APRS_SNAPSHOT_MAX ? store->count : APRS_SNAPSHOT_MAX;
    /* Rank the whole store before truncating: a watched station must not be
     * lost merely because it was heard after the first 64 entries. */
    uint16_t order[APRS_STATION_CAPACITY];
    bool favorite[APRS_STATION_CAPACITY] = {0};
    for (size_t i = 0; i < store->count; ++i) {
        for (size_t f = 0; f < APRS_FAVORITES_MAX; ++f)
            if (store->favorites[f][0] && !strcasecmp(store->favorites[f], store->stations[i].observation.identity))
                favorite[i] = true;
        size_t position = i;
        while (position > 0) {
            uint16_t prior = order[position - 1];
            bool before = favorite[i] != favorite[prior] ? favorite[i] :
                station_order(&store->stations[i], &store->stations[prior]) < 0;
            if (!before) break;
            order[position] = prior; position--;
        }
        order[position] = i;
    }
    for (size_t i = 0; i < count; ++i) snapshot->stations[i] = store->stations[order[i]];
    snapshot->station_count = (uint8_t)count;
}
