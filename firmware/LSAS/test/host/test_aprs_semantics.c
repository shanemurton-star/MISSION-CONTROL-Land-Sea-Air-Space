#include "aprs_parser.h"
#include "aprs_store.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void){aprs_observation_t o;int64_t now=1794009600;
 assert(aprs_parser_parse_line("K1TEST>APRS,qAR,GATE:!4224.00N/08312.00W-House",now,APRS_SOURCE_IS,&o));assert(o.type==APRS_STATION_FIXED&&o.position_at_utc==now);aprs_store_t *s=aprs_store_create(42,-83,120);assert(s);aprs_store_apply(s,&o);assert(aprs_parser_parse_line("K1TEST>APRS,qAR,GATE:>Status only",now+100,APRS_SOURCE_IS,&o));aprs_store_apply(s,&o);aprs_snapshot_t snapshot;aprs_store_snapshot(s,2,2,now+100,&snapshot);assert(snapshot.stations[0].observation.heard_at_utc==now+100&&snapshot.stations[0].observation.position_at_utc==now);
 assert(aprs_parser_parse_line("K1DIGI>APRS:!4224.00N/08312.00W#Repeater",now,APRS_SOURCE_IS,&o)&&o.type==APRS_STATION_DIGIPEATER);assert(aprs_parser_parse_line("K1GATE>APRS:!4224.00N/08312.00W&Gateway",now,APRS_SOURCE_IS,&o)&&o.type==APRS_STATION_IGATE);
 assert(aprs_parser_parse_line("K1WX>APRS:!4224.00N/08312.00W_...t063h72",now,APRS_SOURCE_IS,&o)&&o.has_weather&&o.temperature_f==63&&o.humidity_percent==72);assert(aprs_parser_parse_line("K1TEST>APRS:!4224.00N/08312.00W-House t123h12",now,APRS_SOURCE_IS,&o)&&!o.has_weather&&o.type==APRS_STATION_FIXED);assert(aprs_parser_parse_line("K1WX>APRS:!4224.00N/08312.00W_t",now,APRS_SOURCE_IS,&o)&&!o.has_weather);aprs_store_destroy(s);puts("APRS semantics PASS: origin vs receiving gateway, symbol classes, real-position age carried through status, decoded weather only, truncated weather fields.");}
