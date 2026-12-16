#include "map_tile_owner.h"
#include <stdlib.h>

struct map_tile_owner {
    unsigned references;
    void *allocations[MAP_TILE_OWNER_CAPACITY];
};

map_tile_owner_t *map_tile_owner_create(void)
{
    map_tile_owner_t *owner = calloc(1, sizeof(*owner));
    if (owner) owner->references = 1;
    return owner;
}

void map_tile_owner_retain(map_tile_owner_t *owner)
{
    if (owner) __atomic_add_fetch(&owner->references, 1, __ATOMIC_RELAXED);
}

void map_tile_owner_release(map_tile_owner_t *owner)
{
    if (!owner || __atomic_sub_fetch(&owner->references, 1, __ATOMIC_ACQ_REL)) return;
    for (size_t i = 0; i < MAP_TILE_OWNER_CAPACITY; ++i) free(owner->allocations[i]);
    free(owner);
}

bool map_tile_owner_adopt(map_tile_owner_t *owner, size_t index, void *allocation)
{
    if (!owner || !allocation || index >= MAP_TILE_OWNER_CAPACITY || owner->allocations[index])
        return false;
    if (__atomic_load_n(&owner->references, __ATOMIC_RELAXED) != 1) return false;
    for (size_t i = 0; i < MAP_TILE_OWNER_CAPACITY; ++i)
        if (owner->allocations[i] == allocation) return false;
    owner->allocations[index] = allocation;
    return true;
}
