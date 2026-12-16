#include "spotting_footer.h"
#include <stdio.h>
#include <string.h>
static const char *names[] = {"Cluster", "PSK", "POTA"};
static const char *states[] = {"unconfigured", "connecting",   "connected",
                               "limited",      "stale",        "disconnected",
                               "error",        "rate limited", "empty sample"};
static void action(const sp_view_t *v, unsigned i, char *s, size_t n) {
  const feed_timing_t *t = v->timing + i;
  const char *label = names[i];
  if (!v->source_enabled[i]) {
    snprintf(s, n, "%s disabled", label);
    return;
  }
  const char *verb = t->action == FEED_REFRESH ? "refresh"
                     : t->action == FEED_RETRY ? "retry"
                                               : "starts";
  if (t->action == FEED_REFRESH || t->action == FEED_RETRY ||
      (t->action == FEED_CONNECTING && t->deadline_ms > v->sampled_ms)) {
    if (!t->deadline_ms) {
      snprintf(s, n, "%s not scheduled", label);
      return;
    }
    uint64_t left = t->deadline_ms > v->sampled_ms
                        ? (t->deadline_ms - v->sampled_ms + 999) / 1000
                        : 0;
    if (!left)
      snprintf(s, n, "%s %s due", label, verb);
    else
      snprintf(s, n, "%s %s %llu:%02llu", label, verb,
               (unsigned long long)(left / 60),
               (unsigned long long)(left % 60));
    return;
  }
  const char *word = t->action == FEED_WAITING_RESOURCES
                         ? "waiting for resources"
                     : t->action == FEED_WAITING_NETWORK ? "waiting for network"
                     : t->action == FEED_REFRESHING      ? "refreshing"
                     : t->action == FEED_STREAMING       ? "streaming"
                     : t->action == FEED_CONNECTING      ? "connecting"
                     : t->action == FEED_WAITING_WIFI    ? "waiting for Wi-Fi"
                     : t->action == FEED_DISABLED        ? "disabled"
                                                         : "not scheduled";
  snprintf(s, n, "%s %s", label, word);
}
static const char *problem(const sp_source_status_t *source) {
  if (source->state != SP_ERROR && source->state != SP_DISCONNECTED)
    return "";
  switch (source->problem) {
  case SP_PROBLEM_DNS:
    return "host lookup failed / check saved host";
  case SP_PROBLEM_TCP:
    return "server connection failed";
  case SP_PROBLEM_LOGIN:
    return "login not confirmed";
  case SP_PROBLEM_SOCKET:
    return "socket setup failed";
  case SP_PROBLEM_CLOSED:
    return "connection closed";
  case SP_PROBLEM_MEMORY:
    return "waiting for memory reserve";
  default:
    return "";
  }
}
void spotting_footer_format(const sp_view_t *v, spotting_footer_t *f) {
  memset(f, 0, sizeof(*f));
  bool any = false;
  int chosen = -1, stream = -1;
  uint64_t earliest = UINT64_MAX;
  for (unsigned i = 0; i < 3; i++) {
    char timing[96];
    action(v, i, timing, sizeof(timing));
    const char *cause = problem(v->sources + i);
    snprintf(f->source[i], sizeof(f->source[i]), "%s / %s%s%s%s", timing,
             states[v->sources[i].state <= SP_EMPTY ? v->sources[i].state
                                                    : SP_ERROR],
             v->timing[i].error ? " / last update failed" : "",
             cause[0] ? " / " : "", cause);
    if (!v->source_enabled[i])
      continue;
    any = true;
    if (v->timing[i].action == FEED_STREAMING)
      stream = i;
    if (v->timing[i].action == FEED_REFRESHING ||
        v->timing[i].action == FEED_WAITING_NETWORK ||
        v->timing[i].action == FEED_WAITING_RESOURCES ||
        (v->timing[i].action == FEED_CONNECTING &&
         v->timing[i].deadline_ms <= v->sampled_ms)) {
      if (earliest != 0) {
        chosen = i;
        earliest = 0;
      }
    } else if (v->timing[i].deadline_ms &&
               v->timing[i].deadline_ms < earliest &&
               (v->timing[i].action == FEED_REFRESH ||
                v->timing[i].action == FEED_RETRY ||
                v->timing[i].action == FEED_CONNECTING)) {
      chosen = i;
      earliest = v->timing[i].deadline_ms;
    }
  }
  if (v->save_error != ESP_OK || v->readonly) {
    snprintf(f->issue, sizeof(f->issue), "%s",
             v->readonly ? "Saved rules are read-only"
                         : "Watch/settings save failed");
    f->severity = 2;
  } else if (!v->wifi_online && any) {
    snprintf(f->issue, sizeof(f->issue), "Wi-Fi offline");
    f->severity = 1;
  } else {
    /* Stable priority, not rotating messages. Related stale/error symptoms use
     * one source line; all sources remain accessible in details. */
    for (unsigned pass = 0; pass < 2 && !f->issue[0]; pass++)
      for (unsigned i = 0; i < 3; i++) {
        if (!v->source_enabled[i])
          continue;
        sp_source_state_t state = v->sources[i].state;
        const char *why = state == SP_RATE_LIMITED ? "rate limited"
                          : state == SP_ERROR      ? "connection/update failed"
                          : state == SP_DISCONNECTED ? "disconnected"
                          : v->timing[i].error       ? "last update failed"
                          : state == SP_STALE        ? "cached/stale reports"
                                                     : NULL;
        const char *cause = problem(v->sources + i);
        if (cause[0])
          why = cause;
        bool critical = state == SP_ERROR || state == SP_RATE_LIMITED ||
                        state == SP_DISCONNECTED || v->timing[i].error;
        if (why && critical == (pass == 0)) {
          snprintf(f->issue, sizeof(f->issue), "%s %s", names[i], why);
          f->severity = 1;
          break;
        }
      }
    if (!f->issue[0] && !v->history_available) {
      snprintf(f->issue, sizeof(f->issue),
               "SD history unavailable / watches retained");
      f->severity = 1;
    }
    if (!f->issue[0]) {
      char enabled[64] = "";
      for (unsigned i = 0; i < 3; i++)
        if (v->source_enabled[i]) {
          if (enabled[0])
            strcat(enabled, " + ");
          strcat(enabled, names[i]);
        }
      snprintf(f->issue, sizeof(f->issue), "%s / coverage limited",
               any ? enabled : "No enabled sources");
    }
  }
  if (!v->wifi_online && any)
    snprintf(f->timing, sizeof(f->timing), "Sources waiting for Wi-Fi");
  else {
    char a[96] = "", b[48] = "";
    if (chosen >= 0)
      action(v, chosen, a, sizeof(a));
    if (stream >= 0 && stream != chosen)
      action(v, stream, b, sizeof(b));
    snprintf(f->timing, sizeof(f->timing), "%s%s%s", a,
             a[0] && b[0] ? " / " : "", b);
    if (!f->timing[0])
      snprintf(f->timing, sizeof(f->timing), "%s",
               any ? "Sources not scheduled" : "Sources disabled");
  }
}
