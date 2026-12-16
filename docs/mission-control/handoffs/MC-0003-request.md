# MC-0003 — establish a tracked LSAS baseline and update workflow

- Reserved: 2026-12-16T17:53:50.883694-05:00
- Status: in progress; requester/owner: user.
- Starting Git: main / d5a8aa621447ba20d6198de62698b60b1e56783b; no tracked/staged changes; root AGENTS, continuity docs and firmware/LSAS untracked.
- Prior scope: [directory rename](MC-0002-result.md); current local firmware builds successfully, not flashed.

## Exact incoming request — immutable

```text
First let's do whatever to get it properly tracked and set it up for proper future updates
```

## Context and authorization

User asked whether LSAS can become independent from MissionControl and be committed to a new GitHub repository. Assistant recommended first preparing/reviewing source, excludes, build instructions and continuity. This instruction authorizes establishing local version control and a local source baseline. Create a dedicated codex/ branch in the existing repository for this first baseline; preserve main and original origin. No new remote, publishing/pushing, firmware behavior changes or flash. A standalone repository is a subsequent step, not silently created as a nested repository.

## Acceptance

Track all required source/configuration/dependency pins, local artwork and continuity; exclude generated builds/vendor caches, credentials, personal databases/logbooks and private device captures. Preserve all files locally. Document reproducible build and safe future branch/check/commit workflow. Check staged content, source preservation and a fresh-source build before local baseline commit. Avoid overwriting historic evidence. No UI screenshot rerender needed for a version-control-only change; preserve existing native captures.

Result: [MC-0003-result.md](MC-0003-result.md).
