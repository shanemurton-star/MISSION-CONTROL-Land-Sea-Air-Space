#pragma once
#include "wsjtx_service.h"
void wsjtx_contact_selection(wsjtx_result_t *state,const char *previous_call,const char *previous_grid);
void wsjtx_contact_merge_radio(wsjtx_result_t *current,const wsjtx_result_t *radio);
bool wsjtx_contact_needs_lookup(const wsjtx_result_t *state);
bool wsjtx_contact_should_lookup(const wsjtx_result_t *state,const char *attempted_call);
