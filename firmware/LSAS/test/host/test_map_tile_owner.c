#include "map_tile_owner.h"
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { map_tile_owner_t *owner; uint8_t *data; } reader_t;
static void *reader(void *argument)
{
    reader_t *view = argument;
    for (unsigned i = 0; i < 10000; ++i) {
        map_tile_owner_retain(view->owner);
        assert(view->data[0] == 42 && view->data[255] == 7);
        map_tile_owner_release(view->owner);
    }
    map_tile_owner_release(view->owner);
    return NULL;
}

int main(void)
{
    map_tile_owner_release(NULL);
    map_tile_owner_retain(NULL);
    assert(!map_tile_owner_adopt(NULL, 0, NULL));
    map_tile_owner_t *old = map_tile_owner_create();
    assert(old);
    uint8_t *data[MAP_TILE_OWNER_CAPACITY];
    for (size_t i = 0; i < MAP_TILE_OWNER_CAPACITY; ++i) {
        data[i] = malloc(256);
        assert(data[i]);
        data[i][0] = (uint8_t)i;
        assert(map_tile_owner_adopt(old, i, data[i]));
    }
    uint8_t *extra = malloc(256);
    assert(!map_tile_owner_adopt(old, MAP_TILE_OWNER_CAPACITY, extra));
    assert(!map_tile_owner_adopt(old, 0, extra));
    free(extra);
    map_tile_owner_retain(old); /* Main map. */
    map_tile_owner_retain(old); /* Trail overlay. */
    map_tile_owner_release(old); /* Service switches to another region. */
    map_tile_owner_t *next = map_tile_owner_create();
    assert(next);
    assert(map_tile_owner_adopt(next, 0, malloc(128)));
    map_tile_owner_release(next);
    for (size_t i = 0; i < MAP_TILE_OWNER_CAPACITY; ++i) assert(data[i][0] == i);
    map_tile_owner_release(old); /* Main map closes; trail still holds it. */
    assert(data[11][0] == 11);
    map_tile_owner_release(old);

    map_tile_owner_t *shared = map_tile_owner_create();
    uint8_t *bytes = malloc(256);
    assert(shared && bytes);
    bytes[0] = 42; bytes[255] = 7;
    assert(map_tile_owner_adopt(shared, 0, bytes));
    assert(!map_tile_owner_adopt(shared, 1, bytes)); /* Never double-own an allocation. */
    reader_t view = {shared, bytes};
    pthread_t threads[4];
    map_tile_owner_retain(shared); /* Deterministic lease during adoption check. */
    for (unsigned i = 0; i < 4; ++i) {
        map_tile_owner_retain(shared);
        assert(pthread_create(&threads[i], NULL, reader, &view) == 0);
    }
    extra = malloc(32);
    assert(!map_tile_owner_adopt(shared, 1, extra)); /* Leased frames are immutable. */
    free(extra);
    map_tile_owner_release(shared);
    map_tile_owner_release(shared);
    for (unsigned i = 0; i < 4; ++i) assert(pthread_join(threads[i], NULL) == 0);
    puts("Map tile ownership tests passed: shared generations, delayed readers, concurrent release, adoption guards.");
    return 0;
}
