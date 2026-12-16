#pragma once

/* Install once at boot, before any application JSON users/tasks start.
 * Shared cJSON hooks must never be switched per request or per service. */
void json_memory_init(void);
