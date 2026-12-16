# MC-0006 — saved GitHub access and QRZ subscription note

- [Exact request](MC-0006-request.md); owner: user. Checkpoint: 2026-12-16T18:57:40.303158-05:00. Status: implemented, publication checkpoint; no firmware/UI changes.
- Starting main/HEAD: `8b7bfe4b7dd13e6dda823d69eae99fdf9db0000f`, clean. Work branch: `codex/contact-lookup-subscription-note`; documentation commit is fast-forwarded to main and pushed for the requested GitHub correction. Resolve ending revision with `git rev-parse main` / `git ls-remote origin refs/heads/main`; local completion receipt records its exact hash.

## Access and change

After the owner's GitHub website password reset, the existing saved token still authenticates `shanemurton-star`. GitHub private repository and branch/README endpoints return HTTP 200; HTTPS `git ls-remote` succeeds. No credential value was printed, copied into source or stored in continuity. [Checks](../verification/MC-0006-checks.json).

Added to the [Contact Lookup entry in root README](../../../README.md): **Full QRZ contact details and profile-photo lookup require an active QRZ XML Subscription.** Linked QRZ's [official XML specification](https://docs.qrz.com/development/xml-spec/), which requires an active subscription for most features and limits unsubscribed fields. Wording deliberately applies to QRZ-powered details/photos, preserving truthful HamQTH support, WSJT-X automation and local QSO history. No price or entitlement beyond that documented requirement is asserted.

## Verification and scope

README local links checked, no broken paths. Documentation whitespace and staged-content checks pass before commit; successful push verifies write access without a dummy mutation. Actual final push/commit receipt remains under `firmware/LSAS/build/access-note-MC-0006/`. No source, settings, provider access, artwork, screenshots, firmware build or flash changed. Latest firmware/build/runtime evidence remains MC-0005; no redundant runtime suites or UI captures for this text-only edit.

Exact incoming request, result/checks, handoff index, current checkpoint and portable handoff are updated. No change to the original archived repository. Next action: continue future work from the standalone project; next unused ID MC-0007. Future feature/flash changes need applicable authorization.
