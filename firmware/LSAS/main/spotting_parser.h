#pragma once
#include "spotting_model.h"
typedef struct {
  char line[512];
  unsigned used;
  uint32_t lines, overlong, malformed;
  uint8_t telnet, command, ansi;
  bool dropping, prompt;
} sp_stream_t;
typedef void (*sp_line_fn)(void *, const char *);
typedef void (*sp_send_fn)(void *, const uint8_t *, size_t);
void sp_stream_feed(sp_stream_t *, const uint8_t *, size_t, sp_line_fn,
                    sp_send_fn, void *);
bool sp_parse_dx(const char *line, int64_t utc, uint64_t mono, uint32_t session,
                 uint32_t sequence, sp_report_t *out);
