# Work state and proposals

## Authorized / current

- MC-0001: documentation continuity infrastructure and evidence-based Signal Reach/APRS recovery. Production implementation changes are out of scope. [Result](handoffs/MC-0001-result.md).
- Recovered December 14 correction scope is implemented in current source; the December 15 package/flash record verifies installation/startup. Physical appearance, touch and long-run acceptance of that exact correction remain unconfirmed in recovered evidence.

## Chosen design direction; implementation not authorized here

The [December 15 settings concepts/notes](../../firmware/LSAS/design/settings-compact-2026-12-15/CONCEPT.md) record user choices: keep the left menu; compact main forms with Advanced details; multiple saved Wi-Fi networks with user priority; evaluate priority at startup/reconnection while retaining a working connection. These are chosen requirements/design exploration, **not** existing multi-profile Wi-Fi functionality or permission to start coding. No firmware changes followed the mockup task.

## Proposed next work / approval boundary

1. Owner reviews MC-0001 and authorizes a versioned baseline/backup of the currently untracked active firmware before more development. Do not create that commit automatically.
2. With separate authorization, address the documented Signal Reach rate-limited/no-cache footer contradiction and add an appropriate regression assertion. Record physical Signal Reach/APRS visual/touch/long-run review in a new handoff; only explicit acceptance changes the module acceptance state.
3. If authorized, give the Settings implementation its own MC request, agreed visual references and functional acceptance checks.

Do not reactivate removed HF Forecast/Trends or make Maritime the workstream from historical prompts. No new provider/subscription/RF transmission work is authorized by this bootstrap. Additional UI ideas in old reports remain proposals until selected again.
