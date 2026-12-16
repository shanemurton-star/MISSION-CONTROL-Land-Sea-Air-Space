#pragma once
#include <stdbool.h>
#include <stddef.h>

#define MAP_TILE_OWNER_CAPACITY 12U
typedef struct map_tile_owner map_tile_owner_t;
map_tile_owner_t *map_tile_owner_create(void);
/* Caller must already own a reference (or hold the publisher's mutex). */
void map_tile_owner_retain(map_tile_owner_t *owner);
void map_tile_owner_release(map_tile_owner_t *owner);
/* Single publisher only, before leasing; adopts on success. On failure the
 * caller still owns a new allocation (never re-free an already adopted one). */
bool map_tile_owner_adopt(map_tile_owner_t *owner, size_t index, void *allocation);
