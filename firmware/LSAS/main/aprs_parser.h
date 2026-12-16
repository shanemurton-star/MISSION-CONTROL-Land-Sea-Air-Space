#pragma once

#include <stdbool.h>
#include "aprs_types.h"

bool aprs_parser_parse_line(const char *line, int64_t received_at_utc,
                            aprs_source_t source, aprs_observation_t *observation);
const char *aprs_station_type_name(aprs_station_type_t type);
