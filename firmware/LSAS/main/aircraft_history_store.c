#include "aircraft_history_store.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
uint32_t ah_crc(const void *p, size_t n) {
  const unsigned char *b = p;
  uint32_t c = ~0U;
  for (size_t i = 0; i < n; i++) {
    c ^= b[i];
    for (unsigned j = 0; j < 8; j++)
      c = (c >> 1) ^ (0xEDB88320U & -(int32_t)(c & 1));
  }
  return ~c;
}
bool ah_normalize(const char *h, char out[8]) {
  if (!h || strlen(h) != 6)
    return false;
  for (unsigned i = 0; i < 6; i++) {
    if (!isxdigit((unsigned char)h[i]))
      return false;
    out[i] = toupper((unsigned char)h[i]);
  }
  out[6] = out[7] = 0;
  return true;
}
bool ah_record_valid(const ah_record_t *r) {
  char h[8];
  return r && r->magic == AH_MAGIC && r->version == 1 &&
         r->bytes == sizeof(*r) && r->hex[6] == 0 && r->hex[7] == 0 &&
         memchr(r->provider, 0, sizeof(r->provider)) &&
         memchr(r->registration, 0, sizeof(r->registration)) &&
         memchr(r->callsign, 0, sizeof(r->callsign)) &&
         memchr(r->type, 0, sizeof(r->type)) && ah_normalize(r->hex, h) &&
         !memcmp(h, r->hex, 8) && (r->flags & AH_POSITION) &&
         isfinite(r->latitude) && isfinite(r->longitude) &&
         fabs(r->latitude) <= 90 && fabs(r->longitude) <= 180 &&
         r->crc == ah_crc(r, offsetof(ah_record_t, crc));
}
static void name(char *path, size_t n, const ah_store_t *s, unsigned segment) {
  snprintf(path, n, "%s/observations-%03u.v1", s->directory, segment);
}
static bool read_at(const ah_store_t *s, uint32_t index, ah_record_t *r) {
  char p[448];
  name(p, sizeof(p), s, index / AH_SEGMENT_RECORDS);
  FILE *f = fopen(p, "rb");
  if (!f)
    return false;
  bool ok = fseek(f, (long)(index % AH_SEGMENT_RECORDS) * sizeof(*r),
                  SEEK_SET) == 0 &&
            fread(r, sizeof(*r), 1, f) == 1;
  fclose(f);
  return ok && ah_record_valid(r) && r->sequence == index + 1;
}
static bool checkpoint(ah_store_t *s) {
  char p[448];
  uint32_t sequences[2] = {0};
  for (unsigned i = 0; i < 2; i++) {
    snprintf(p, sizeof(p), "%s/summary-%u.v1", s->directory, i);
    FILE *old = fopen(p, "rb");
    if (old) {
      ah_record_t r;
      if (fread(&r, sizeof(r), 1, old) == 1 && ah_record_valid(&r))
        sequences[i] = r.sequence;
      fclose(old);
    }
  }
  unsigned slot = sequences[0] <= sequences[1] ? 0 : 1;
  snprintf(p, sizeof(p), "%s/summary-%u.v1", s->directory, slot);
  struct stat st;
  uint64_t old_bytes = stat(p, &st) ? 0 : (uint64_t)st.st_size;
  FILE *f = fopen(p, "wb");
  if (!f)
    return false;
  bool ok = fwrite(&s->last, sizeof(s->last), 1, f) == 1 && fflush(f) == 0;
  if (ok)
    ok = fsync(fileno(f)) == 0;
  if (fclose(f))
    ok = false;
  if (ok)
    s->disk_bytes = s->disk_bytes - old_bytes + sizeof(s->last);
  return ok;
}
ah_error_t ah_open(ah_store_t *s, const char *root, const char *hex,
                   bool create) {
  char h[8], p[448];
  if (!s || !root || !ah_normalize(hex, h))
    return AH_INVALID;
  memset(s, 0, sizeof(*s));
  if (snprintf(s->directory, sizeof(s->directory), "%s/aircraft/history/%s",
               root, h) >= (int)sizeof(s->directory))
    return AH_INVALID;
  if (create) {
    snprintf(p, sizeof(p), "%s/aircraft", root);
    if (mkdir(p, 0775) && errno != EEXIST)
      return AH_IO;
    snprintf(p, sizeof(p), "%s/aircraft/history", root);
    if (mkdir(p, 0775) && errno != EEXIST)
      return AH_IO;
    if (mkdir(s->directory, 0775) && errno != EEXIST)
      return AH_IO;
  }
  struct stat st;
  uint32_t disk_count = 0;
  for (unsigned seg = 0; seg < AH_SEGMENTS; seg++) {
    name(p, sizeof(p), s, seg);
    if (stat(p, &st)) {
      if (errno == ENOENT)
        break;
      return AH_IO;
    }
    if (st.st_size < 0 || (uint64_t)st.st_size > (uint64_t)AH_SEGMENT_RECORDS *
                                                     sizeof(ah_record_t))
      return AH_CORRUPT;
    s->disk_bytes += st.st_size;
    disk_count =
        seg * AH_SEGMENT_RECORDS + (uint32_t)(st.st_size / sizeof(ah_record_t));
    if (st.st_size < (long long)AH_SEGMENT_RECORDS * sizeof(ah_record_t))
      break;
  }
  ah_record_t summary = {0};
  for (unsigned slot = 0; slot < 2; slot++) {
    snprintf(p, sizeof(p), "%s/summary-%u.v1", s->directory, slot);
    FILE *f = fopen(p, "rb");
    if (f) {
      if (!fstat(fileno(f), &st) && st.st_size > 0)
        s->disk_bytes += st.st_size;
      ah_record_t saved;
      if (fread(&saved, sizeof(saved), 1, f) == 1 && ah_record_valid(&saved) &&
          !strcmp(saved.hex, h) && saved.sequence >= summary.sequence)
        summary = saved;
      fclose(f);
    }
  }
  if (!disk_count) {
    if (summary.flags & AH_POSITION) {
      s->last = summary;
      return AH_CORRUPT;
    }
    return AH_EMPTY;
  }
  /* Bounded tail recovery. Interrupted append/checkpoint never requires loading
   * the archive into RAM. Committed middle-record CRC failures remain explicit.
   */
  for (unsigned back = 0; back < 256 && back < disk_count; back++)
    if (read_at(s, disk_count - back - 1, &s->last)) {
      if (strcmp(s->last.hex, h))
        return AH_CORRUPT;
      s->count = disk_count - back;
      return AH_OK;
    }
  s->last = summary;
  return AH_CORRUPT;
}
static ah_error_t append_unflushed(ah_store_t *s, const ah_record_t *input,
                                   uint64_t budget) {
  if (!s || !input || input->hex[6] || input->hex[7] ||
      !strrchr(s->directory, '/') ||
      strcmp(strrchr(s->directory, '/') + 1, input->hex) ||
      !(input->flags & AH_POSITION) || !isfinite(input->latitude) ||
      !isfinite(input->longitude) || fabs(input->latitude) > 90 ||
      fabs(input->longitude) > 180)
    return AH_INVALID;
  if (s->count >= AH_SEGMENT_RECORDS * AH_SEGMENTS)
    return AH_FULL;
  if (budget < sizeof(*input) + sizeof(*input) * 2)
    return AH_FULL;
  ah_record_t r = *input;
  r.magic = AH_MAGIC;
  r.version = 1;
  r.bytes = sizeof(r);
  r.sequence = s->count + 1;
  r.crc = ah_crc(&r, offsetof(ah_record_t, crc));
  if (!ah_record_valid(&r))
    return AH_INVALID;
  char p[448];
  name(p, sizeof(p), s, s->count / AH_SEGMENT_RECORDS);
  FILE *f = fopen(p, "r+b");
  if (!f)
    f = fopen(p, "w+b");
  if (!f)
    return AH_IO;
  struct stat before;
  uint64_t old_bytes = fstat(fileno(f), &before) ? 0 : (uint64_t)before.st_size;
  long offset = (long)(s->count % AH_SEGMENT_RECORDS) * sizeof(r);
  bool ok = ftruncate(fileno(f), offset) == 0 &&
            fseek(f, offset, SEEK_SET) == 0 &&
            fwrite(&r, sizeof(r), 1, f) == 1 && fflush(f) == 0;
  if (fclose(f))
    ok = false;
  if (!ok)
    return errno == ENOSPC ? AH_FULL : AH_IO;
  s->disk_bytes = s->disk_bytes - old_bytes + offset + sizeof(r);
  s->last = r;
  s->count++;
  return AH_OK;
}
ah_error_t ah_page(const ah_store_t *s, uint32_t page,
                   ah_record_t records[AH_PAGE_SIZE], size_t *n) {
  if (!n || !records)
    return AH_INVALID;
  *n = 0;
  if (!s || page > UINT32_MAX / AH_PAGE_SIZE)
    return AH_INVALID;
  uint32_t skip = page * AH_PAGE_SIZE;
  if (skip >= s->count)
    return AH_EMPTY;
  for (unsigned i = 0; i < AH_PAGE_SIZE && skip + i < s->count; i++) {
    if (!read_at(s, s->count - skip - i - 1, &records[i]))
      return AH_CORRUPT;
    (*n)++;
  }
  return AH_OK;
}
uint64_t ah_usage(const char *root) {
  char p[448];
  snprintf(p, sizeof(p), "%s/aircraft/history", root);
  DIR *d = opendir(p);
  if (!d)
    return 0;
  uint64_t total = 0;
  struct dirent *e;
  while ((e = readdir(d))) {
    char h[8];
    if (!ah_normalize(e->d_name, h))
      continue;
    char dir[448];
    snprintf(dir, sizeof(dir), "%s/aircraft/history/%s", root, h);
    DIR *a = opendir(dir);
    if (!a)
      continue;
    struct dirent *f;
    while ((f = readdir(a))) {
      if (f->d_name[0] == '.')
        continue;
      char file[768];
      snprintf(file, sizeof(file), "%s/%s", dir, f->d_name);
      struct stat st;
      if (!stat(file, &st) && S_ISREG(st.st_mode))
        total += st.st_size;
    }
    closedir(a);
  }
  closedir(d);
  return total;
}

bool ah_should_append(const ah_record_t *previous, const ah_record_t *next) {
  if (!previous || !next)
    return false;
  bool same = previous->source == next->source &&
              previous->latitude == next->latitude &&
              previous->longitude == next->longitude;
  bool duplicate =
      same &&
      ((next->observed_utc && next->observed_utc == previous->observed_utc) ||
       (!next->observed_utc && next->received_utc == previous->received_utc));
  bool stale = next->observed_utc && previous->observed_utc &&
               next->observed_utc < previous->observed_utc;
  bool sampled = same && next->received_utc && previous->received_utc &&
                 next->received_utc - previous->received_utc < 60;
  return !duplicate && !stale && !sampled;
}

ah_error_t ah_append_batch(ah_store_t *s, const ah_record_t *records,
                           size_t count, uint64_t budget) {
  if (!s || !records || !count || count > 4)
    return AH_INVALID;
  if (budget < (count + 2) * sizeof(ah_record_t))
    return AH_FULL;
  uint32_t first = s->count;
  for (size_t i = 0; i < count; i++) {
    ah_error_t e = append_unflushed(s, &records[i], budget);
    if (e != AH_OK)
      return e;
    budget -= sizeof(ah_record_t);
  }
  for (unsigned seg = first / AH_SEGMENT_RECORDS;
       seg <= (s->count - 1) / AH_SEGMENT_RECORDS; seg++) {
    char p[448];
    name(p, sizeof(p), s, seg);
    FILE *f = fopen(p, "r+b");
    if (!f)
      return AH_IO;
    bool ok = fsync(fileno(f)) == 0;
    if (fclose(f))
      ok = false;
    if (!ok)
      return errno == ENOSPC ? AH_FULL : AH_IO;
  }
  return checkpoint(s) ? AH_OK : AH_IO;
}
ah_error_t ah_append(ah_store_t *s, const ah_record_t *record,
                     uint64_t budget) {
  return ah_append_batch(s, record, 1, budget);
}
