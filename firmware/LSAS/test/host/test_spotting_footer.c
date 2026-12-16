#include "spotting_footer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sp_view_t v;
static spotting_footer_t f;
static void reset(void) {
  memset(&v, 0, sizeof(v));
  v.wifi_online = v.history_available = true;
  v.sampled_ms = 10000;
  for (unsigned i = 0; i < 3; i++) {
    v.source_enabled[i] = true;
    v.sources[i].state = SP_LIMITED;
  }
  v.sources[0].state = SP_CONNECTED;
  v.timing[0].action = FEED_STREAMING;
  v.timing[1] = (feed_timing_t){.action = FEED_REFRESH, .deadline_ms = 40000};
  v.timing[2] = (feed_timing_t){.action = FEED_REFRESH, .deadline_ms = 30000};
}
int main(void) {
  reset();
  spotting_footer_format(&v, &f);
  assert(!f.severity && strstr(f.issue, "Cluster + PSK + POTA"));
  assert(!strcmp(f.timing, "POTA refresh 0:20 / Cluster streaming"));
  v.sampled_ms = 31000;
  spotting_footer_format(&v, &f);
  assert(strstr(f.timing, "POTA refresh due"));
  /* UTC changes do not participate in monotonic countdowns. */
  v.sources[2].last_event = -999999;
  spotting_footer_format(&v, &f);
  assert(strstr(f.timing, "POTA refresh due"));
  reset();
  v.sources[1].state = SP_RATE_LIMITED;
  v.timing[1].action = FEED_RETRY;
  v.timing[1].deadline_ms = 15000;
  spotting_footer_format(&v, &f);
  assert(strstr(f.issue, "PSK rate limited") &&
         strstr(f.timing, "PSK retry 0:05"));
  v.save_error = ESP_ERR_INVALID_ARG;
  v.sources[0].state = SP_ERROR;
  spotting_footer_format(&v, &f);
  assert(f.severity == 2 && !strcmp(f.issue, "Watch/settings save failed"));
  v.save_error = ESP_OK;
  spotting_footer_format(&v, &f);
  assert(strstr(f.issue, "Cluster connection/update failed"));
  reset();
  v.wifi_online = false;
  spotting_footer_format(&v, &f);
  assert(!strcmp(f.issue, "Wi-Fi offline") &&
         strstr(f.timing, "waiting for Wi-Fi"));
  reset();
  v.history_available = false;
  spotting_footer_format(&v, &f);
  assert(strstr(f.issue, "SD history unavailable"));
  reset();
  v.sources[2].state = SP_EMPTY;
  spotting_footer_format(&v, &f);
  assert(!f.severity);
  v.sources[2].state = SP_STALE;
  spotting_footer_format(&v, &f);
  assert(strstr(f.issue, "POTA cached/stale"));
  reset();
  v.timing[2].action = FEED_WAITING_NETWORK;
  spotting_footer_format(&v, &f);
  assert(strstr(f.timing, "POTA waiting for network"));
  v.timing[2].action = FEED_REFRESHING;
  spotting_footer_format(&v, &f);
  assert(strstr(f.timing, "POTA refreshing"));
  v.timing[2].action = FEED_WAITING_RESOURCES;
  spotting_footer_format(&v, &f);
  assert(strstr(f.timing, "POTA waiting for resources"));
  reset();
  for (unsigned i = 0; i < 3; i++) {
    v.timing[i].action = FEED_UNSCHEDULED;
    v.timing[i].deadline_ms = 0;
  }
  spotting_footer_format(&v, &f);
  assert(!strcmp(f.timing, "Sources not scheduled"));
  for (unsigned i = 0; i < 3; i++)
    v.source_enabled[i] = false;
  spotting_footer_format(&v, &f);
  assert(!strcmp(f.timing, "Sources disabled"));
  reset();
  v.sampled_ms = (1ULL << 32) + 10000;
  v.timing[2].deadline_ms = v.sampled_ms + 12000;
  v.timing[1].deadline_ms = 0;
  spotting_footer_format(&v, &f);
  assert(strstr(f.timing, "POTA refresh 0:12"));
  reset();
  v.timing[0] =
      (feed_timing_t){.action = FEED_CONNECTING, .deadline_ms = 12000};
  spotting_footer_format(&v, &f);
  assert(!strcmp(f.timing, "Cluster starts 0:02"));
  v.sampled_ms = 12001;
  spotting_footer_format(&v, &f);
  assert(!strcmp(f.timing, "Cluster connecting"));
  reset();
  v.sources[0].state = SP_ERROR;
  const struct {
    sp_source_problem_t cause;
    const char *message;
  } problems[] = {{SP_PROBLEM_DNS, "host lookup failed / check saved host"},
                  {SP_PROBLEM_TCP, "server connection failed"},
                  {SP_PROBLEM_SOCKET, "socket setup failed"},
                  {SP_PROBLEM_LOGIN, "login not confirmed"},
                  {SP_PROBLEM_CLOSED, "connection closed"},
                  {SP_PROBLEM_MEMORY, "waiting for memory reserve"}};
  for (unsigned i = 0; i < sizeof(problems) / sizeof(*problems); i++) {
    v.sources[0].problem = problems[i].cause;
    spotting_footer_format(&v, &f);
    assert(strstr(f.issue, problems[i].message) &&
           strstr(f.source[0], problems[i].message));
  }
  v.sources[0].state = SP_CONNECTED;
  spotting_footer_format(&v, &f);
  assert(!strstr(f.issue, "memory reserve") &&
         !strstr(f.source[0], "memory reserve"));
  puts("Spotting footer PASS: save/source priority, recovery, rate limit, "
       "empty/stale, Wi-Fi, SD, streaming, actual retry/refresh deadlines, "
       "admission/resource waits, overdue/unknown plans, UTC independence and "
       ">32-bit uptime.");
}
