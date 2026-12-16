#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#ifdef ESP_PLATFORM
#include "psa/crypto.h"
#else
#include <CommonCrypto/CommonDigest.h> /* Host integrity tests only. */
#endif

#define HF_ASSET_COUNT 25U
#define HF_ASSET_VERIFY_CHUNK 4096U
typedef struct {
    const char *name;
    uint32_t bytes;
    unsigned char sha256[32];
} hf_asset_descriptor_t;
typedef enum {
    HF_ASSET_IDLE, HF_ASSET_READING, HF_ASSET_VERIFIED,
    HF_ASSET_IO_ERROR, HF_ASSET_HASH_ERROR, HF_ASSET_CRYPTO_ERROR,
    HF_ASSET_CANCELLED
} hf_asset_verify_status_t;
typedef struct {
#ifdef ESP_PLATFORM
    psa_hash_operation_t hash;
#else
    CC_SHA256_CTX hash;
#endif
    uint32_t offset;
    unsigned asset;
    const hf_asset_descriptor_t *descriptor; /* Owner keeps descriptor alive. */
    hf_asset_verify_status_t status;
    unsigned char buffer[HF_ASSET_VERIFY_CHUNK];
} hf_asset_verifier_t;

const hf_asset_descriptor_t *hf_asset_descriptor(unsigned asset);
/* Initialize once before begin. One exclusive checker owner; put it off the
 * task stack. Begin cancels a previous operation. No file is retained.
 * step reads at most 4 KiB. Caller owns the SD lock only during each step,
 * reopening the exact catalog path on subsequent steps, then releases it
 * and yields/checks cancellation/memory before continuing. Never call on UI.
 * VERIFIED concerns the read bytes only, NOT later modified/reopened files.
 * A production loader must validate and consume the same locked file/version. */
void hf_asset_verifier_init(hf_asset_verifier_t *check);
bool hf_asset_verifier_begin(hf_asset_verifier_t *check, unsigned asset);
/* Fixed caller-owned descriptor, e.g. an independently pinned antenna pilot.
 * Descriptor must remain unchanged/alive through all steps. */
bool hf_asset_verifier_begin_descriptor(hf_asset_verifier_t *, const hf_asset_descriptor_t *);
hf_asset_verify_status_t hf_asset_verifier_step(hf_asset_verifier_t *check, FILE *file);
void hf_asset_verifier_cancel(hf_asset_verifier_t *check);
