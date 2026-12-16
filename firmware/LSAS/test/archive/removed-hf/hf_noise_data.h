#pragma once
#include <stdbool.h>
#include <stdio.h>

/* P372 coefficient storage, flat in the official loader's reshape order.
 * Caller owns it; eventual firmware allocation belongs in PSRAM, not a task
 * stack. No pointers into this block are retained by the reader. */
typedef struct {
    double fakp[6 * 16 * 29];
    double fakabp[6 * 2];
    double dud[5 * 12 * 5];
    double fam[12 * 14];
    unsigned month;
    bool valid;
} hf_noise_data_t;

/* Expected month is 1..12. Requires the official month header, ordered
 * sections and finite numeric coefficients. No allocation. On failure old
 * data is invalidated; partially read arrays MUST NOT be used. Stream owner
 * must verify the official asset hash separately before trusting its data. */
bool hf_noise_data_load(hf_noise_data_t *data, FILE *file, unsigned month);
bool hf_noise_data_load_checked(hf_noise_data_t *,FILE *,unsigned,
                               bool (*checkpoint)(void *),void *);
