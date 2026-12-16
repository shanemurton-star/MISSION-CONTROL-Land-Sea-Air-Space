#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define AH_PAGE_SIZE 6
#define AH_SEGMENT_RECORDS 65536U
#define AH_SEGMENTS 64U
#define AH_MAGIC 0x41484a31U
enum {
  AH_POSITION = 1,
  AH_ALTITUDE = 2,
  AH_SPEED = 4,
  AH_GROUND = 8,
  AH_AGE = 16,
  AH_TIME_ESTIMATED = 32,
  AH_COURSE = 64,
  AH_VERTICAL = 128
};
typedef struct {
  uint32_t magic, version, bytes, sequence;
  char hex[8], provider[20], registration[16], callsign[12], type[12];
  int64_t observed_utc, received_utc;
  double latitude, longitude;
  float altitude, speed, course, position_age;
  int32_t vertical_fpm;
  uint32_t flags, source, crc;
} ah_record_t;
_Static_assert(offsetof(ah_record_t, observed_utc) == 88 &&
                   offsetof(ah_record_t, crc) == 148,
               "History v1 field offsets must match");
_Static_assert(sizeof(ah_record_t) == 152,
               "History v1 requires the documented 152-byte layout");
typedef enum {
  AH_OK,
  AH_EMPTY,
  AH_IO,
  AH_CORRUPT,
  AH_FULL,
  AH_INVALID
} ah_error_t;
typedef struct {
  char directory[384];
  uint32_t count;
  uint64_t disk_bytes;
  ah_record_t last;
} ah_store_t;
bool ah_normalize(const char *hex, char out[8]);
uint32_t ah_crc(const void *data, size_t length);
bool ah_record_valid(const ah_record_t *record);
ah_error_t ah_open(ah_store_t *store, const char *root, const char *hex,
                   bool create);
ah_error_t ah_append(ah_store_t *store, const ah_record_t *record,
                     uint64_t available_budget);
ah_error_t ah_page(const ah_store_t *store, uint32_t page,
                   ah_record_t records[AH_PAGE_SIZE], size_t *count);
uint64_t ah_usage(const char *root);

bool ah_should_append(const ah_record_t *previous, const ah_record_t *next);

ah_error_t ah_append_batch(ah_store_t *store, const ah_record_t *records,
                           size_t count, uint64_t available_budget);
