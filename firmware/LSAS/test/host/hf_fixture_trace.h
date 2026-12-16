#pragma once
#include <stdio.h>
size_t hf_fixture_trace_read(void *data, size_t size, size_t count, FILE *file);
#define fread hf_fixture_trace_read
