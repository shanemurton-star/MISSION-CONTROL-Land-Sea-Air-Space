# POTA account connection — 2026-11-24

The optional Settings → POTA Account page adds on-panel username/password SRP
sign-in, supported one-time verification codes, Sync Now, status refresh and
Disconnect. The station callsign still comes from Ham Station. The connection
must match the account's primary callsign or a valid linked callsign; it never
changes the configured station or impersonates another user.

## Verified access and current limits

The official POTA web client configures Amazon Cognito pool
`us-east-2_nA5jZ0klh`, public client `7hluqct0n2nckib7i7sd5753oa`, and uses
its ID token as the API Authorization header. One capability request with a
reserved nonexistent `example.invalid` test identity confirmed that
USER_PASSWORD_AUTH is disabled; USER_SRP_AUTH was accepted as a flow and returned
UserNotFound. No real account credentials were used for development probes.

The official account statistics component requests these self-account endpoints:

- `/user/award/progress/hunter/dxentity`
- `/user/award/progress/activator/dxentity`

It reads `numEntities` from each. Anonymous reads returned 403. The panel now
requests both only after authenticated identity validation. A pair is published
atomically; missing/malformed/failed responses never become invented zeroes.
My POTA's bottom row is Total Contacts, Hunter DX, Activator DX. DX means POTA
DX entities containing parks hunted/activated, including the home entity, not
merely foreign contacts or geopolitical countries.

This is a compatibility integration with the observed official web-client
protocol, not a claim of a documented third-party API agreement or guaranteed
provider stability. POTA's public API documentation is under construction.
Real account login, actual authenticated response bodies, renewal and long-run
hardware behavior still require the user's panel confirmation.

## Credential handling and runtime

- Uses Cognito SRP-6a with the existing mbedTLS crypto primitives. The plaintext
  password is not sent to Cognito, written to NVS, written to SD or logged.
- Password/code fields are masked, cleared after attempts and wiped on leaving
  the category/closing Settings. Queued secret copies and serialized request
  buffers are explicitly cleared. Username/password input currently has the
  existing Settings limit of 95 characters each.
- A renewable refresh token and username are saved in the panel's existing NVS
  credential pattern. This does not claim encrypted-at-rest protection unless
  enabled separately in the firmware/device configuration. No browser cookies
  are extracted. No Mac server or extra subscription/account is used.
- Validates provider issuer, application audience, ID-token type, expiry and
  station association on tokens obtained directly over certificate-validated
  TLS. No UI token-import path is provided. MFA supports software authenticator,
  SMS and email OTP challenges. Federation, password resets, new-password and
  remembered-device SRP challenges are not implemented; failures are explicit.
- Session renewal and DX requests run in workers through the shared network
  gate, with transport reserve admission. Configured accounts are admitted by
  the existing background warmup loop; no HTTP/SD work happens in LVGL callbacks.
  DX updates default hourly; manual sync is guarded to one per minute. Failure
  backoff is 15 minutes; rejected/expired credentials pause automatic retries.
- Only scoped DX counts/source timestamps are cached on SD, never credentials.
  Cached values remain labeled saved data after failures. Disconnect clears the
  local saved session and DX cache; it does not sign out other POTA devices.
- Full credited park history is not integrated in this first authentication
  pass. Inspect an actual authorized history response before adding that adapter.
  The old incomplete US/outside tiles and catalogue fetch are no longer invoked.

## Verification

- `test_pota_srp.py`: independent Python math vs the actual C SRP algorithm using
  OpenSSL host primitives, including Cognito's high-bit padding, HKDF/HMAC proof,
  invalid hex and zero/mod-N rejection. Panel primitives remain mbedTLS.
- `test_pota_account.py`: actual account client with SDK transport/storage mocks;
  verifies SRP challenge proof, station binding, both DX counts, renewal without
  unnecessary credential writes, throttling, malformed data/cache retention,
  rejected sessions, MFA, unsupported challenges, bad login and Disconnect.
  No real credentials or actual successful account login are used in these tests.
- Native LVGL tests exercise all 13 Settings categories, all 23 text fields with
  pointer-driven keyboard entry, masked fields, viewport/Save, secret cleanup,
  repeated page lifecycle and My POTA rendering.
- Existing feed-owner timing tests remain unchanged for regional PSK/POTA launch
  cadence. Full ESP-IDF build and cache-safe display placement audit are required.

Artifacts and actual native previews: `build/pota-account/`. Preview DX values
and account status are explicitly fixtures; they are not live account readings.

## Network-failure diagnostic follow-up

The first user login failed with the generic network-unavailable message. No
failed-login-specific transport trace was captured in the original sample, so
the original cause is not established. The old message combined memory
admission, a five-second shared-gate timeout, allocation, TLS, socket and malformed
reply failures. It must not be interpreted as proof of bad Wi-Fi/password.

The follow-up distinguishes these cases, checks both free and largest internal
blocks before/after admission, and allows up to 30 seconds waiting off the UI
thread for the existing transport gate. Request timeout remains 15 seconds. No
certificate checks are disabled and no failed credential attempt is repeated
automatically. Logs contain only fixed phase labels, codes, timing and memory
counts; no usernames, passwords, bodies, headers, challenge values or tokens.

The diagnostic image in `build/pota-account-network/` sets
`MC_POTA_CONNECTION_PROBE=ON` (normal default OFF). It performs exactly one
credential-free read of the published Cognito OIDC metadata after a 30-second
startup delay. This does not mark an account connected or change DX values.
A later normal build should explicitly set this option OFF; the CMake cache
retains explicit diagnostic options. Existing provider launch timing tests and
account mock tests pass, including memory/fragmentation, queue timeout, socket,
certificate, response-overflow and malformed-response failure cases. Actual
probe results and subsequent login observations are recorded after flash.

On-panel diagnostic result: running factory ELF 199a5905f8c18a4a verified.
The public Cognito metadata check returned HTTP 200 / ESP_OK / 1,139 bytes.
Total admission/request time was 26,597 ms; transport started at 66,868 ms and
completed at 67,328 ms, so approximately 26 seconds were spent waiting before
transport. No TLS/socket error was reported. This directly demonstrates that
the previous five-second queue budget could fail despite a healthy secure
connection. The original failed-login cause was not independently captured;
credentialed login still requires a user retry with the new bounded wait.

## Local proof diagnostic — 2026-11-24

A subsequent user attempt reached the local password-verifier calculation and
reported invalid verification parameters. This is not a server password verdict.
`pota_srp_proof_ex` now returns a fixed operation name and library error code;
account diagnostics log those and input lengths only. No proof, challenge value,
username or password is logged. The user-facing message explicitly states that
no password result was received. Valid positive-padded server values are accepted
without weakening nonzero/modulus checks.

The diagnostic image also runs a credential-free known-answer calculation on
the panel backend before the public connectivity check. Its inputs are public
test fixtures and its expected signature comes from independent Python math.
The computer version and ASan/UBSan tests pass, including padded server values
and named zero-server rejection. Hardware outcome is recorded below.

Hardware known-answer result: PASS on factory ELF `efd690775d75bcab`,
logged at 41.114 seconds after boot. The arithmetic and expected proof match
on the ESP32-P4 backend. This does not establish that the real sign-in challenge
has the same shape or sufficient resources; a safe failing-stage capture is
still needed if the actual account attempt fails. Flash hash verification and
cache-safe display audit passed.

## Confirmed real-challenge failure and fix — 2026-11-25

The user's credentialed attempt returned HTTP 200 / 3,579 response bytes from
InitiateAuth. The safe log isolated `stage=text bounds`, with server hex length
768, salt hex length32 and SECRET_BLOCK encoded length2,572. The client had
incorrectly capped that opaque block at2,048. No password proof was submitted,
so this was not a provider password rejection or a cryptographic backend fault.

The encoded-block limit is now4,096, retaining the same bounded4,096-byte proof
workspace. At most3,072 decoded bytes can be produced; timestamp space is also
reserved explicitly before decoding. Independent known-answer and actual account
client mock tests now use a fake2,572-byte encoded block, matching the observed
length. Oversized input rejection and ASan/UBSan checks pass. No actual challenge
contents or credentials are retained in fixtures.

The corrected production build explicitly disables the temporary startup probe
so its public connectivity status does not obscure account status. Actual account
completion and official DX response still require a user sign-in after flashing.

Corrected image flashed with hash verification; factory boot ELF
`974a40817fece31b` confirmed and startup completed without a captured panic.
Artifacts and tests: `build/pota-srp-block-fix/`. Credentialed confirmation pending.

## Session persistence follow-up — 2026-11-25

The size-corrected image completed both Cognito exchanges with HTTP200 and
validated the authenticated account, then failed session persistence with
`ESP_ERR_NVS_NOT_ENOUGH_SPACE`. No credentials were captured. NVS strings require
contiguous page entries; a renewable token is a poor fit when existing settings
fragment the partition. This error alone does not establish total free capacity.

New saves use a versioned variable-length NVS blob (`session_v1`) containing
the username and renewable token together. NVS blobs can span pages. Existing
string-format sessions are still readable, and no other namespaces or partitions
are erased/resized. Disconnect erases only this feature's namespace. Record
version/length/termination are validated before copying, and serialized session
buffers are wiped. A failed save remains eligible for a later retry even if
Cognito returns the same refresh token. On failure, safe logs now include the
NVS error and aggregate free/used entry counts to distinguish capacity pressure.

Mock-client tests cover blob save/restore, legacy restore, invalid-record rejection
and a failed save followed by retry, with ASan/UBSan. They verify the storage
API choice; they do not emulate actual NVS page fragmentation. Hardware saving
and survival across reboot still require confirmation on the panel.

### Dedicated session capacity

The blob diagnostic boot reported184 free /1,328 used entries in the default
48KiB NVS partition. This leaves little safe headroom for large credentials and
atomic replacement. The final layout appends a64KiB `pota_auth` NVS partition at
0x1A30000, immediately after the unchanged coredump partition, within the
verified32MiB flash. All existing partition offsets/sizes stay unchanged. The
actual device's pre-update partition table was read (no credential data) to
verify this region is outside every existing partition.

New POTA sessions use only this dedicated partition. Valid sessions in the old
POTA namespace are read for compatibility and migrated on a successful renewal;
Disconnect removes both POTA namespaces so legacy credentials cannot reappear.
Other modules' namespaces are never erased. Partition initialization errors do
not trigger automatic erasure. The initial deployment writes an all-FF seed
ONLY to the newly allocated, previously unassigned64KiB region. Future firmware
flashes must not repeat that seed write, which would remove saved POTA sessions.
No tokens are written to the SD card or read onto the Mac.

Final dedicated-store deployment: all three write hashes verified (table, app,
new-region seed). Factory ELF `d0bc1793dc466dfc` booted successfully. The new
`pota_auth` partition initialized with2,016 free /0 used entries, and splash
completed without a captured panic. Actual account save/reboot retention pending.
Artifacts: `build/pota-session-partition/`. Do not repeat the initialization seed
on subsequent flashes.

## Authenticated header buffer follow-up — 2026-11-25

The dedicated-store image completed sign-in and saved the session, then the
first Hunter DX request failed locally with `ESP_ERR_HTTP_HEADER_TOO_LONG`.
ESP-IDF's strict request-header check requires each single header to fit the
TX buffer; the raw Cognito ID token exceeds the default512-byte allocation.
Authenticated requests now allocate token length plus1,024 bytes, bounded by
the existing8,192-byte ID-token field. Other requests keep the SDK default.
The mock transport asserts sufficient bounded header capacity. DX failures now
preserve the specific transport failure message rather than hiding it behind
a generic failure. Disconnect checks for a legacy namespace before erasing it,
so it never creates a namespace in the nearly-full default partition.

Subsequent deployment writes the application only. The saved POTA partition is
never reinitialized. On startup the configured background worker should renew
from the saved session and request both official DX counts without a password.
Hardware outcome is recorded after that run.

Header-fix image `9be8bbc05863cc4e` flashed application-only with hash
verification. On reboot `session_storage loaded=1` confirmed durable restoration;
the POTA store has68 used /1,948 free entries. No password entry or seed write
was required. Automatic DX requests are monitored through the normal staged
background scheduler.

## Renewal compatibility follow-up

The header-fix boot restored the saved session but Cognito rejected its first
REFRESH_TOKEN_AUTH request with HTTP400 /70 bytes. The earlier image did not
log the provider error category, so the exact cause is not established solely
by that sample. AWS documents that confirmed device keys can be required for
renewal; refresh-token rotation also requires a different API.

The current implementation uses GetTokensFromRefreshToken, supported with and
without rotation. When a fresh login returns NewDeviceMetadata, it generates a
cryptographically random device verifier, confirms the device with the access
token, and stores the issued device key beside the renewable token. For opt-in
tracking it explicitly sets not_remembered, rather than suppressing MFA. Initial
password sign-ins never submit a device key or implement DEVICE_SRP_AUTH, so
normal password/MFA behavior remains. The generated device secret is transient,
never persisted or logged. The device key is submitted only for renewal.

The internal session record is now version2 under the existing stable NVS key,
with compatible version1/string readers. All aggregate/cache records remain
separate from credentials. Safe diagnostics record fixed provider-error
classifications and the presence (never content) of device metadata. Logs record
completed DX publication and the SD-cache write result. Legacy sessions without
a device key may need one fresh user connection if the provider requires a
confirmed device. No credentials are extracted onto the Mac.

Independent Python/C known-answer tests cover the device verifier and high-bit
salt padding. Actual client mocks cover ConfirmDevice, not_remembered selection,
key persistence, renewal with that key, rotated refresh-token persistence, and
version1 compatibility; ASan/UBSan pass. Full firmware build and cache-safe
display audit pass. Actual device registration/renewal remain hardware checks.

Primary specifications:
- https://docs.aws.amazon.com/cognito-user-identity-pools/latest/APIReference/API_ConfirmDevice.html
- https://docs.aws.amazon.com/cognito-user-identity-pools/latest/APIReference/API_GetTokensFromRefreshToken.html
- https://docs.aws.amazon.com/cognito/latest/developerguide/amazon-cognito-user-pools-device-tracking.html

Renewal-support image `630778b58e01922a` flashed application-only with hash
verification. Startup completed and restored the existing version1 saved session.
Fresh registration and official DX publication still need hardware confirmation;
`build/pota-renewal/` contains the build, tests and safe diagnostic capture.

Hardware fresh-connection result: NewDeviceMetadata was present. ConfirmDevice
and the not_remembered update returned HTTP200. Hunter DX (137-byte response)
and Activator DX (81-byte response) both returned HTTP200; atomic official DX
publication completed and SD caching returned ESP_OK. Settings completed ESP_OK,
and the user confirmed DX values are visible. Renewal after reboot with the
newly saved device key remains a separate check; do not claim it verified yet.

DX drilldown feasibility: current metric7/8 handler intentionally shows totals
and help only. The observed official web stats component fetches grouped hunter
and activator park statistics (`/user/stats/{role}/park?grouped=1`) with locations,
entity and column-defined park records, then aggregates parks/QSOs by entity.
This supports investigating official entity summaries. Individual official QSO
access is not established by those summaries. The local QRZ sidecar preserves
park attribution for linked records but remains partial and distinct from
official POTA credit. Any future entity grouping must use the park's POTA entity,
not the contacted operator's DXCC country; summary rows must not imply complete
QSO histories.
