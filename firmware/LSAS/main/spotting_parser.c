#include "spotting_parser.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
void sp_stream_feed(sp_stream_t *s, const uint8_t *bytes, size_t length,
                    sp_line_fn line, sp_send_fn send, void *ctx) {
  for (size_t i = 0; i < length; i++) {
    uint8_t c = bytes[i];
    if (s->telnet == 1) {
      if (c == 250)
        s->telnet = 3;
      else if (c >= 251 && c <= 254) {
        s->command = c;
        s->telnet = 2;
      } else
        s->telnet = 0;
      continue;
    }
    if (s->telnet == 2) {
      if (send && (s->command == 251 || s->command == 253)) {
        uint8_t reply[] = {255, s->command == 251 ? 254 : 252, c};
        send(ctx, reply, 3);
      }
      s->telnet = 0;
      continue;
    }
    if (s->telnet == 3) {
      if (c == 255)
        s->telnet = 4;
      continue;
    }
    if (s->telnet == 4) {
      s->telnet = c == 240 ? 0 : 3;
      continue;
    }
    if (c == 255) {
      s->telnet = 1;
      continue;
    }
    if (s->ansi) {
      if (s->ansi == 1 && c == '[')
        s->ansi = 2;
      else if (s->ansi == 1 || (c >= 64 && c <= 126))
        s->ansi = 0;
      continue;
    }
    if (c == 27) {
      s->ansi = 1;
      continue;
    }
    if (c == '\r' || c == 7)
      continue;
    if (c == '\n') {
      if (!s->dropping && s->used) {
        s->line[s->used] = 0;
        line(ctx, s->line);
        s->lines++;
      }
      s->used = 0;
      s->dropping = false;
      continue;
    }
    if (c < 32 || c > 126)
      continue;
    if (s->dropping)
      continue;
    if (s->used + 1 >= sizeof(s->line)) {
      s->dropping = true;
      s->used = 0;
      s->overlong++;
      continue;
    }
    s->line[s->used++] = (char)c;
    s->line[s->used] = 0;
    if (s->used < 80 && c == ':') {
      char lower[80];
      for (unsigned j = 0; j <= s->used; j++)
        lower[j] = tolower((unsigned char)s->line[j]);
      if (strstr(lower, "login:") || strstr(lower, "callsign:") ||
          strstr(lower, "call:"))
        s->prompt = true;
    }
  }
}
static const char *token(const char *p, char *out, size_t n) {
  while (*p && isspace((unsigned char)*p))
    p++;
  size_t i = 0;
  while (*p && !isspace((unsigned char)*p)) {
    if (i + 1 < n)
      out[i++] = *p;
    p++;
  }
  out[i] = 0;
  return p;
}
bool sp_parse_dx(const char *line, int64_t utc, uint64_t mono, uint32_t session,
                 uint32_t sequence, sp_report_t *p) {
  if (!line || strncmp(line, "DX de ", 6))
    return false;
  memset(p, 0, sizeof(*p));
  p->snr = p->wpm = INT16_MIN;
  p->source = SP_CLUSTER;
  p->session = session;
  p->sequence = sequence;
  p->received_utc = utc;
  p->received_ms = mono;
  const char *colon = strchr(line + 6, ':');
  if (!colon || colon - (line + 6) < 1 || colon - (line + 6) > 19)
    return false;
  memcpy(p->reporter, line + 6, colon - (line + 6));
  char freq[32], call[32];
  const char *tail = token(colon + 1, freq, sizeof(freq));
  tail = token(tail, call, sizeof(call));
  if (!sp_call(p->call, call) || !sp_frequency(freq, 1000, &p->hz))
    return false;
  p->band = sp_band(p->hz);
  p->precision_hz = 1000;
  const char *decimal = strchr(freq, '.');
  if (decimal)
    for (const char *c = decimal + 1; *c && p->precision_hz > 1; c++)
      p->precision_hz /= 10;
  while (*tail == ' ')
    tail++;
  char comment[512];
  snprintf(comment, sizeof(comment), "%s", tail);
  char *scan = comment, *stamp = NULL;
  while (*scan) {
    if ((scan == comment || isspace((unsigned char)scan[-1])) &&
        strlen(scan) >= 5 && isdigit((unsigned char)scan[0]) &&
        isdigit((unsigned char)scan[1]) && isdigit((unsigned char)scan[2]) &&
        isdigit((unsigned char)scan[3]) && scan[4] == 'Z' &&
        (!scan[5] || isspace((unsigned char)scan[5])))
      stamp = scan;
    scan++;
  }
  if (stamp) {
    char t[6];
    memcpy(t, stamp, 5);
    t[5] = 0;
    p->event_utc = sp_hhmm(t, utc);
    if (p->event_utc) {
      p->flags |= SP_EVENT | SP_MINUTE;
      if (p->event_utc > utc + 30)
        p->flags |= SP_FUTURE;
    }
    *stamp = 0;
  }
  size_t len = strlen(comment);
  while (len && comment[len - 1] == ' ')
    comment[--len] = 0;
  if (len > SP_COMMENT_MAX)
    p->flags |= SP_TRUNCATED;
  sp_text(p->comment, sizeof(p->comment), comment);
  // Only explicit mode tokens qualify. Frequency alone never supplies a mode.
  const char *cursor = comment;
  while (*cursor) {
    char word[32];
    cursor = token(cursor, word, sizeof(word));
    if (!*word)
      break;
    size_t n = strlen(word);
    while (n && strchr(",;()", word[n - 1]))
      word[--n] = 0;
    sp_mode_t mode = sp_mode(word);
    if (mode != SP_UNKNOWN) {
      p->mode = mode;
      sp_text(p->raw_mode, sizeof(p->raw_mode), word);
      break;
    }
  }
  int snr, wpm;
  if (sscanf(comment, "%*s %d dB %d WPM", &snr, &wpm) == 2) {
    if (snr >= -100 && snr <= 100)
      p->snr = snr;
    if (wpm >= 0 && wpm <= 150)
      p->wpm = wpm;
  }
  p->id = sp_identity(p);
  return sp_report_valid(p);
}
