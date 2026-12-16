#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Cognito's SRP-6a client arithmetic. Random input comes from the platform
 * CSPRNG. Private a and passwords are transient; caller wipes them after
 * authentication. */
bool pota_srp_start(const uint8_t random[128], char a_hex[257],
                    char A_hex[769]);
bool pota_srp_proof(const char *a_hex, const char *A_hex, const char *pool,
                    const char *user, const char *password, const char *B_hex,
                    const char *salt_hex, const char *secret_block,
                    const char *timestamp, char proof[45]);
void pota_secret_clear(void *p, size_t n);

/* Diagnostics expose only a fixed operation label and library error code. */
typedef struct {
  const char *stage;
  int code;
} pota_srp_failure_t;
bool pota_srp_proof_ex(const char *a_hex, const char *A_hex, const char *pool,
                       const char *user, const char *password,
                       const char *B_hex, const char *salt_hex,
                       const char *secret_block, const char *timestamp,
                       char proof[45], pota_srp_failure_t *failure);
bool pota_srp_self_test(pota_srp_failure_t *failure);

/* Register a Cognito device for token renewal; the random device secret is
 * transient and is never the user's password. */
bool pota_srp_device_verifier(const char *group, const char *device,
                              const uint8_t secret_random[40],
                              const uint8_t salt_random[16], char salt_b64[25],
                              char verifier_b64[517]);
