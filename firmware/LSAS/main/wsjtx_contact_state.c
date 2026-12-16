#include "wsjtx_contact_state.h"
#include <string.h>
#include <stdio.h>
bool wsjtx_contact_needs_lookup(const wsjtx_result_t *state)
{ return state && state->callsign[0] && !state->callbook_valid; }
bool wsjtx_contact_should_lookup(const wsjtx_result_t *state,const char *attempted_call)
{ return wsjtx_contact_needs_lookup(state) && (!attempted_call || strcmp(state->callsign,attempted_call)); }
static void copy_callbook(wsjtx_result_t *to,const wsjtx_result_t *from)
{
#define COPY(field) memcpy(to->field,from->field,sizeof(to->field))
    COPY(callbook_provider);COPY(callbook_name);COPY(callbook_location);
    COPY(callbook_country);COPY(callbook_state);COPY(callbook_grid);
    COPY(callbook_image_url);COPY(lookup_status);
#undef COPY
    to->callbook_valid=from->callbook_valid;
}
void wsjtx_contact_selection(wsjtx_result_t *state,const char *previous_call,const char *previous_grid)
{
    /* Empty DX fields during monitoring do not select a different person. */
    if(!state->callsign[0] && previous_call[0]) {
        snprintf(state->callsign,sizeof(state->callsign),"%s",previous_call);
        snprintf(state->grid,sizeof(state->grid),"%s",previous_grid);
    }
    if(state->callsign[0] && strcmp(state->callsign,previous_call)) {
        state->callbook_valid=false;
        state->callbook_provider[0]=state->callbook_name[0]=state->callbook_location[0]=0;
        state->callbook_country[0]=state->callbook_grid[0]=state->callbook_state[0]=state->callbook_image_url[0]=0;
        snprintf(state->lookup_status,sizeof(state->lookup_status),"CALLBOOK LOOKUP QUEUED");
    } else if(!state->grid[0] && previous_grid[0]) {
        snprintf(state->grid,sizeof(state->grid),"%s",previous_grid);
    }
}
void wsjtx_contact_merge_radio(wsjtx_result_t *current,const wsjtx_result_t *radio)
{
    wsjtx_result_t merged=*radio;
    /* The listener may have read its snapshot just before lookup completion. */
    if(!strcmp(current->callsign,radio->callsign)) copy_callbook(&merged,current);
    merged.revision=current->revision+1;
    *current=merged;
}
