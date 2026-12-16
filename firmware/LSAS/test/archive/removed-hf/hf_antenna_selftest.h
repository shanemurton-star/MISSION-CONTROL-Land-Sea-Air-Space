#pragma once
#include <stdbool.h>
#include <stddef.h>
#define HF_ANTENNA_SELFTEST_BYTES (300*1024)
typedef bool (*hf_antenna_selftest_checkpoint_t)(void *context);
/* Diagnostic ONLY: generates a synthetic table in caller PSRAM, never SD.
 * Return false on cancellation, stream/parse failure or numerical mismatch.
 * Checkpoint runs between bounded rows/lookups so a worker can yield. */
bool hf_antenna_selftest(char *buffer,size_t capacity,unsigned *comparisons,
    hf_antenna_selftest_checkpoint_t checkpoint,void *context);
