# LAND SEA AIR SPACE / Mission Control continuity

Permanent restart point for this existing repository. Current active firmware: [firmware/LSAS](../../firmware/LSAS/). This is the independent private project; root README presents the active P4 application. Original legacy PlatformIO code/history remains in the separate MissionControl repository; see [source origin](../migration/SOURCE_ORIGIN.md).

## Fresh-chat restart

1. Read [root AGENTS.md](../../AGENTS.md), [CURRENT_STATE](CURRENT_STATE.md), [PROJECT_CONTEXT](PROJECT_CONTEXT.md), [DESIGN_SYSTEM](DESIGN_SYSTEM.md), the relevant [module records](modules/), [DECISIONS](DECISIONS.md) and latest applicable [handoff](handoffs/README.md).
2. Inspect Git status and preserve the working tree. This independent repository starts on `main` at MC-0005. The source came from the original project's `lsas-baseline-MC-0003` plus approved MC-0004 documentation; that original branch/tag stays in the old repository. Confirm this repository, branch and latest verification.
3. Read the exact request and references; reserve the next unused MC ID in the handoff index before implementation. Do not treat proposals or old instructions as new approval.
4. Follow the request/result templates. Record an interruption immediately in CURRENT_STATE and the result, with remaining work. Completion, flashing, owner acceptance and commit approval are separate states.
5. Finish with a durable checkpoint, module updates, verification outcomes, actual screenshot metadata and a compact return handoff. No automatic commit/push or flash.

For ChatGPT, bring [LSAS_RECOVERY_HANDOFF](LSAS_RECOVERY_HANDOFF.md), the relevant native PNGs listed there, and only the applicable design references. Repository files and evidence are the source of continuity; chat titles and memory are supplementary.

## Records

- [Project context and safe commands](PROJECT_CONTEXT.md)
- [Compact checkpoint](CURRENT_STATE.md)
- [Shared visual/interaction system](DESIGN_SYSTEM.md)
- [Accepted work versus proposals](ROADMAP.md)
- [Append-only significant decisions](DECISIONS.md)
- [Asset/screenshot index](ASSET_INDEX.md)
- [Signal Reach](modules/SIGNAL_REACH.md) · [APRS](modules/APRS.md)
- [Handoff workflow/index/templates](handoffs/README.md)
- [Current verification](verification/MC-0001-verification.md)
- [Native screenshot gallery](screenshots/index.html) · [Concept references](mockups/README.md)

Historical module notes, original design art, previous build packages and user data remain in place. MC-0003 establishes the local tracked source baseline. Git does not include ignored SD histories, account state or generated asset/release archives; those need separate backups. See [development/update guide](../../firmware/LSAS/docs/DEVELOPMENT.md).

## Directory relocation — MC-0002

The active directory was renamed from `firmware/SportsTracker/` to `firmware/LSAS/`. Historical handoffs, verification JSON and archived build logs retain original paths for provenance; substitute the new prefix when locating those files. Current build/editor metadata is maintained separately from archived builds. See [rename result](handoffs/MC-0002-result.md).
