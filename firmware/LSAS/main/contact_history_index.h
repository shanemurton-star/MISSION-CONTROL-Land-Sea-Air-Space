#pragma once
#include "ham_contact.h"
#define CONTACT_INDEX_MAX_RECORDS 16384U
#define CONTACT_HISTORY_CACHE_SIZE 8U
typedef struct { char call[20]; uint32_t record; } contact_index_entry_t;
typedef struct {
    contact_index_entry_t *entries;
    uint32_t count,capacity,records,generation;
    bool ready;
} contact_history_index_t;
void contact_index_begin(contact_history_index_t *index,contact_index_entry_t *entries,
    uint32_t records,uint32_t generation);
bool contact_index_add(contact_history_index_t *index,const char *call,uint32_t record);
void contact_index_finish(contact_history_index_t *index);
void contact_index_range(const contact_history_index_t *index,const char *call,uint32_t *first,uint32_t *end);
typedef struct { ham_contact_result_t result; uint32_t used; } contact_history_cache_entry_t;
typedef struct { contact_history_cache_entry_t entries[CONTACT_HISTORY_CACHE_SIZE];uint32_t clock; } contact_history_cache_t;
bool contact_history_cache_get(contact_history_cache_t *cache,const ham_contact_query_t *query,
    uint32_t generation,ham_contact_result_t *out);
void contact_history_cache_put(contact_history_cache_t *cache,const ham_contact_result_t *result);
bool contact_history_needs_request(const ham_contact_query_t *query,uint32_t generation,
    const ham_contact_query_t *requested,uint32_t requested_generation,const ham_contact_result_t *result);
/* NULL means a matching successful result is ready to render. */
const char *contact_history_pending_message(const ham_contact_query_t *query,uint32_t generation,
    const ham_contact_result_t *result,bool memory_wait,bool delayed);
