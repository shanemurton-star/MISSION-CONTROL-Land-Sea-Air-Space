#include "aircraft_year_store.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static bool day_name(const char *name, int64_t *day) {
  long long d;
  char suffix;
  int used = 0;
  if (sscanf(name, "day-%lld.v1%n%c", &d, &used, &suffix) != 1 || name[used] ||
      d < 18262 || d > 1000000)
    return false;
  char canonical[64];
  snprintf(canonical, sizeof(canonical), "day-%lld.v1", d);
  if (strcmp(name, canonical))
    return false;
  *day = d;
  return true;
}
static void filename(char *out, size_t n, const ay_store_t *s, int64_t day) {
  snprintf(out, n, "%s/day-%lld.v1", s->directory, (long long)day);
}
static bool valid(const ah_record_t *r, const ay_store_t *s, int64_t day,
                  unsigned sequence) {
  return ah_record_valid(r) && r->source == AY_SOURCE &&
         !strcmp(r->hex, s->hex) && r->received_utc / 86400 == day &&
         r->received_utc >= 1577836800 && r->sequence == sequence;
}
static ah_error_t day_prefix(ay_store_t *s, int64_t day, uint16_t *count,
                             ah_record_t *last) {
  char path[448];
  filename(path, sizeof(path), s, day);
  FILE *f = fopen(path, "rb");
  *count = 0;
  if (!f)
    return errno == ENOENT ? AH_EMPTY : AH_IO;
  ah_record_t r;
  int64_t slot = -1;
  while (*count < AY_DAILY_MAX && fread(&r, sizeof(r), 1, f) == 1) {
    if (!valid(&r, s, day, *count + 1) || r.received_utc / AY_INTERVAL <= slot)
      break;
    slot = r.received_utc / AY_INTERVAL;
    *last = r;
    (*count)++;
  }
  bool error = ferror(f);
  fclose(f);
  return error ? AH_IO : AH_OK;
}
ah_error_t ay_open(ay_store_t *s, const char *root, const char *hex,
                   int64_t now, bool create) {
  if (!s || !root || now < 1704067200)
    return AH_INVALID;
  memset(s, 0, sizeof(*s));
  if (!ah_normalize(hex, s->hex))
    return AH_INVALID;
  s->today = now / 86400;
  char path[384];
  if (snprintf(path, sizeof(path), "%s/aircraft", root) >= (int)sizeof(path))
    return AH_INVALID;
  if (create && mkdir(path, 0775) && errno != EEXIST)
    return AH_IO;
  if (snprintf(path, sizeof(path), "%s/aircraft/watch-year", root) >=
      (int)sizeof(path))
    return AH_INVALID;
  if (create && mkdir(path, 0775) && errno != EEXIST)
    return AH_IO;
  if (snprintf(s->directory, sizeof(s->directory), "%s/%s", path, s->hex) >=
      (int)sizeof(s->directory))
    return AH_INVALID;
  if (create && mkdir(s->directory, 0775) && errno != EEXIST)
    return AH_IO;
  DIR *dir = opendir(s->directory);
  if (!dir) {
    bool absent = errno == ENOENT;
    s->directory[0] = 0;
    return absent ? AH_EMPTY : AH_IO;
  }
  struct dirent *entry;
  ah_error_t result = AH_OK;
  while ((entry = readdir(dir))) {
    int64_t day;
    if (!day_name(entry->d_name, &day))
      continue;
    filename(path, sizeof(path), s, day);
    if (day < s->today - (AY_DAYS - 1)) {
      if (create && unlink(path) && errno != ENOENT)
        result = AH_IO;
      continue;
    }
    if (day > s->today)
      continue;
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size < 0) {
      result = AH_IO;
      continue;
    }
    if (st.st_size > (long long)(AY_DAILY_MAX+1) * sizeof(ah_record_t)-1) {
      result = AH_CORRUPT;
      continue;
    }
    s->counts[s->today - day] = st.st_size / sizeof(ah_record_t);
  }
  closedir(dir);
  // Validate the newest day and recover only a valid prefix after a partial
  // tail.
  for (unsigned age = 0; age < AY_DAYS; age++)
    if (s->counts[age]) {
      uint16_t good;
      ah_error_t e = day_prefix(s, s->today - age, &good, &s->last);
      s->counts[age] = good;
      if (e == AH_IO)
        result = e;
      if (good)
        break;
    }
  for (unsigned i = 0; i < AY_DAYS; i++)
    s->total += s->counts[i];
  return result == AH_OK ? (s->total ? AH_OK : AH_EMPTY) : result;
}
ah_error_t ay_append(ay_store_t *s, const ah_record_t *input, uint64_t budget) {
  if (!s || !input || !s->directory[0] ||
      !memchr(input->hex, 0, sizeof(input->hex)) ||
      strcmp(input->hex, s->hex) || input->source != AY_SOURCE ||
      input->received_utc / 86400 > s->today ||
      input->received_utc / 86400 < s->today - (AY_DAYS - 1))
    return AH_INVALID;
  int64_t day = input->received_utc / 86400;
  unsigned age = s->today - day;
  uint16_t good = 0;
  ah_record_t last = {0};
  ah_error_t e = day_prefix(s, day, &good, &last);
  if (e != AH_OK && e != AH_EMPTY)
    return e;
  if (good &&
      input->received_utc / AY_INTERVAL <= last.received_utc / AY_INTERVAL)
    return AH_OK;
  if (good >= AY_DAILY_MAX)
    return AH_FULL;
  ah_record_t r = *input;
  r.magic = AH_MAGIC;
  r.version = 1;
  r.bytes = sizeof(r);
  r.sequence = good + 1;
  r.crc = ah_crc(&r, offsetof(ah_record_t, crc));
  if (!valid(&r, s, day, good + 1))
    return AH_INVALID;
  if (budget < sizeof(r))
    return AH_FULL;
  char path[448];
  filename(path, sizeof(path), s, day);
  FILE *f = fopen(path, "r+b");
  if (!f)
    f = fopen(path, "w+b");
  if (!f)
    return errno == ENOSPC ? AH_FULL : AH_IO;
  bool ok = !ftruncate(fileno(f), (off_t)good * sizeof(r)) &&
            !fseek(f, (long)good * sizeof(r), SEEK_SET) &&
            fwrite(&r, sizeof(r), 1, f) == 1 && !fflush(f) && !fsync(fileno(f));
  if (fclose(f))
    ok = false;
  if (!ok)
    return errno == ENOSPC ? AH_FULL : AH_IO;
  s->total = s->total - s->counts[age] + good + 1;
  s->counts[age] = good + 1;
  if (r.received_utc > s->last.received_utc)
    s->last = r;
  return AH_OK;
}
ah_error_t ay_page(const ay_store_t *s, uint32_t page,
                   ah_record_t out[AH_PAGE_SIZE], size_t *count) {
  if (!s || !out || !count)
    return AH_INVALID;
  *count = 0;
  uint64_t skip = (uint64_t)page * AH_PAGE_SIZE;
  if (skip >= s->total)
    return AH_EMPTY;
  for (unsigned age = 0; age < AY_DAYS && *count < AH_PAGE_SIZE; age++) {
    unsigned n = s->counts[age];
    if (skip >= n) {
      skip -= n;
      continue;
    }
    char path[448];
    filename(path, sizeof(path), s, s->today - age);
    FILE *f = fopen(path, "rb");
    if (!f)
      return AH_IO;
    for (int i = (int)n - 1 - (int)skip; i >= 0 && *count < AH_PAGE_SIZE; i--) {
      ah_record_t r;
      if (fseek(f, (long)i * sizeof(r), SEEK_SET) ||
          fread(&r, sizeof(r), 1, f) != 1) {
        fclose(f);
        return AH_IO;
      }
      if (!valid(&r, s, s->today - age, i + 1)) {
        fclose(f);
        return AH_CORRUPT;
      }
      out[(*count)++] = r;
    }
    skip = 0;
    fclose(f);
  }
  return *count ? AH_OK : AH_EMPTY;
}
uint64_t ay_usage(const char *root, int64_t now, bool prune) {
  if (!root || now < 1704067200)
    return 0;
  char base[384];
  snprintf(base, sizeof(base), "%s/aircraft/watch-year", root);
  DIR *dir = opendir(base);
  if (!dir)
    return 0;
  uint64_t used = 0;
  struct dirent *plane;
  while ((plane = readdir(dir))) {
    char hex[8];
    if (!ah_normalize(plane->d_name, hex) || strcmp(hex, plane->d_name))
      continue;
    char folder[448];
    snprintf(folder, sizeof(folder), "%s/%s", base, hex);
    DIR *files = opendir(folder);
    if (!files)
      continue;
    struct dirent *entry;
    while ((entry = readdir(files))) {
      int64_t day;
      if (!day_name(entry->d_name, &day))
        continue;
      char path[512];
      int length = snprintf(path, sizeof(path), "%s/day-%lld.v1", folder, (long long)day);
      if (length < 0 || (size_t)length >= sizeof(path))
        continue;
      if (prune && day < now / 86400 - (AY_DAYS - 1)) {
        if (!unlink(path) || errno == ENOENT)
          continue;
      }
      struct stat st;
      if (!stat(path, &st) && S_ISREG(st.st_mode))
        used += st.st_size;
    }
    closedir(files);
  }
  closedir(dir);
  return used;
}
