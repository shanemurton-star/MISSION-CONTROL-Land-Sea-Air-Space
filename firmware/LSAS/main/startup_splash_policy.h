#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { STARTUP_SPLASH_MIN_MS=5000, STARTUP_SPLASH_TIMEOUT_MS=20000 };
/* Elapsed time starts when the completed first frame becomes visible, not
 * when widgets are created. Never block the UI or network startup tasks. */
static inline bool startup_splash_can_finish(uint32_t elapsed,bool setup_complete,
                                             bool wifi_configured,bool weather_ready,
                                             bool maritime_ready)
{
    return elapsed>=STARTUP_SPLASH_MIN_MS &&
        (!setup_complete || !wifi_configured || (weather_ready && maritime_ready) ||
         elapsed>=STARTUP_SPLASH_TIMEOUT_MS);
}
