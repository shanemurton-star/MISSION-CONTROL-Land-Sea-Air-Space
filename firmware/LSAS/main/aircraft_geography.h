#pragma once
#include <stdbool.h>
#include <stddef.h>
/* Approximate offline polygon labels, not navigation/reverse street addresses.
 * US/Canada state/province where available; country elsewhere. No allocation,
 * network, SD IO or persistent-record format change. False means unmapped. */
bool aircraft_geography_label(double latitude, double longitude,
                              char *label, size_t capacity);
