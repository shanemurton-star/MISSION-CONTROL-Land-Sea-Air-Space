#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aprs_store.h"

static aprs_observation_t position(const char *call, int64_t time, double lat)
{
    aprs_observation_t p = {0};
    strlcpy(p.identity, call, sizeof(p.identity));
    strlcpy(p.callsign, call, sizeof(p.callsign));
    p.latitude = lat; p.longitude = -83;
    p.has_position = true; p.heard_at_utc = time;p.position_at_utc=time;
    p.source_mask = APRS_SOURCE_IS; p.type = APRS_STATION_MOBILE;
    return p;
}

int main(void)
{
    aprs_store_t *store = aprs_store_create(42, -83, 120);
    assert(store);
    aprs_track_t track;
    aprs_observation_t p = position("K8TEST-9", 10000, 42);
    aprs_store_apply(store, &p);
    p.heard_at_utc++;
    aprs_store_apply(store, &p); // Stationary jitter is not a new trail vertex.
    p.has_position = false; p.heard_at_utc++;
    aprs_store_apply(store, &p); // Status packets must not create position fixes.
    assert(aprs_store_copy_track(store, "k8test-9", &track) && track.count == 1);
    for (unsigned i = 0; i < 40; ++i) {
        p = position("K8TEST-9", 10100 + i, 42 + i * 0.001);
        aprs_store_apply(store, &p);
    }
    assert(aprs_store_copy_track(store, "K8TEST-9", &track) && track.count == APRS_TRACK_MAX);
    assert(track.points[0].heard_at_utc == 10108 && track.points[31].heard_at_utc == 10139);
    p = position("K8TEST-9", 9000, 10); // Late packet cannot rewind the track.
    aprs_store_apply(store, &p);
    assert(aprs_store_copy_track(store, "K8TEST-9", &track) && track.points[31].heard_at_utc == 10139);
    p = position("K8TEST-9", 18000, 43); aprs_store_apply(store, &p);
    assert(aprs_store_copy_track(store, "K8TEST-9", &track) && track.count == 1);
    p.has_position = false; p.heard_at_utc = 26000; aprs_store_apply(store, &p);
    aprs_store_expire(store, 26000);
    assert(aprs_store_copy_track(store, "K8TEST-9", &track) && track.count == 0);
    aprs_store_destroy(store);

    store = aprs_store_create(42, -83, 120);
    p = position("EXPIRE", 10000, 42); aprs_store_apply(store, &p);
    p = position("KEEP", 17000, 42); aprs_store_apply(store, &p);
    aprs_store_expire(store, 18000);
    assert(!aprs_store_copy_track(store, "EXPIRE", &track));
    assert(aprs_store_copy_track(store, "KEEP", &track) && track.count == 1);
    aprs_store_destroy(store);

    store = aprs_store_create(42, -83, 120);
    for (unsigned i = 0; i < APRS_STATION_CAPACITY + 1; ++i) {
        char call[20]; snprintf(call, sizeof(call), "TEST%u", i);
        p = position(call, 20000 + i, 42 + i * 0.001); aprs_store_apply(store, &p);
    }
    assert(!aprs_store_copy_track(store, "TEST0", &track));
    assert(aprs_store_copy_track(store, "TEST160", &track) && track.count == 1);
    char favorites[APRS_FAVORITES_MAX][APRS_CALLSIGN_LENGTH] = {0};
    strcpy(favorites[0], "test160"); aprs_store_set_favorites(store, favorites);
    aprs_snapshot_t *snapshot = calloc(1, sizeof(*snapshot)); assert(snapshot);
    aprs_store_snapshot(store, 161, 1, 20200, snapshot);
    assert(snapshot->tracked_total == APRS_STATION_CAPACITY);
    assert(snapshot->station_count == APRS_SNAPSHOT_MAX);
    assert(!strcmp(snapshot->stations[0].observation.identity, "TEST160"));
    assert(!strcmp(snapshot->stations[1].observation.identity, "TEST1"));
    free(snapshot); aprs_store_destroy(store);
    puts("APRS store tests passed: trail bounds, jitter/status, age, late packets, compaction, eviction, favorite priority.");
}
