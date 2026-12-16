#pragma once
#include <stdbool.h>
/* Bounded, allocation-free envelope validation. Rejects HTML, service messages,
 * mismatched/truncated XML, declarations/entities and excessive nesting. */
bool radio_spots_xml_valid(const char *xml);
char *radio_spots_xml_next_report(char *cursor);
