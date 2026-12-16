#include "lvgl.h"
#include "contact_history_index.h"
#include "logbook_service.h"
#include "wsjtx_service.h"
#include "ui_theme.h"
#include "mission_home.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define ESP_ERR_INVALID_STATE 0x103

static lv_obj_t *contact_history_label,*contact_qso_list_label,*contact_qso_scroll;
static lv_obj_t *contact_logged_total,*contact_confirmed_total;
static lv_obj_t *contact_qso_rows[HAM_CONTACT_RECENT_MAX],*contact_qso_dates[HAM_CONTACT_RECENT_MAX],*contact_qso_details[HAM_CONTACT_RECENT_MAX],*contact_qso_reports[HAM_CONTACT_RECENT_MAX];
static char contact_history_displayed_call[20];
static int32_t contact_history_saved_scroll;static bool contact_history_restore_scroll;
static ham_contact_query_t contact_requested;
static uint32_t contact_requested_generation;
static int64_t contact_request_retry,contact_request_started,now=1000000;
static esp_err_t contact_request_error;
static ham_contact_result_t provider;
static uint32_t generation=10;
static logbook_status_t status=LOGBOOK_READY;
static esp_err_t request_error;
static unsigned requests;
static bool cache_hit,copy_ready=true;
static int64_t esp_timer_get_time(void){return now;}
bool logbook_service_copy_state(logbook_state_t *s){s->status=status;return true;}
bool logbook_service_peek_stats(uint32_t *g){*g=generation;return true;}
bool logbook_service_copy_contact(ham_contact_result_t *r){if(!copy_ready)return false;*r=provider;return true;}
esp_err_t logbook_service_request_contact(const ham_contact_query_t *q)
{
    requests++;if(request_error!=ESP_OK)return request_error;
    provider=(ham_contact_result_t){.query=*q,.generation=generation,.busy=!cache_hit,.valid=cache_hit,.qsos=cache_hit?2:0};return ESP_OK;
}
#include "contact_history_ui.inc"
static const char *message(void){return lv_label_get_text(contact_history_label);}
static void tick(wsjtx_result_t *c){now+=2100000;refresh_contact_history(c);}
int main(void)
{
    lv_init();lv_display_create(1024,600);
    contact_history_label=lv_label_create(lv_screen_active());
    contact_qso_list_label=lv_label_create(lv_screen_active());
    contact_qso_scroll=lv_obj_create(lv_screen_active());
    for(unsigned i=0;i<HAM_CONTACT_RECENT_MAX;i++) {
        contact_qso_rows[i]=lv_obj_create(contact_qso_scroll);
        contact_qso_dates[i]=lv_label_create(contact_qso_rows[i]);
        contact_qso_details[i]=lv_label_create(contact_qso_rows[i]);
        contact_qso_reports[i]=lv_label_create(contact_qso_rows[i]);
    }
    wsjtx_result_t contact={0};strcpy(contact.callsign,"K1TEST");
    request_error=ESP_ERR_NO_MEM;
    for(unsigned i=0;i<100;i++){tick(&contact);assert(strstr(message(),"memory")&&!strstr(message(),"Checking"));}
    request_error=ESP_OK;tick(&contact);assert(!strcmp(message(),"Checking local history..."));
    unsigned before=requests;
    for(unsigned i=0;i<20;i++)tick(&contact);
    assert(requests==before&&strstr(message(),"delayed"));
    provider.busy=false;provider.valid=true;provider.qsos=3;provider.confirmed=1;provider.recent_count=1;
    provider.recent[0]=(ham_contact_qso_t){.date=20261108,.time=13700,.confirmed=true};
    strcpy(provider.recent[0].band,"20m");strcpy(provider.recent[0].mode,"FT8");
    tick(&contact);assert(!strcmp(message(),"3 QSOs / 1 confirmed"));
    assert(!strcmp(lv_label_get_text(contact_qso_dates[0]),"2026-11-08  01:37 UTC"));
    for(unsigned i=0;i<100;i++){contact.transmitting=!contact.transmitting;tick(&contact);}
    assert(requests==before&&!lv_obj_has_flag(contact_qso_rows[0],LV_OBJ_FLAG_HIDDEN));
    strcpy(contact.callsign,"K2TEST");cache_hit=true;tick(&contact);
    assert(!strcmp(message(),"2 QSOs / 0 confirmed")); /* No fake busy for a cache hit. */
    assert(lv_obj_has_flag(contact_qso_rows[0],LV_OBJ_FLAG_HIDDEN));
    cache_hit=false;generation++;tick(&contact);assert(provider.busy);
    strcpy(contact.callsign,"K3TEST");request_error=ESP_ERR_INVALID_STATE;tick(&contact);
    assert(strstr(message(),"previous"));
    provider.busy=false;provider.valid=false;provider.failed=true;request_error=ESP_OK;tick(&contact);
    assert(provider.busy&&!strcmp(provider.query.call,"K3TEST"));
    provider.busy=false;provider.valid=true;provider.qsos=0;tick(&contact);
    assert(!strcmp(message(),"0 QSOs / 0 confirmed"));
    assert(strstr(lv_label_get_text(contact_qso_list_label),"No previous"));
    copy_ready=false;tick(&contact);assert(!strcmp(message(),"0 QSOs / 0 confirmed"));copy_ready=true;
    status=LOGBOOK_LOADING;tick(&contact);assert(strstr(message(),"Loading"));
    status=LOGBOOK_NO_SD;tick(&contact);assert(strstr(message(),"unavailable"));
    contact.callsign[0]=0;tick(&contact);assert(!strcmp(message(),"Waiting for a contact"));
    puts("Contact history UI PASS: actual controller, 100 rejected memory retries without fake checking; active/delayed/busy/cache/generation/zero/SD states; same-call TX preservation; correct UTC");
    return 0;
}
