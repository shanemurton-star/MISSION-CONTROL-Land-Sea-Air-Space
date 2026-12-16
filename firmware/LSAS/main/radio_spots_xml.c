#include "radio_spots_xml.h"
#include <ctype.h>
#include <stddef.h>
#include <string.h>
static bool name_char(unsigned char c) {
  return isalnum(c) || c == '_' || c == '-' || c == '.' || c == ':';
}
bool radio_spots_xml_valid(const char *xml) {
  if (!xml)
    return false;
  const char *p = xml, *names[16];
  if (!strncmp(p, "\xef\xbb\xbf", 3))
    p += 3;
  size_t lengths[16];
  unsigned depth = 0;
  bool root = false, closed = false;
  while (*p) {
    if (*p != '<') {
      if (!isspace((unsigned char)*p))
        return false;
      p++;
      continue;
    }
    if (!strncmp(p, "<!--", 4)) {
      const char *end = strstr(p + 4, "-->");
      if (!end)
        return false;
      p = end + 3;
      continue;
    }
    if (!strncmp(p, "<?xml", 5) && !root) {
      const char *end = strstr(p + 5, "?>");
      if (!end)
        return false;
      p = end + 2;
      continue;
    }
    if (p[1] == '!' || p[1] == '?')
      return false;
    p++;
    bool closing = *p == '/';
    if (closing)
      p++;
    const char *name = p;
    while (name_char((unsigned char)*p))
      p++;
    size_t n = (size_t)(p - name);
    if (!n || n > 64 ||
        !(isalpha((unsigned char)name[0]) || name[0] == '_' || name[0] == ':'))
      return false;
    if ((n == 5 && !strncmp(name, "error", 5)) ||
        (n == 7 && !strncmp(name, "message", 7)))
      return false;
    if (!root) {
      if (closing || n != 16 || strncmp(name, "receptionReports", 16))
        return false;
      root = true;
    } else if (closed)
      return false;
    bool self = false;
    char quote = 0;
    for (; *p; p++) {
      if (quote) {
        if (*p == quote)
          quote = 0;
        else if (*p == '<')
          return false;
        continue;
      }
      if (*p == '\'' || *p == '"') {
        quote = *p;
        continue;
      }
      if (*p == '<')
        return false;
      if (*p == '>') {
        self = p > name && p[-1] == '/';
        break;
      }
      if (closing && !isspace((unsigned char)*p))
        return false;
    }
    if (!*p || quote)
      return false;
    p++;
    if (!closing && n == 15 && !strncmp(name, "receptionReport", 15) &&
        (!self || depth != 1))
      return false;
    if (closing) {
      if (!depth || lengths[depth - 1] != n ||
          strncmp(names[depth - 1], name, n))
        return false;
      depth--;
      if (!depth)
        closed = true;
    } else if (!self) {
      if (depth == 16)
        return false;
      names[depth] = name;
      lengths[depth++] = n;
    } else if (!depth)
      closed = true;
  }
  return root && closed && !depth;
}
char *radio_spots_xml_next_report(char *cursor) {
  while (cursor && (cursor = strchr(cursor, '<'))) {
    if (!strncmp(cursor, "<!--", 4)) {
      char *end = strstr(cursor + 4, "-->");
      if (!end)
        return NULL;
      cursor = end + 3;
      continue;
    }
    if (!strncmp(cursor, "<?", 2)) {
      char *end = strstr(cursor + 2, "?>");
      if (!end)
        return NULL;
      cursor = end + 2;
      continue;
    }
    if (!strncmp(cursor, "<receptionReport", 16) &&
        (isspace((unsigned char)cursor[16]) || cursor[16] == '/' ||
         cursor[16] == '>'))
      return cursor;
    cursor++;
  }
  return NULL;
}
