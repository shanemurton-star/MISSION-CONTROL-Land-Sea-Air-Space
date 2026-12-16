#include "solar_history.h"
void solar_history_init(void){}
void solar_history_offer(const solar_snapshot_t*s){(void)s;}
void solar_history_request(unsigned m,unsigned d){(void)m;(void)d;}
bool solar_history_copy(sh_view_t*v){(void)v;return false;}

#include <stdlib.h>
void solar_history_offer_observations(sh_record_t*r,unsigned n){(void)n;free(r);}
