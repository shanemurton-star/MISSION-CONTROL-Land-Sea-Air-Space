#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "radio_band_activity.h"


int main(void)
{
    radio_spots_snapshot_t snapshot = {0};
    radio_spot_t spot = {.mode_bit = RADIO_MODE_FT8, .distance_miles = 100};
    snprintf(spot.sender, sizeof(spot.sender), "K1TEST");
    snprintf(spot.sender_grid, sizeof(spot.sender_grid), "FN42");
    for (unsigned i = 0; i < 100; ++i) radio_band_activity_add(&snapshot, &spot, 5);
    spot.mode_bit = RADIO_MODE_CW; spot.distance_miles = 300;
    snprintf(spot.sender, sizeof(spot.sender), "G1TEST");
    radio_band_activity_add(&snapshot, &spot, 5);
    radio_band_activity_t result;
    radio_band_activity_select(&snapshot, 5, RADIO_MODE_FT8, &result);
    assert(result.reports == 100 && result.farthest_miles == 100);
    radio_band_activity_select(&snapshot, 5, 0xFF, &result);
    assert(result.reports == 101 && result.farthest_miles == 300);
    assert(!strcmp(result.farthest_call, "G1TEST"));
    spot.sender_grid[0] = 0; spot.distance_miles = 900;
    radio_band_activity_add(&snapshot, &spot, 5);
    radio_band_activity_select(&snapshot, 5, RADIO_MODE_CW, &result);
    assert(result.reports == 2 && result.farthest_miles == 300);
    spot.mode_bit = 3; radio_band_activity_add(&snapshot, &spot, 5);
    radio_band_activity_add(&snapshot, &spot, -1);
    radio_band_activity_select(&snapshot, 11, 0xFF, &result); assert(result.reports == 0);
    snapshot.activity[5][0].reports = UINT16_MAX;
    spot.mode_bit = RADIO_MODE_FT8; radio_band_activity_add(&snapshot, &spot, 5);
    radio_band_activity_select(&snapshot, 5, 0xFF, &result); assert(result.reports == UINT16_MAX);

    puts("Radio band activity tests passed; removed HF settings tests are archival.");
}
