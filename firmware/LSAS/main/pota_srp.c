/* SRP-6a/Cognito protocol, checked against Amazon's AuthenticationHelper
 * (amazon-archives/amazon-cognito-identity-js, Apache-2.0). All cryptographic
 * primitives are supplied by mbedTLS on the panel, OpenSSL in host tests. */
#include "pota_srp.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(ESP_PLATFORM) || defined(POTA_NATIVE_MBEDTLS)
#include "mbedtls/base64.h"
#include "mbedtls/bignum.h"
#include "mbedtls/md.h"
typedef mbedtls_mpi Big;
#define init mbedtls_mpi_init
#define drop mbedtls_mpi_free
#define readhex(b, s) mbedtls_mpi_read_string(b, 16, s)
#define set(b, v) mbedtls_mpi_lset(b, v)
#define mod mbedtls_mpi_mod_mpi
#define mul mbedtls_mpi_mul_mpi
#define add mbedtls_mpi_add_mpi
#define sub mbedtls_mpi_sub_mpi
#define cmp(b, v) mbedtls_mpi_cmp_int(b, v)
#define power(r, b, e, n) mbedtls_mpi_exp_mod(r, b, e, n, NULL)
static int bytes(Big *b, uint8_t *out, size_t n) {
  return mbedtls_mpi_write_binary(b, out, n);
}
static size_t size(Big *b) { return mbedtls_mpi_size(b); }
static bool digest(const void *p, size_t n, uint8_t out[32]) {
  return !mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), p, n, out);
}
static bool hmac(const void *k, size_t kn, const void *p, size_t n,
                 uint8_t out[32]) {
  return !mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), k, kn,
                          p, n, out);
}
static bool decode(const char *s, uint8_t *out, size_t cap, size_t *n) {
  return !mbedtls_base64_decode(out, cap, n, (const uint8_t *)s, strlen(s));
}
static bool encode(const uint8_t *in, size_t n, char *out, size_t cap) {
  size_t used;
  return !mbedtls_base64_encode((uint8_t *)out, cap, &used, in, n);
}
#else
#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/sha.h>
typedef struct {
  BIGNUM *p;
} Big;
static void init(Big *b) { b->p = BN_new(); }
static void drop(Big *b) { BN_clear_free(b->p); }
static int readhex(Big *b, const char *s) {
  return BN_hex2bn(&b->p, s) ? 0 : -1;
}
static int set(Big *b, int v) { return BN_set_word(b->p, v) ? 0 : -1; }
static int cmp(Big *b, int v) {
  BIGNUM *n = BN_new();
  BN_set_word(n, v);
  int c = BN_cmp(b->p, n);
  BN_free(n);
  return c;
}
static int mod(Big *r, Big *a, Big *n) {
  BN_CTX *c = BN_CTX_new();
  int ok = BN_nnmod(r->p, a->p, n->p, c);
  BN_CTX_free(c);
  return ok ? 0 : -1;
}
static int mul(Big *r, Big *a, Big *b) {
  BN_CTX *c = BN_CTX_new();
  int ok = BN_mul(r->p, a->p, b->p, c);
  BN_CTX_free(c);
  return ok ? 0 : -1;
}
static int add(Big *r, Big *a, Big *b) {
  return BN_add(r->p, a->p, b->p) ? 0 : -1;
}
static int sub(Big *r, Big *a, Big *b) {
  return BN_sub(r->p, a->p, b->p) ? 0 : -1;
}
static int power(Big *r, Big *b, Big *e, Big *n) {
  BN_CTX *c = BN_CTX_new();
  int ok = BN_mod_exp(r->p, b->p, e->p, n->p, c);
  BN_CTX_free(c);
  return ok ? 0 : -1;
}
static int bytes(Big *b, uint8_t *out, size_t n) {
  return BN_bn2binpad(b->p, out, n) == (int)n ? 0 : -1;
}
static size_t size(Big *b) { return BN_num_bytes(b->p); }
static bool digest(const void *p, size_t n, uint8_t out[32]) {
  return SHA256(p, n, out) != NULL;
}
static bool hmac(const void *k, size_t kn, const void *p, size_t n,
                 uint8_t out[32]) {
  unsigned used;
  return HMAC(EVP_sha256(), k, kn, p, n, out, &used) != NULL;
}
static bool decode(const char *s, uint8_t *out, size_t cap, size_t *n) {
  size_t len = strlen(s);
  if (!len || len % 4 || len / 4 * 3 > cap)
    return false;
  int r = EVP_DecodeBlock(out, (const unsigned char *)s, len);
  if (r < 0)
    return false;
  while (len && s[len - 1] == '=') {
    r--;
    len--;
  }
  *n = r;
  return true;
}
static bool encode(const uint8_t *in, size_t n, char *out, size_t cap) {
  return cap > 4 * ((n + 2) / 3) &&
         EVP_EncodeBlock((unsigned char *)out, in, n) > 0;
}
#endif
void pota_secret_clear(void *p, size_t n) {
  volatile uint8_t *b = p;
  while (n--)
    *b++ = 0;
}
static void hex(const uint8_t *p, size_t n, char *out) {
  static const char *h = "0123456789abcdef";
  for (size_t i = 0; i < n; i++) {
    out[i * 2] = h[p[i] >> 4];
    out[i * 2 + 1] = h[p[i] & 15];
  }
  out[n * 2] = 0;
}
static bool valid_hex(const char *s, size_t max) {
  size_t n = strlen(s);
  if (n > max + 2)
    return false;
  while (n > 1 && *s == '0') {
    s++;
    n--;
  }
  if (!n || n > max)
    return false;
  for (size_t i = 0; i < n; i++)
    if (!isxdigit((unsigned char)s[i]))
      return false;
  return true;
}
/* Cognito uses minimal positive signed-byte padding, not fixed N-width. */
static bool padded(Big *b, uint8_t *out, size_t cap, size_t *n) {
  size_t len = size(b);
  if (!len)
    len = 1;
  if (len + 1 > cap || bytes(b, out, len))
    return false;
  if (out[0] & 128) {
    memmove(out + 1, out, len);
    out[0] = 0;
    len++;
  }
  *n = len;
  return true;
}
static bool hashed_number(const uint8_t *p, size_t n, Big *out) {
  uint8_t d[32] = {0};
  char h[65];
  bool ok = digest(p, n, d);
  hex(d, 32, h);
  if (ok)
    ok = !readhex(out, h);
  pota_secret_clear(d, sizeof(d));
  pota_secret_clear(h, sizeof(h));
  return ok;
}
static const char N_HEX[] = "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD1"
                            "29024E088A67CC74020BBEA63B139B22514A08798E3404DD"
                            "EF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245"
                            "E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7ED"
                            "EE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3D"
                            "C2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F"
                            "83655D23DCA3AD961C62F356208552BB9ED529077096966D"
                            "670C354E4ABC9804F1746C08CA18217C32905E462E36CE3B"
                            "E39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9"
                            "DE2BCBF6955817183995497CEA956AE515D2261898FA0510"
                            "15728E5A8AAAC42DAD33170D04507A33A85521ABDF1CBA64"
                            "ECFB850458DBEF0A8AEA71575D060C7DB3970F85A6E1E4C7"
                            "ABF5AE8CDB0933D71E8C94E04A25619DCEE3D2261AD2EE6B"
                            "F12FFA06D98A0864D87602733EC86A64521F2B18177B200C"
                            "BBE117577A615D6C770988C0BAD946E208E24FA074E5AB31"
                            "43DB5BFCE0FD108E4B82D120A93AD2CAFFFFFFFFFFFFFFFF";
#define CHECK(x)                                                               \
  do {                                                                         \
    if ((x) != 0)                                                              \
      goto done;                                                               \
  } while (0)
bool pota_srp_start(const uint8_t random[128], char a_hex[257],
                    char A_hex[769]) {
  Big n, g, a, A;
  init(&n);
  init(&g);
  init(&a);
  init(&A);
  bool ok = false;
  uint8_t buf[384];
  hex(random, 128, a_hex);
  CHECK(readhex(&n, N_HEX));
  CHECK(readhex(&a, a_hex));
  if (!cmp(&a, 0))
    goto done;
  CHECK(set(&g, 2));
  CHECK(power(&A, &g, &a, &n));
  CHECK(bytes(&A, buf, sizeof(buf)));
  hex(buf, sizeof(buf), A_hex);
  ok = true;
done:
  drop(&n);
  drop(&g);
  drop(&a);
  drop(&A);
  pota_secret_clear(buf, sizeof(buf));
  return ok;
}
bool pota_srp_proof_ex(const char *a_hex, const char *A_hex, const char *pool,
                       const char *user, const char *password,
                       const char *B_hex, const char *salt_hex,
                       const char *block, const char *stamp, char proof[45],
                       pota_srp_failure_t *failure) {
  if (failure)
    *failure = (pota_srp_failure_t){0};
#define INPUT(label, expr)                                                     \
  do {                                                                         \
    if (!(expr)) {                                                             \
      if (failure)                                                             \
        *failure = (pota_srp_failure_t){label, -1};                            \
      return false;                                                            \
    }                                                                          \
  } while (0)
  INPUT("private value format", valid_hex(a_hex, 256));
  INPUT("public value format", valid_hex(A_hex, 768));
  INPUT("server value format", valid_hex(B_hex, 768));
  INPUT("salt format", valid_hex(salt_hex, 128));
  INPUT("text bounds", strlen(pool) <= 64 && strlen(user) <= 128 &&
                           strlen(password) <= 256 && strlen(block) <= 4096 &&
                           strlen(stamp) <= 64);
#undef INPUT
  enum { N, G, A, SMALL, B, SALT, K, U, X, T, E, S, COUNT };
  Big v[COUNT];
  for (unsigned i = 0; i < COUNT; i++)
    init(&v[i]);
  const char *stage = "workspace allocation";
  int code = -1;
#define STEP(label, expr)                                                      \
  do {                                                                         \
    stage = label;                                                             \
    code = (expr);                                                             \
    if (code)                                                                  \
      goto done;                                                               \
  } while (0)
#define REQUIRE(label, expr)                                                   \
  do {                                                                         \
    stage = label;                                                             \
    code = -1;                                                                 \
    if (!(expr))                                                               \
      goto done;                                                               \
  } while (0)
  bool ok = false;
  uint8_t *buf = calloc(4096, 1);
  uint8_t d[32] = {0}, key[32] = {0}, prk[32] = {0};
  size_t n = 0, m = 0;
  if (!buf)
    goto done;
  STEP("modulus decode", readhex(&v[N], N_HEX));
  STEP("generator", set(&v[G], 2));
  STEP("public value decode", readhex(&v[A], A_hex));
  STEP("private value decode", readhex(&v[SMALL], a_hex));
  STEP("server value decode", readhex(&v[B], B_hex));
  STEP("salt decode", readhex(&v[SALT], salt_hex));
  STEP("server modular check", mod(&v[T], &v[B], &v[N]));
  REQUIRE("nonzero server value", cmp(&v[T], 0) != 0);
  STEP("public modular check", mod(&v[T], &v[A], &v[N]));
  REQUIRE("nonzero public value", cmp(&v[T], 0) != 0);
  stage = "multiplier hash";
  code = -1;
  if (!padded(&v[N], buf, 4096, &n) || !padded(&v[G], buf + n, 4096 - n, &m) ||
      !hashed_number(buf, n + m, &v[K]))
    goto done;
  stage = "scrambler hash";
  code = -1;
  if (!padded(&v[A], buf, 4096, &n) || !padded(&v[B], buf + n, 4096 - n, &m) ||
      !hashed_number(buf, n + m, &v[U]) || !cmp(&v[U], 0))
    goto done;
  n = snprintf((char *)buf, 4096, "%s%s:%s", pool, user, password);
  stage = "identity hash";
  code = -1;
  if (!digest(buf, n, d))
    goto done;
  stage = "salt padding";
  code = -1;
  if (!padded(&v[SALT], buf, 4096, &n))
    goto done;
  memcpy(buf + n, d, 32);
  stage = "password exponent hash";
  code = -1;
  if (!hashed_number(buf, n + 32, &v[X]))
    goto done;
  STEP("verifier exponentiation", power(&v[T], &v[G], &v[X], &v[N]));
  STEP("multiplier product", mul(&v[T], &v[K], &v[T]));
  STEP("shared base subtraction", sub(&v[T], &v[B], &v[T]));
  STEP("shared base reduction", mod(&v[T], &v[T], &v[N]));
  STEP("scrambler product", mul(&v[E], &v[U], &v[X]));
  STEP("exponent addition", add(&v[E], &v[SMALL], &v[E]));
  STEP("shared secret exponentiation", power(&v[S], &v[T], &v[E], &v[N]));
  uint8_t salt[33];
  stage = "HKDF extract";
  code = -1;
  if (!padded(&v[U], salt, sizeof(salt), &m) || !padded(&v[S], buf, 4096, &n) ||
      !hmac(salt, m, buf, n, prk))
    goto done;
  static const char info[] = "Caldera Derived Key\1";
  stage = "HKDF expand";
  code = -1;
  if (!hmac(prk, 32, info, sizeof(info) - 1, key))
    goto done;
  n = snprintf((char *)buf, 4096, "%s%s", pool, user);
  stage = "secret-block decoding";
  code = -1;
  /* Reserve timestamp space before decoding the provider-owned block.
   * POTA currently sends 2,572 encoded bytes; the 4,096-byte encoded bound
   * permits at most 3,072 decoded bytes without growing this workspace. */
  if (!decode(block, buf + n, 4096 - n - strlen(stamp), &m))
    goto done;
  n += m;
  memcpy(buf + n, stamp, strlen(stamp));
  n += strlen(stamp);
  stage = "proof HMAC/encoding";
  code = -1;
  if (!hmac(key, 16, buf, n, d) || !encode(d, 32, proof, 45))
    goto done;
  ok = true;
done:
  if (!ok && failure)
    *failure = (pota_srp_failure_t){stage, code};
#undef STEP
#undef REQUIRE
  for (unsigned i = 0; i < COUNT; i++)
    drop(&v[i]);
  if (buf) {
    pota_secret_clear(buf, 4096);
    free(buf);
  }
  pota_secret_clear(d, 32);
  pota_secret_clear(key, 32);
  pota_secret_clear(prk, 32);
  return ok;
}

bool pota_srp_proof(const char *a, const char *A, const char *pool,
                    const char *user, const char *password, const char *B,
                    const char *salt, const char *block, const char *stamp,
                    char proof[45]) {
  return pota_srp_proof_ex(a, A, pool, user, password, B, salt, block, stamp,
                           proof, NULL);
}

/* Fixed public test credentials only: this offline check never contacts POTA.
 */
bool pota_srp_device_verifier(const char *group, const char *device,
                              const uint8_t secret_random[40],
                              const uint8_t salt_random[16], char salt_b64[25],
                              char verifier_b64[517]) {
  if (!group || !device || !group[0] || !device[0] || strlen(group) > 128 ||
      strlen(device) > 55)
    return false;
  Big n, g, salt, x, verifier;
  init(&n);
  init(&g);
  init(&salt);
  init(&x);
  init(&verifier);
  char secret[57] = {0}, salt_hex[33];
  uint8_t buf[512] = {0}, d[32] = {0};
  size_t used = 0;
  bool ok = false;
  if (!encode(secret_random, 40, secret, sizeof(secret)))
    goto done;
  hex(salt_random, 16, salt_hex);
  if (readhex(&n, N_HEX) || set(&g, 2) || readhex(&salt, salt_hex))
    goto done;
  used = snprintf((char *)buf, sizeof(buf), "%s%s:%s", group, device, secret);
  if (!digest(buf, used, d) || !padded(&salt, buf, sizeof(buf), &used))
    goto done;
  if (!encode(buf, used, salt_b64, 25))
    goto done;
  memcpy(buf + used, d, 32);
  if (!hashed_number(buf, used + 32, &x) || power(&verifier, &g, &x, &n) ||
      !padded(&verifier, buf, sizeof(buf), &used) ||
      !encode(buf, used, verifier_b64, 517))
    goto done;
  ok = true;
done:
  drop(&n);
  drop(&g);
  drop(&salt);
  drop(&x);
  drop(&verifier);
  pota_secret_clear(secret, sizeof(secret));
  pota_secret_clear(salt_hex, sizeof(salt_hex));
  pota_secret_clear(buf, sizeof(buf));
  pota_secret_clear(d, sizeof(d));
  return ok;
}

bool pota_srp_self_test(pota_srp_failure_t *failure) {
  uint8_t random[128];
  for (unsigned i = 0; i < 128; i++)
    random[i] = i + 1;
  char a[257], A[769], proof[45];
  bool ok = pota_srp_start(random, a, A);
  if (!ok) {
    if (failure)
      *failure = (pota_srp_failure_t){"self-test public value", -1};
    goto done;
  }
  ok = pota_srp_proof_ex(
      a, A, "nA5jZ0klh", "test-canonical-user", "Test-only-Passw0rd!",
      "40206c2e66e54a3d915c20fc97a6dd4aaf24c50686c68c4b2f4beb32087bcf30a6536ce3"
      "5b7f4c460238572c4f6177ee616f239da288091660b07a33f8a6d4e7483f4f9068cc576e"
      "a38c3f8e56efb5e3c196af69f1f5fa885448b3cb3644d2db1c4df6428610317723ef7d9d"
      "9336fb3ca258ddde723a5fdd159a4b17d091cfb95cc2854c8f7a928a73d81c5e77a185e4"
      "99968b0192341c998192af42cb6bfeb083f2ac31a9a8b507980b1b55004886bc40b648a7"
      "46a69867ceb40c3e198ad823766b4e84352a41c52ba283b361c81b31b37d16f9ce55c86e"
      "76ea4096399b5cf3a2cf15be2ff1b649bb67c234dc32bf4ecfa12e3589394f76aeca980f"
      "80d9096e355b4ba0b8ed0bf68a2a37aa4373749f80e447044c493ac240d2a4c521994f6d"
      "8baf6ea367c28a165f3b61e48e728e32069b84ecec81f0d9ee8010dcd7824618cf154559"
      "43072798071b23d3422574a3b56fa901a845c017a3c9235568810af1ad718580ef585b7f"
      "f980ee3a1e074df04a1e241c5342898684a4d902d6c8ce25",
      "f1a23456789abcdef0011223344556677",
      "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8=",
      "Tue Nov 24 9:08:07 UTC 2026", proof, failure);
  if (ok && strcmp(proof, "M9ibqWMfIckvvVKTa6Dtihw9LDsBz+fJND8eUa6VubE=")) {
    ok = false;
    if (failure)
      *failure = (pota_srp_failure_t){"self-test known-answer mismatch", -2};
  }
done:
  pota_secret_clear(a, sizeof(a));
  pota_secret_clear(A, sizeof(A));
  pota_secret_clear(proof, sizeof(proof));
  pota_secret_clear(random, sizeof(random));
  return ok;
}
