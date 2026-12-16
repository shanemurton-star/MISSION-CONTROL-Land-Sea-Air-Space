#include "snapshot_policy.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    assert(snapshot_cache_should_restore(false, 0, 100));
    assert(snapshot_cache_should_restore(false, 0, 0));
    assert(!snapshot_cache_should_restore(true, 200, 100));
    assert(!snapshot_cache_should_restore(true, 200, 200));
    assert(snapshot_cache_should_restore(true, 200, 201));
    assert(!snapshot_cache_should_restore(true, 200, 0));
    assert(!snapshot_cache_should_restore(true, 0, 200));
    assert(!snapshot_cache_should_restore(true, -1, 200));
    puts("Snapshot cache policy tests passed: older/equal/unknown/newer timestamps.");
    return 0;
}
