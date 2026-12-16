# Release and device security

## Development state

HTTPS certificate validation, dual OTA slots and automatic rollback are enabled. Secure
Boot and flash encryption are deliberately disabled on development hardware because
their eFuse provisioning is security-sensitive and can be irreversible.

## Production release gate

A production candidate is not releasable until all of the following are automated and
tested:

- reproducible, versioned builds from a clean source revision;
- per-product signing keys held outside developer machines, preferably in an HSM/KMS;
- Secure Boot V2 and flash encryption provisioned with documented key custody/recovery;
- signed OTA manifest and image verification, anti-rollback and hardware compatibility;
- staged deployment with abort controls and measured boot/rollback success rates;
- SBOM, dependency pinning, vulnerability review and source/license compliance;
- secrets redaction, unique device identity and revocable backend credentials;
- recovery/factory procedure and retained known-good factory firmware;
- power-loss, corrupt-image, expired-certificate and unavailable-server test cases.

Never enable security eFuses ad hoc on the current development board. First establish a
repeatable provisioning station and validate it on sacrificial production-equivalent
units.
