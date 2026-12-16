#include "pota_account.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"
#include "network_gate.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "pota_history.h"
#include "pota_srp.h"
#include "sd_storage.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#define CLIENT "7hluqct0n2nckib7i7sd5753oa"
#define POOL "nA5jZ0klh"
#define ISSUER "https://cognito-idp.us-east-2.amazonaws.com/us-east-2_nA5jZ0klh"
#define AUTH_URL "https://cognito-idp.us-east-2.amazonaws.com/"
#define MAX_BODY 32768U
#define DX_CACHE "pota/account-dx-v1.json"
#define SESSION_PARTITION "pota_auth"
typedef struct {
  char id[8192], refresh[4096], session[4097], challenge[40], canonical[129],
      device[56];
  time_t expires;
} credentials_t;
static credentials_t *credentials;
static SemaphoreHandle_t state_lock, operation;
static pota_account_state_t state;
static bool background, session_saved;
static esp_err_t session_storage_error = ESP_ERR_INVALID_STATE;
/* Variable-length NVS blob: unlike strings, blobs can span fragmented pages.
 * Keep the username and renewable token together; never store the password. */
typedef struct {
  uint32_t version;
  char username[96];
  char device[56];
  char refresh[4096];
} saved_session_t;
static bool restore_session(nvs_handle_t h) {
  saved_session_t *saved =
      heap_caps_calloc(1, sizeof(*saved), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!saved)
    return false;
  size_t n = sizeof(*saved);
  esp_err_t e = nvs_get_blob(h, "session_v1", saved, &n);
  /* Retain the stable key, with an internal version for old token-only records.
   */
  size_t offset = saved->version == 1 ? sizeof(uint32_t) + 96
                                      : offsetof(saved_session_t, refresh);
  char *token = (char *)saved + offset;
  bool ok = e == ESP_OK && n > offset + 1 && n <= sizeof(*saved) &&
            n - offset <= sizeof(credentials->refresh) &&
            (saved->version == 1 || saved->version == 2) &&
            (saved->version == 1 || saved->device[55] == 0) &&
            saved->username[95] == 0 && token[n - offset - 1] == 0 &&
            token[0] && strnlen(token, n - offset) == n - offset - 1;
  if (ok) {
    memcpy(credentials->refresh, token, n - offset);
    snprintf(state.username, sizeof(state.username), "%s", saved->username);
    if (saved->version == 2)
      snprintf(credentials->device, sizeof(credentials->device), "%s",
               saved->device);
  } else if (e == ESP_ERR_NVS_NOT_FOUND) {
    /* Read existing string sessions without deleting or changing them. */
    n = sizeof(credentials->refresh);
    ok = nvs_get_str(h, "refresh", credentials->refresh, &n) == ESP_OK &&
         credentials->refresh[0];
    if (ok) {
      n = sizeof(state.username);
      nvs_get_str(h, "username", state.username, &n);
    }
  }
  pota_secret_clear(saved, sizeof(*saved));
  free(saved);
  return ok;
}
static time_t last_sync_attempt, last_login_attempt;
static const char *str(const cJSON *j, const char *k) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, k);
  return cJSON_IsString(v) ? v->valuestring : "";
}
static void message(const char *s) {
  xSemaphoreTake(state_lock, portMAX_DELAY);
  snprintf(state.message, sizeof(state.message), "%s", s);
  state.revision++;
  xSemaphoreGive(state_lock);
}
static void private_wipe(cJSON *j) {
  for (cJSON *p = j; p; p = p->next) {
    if (p->valuestring)
      pota_secret_clear(p->valuestring, strlen(p->valuestring));
    if (p->child)
      private_wipe(p->child);
  }
}
static void private_delete(cJSON *j) {
  private_wipe(j);
  cJSON_Delete(j);
}
static bool count(const cJSON *j, const char *k, unsigned *out) {
  const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, k);
  if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble) || v->valuedouble < 0 ||
      v->valuedouble > 100000 || floor(v->valuedouble) != v->valuedouble)
    return false;
  *out = v->valuedouble;
  return true;
}
bool pota_account_copy(pota_account_state_t *out) {
  if (!out || !state_lock || xSemaphoreTake(state_lock, 0) != pdTRUE)
    return false;
  *out = state;
  xSemaphoreGive(state_lock);
  return true;
}
void pota_account_init(void) {
  if (operation)
    return;
  state_lock = xSemaphoreCreateMutex();
  operation = xSemaphoreCreateMutex();
  credentials = heap_caps_calloc(1, sizeof(*credentials),
                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!state_lock || !operation || !credentials)
    return;
  nvs_handle_t h;
  session_storage_error = nvs_flash_init_partition(SESSION_PARTITION);
  bool loaded = false;
  if (session_storage_error == ESP_OK &&
      nvs_open_from_partition(SESSION_PARTITION, "pota_account", NVS_READONLY,
                              &h) == ESP_OK) {
    loaded = session_saved = restore_session(h);
    nvs_close(h);
  }
  if (!loaded && nvs_open("pota_account", NVS_READONLY, &h) == ESP_OK) {
    /* Copy legacy credentials only in RAM. A later successful worker-owned
     * renewal migrates them; retain the old copy until explicit Disconnect. */
    loaded = restore_session(h);
    nvs_close(h);
  }
  state.configured = loaded;
  state.next_sync = 0;
  nvs_stats_t stats = {0};
  if (nvs_get_stats(SESSION_PARTITION, &stats) == ESP_OK)
    ESP_LOGI("pota_account",
             "session_storage backend=%s loaded=%u free_entries=%u used=%u",
             SESSION_PARTITION, (unsigned)loaded, (unsigned)stats.free_entries,
             (unsigned)stats.used_entries);
  if (session_storage_error != ESP_OK)
    ESP_LOGE("pota_account", "session_storage init=%s (no automatic erasure)",
             esp_err_to_name(session_storage_error));
  snprintf(state.message, sizeof(state.message), "%s",
           state.configured ? "Saved session / waiting for connection"
                            : "Not connected to POTA account");
  char raw[512];
  if (sd_storage_read_blob(DX_CACHE, raw, sizeof(raw)) == ESP_OK) {
    raw[sizeof(raw) - 1] = 0;
    cJSON *j = cJSON_Parse(raw);
    unsigned a, b;
    const cJSON *at = cJSON_GetObjectItemCaseSensitive(j, "at");
    if (j && !strcmp(str(j, "schema"), "pota-account-dx-1") &&
        ph_station(str(j, "station"), state.station) &&
        count(j, "hunter", &a) && count(j, "activator", &b) &&
        cJSON_IsNumber(at) && isfinite(at->valuedouble) &&
        at->valuedouble > 0 && floor(at->valuedouble) == at->valuedouble &&
        at->valuedouble < 7258118400.0) {
      state.hunter_dx = a;
      state.activator_dx = b;
      state.dx_known = true;
      state.updated_at = at->valuedouble;
    }
    private_delete(j);
  }
}
static bool begin(void) {
  pota_account_init();
  if (!state_lock || !operation || !credentials ||
      xSemaphoreTake(operation, 0) != pdTRUE)
    return false;
  xSemaphoreTake(state_lock, portMAX_DELAY);
  state.busy = true;
  xSemaphoreGive(state_lock);
  return true;
}
static esp_err_t end(esp_err_t e) {
  xSemaphoreTake(state_lock, portMAX_DELAY);
  state.busy = false;
  state.revision++;
  xSemaphoreGive(state_lock);
  xSemaphoreGive(operation);
  return e;
}
typedef struct {
  char *p;
  size_t n, capacity;
  bool overflow;
} body_t;
static esp_err_t event(esp_http_client_event_t *e) {
  body_t *b = e->user_data;
  if (e->event_id == HTTP_EVENT_ON_DATA && e->data_len > 0) {
    if ((size_t)e->data_len >= b->capacity - b->n)
      b->overflow = true;
    else {
      memcpy(b->p + b->n, e->data, e->data_len);
      b->n += e->data_len;
    }
  }
  return ESP_OK;
}
/* Operation-serialized, credential-free diagnostics. Never print URLs,
 * request/reply bodies, usernames, challenges, headers or tokens. */
static char request_failure[160];
static const char *request_phase(const char *url, const char *target) {
  if (strstr(url, ".well-known"))
    return "public sign-in check";
  if (target) {
    if (strstr(target, "GetTokensFromRefreshToken"))
      return "session renewal";
    if (strstr(target, "ConfirmDevice") || strstr(target, "UpdateDeviceStatus"))
      return "device registration";
    if (strstr(target, "RespondTo"))
      return "password/code proof";
    return "sign-in/session start";
  }
  if (strstr(url, "/stats/"))
    return "DX entity park summary";
  if (strstr(url, "/hunter/"))
    return "Hunter DX";
  if (strstr(url, "/activator/"))
    return "Activator DX";
  return "account callsigns";
}
static esp_err_t request_bounded(const char *url, const char *target,
                                 cJSON *input, bool authenticated, cJSON **out,
                                 size_t capacity) {
  *out = NULL;
  request_failure[0] = 0;
  const char *phase = request_phase(url, target);
  int64_t started = esp_timer_get_time();
  esp_err_t e = ESP_ERR_NO_MEM;
  int status = 0, socket_error = 0, tls_error = 0, tls_flags = 0;
  size_t free_bytes =
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
         largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL |
                                                    MALLOC_CAP_8BIT);
  if (free_bytes < 64 * 1024 || largest < 16 * 1024) {
    snprintf(request_failure, sizeof(request_failure),
             "POTA %s waiting for memory; try again shortly", phase);
    ESP_LOGW("pota_account", "phase=%s admission=memory free=%u largest=%u",
             phase, (unsigned)free_bytes, (unsigned)largest);
    return ESP_ERR_NO_MEM;
  }
  message("POTA sign-in waiting for shared network access");
  /* The queue wait does not hold the transport gate or change feed rates.
   * A five-second wait could expire behind another provider's TLS request. */
  if (!network_gate_acquire_named("POTA ACCOUNT", pdMS_TO_TICKS(30000))) {
    snprintf(request_failure, sizeof(request_failure),
             "POTA %s waiting for network access; another service is busy",
             phase);
    ESP_LOGW("pota_account",
             "phase=%s admission=queue owner=%s elapsed_ms=%lld", phase,
             network_gate_owner(),
             (long long)(esp_timer_get_time() - started) / 1000);
    return ESP_ERR_TIMEOUT;
  }
  body_t b = {.capacity = capacity};
  char *payload = NULL;
  esp_http_client_handle_t h = NULL;
  free_bytes = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  largest =
      heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (free_bytes < 64 * 1024 || largest < 16 * 1024) {
    snprintf(request_failure, sizeof(request_failure),
             "POTA %s waiting for memory; try again shortly", phase);
    goto done;
  }
  b.p = heap_caps_calloc(capacity, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  payload = input ? cJSON_PrintUnformatted(input) : NULL;
  if (!b.p || (input && !payload))
    goto done;
  esp_http_client_config_t cfg = {
      .url = url,
      .event_handler = event,
      .user_data = &b,
      .timeout_ms = 15000,
      /* Cognito ID tokens exceed the default 512-byte TX header buffer.
       * ID length was bounded at acceptance; keep this allocation bounded too.
       */
      .buffer_size_tx = authenticated ? (int)strlen(credentials->id) + 1024 : 0,
      .crt_bundle_attach = esp_crt_bundle_attach,
      .method = input ? HTTP_METHOD_POST : HTTP_METHOD_GET,
      .user_agent = "MissionControl-ESP32/2.1 personal POTA account"};
  h = esp_http_client_init(&cfg);
  if (!h)
    goto done;
  if (input) {
    e = esp_http_client_set_header(h, "Content-Type",
                                   "application/x-amz-json-1.1");
    if (e == ESP_OK)
      e = esp_http_client_set_header(h, "X-Amz-Target", target);
    if (e == ESP_OK)
      e = esp_http_client_set_post_field(h, payload, strlen(payload));
    if (e != ESP_OK)
      goto done;
  }
  if (authenticated) {
    e = esp_http_client_set_header(h, "Authorization", credentials->id);
    if (e != ESP_OK)
      goto done;
  }
  message("POTA secure account request in progress");
  ESP_LOGI("pota_account", "phase=%s transport=start free=%u largest=%u", phase,
           (unsigned)free_bytes, (unsigned)largest);
  e = esp_http_client_perform(h);
  status = esp_http_client_get_status_code(h);
  if (e != ESP_OK) {
    socket_error = esp_http_client_get_errno(h);
    esp_http_client_get_and_clear_last_tls_error(h, &tls_error, &tls_flags);
  }
  b.p[b.n] = 0;
  if (e == ESP_OK && b.overflow)
    e = ESP_ERR_INVALID_SIZE;
  if (e == ESP_OK) {
    *out = cJSON_ParseWithOpts(b.p, NULL, true);
    if (!*out)
      e = ESP_ERR_INVALID_RESPONSE;
    else if (status == 401 || status == 403)
      e = ESP_ERR_INVALID_STATE;
    else if (status != 200)
      e = ESP_FAIL;
  }
done:
  if (e != ESP_OK && !request_failure[0]) {
    if (e == ESP_ERR_NO_MEM)
      snprintf(request_failure, sizeof(request_failure),
               "POTA %s could not allocate connection memory; retry shortly",
               phase);
    else if (tls_flags)
      snprintf(request_failure, sizeof(request_failure),
               "POTA %s certificate check failed (flags %x); check panel clock",
               phase, (unsigned)tls_flags);
    else if (tls_error)
      snprintf(request_failure, sizeof(request_failure),
               "POTA %s secure connection failed (TLS %x)", phase,
               (unsigned)tls_error);
    else if (e == ESP_ERR_INVALID_SIZE)
      snprintf(request_failure, sizeof(request_failure),
               "POTA %s reply exceeded its safe size limit", phase);
    else if (e == ESP_ERR_INVALID_RESPONSE)
      snprintf(request_failure, sizeof(request_failure),
               "POTA %s returned an unreadable reply (HTTP %d)", phase, status);
    else
      snprintf(request_failure, sizeof(request_failure),
               "POTA %s connection failed: %s / HTTP %d / socket %d", phase,
               esp_err_to_name(e), status, socket_error);
  }
  ESP_LOGI("pota_account",
           "phase=%s result=%s http=%d socket=%d tls=%x flags=%x bytes=%u "
           "elapsed_ms=%lld",
           phase, esp_err_to_name(e), status, socket_error, (unsigned)tls_error,
           (unsigned)tls_flags, (unsigned)b.n,
           (long long)(esp_timer_get_time() - started) / 1000);
  if (h)
    esp_http_client_cleanup(h);
  if (payload) {
    pota_secret_clear(payload, strlen(payload));
    cJSON_free(payload);
  }
  if (b.p) {
    pota_secret_clear(b.p, capacity);
    free(b.p);
  }
  network_gate_release();
  return e;
}
static esp_err_t request(const char *url, const char *target, cJSON *input,
                         bool authenticated, cJSON **out) {
  return request_bounded(url, target, input, authenticated, out, MAX_BODY);
}
static bool token_claims(const char *token, const char *station,
                         char primary[20], time_t *expires) {
  const char *dot = strchr(token, '.');
  if (!dot)
    return false;
  const char *last = strchr(dot + 1, '.');
  if (!last)
    return false;
  size_t n = last - dot - 1;
  if (n > 12000)
    return false;
  size_t capacity = n + 8;
  char *encoded =
      heap_caps_calloc(capacity, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  uint8_t *decoded =
      heap_caps_calloc(capacity, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  bool ok = false;
  if (encoded && decoded) {
    memcpy(encoded, dot + 1, n);
    for (size_t i = 0; i < n; i++) {
      if (encoded[i] == '-')
        encoded[i] = '+';
      if (encoded[i] == '_')
        encoded[i] = '/';
    }
    while (n % 4)
      encoded[n++] = '=';
    size_t used = 0;
    if (!mbedtls_base64_decode(decoded, capacity, &used, (uint8_t *)encoded,
                               n)) {
      cJSON *j = cJSON_Parse((char *)decoded);
      const cJSON *exp = cJSON_GetObjectItemCaseSensitive(j, "exp"),
                  *inactive =
                      cJSON_GetObjectItemCaseSensitive(j, "pota:inactive");
      ok = j && !strcmp(str(j, "iss"), ISSUER) &&
           !strcmp(str(j, "aud"), CLIENT) &&
           !strcmp(str(j, "token_use"), "id") && !cJSON_IsTrue(inactive) &&
           ph_station(str(j, "pota:callsign"), primary) &&
           cJSON_IsNumber(exp) && exp->valuedouble > time(NULL) + 30 &&
           exp->valuedouble < time(NULL) + 86401;
      if (ok)
        *expires = exp->valuedouble;
      private_delete(j);
    }
  }
  if (encoded) {
    pota_secret_clear(encoded, capacity);
    free(encoded);
  }
  if (decoded) {
    pota_secret_clear(decoded, capacity);
    free(decoded);
  }
  return ok;
}
static esp_err_t persist(void) {
  nvs_handle_t h;
  if (session_storage_error != ESP_OK)
    return session_storage_error;
  esp_err_t e = nvs_open_from_partition(SESSION_PARTITION, "pota_account",
                                        NVS_READWRITE, &h);
  if (e != ESP_OK)
    return e;
  saved_session_t *saved =
      heap_caps_calloc(1, sizeof(*saved), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!saved) {
    nvs_close(h);
    return ESP_ERR_NO_MEM;
  }
  saved->version = 2;
  snprintf(saved->device, sizeof(saved->device), "%s", credentials->device);
  snprintf(saved->username, sizeof(saved->username), "%s", state.username);
  snprintf(saved->refresh, sizeof(saved->refresh), "%s", credentials->refresh);
  e = nvs_set_blob(h, "session_v1", saved,
                   offsetof(saved_session_t, refresh) + strlen(saved->refresh) +
                       1);
  if (e == ESP_OK)
    e = nvs_commit(h);
  if (e != ESP_OK) {
    nvs_stats_t stats = {0};
    if (nvs_get_stats(SESSION_PARTITION, &stats) == ESP_OK)
      ESP_LOGW("pota_account", "session_save=%s nvs_free_entries=%u used=%u",
               esp_err_to_name(e), (unsigned)stats.free_entries,
               (unsigned)stats.used_entries);
  }
  nvs_close(h);
  pota_secret_clear(saved, sizeof(*saved));
  free(saved);
  session_saved = e == ESP_OK;
  return e;
}
static esp_err_t confirm_device(const cJSON *auth) {
  const cJSON *metadata =
      cJSON_GetObjectItemCaseSensitive(auth, "NewDeviceMetadata");
  if (!metadata)
    return ESP_OK;
  const char *key = str(metadata, "DeviceKey"),
             *group = str(metadata, "DeviceGroupKey"),
             *access = str(auth, "AccessToken");
  ESP_LOGI("pota_account", "device_metadata_present=1");
  if (!key[0] || strlen(key) > 55 || !group[0] || strlen(group) > 128 ||
      !access[0] || strlen(access) >= 8192) {
    message("POTA returned incomplete panel registration information");
    return ESP_ERR_INVALID_RESPONSE;
  }
  uint8_t random[56];
  char salt[25], verifier[517];
  esp_fill_random(random, sizeof(random));
  bool ok =
      pota_srp_device_verifier(group, key, random, random + 40, salt, verifier);
  pota_secret_clear(random, sizeof(random));
  if (!ok) {
    message("The panel could not prepare its device registration");
    return ESP_FAIL;
  }
  cJSON *input = cJSON_CreateObject(), *reply = NULL;
  cJSON_AddStringToObject(input, "AccessToken", access);
  cJSON_AddStringToObject(input, "DeviceKey", key);
  cJSON_AddStringToObject(input, "DeviceName", "Mission Control panel");
  cJSON *config = cJSON_AddObjectToObject(input, "DeviceSecretVerifierConfig");
  cJSON_AddStringToObject(config, "Salt", salt);
  cJSON_AddStringToObject(config, "PasswordVerifier", verifier);
  pota_secret_clear(salt, sizeof(salt));
  pota_secret_clear(verifier, sizeof(verifier));
  esp_err_t e =
      request(AUTH_URL, "AWSCognitoIdentityProviderService.ConfirmDevice",
              input, false, &reply);
  private_delete(input);
  bool choice = cJSON_IsTrue(
      cJSON_GetObjectItemCaseSensitive(reply, "UserConfirmationNecessary"));
  private_delete(reply);
  reply = NULL;
  if (e == ESP_OK && choice) {
    /* Confirm registration for renewal, without opting in to MFA suppression.
     */
    input = cJSON_CreateObject();
    cJSON_AddStringToObject(input, "AccessToken", access);
    cJSON_AddStringToObject(input, "DeviceKey", key);
    cJSON_AddStringToObject(input, "DeviceRememberedStatus", "not_remembered");
    e = request(AUTH_URL,
                "AWSCognitoIdentityProviderService.UpdateDeviceStatus", input,
                false, &reply);
    private_delete(input);
    private_delete(reply);
  }
  if (e == ESP_OK) {
    snprintf(credentials->device, sizeof(credentials->device), "%s", key);
    session_saved = false;
  } else
    message(request_failure[0]
                ? request_failure
                : "POTA panel registration failed; reconnect to retry");
  return e;
}
static esp_err_t account_accept(const cJSON *root, const char *station) {
  const cJSON *auth =
      cJSON_GetObjectItemCaseSensitive(root, "AuthenticationResult");
  const char *id = str(auth, "IdToken"), *refresh = str(auth, "RefreshToken");
  char primary[20];
  time_t expires;
  if (!id[0] || strlen(id) >= sizeof(credentials->id) ||
      strlen(refresh) >= sizeof(credentials->refresh) ||
      !token_claims(id, station, primary, &expires)) {
    message("Sign-in succeeded but the POTA account identity is unavailable");
    return ESP_ERR_INVALID_RESPONSE;
  }
  pota_secret_clear(credentials->id, sizeof(credentials->id));
  snprintf(credentials->id, sizeof(credentials->id), "%s", id);
  credentials->expires = expires;
  bool permitted = !strcmp(primary, station);
  if (!permitted) {
    cJSON *aliases = NULL;
    esp_err_t e = request("https://api.pota.app/user/callsigns", NULL, NULL,
                          true, &aliases);
    if (e == ESP_OK && cJSON_IsArray(aliases)) {
      const cJSON *a;
      cJSON_ArrayForEach(a, aliases) {
        const cJSON *valid = cJSON_GetObjectItemCaseSensitive(a, "valid");
        if ((cJSON_IsTrue(valid) ||
             (cJSON_IsNumber(valid) && valid->valuedouble == 1)) &&
            !strcasecmp(str(a, "callsign"), station))
          permitted = true;
      }
    }
    private_delete(aliases);
  }
  if (!permitted) {
    pota_secret_clear(credentials->id, sizeof(credentials->id));
    message(
        "This POTA account does not include the configured station callsign");
    return ESP_ERR_INVALID_STATE;
  }
  esp_err_t registration = confirm_device(auth);
  if (registration != ESP_OK)
    return registration;
  bool save_needed =
      !session_saved || (refresh[0] && strcmp(refresh, credentials->refresh));
  if (refresh[0])
    snprintf(credentials->refresh, sizeof(credentials->refresh), "%s", refresh);
  if (!credentials->refresh[0])
    return ESP_ERR_INVALID_RESPONSE;
  xSemaphoreTake(state_lock, portMAX_DELAY);
  if (strcmp(state.station, station)) {
    state.dx_known = false;
    state.updated_at = 0;
  }
  snprintf(state.station, 20, "%s", station);
  state.connected = state.configured = true;
  state.needs_code = false;
  xSemaphoreGive(state_lock);
  pota_secret_clear(credentials->session, sizeof(credentials->session));
  credentials->challenge[0] = 0;
  esp_err_t e = save_needed ? persist() : ESP_OK;
  if (e != ESP_OK)
    message(
        "Signed in, but the session could not be saved; reconnect to retry");
  return e;
}
static void auth_error(const cJSON *r) {
  if (!r) {
    message(request_failure[0] ? request_failure
                               : "POTA sign-in could not start; retry shortly");
    return;
  }
  const char *type = str(r, "__type");
  ESP_LOGW(
      "pota_account",
      "auth_rejection unauthorized=%u invalid_parameter=%u invalid_refresh=%u",
      (unsigned)(strstr(type, "NotAuthorized") != NULL),
      (unsigned)(strstr(type, "InvalidParameter") != NULL),
      (unsigned)(strcmp(str(r, "message"), "Invalid Refresh Token.") == 0));
  if (strstr(type, "NotAuthorized") || strstr(type, "UserNotFound"))
    message("Sign-in failed; check username/password or reconnect an expired "
            "session");
  else if (strstr(type, "CodeMismatch"))
    message("Verification code was not accepted; check the code and retry");
  else if (strstr(type, "TooMany"))
    message("POTA is limiting sign-in attempts; wait before retrying");
  else
    message("POTA sign-in failed or requires an unsupported account challenge");
}
static esp_err_t finish_auth(cJSON *r, const char *station) {
  const char *challenge = str(r, "ChallengeName");
  if (!challenge[0])
    return account_accept(r, station);
  if ((!strcmp(challenge, "SOFTWARE_TOKEN_MFA") ||
       !strcmp(challenge, "SMS_MFA") || !strcmp(challenge, "EMAIL_OTP")) &&
      strlen(str(r, "Session")) < sizeof(credentials->session)) {
    snprintf(credentials->challenge, sizeof(credentials->challenge), "%s",
             challenge);
    snprintf(credentials->session, sizeof(credentials->session), "%s",
             str(r, "Session"));
    xSemaphoreTake(state_lock, portMAX_DELAY);
    state.needs_code = true;
    xSemaphoreGive(state_lock);
    message(
        "Verification required. Enter the current code and tap Submit Code");
    return ESP_OK;
  }
  message("This account requires a challenge the panel does not support; use "
          "POTA to resolve it");
  return ESP_ERR_NOT_SUPPORTED;
}
static esp_err_t dx_sync(void) {
  last_sync_attempt = time(NULL);
  unsigned values[2] = {0};
  const char *urls[] = {
      "https://api.pota.app/user/award/progress/hunter/dxentity",
      "https://api.pota.app/user/award/progress/activator/dxentity"};
  for (unsigned i = 0; i < 2; i++) {
    cJSON *r = NULL;
    esp_err_t e = request(urls[i], NULL, NULL, true, &r);
    bool ok = e == ESP_OK && count(r, "numEntities", values + i);
    private_delete(r);
    if (!ok) {
      message(
          e == ESP_ERR_INVALID_STATE
              ? "POTA session was rejected; reconnect your account"
          : e == ESP_OK
              ? "POTA DX response has no entity count; saved values retained"
          : request_failure[0] ? request_failure
                               : "DX update failed; saved values retained");
      return e == ESP_OK ? ESP_ERR_INVALID_RESPONSE : e;
    }
  }
  time_t now = time(NULL);
  xSemaphoreTake(state_lock, portMAX_DELAY);
  state.hunter_dx = values[0];
  state.activator_dx = values[1];
  state.dx_known = true;
  state.updated_at = now;
  state.next_sync = now + 3600;
  xSemaphoreGive(state_lock);
  char cache[512] = {0};
  snprintf(cache, sizeof(cache),
           "{\"schema\":\"pota-account-dx-1\",\"station\":\"%s\",\"hunter\":%u,"
           "\"activator\":%u,\"at\":%lld}",
           state.station, values[0], values[1], (long long)now);
  esp_err_t cache_result =
      sd_storage_write_blob(DX_CACHE, cache, sizeof(cache));
  ESP_LOGI("pota_account", "official_dx_update=complete sd_cache=%s",
           esp_err_to_name(cache_result));
  message(cache_result == ESP_OK
              ? "POTA account connected / official DX entity totals updated"
              : "POTA account connected / DX updated; SD cache save failed");
  return ESP_OK;
}
esp_err_t pota_account_connect(const char *user, const char *password,
                               const char *station) {
  if (!user || !password || !user[0] || !password[0] || strlen(user) > 95 ||
      strlen(password) > 95) {
    pota_account_init();
    if (state_lock)
      message("Enter POTA username and password, then Connect");
    return ESP_ERR_INVALID_ARG;
  }
  if (!begin())
    return ESP_ERR_INVALID_STATE;
  esp_err_t e = ESP_FAIL;
  time_t now = time(NULL);
  if (now < 1577836800) {
    message("Wait for the panel clock to synchronize, then Connect");
    return end(ESP_ERR_INVALID_STATE);
  }
  if (now - last_login_attempt < 5) {
    message("Wait a few seconds before another sign-in attempt");
    return end(ESP_ERR_TIMEOUT);
  }
  last_login_attempt = now;
  char normalized[20];
  if (!ph_station(station, normalized))
    return end(ESP_ERR_INVALID_ARG);
  station = normalized;
  uint8_t random[128];
  char *a = heap_caps_calloc(257, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
       *A = heap_caps_calloc(769, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  cJSON *r = NULL, *input = NULL;
  esp_fill_random(random, sizeof(random));
  if (!a || !A || !pota_srp_start(random, a, A)) {
    e = ESP_ERR_NO_MEM;
    goto done;
  }
  message("Signing in to POTA / SRP verification");
  input = cJSON_CreateObject();
  cJSON_AddStringToObject(input, "AuthFlow", "USER_SRP_AUTH");
  cJSON_AddStringToObject(input, "ClientId", CLIENT);
  cJSON *p = cJSON_AddObjectToObject(input, "AuthParameters");
  cJSON_AddStringToObject(p, "USERNAME", user);
  cJSON_AddStringToObject(p, "SRP_A", A);
  e = request(AUTH_URL, "AWSCognitoIdentityProviderService.InitiateAuth", input,
              false, &r);
  private_delete(input);
  input = NULL;
  if (e != ESP_OK) {
    auth_error(r);
    goto done;
  }
  if (strcmp(str(r, "ChallengeName"), "PASSWORD_VERIFIER")) {
    e = ESP_ERR_NOT_SUPPORTED;
    message("POTA did not offer the expected password verification challenge");
    goto done;
  }
  const cJSON *params =
      cJSON_GetObjectItemCaseSensitive(r, "ChallengeParameters");
  const char *canonical = str(params, "USER_ID_FOR_SRP"),
             *block = str(params, "SECRET_BLOCK");
  if (!canonical[0] || strlen(canonical) >= sizeof(credentials->canonical)) {
    e = ESP_ERR_INVALID_RESPONSE;
    goto done;
  }
  snprintf(credentials->canonical, sizeof(credentials->canonical), "%s",
           canonical);
  struct tm utc;
  gmtime_r(&now, &utc);
  static const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"},
                    *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char stamp[64], proof[45];
  snprintf(stamp, sizeof(stamp), "%s %s %d %02d:%02d:%02d UTC %d",
           days[utc.tm_wday], months[utc.tm_mon], utc.tm_mday, utc.tm_hour,
           utc.tm_min, utc.tm_sec, utc.tm_year + 1900);
  pota_srp_failure_t failure = {0};
  if (!pota_srp_proof_ex(a, A, POOL, canonical, password, str(params, "SRP_B"),
                         str(params, "SALT"), block, stamp, proof, &failure)) {
    e = ESP_ERR_INVALID_RESPONSE;
    ESP_LOGE("pota_account",
             "local_proof_failed stage=%s code=%x server_hex_len=%u "
             "salt_hex_len=%u block_len=%u",
             failure.stage ? failure.stage : "unknown", (unsigned)failure.code,
             (unsigned)strlen(str(params, "SRP_B")),
             (unsigned)strlen(str(params, "SALT")), (unsigned)strlen(block));
    message("The panel could not complete sign-in verification; no password "
            "result was received");
    goto done;
  }
  input = cJSON_CreateObject();
  cJSON_AddStringToObject(input, "ClientId", CLIENT);
  cJSON_AddStringToObject(input, "ChallengeName", "PASSWORD_VERIFIER");
  if (str(r, "Session")[0])
    cJSON_AddStringToObject(input, "Session", str(r, "Session"));
  p = cJSON_AddObjectToObject(input, "ChallengeResponses");
  cJSON_AddStringToObject(p, "USERNAME", canonical);
  cJSON_AddStringToObject(p, "PASSWORD_CLAIM_SECRET_BLOCK", block);
  cJSON_AddStringToObject(p, "PASSWORD_CLAIM_SIGNATURE", proof);
  cJSON_AddStringToObject(p, "TIMESTAMP", stamp);
  private_delete(r);
  r = NULL;
  e = request(AUTH_URL,
              "AWSCognitoIdentityProviderService.RespondToAuthChallenge", input,
              false, &r);
  if (e != ESP_OK) {
    auth_error(r);
    goto done;
  }
  xSemaphoreTake(state_lock, portMAX_DELAY);
  snprintf(state.username, 96, "%s", user);
  xSemaphoreGive(state_lock);
  e = finish_auth(r, station);
  if (e == ESP_OK && !state.needs_code)
    e = dx_sync();
done:
  private_delete(input);
  private_delete(r);
  pota_secret_clear(random, sizeof(random));
  if (a) {
    pota_secret_clear(a, 257);
    free(a);
  }
  if (A) {
    pota_secret_clear(A, 769);
    free(A);
  }
  return end(e);
}
esp_err_t pota_account_code(const char *code, const char *station) {
  if (!begin())
    return ESP_ERR_INVALID_STATE;
  char normalized[20];
  if (!station || !ph_station(station, normalized))
    return end(ESP_ERR_INVALID_ARG);
  station = normalized;
  if (!state.needs_code || !code || strlen(code) < 6 || strlen(code) > 8)
    return end(ESP_ERR_INVALID_ARG);
  for (const char *p = code; *p; p++)
    if (*p < '0' || *p > '9')
      return end(ESP_ERR_INVALID_ARG);
  cJSON *input = cJSON_CreateObject(), *r = NULL;
  cJSON_AddStringToObject(input, "ClientId", CLIENT);
  cJSON_AddStringToObject(input, "ChallengeName", credentials->challenge);
  cJSON_AddStringToObject(input, "Session", credentials->session);
  cJSON *p = cJSON_AddObjectToObject(input, "ChallengeResponses");
  cJSON_AddStringToObject(p, "USERNAME", credentials->canonical);
  cJSON_AddStringToObject(p,
                          !strcmp(credentials->challenge, "SMS_MFA")
                              ? "SMS_MFA_CODE"
                          : !strcmp(credentials->challenge, "EMAIL_OTP")
                              ? "EMAIL_OTP_CODE"
                              : "SOFTWARE_TOKEN_MFA_CODE",
                          code);
  esp_err_t e = request(
      AUTH_URL, "AWSCognitoIdentityProviderService.RespondToAuthChallenge",
      input, false, &r);
  if (e == ESP_OK) {
    e = finish_auth(r, station);
    if (e == ESP_OK && !state.needs_code)
      e = dx_sync();
  } else
    auth_error(r);
  private_delete(input);
  private_delete(r);
  return end(e);
}
esp_err_t pota_account_sync(const char *station) {
  if (!begin())
    return ESP_ERR_INVALID_STATE;
  char normalized[20];
  if (!station || !ph_station(station, normalized))
    return end(ESP_ERR_INVALID_ARG);
  station = normalized;
  time_t now = time(NULL);
  esp_err_t e = ESP_FAIL;
  if (!credentials->refresh[0]) {
    message("Connect your POTA account first");
    return end(ESP_ERR_INVALID_STATE);
  }
  if (now < 1577836800)
    return end(ESP_ERR_INVALID_STATE);
  if (now - last_sync_attempt < 60) {
    message("Account sync already checked recently; wait one minute");
    return end(ESP_ERR_TIMEOUT);
  }
  last_sync_attempt = now;
  if (!credentials->id[0] || credentials->expires < now + 120 ||
      strcmp(state.station, station)) {
    cJSON *input = cJSON_CreateObject(), *r = NULL;
    cJSON_AddStringToObject(input, "ClientId", CLIENT);
    cJSON_AddStringToObject(input, "RefreshToken", credentials->refresh);
    if (credentials->device[0])
      cJSON_AddStringToObject(input, "DeviceKey", credentials->device);
    e = request(AUTH_URL,
                "AWSCognitoIdentityProviderService.GetTokensFromRefreshToken",
                input, false, &r);
    if (e == ESP_OK)
      e = account_accept(r, station);
    else {
      auth_error(r);
      if (strstr(str(r, "__type"), "NotAuthorized"))
        e = ESP_ERR_INVALID_STATE;
    }
    private_delete(input);
    private_delete(r);
    if (e != ESP_OK)
      goto done;
  }
  e = dx_sync();
done:
  if (e != ESP_OK) {
    xSemaphoreTake(state_lock, portMAX_DELAY);
    state.connected = false;
    state.next_sync = e == ESP_ERR_INVALID_STATE ? INT64_MAX : now + 900;
    xSemaphoreGive(state_lock);
  }
  return end(e);
}
esp_err_t pota_account_disconnect(void) {
  if (!begin())
    return ESP_ERR_INVALID_STATE;
  nvs_handle_t h;
  esp_err_t e = session_storage_error;
  if (e == ESP_OK)
    e = nvs_open_from_partition(SESSION_PARTITION, "pota_account",
                                NVS_READWRITE, &h);
  if (e == ESP_OK) {
    e = nvs_erase_all(h);
    if (e == ESP_OK)
      e = nvs_commit(h);
    nvs_close(h);
  }
  if (e == ESP_OK) {
    /* Remove this feature's legacy namespace too, so a disconnected session
     * cannot reappear through the compatibility reader after a reboot. */
    e = nvs_open("pota_account", NVS_READONLY, &h);
    if (e == ESP_OK) {
      nvs_close(h);
      e = nvs_open("pota_account", NVS_READWRITE, &h);
      if (e == ESP_OK) {
        e = nvs_erase_all(h);
        if (e == ESP_OK)
          e = nvs_commit(h);
        nvs_close(h);
      }
    } else if (e == ESP_ERR_NVS_NOT_FOUND) {
      e = ESP_OK; /* Never create a legacy namespace just to remove it. */
    }
  }
  if (e == ESP_OK) {
    session_saved = false;
    pota_secret_clear(credentials, sizeof(*credentials));
    xSemaphoreTake(state_lock, portMAX_DELAY);
    memset(&state, 0, sizeof(state));
    xSemaphoreGive(state_lock);
    char empty[512] = {0};
    snprintf(empty, sizeof(empty), "{}");
    sd_storage_write_blob(DX_CACHE, empty, sizeof(empty));
    message("POTA account disconnected; password was never saved");
  }
  if (e != ESP_OK)
    message("The saved POTA session could not be removed; retry Disconnect");
  return end(e);
}
static void background_worker(void *arg) {
  char station[20];
  snprintf(station, 20, "%s", (char *)arg);
  free(arg);
  pota_account_sync(station);
  xSemaphoreTake(state_lock, portMAX_DELAY);
  background = false;
  xSemaphoreGive(state_lock);
  vTaskDelete(NULL);
}
void pota_account_schedule(const char *station) {
  pota_account_state_t s;
  if (!station || !pota_account_copy(&s) || !s.configured || s.busy ||
      time(NULL) < s.next_sync ||
      heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) <
          96 * 1024)
    return;
  xSemaphoreTake(state_lock, portMAX_DELAY);
  if (background) {
    xSemaphoreGive(state_lock);
    return;
  }
  background = true;
  xSemaphoreGive(state_lock);
  char *copy = heap_caps_calloc(20, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (copy) {
    snprintf(copy, 20, "%s", station);
    if (xTaskCreate(background_worker, "pota_account", 16384, copy, 2, NULL) ==
        pdPASS)
      return;
    free(copy);
  }
  xSemaphoreTake(state_lock, portMAX_DELAY);
  background = false;
  xSemaphoreGive(state_lock);
}
esp_err_t pota_account_network_check(void) {
  if (!begin())
    return ESP_ERR_INVALID_STATE;
  cJSON *reply = NULL;
  esp_err_t e = request(ISSUER "/.well-known/openid-configuration", NULL, NULL,
                        false, &reply);
  if (e == ESP_OK && strcmp(str(reply, "issuer"), ISSUER)) {
    e = ESP_ERR_INVALID_RESPONSE;
    message("POTA connection check returned unexpected provider information");
  } else if (e == ESP_OK)
    message("POTA secure connection check passed / no credentials used");
  else
    message(request_failure[0] ? request_failure
                               : "POTA connection check could not start");
  private_delete(reply);
  ESP_LOGI("pota_account", "credential_free_probe=%s", esp_err_to_name(e));
  return end(e);
}
#ifdef MC_POTA_CONNECTION_PROBE
static void network_probe_task(void *unused) {
  (void)unused;
  vTaskDelay(pdMS_TO_TICKS(30000));
  pota_srp_failure_t failure = {0};
  bool pass = pota_srp_self_test(&failure);
  ESP_LOGI("pota_account", "local_srp_self_test=%s stage=%s code=%x",
           pass ? "PASS" : "FAIL", failure.stage ? failure.stage : "none",
           (unsigned)failure.code);
  pota_account_network_check();
  vTaskDelete(NULL);
}
void pota_account_start_network_probe(void) {
  static bool requested;
  if (requested)
    return;
  requested = xTaskCreate(network_probe_task, "pota_net_probe", 16384, NULL, 2,
                          NULL) == pdPASS;
  if (!requested)
    ESP_LOGW("pota_account",
             "Could not start credential-free connection probe");
}
#endif

esp_err_t pota_account_park_stats(const char *station, bool activator,
                                  cJSON **out) {
  if (!out || !station)
    return ESP_ERR_INVALID_ARG;
  *out = NULL;
  if (!begin())
    return operation && credentials && state_lock ? ESP_ERR_TIMEOUT
                                                  : ESP_ERR_NO_MEM;
  bool valid = credentials->id[0] && credentials->expires >= time(NULL) + 120 &&
               !strcmp(state.station, station);
  if (!valid) {
    end(ESP_OK);
    pota_account_sync(station);
    if (!begin())
      return operation && credentials && state_lock ? ESP_ERR_TIMEOUT
                                                    : ESP_ERR_NO_MEM;
  }
  if (!credentials->id[0] || credentials->expires < time(NULL) + 30 ||
      strcmp(state.station, station))
    return end(ESP_ERR_INVALID_STATE);
  const char *url =
      activator ? "https://api.pota.app/user/stats/activator/park?grouped=1"
                : "https://api.pota.app/user/stats/hunter/park?grouped=1";
  esp_err_t e = request_bounded(url, NULL, NULL, true, out, 512U * 1024U);
  message(e == ESP_OK ? "POTA account connected / park summary received"
          : request_failure[0] ? request_failure
                               : "POTA park summary request did not complete");
  return end(e);
}
