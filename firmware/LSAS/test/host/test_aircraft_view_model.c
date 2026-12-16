#include "aircraft_view_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    aircraft_result_t result = {0};
    aircraft_target_binding_t binding;
    result.snapshot_revision = 4;
    result.snapshot.target_count = 2;
    strcpy(result.snapshot.targets[0].hex, "ABC123");
    strcpy(result.snapshot.targets[1].hex, "def456");
    assert(aircraft_view_bind(&binding, &result, 0));
    assert(aircraft_view_resolve(&binding, &result) == 0);
    strcpy(result.snapshot.targets[0].hex, "DEF456");
    strcpy(result.snapshot.targets[1].hex, "abc123");
    ++result.snapshot_revision;
    assert(aircraft_view_resolve(&binding, &result) == 1);
    result.snapshot.target_count = 1;
    assert(aircraft_view_resolve(&binding, &result) == SIZE_MAX);

    result.snapshot.targets[0].hex[0] = '\0';
    assert(aircraft_view_bind(&binding, &result, 0));
    assert(aircraft_view_resolve(&binding, &result) == 0);
    ++result.snapshot_revision;
    assert(aircraft_view_resolve(&binding, &result) == SIZE_MAX);
    assert(!aircraft_view_bind(&binding, &result, 1));
    assert(aircraft_view_resolve(&binding, &result) == SIZE_MAX);
    result.snapshot.target_count = AIRCRAFT_MAX_TARGETS + 1;
    assert(!aircraft_view_bind(&binding, &result, AIRCRAFT_MAX_TARGETS));
    memset(result.snapshot.targets[0].hex, 'A', sizeof(result.snapshot.targets[0].hex));
    assert(!aircraft_view_bind(&binding, &result, 0));
    assert(!aircraft_view_bind(NULL, &result, 0));
    assert(!aircraft_view_bind(&binding, NULL, 0));
    assert(aircraft_view_resolve(NULL, &result) == SIZE_MAX);
    assert(aircraft_view_resolve(&binding, NULL) == SIZE_MAX);
    puts("aircraft view model tests passed");
    return 0;
}
