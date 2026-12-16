# MC-0005 — private standalone GitHub repository migration

- Reserved: 2026-12-16T18:33:22.422014-05:00
- Status: in progress; owner/requester: user.
- Starting branch/HEAD: codex/lsas-tracked-baseline / f0a097c1356e57880e27c279dfc1c4a0c4f687b3. Existing nine MC-0004 documentation changes preserved; no staged changes.
- Source baseline: MC-0003; presentation approved from MC-0004.

## Exact incoming request — immutable

```text
Looks good. Let's create the new private GitHub repository and get everything moved over.
```

## Authorized scope

Create a private repository named MISSION-CONTROL-Land-Sea-Air-Space (README title MISSION CONTROL - Land Sea Air Space) under the existing GitHub owner, shanemurton-star. Prepare a separate local standalone project with source, required artwork, tests, dependency/config pins, continuity history and the approved RF-first README/screenshots. Adapt paths/hooks/build instructions; verify source preservation, exclusions and a clean-source firmware build. Commit and push this new project. Preserve original MissionControl repository, main/origin and all local/private build/SD data; do not delete or publish private state. No flash, feature/redesign changes or blanket license changes.

## Initial access observations

No GitHub connector tools or gh executable currently found; Git HTTPS uses macOS credential helper. Inspect supported access methods without exposing credentials. Proceed with all local preparation independently; record exact remote access blockers if necessary.

Result: [MC-0005-result.md](MC-0005-result.md).
