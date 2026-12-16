#ifndef COMMON_H
#define COMMON_H
/* Independently declared mathematical constants matching the reference.
 * The upstream Common.h has a separate restrictive publication notice and
 * is not reproduced here. Rounded conversions deliberately stay unchanged. */
#include <float.h>
#define MAX(x,y) ((x) > (y) ? (x) : (y))
#define MIN(x,y) ((x) < (y) ? (x) : (y))
#define max(x,y) MAX(x,y)
#define min(x,y) MIN(x,y)
#define TRUE 1
#define FALSE 0
#define PI 3.14159265358979323846
#define R0 6371.009
#define D2R 0.0174532925
#define R2D 57.2957795
#define VofL 299792458.0
#define TINYDB DBL_MIN_10_EXP
#define TOOBIG DBL_MAX
#endif
