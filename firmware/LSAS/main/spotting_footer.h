#pragma once
#include "spotting_service.h"
typedef struct {
  char issue[256], timing[160], source[3][192];
  unsigned severity;
} spotting_footer_t;
/* Pure presentation of copied owner state. No IO or scheduling side effects. */
void spotting_footer_format(const sp_view_t *, spotting_footer_t *);
