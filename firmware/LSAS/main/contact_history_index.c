#include "contact_history_index.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
static void normalize(char out[20],const char *call)
{
    unsigned i=0;for(;i<19&&call[i];i++)out[i]=(char)toupper((unsigned char)call[i]);out[i]=0;
}
static int compare(const void *a,const void *b)
{
    const contact_index_entry_t *x=a,*y=b;int order=strcmp(x->call,y->call);
    return order?order:(x->record>y->record)-(x->record<y->record);
}
void contact_index_begin(contact_history_index_t *i,contact_index_entry_t *entries,uint32_t records,uint32_t generation)
{
    *i=(contact_history_index_t){.entries=entries,.records=records,.capacity=records,.generation=generation};
}
bool contact_index_add(contact_history_index_t *i,const char *call,uint32_t record)
{
    if(!call[0])return true;
    if(!i->entries||i->count>=i->capacity||record>=i->records)return false;
    contact_index_entry_t *entry=&i->entries[i->count++];normalize(entry->call,call);entry->record=record;return true;
}
void contact_index_finish(contact_history_index_t *i)
{
    if(i->count>1)qsort(i->entries,i->count,sizeof(*i->entries),compare);
    i->ready=true;
}
void contact_index_range(const contact_history_index_t *i,const char *call,uint32_t *first,uint32_t *end)
{
    char key[20];normalize(key,call);uint32_t lo=0,hi=i->ready?i->count:0;
    while(lo<hi){uint32_t mid=lo+(hi-lo)/2;if(strcmp(i->entries[mid].call,key)<0)lo=mid+1;else hi=mid;}
    *first=lo;hi=i->ready?i->count:0;
    while(lo<hi){uint32_t mid=lo+(hi-lo)/2;if(strcmp(i->entries[mid].call,key)<=0)lo=mid+1;else hi=mid;}
    *end=lo;
}
bool contact_history_cache_get(contact_history_cache_t *c,const ham_contact_query_t *q,uint32_t generation,ham_contact_result_t *out)
{
    if(!c)return false;
    for(unsigned i=0;i<CONTACT_HISTORY_CACHE_SIZE;i++) {
        contact_history_cache_entry_t *e=&c->entries[i];
        if(e->used&&e->result.generation==generation&&ham_contact_query_equal(&e->result.query,q)) {
            e->used=++c->clock;*out=e->result;return true;
        }
    }
    return false;
}
void contact_history_cache_put(contact_history_cache_t *c,const ham_contact_result_t *r)
{
    if(!c||!r->valid||r->failed||r->busy)return;
    unsigned slot=0;
    for(unsigned i=0;i<CONTACT_HISTORY_CACHE_SIZE;i++) {
        if(c->entries[i].used&&ham_contact_query_equal(&c->entries[i].result.query,&r->query)){slot=i;break;}
        if(c->entries[i].used<c->entries[slot].used)slot=i;
    }
    c->entries[slot].result=*r;c->entries[slot].used=++c->clock;
}
bool contact_history_needs_request(const ham_contact_query_t *q,uint32_t generation,
    const ham_contact_query_t *requested,uint32_t requested_generation,const ham_contact_result_t *r)
{
    if(!ham_contact_history_key_equal(q,generation,requested,requested_generation))return true;
    if(r->busy)return false;
    return !r->valid||r->failed||r->generation!=generation||!ham_contact_query_equal(&r->query,q);
}
const char *contact_history_pending_message(const ham_contact_query_t *q,uint32_t generation,
    const ham_contact_result_t *r,bool memory_wait,bool delayed)
{
    bool matching=ham_contact_query_equal(&r->query,q);
    if(r->busy) {
        if(delayed)return "Local history delayed\nWaiting for SD card...";
        return matching?"Checking local history...":"Finishing previous lookup...";
    }
    if(matching&&r->valid&&!r->failed&&r->generation==generation)return NULL;
    if(memory_wait)return "Waiting for lookup memory\nRetrying automatically...";
    if(!matching || (r->valid&&r->generation!=generation))
        return "Waiting for local history\nRetrying automatically...";
    return "History temporarily unavailable\nRetrying automatically...";
}
