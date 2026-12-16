# Compact Settings concept — December 15, 2026

Design exploration only. No firmware implementation, configuration changes, or flashing in this pass. Images are generated concepts with illustrative networks, status and values; they are not native LVGL screenshots or actual network observations. `current-wifi-lvgl.png` is an existing native test-fixture capture of the current settings shell.

## User choices

- Keep the current left category menu.
- Compact main pages, with Advanced details when needed.
- Save multiple known Wi-Fi networks and their passwords.
- Let the user designate connection priority.
- Evaluate priority at startup or reconnection. Keep a working connection even if a higher-priority network appears.

## Shared design

Keep the approved continuous charcoal/editorial palette, full-width Roboto, plain menu/Wi-Fi/Close header and current thirteen-category rail. The right pane uses restrained headings, short labels, 44–48-pixel edit controls, paired related fields and subtle section rules. Avoid large repeated instructions and full-width action stacks. Basic settings should normally fit on one screen. Advanced details and contextual help remain accessible without expanding the normal form.

Fixed Save/status area on ordinary categories: clearly distinguish unchanged, unsaved, saving, saved and failed states. Preserve editable drafts while changing categories. Do not imply a successful save before persistence and validation complete. Error text belongs next to the affected control, with a concise summary near the action.

When editing: keep the active field, its label, current validation and the relevant Save/Connect action above the keyboard. The keyboard may temporarily replace the lower detail/list area. Preserve keyboard dismissal, menu navigation, drafts and safe field lifecycle. Numeric fields should use a numeric keyboard; hostnames/email/passwords use appropriate text entry. Password visibility controls need comfortable invisible touch targets.

## Wi-Fi concept

1. Compact current-connection summary, followed by Network/Password/Connect on one aligned row. Clearly distinguish the connected network from the network selected for a new connection.
2. Available networks appear automatically when this category opens. Show loading/error/no-results truthfully; refresh asynchronously while visible with conservative scheduling and a manual refresh action. Do not continuously scan every module or block the GUI/network manager.
3. Tap an available network to select its actual SSID and security type. Reuse credentials for saved networks; request a password only when necessary. Keep a hidden-network/manual entry path in Advanced or a small secondary action.
4. Remember this network defaults on. Persist a new/changed profile after a successful connection; preserve the previous working profile when a connection attempt fails. The explicit Connect action replaces a redundant generic Wi-Fi Save button.
5. Separate Available and Saved lists. Saved entries remain visible when out of range. Show preferred order and whether each saved SSID is currently available. Keep credentials out of lists.
6. Manage opens a focused saved-network editor: change priority with comfortable up/down controls, update a password, enable/disable auto-join and Forget with confirmation. Avoid reliance on tiny drag handles.
7. At startup/link loss, try available auto-join profiles in saved priority order, with bounded retry/backoff. Do not roam away from a working connection merely because a preferred SSID appears. An explicit Connect may switch immediately.
8. Migrate the current single saved connection without requiring re-entry. Store profiles in device credential storage, not SD artwork/history files. Bounded storage and asynchronous persistence must be designed during implementation; do not claim that multi-profile support already exists.
9. Advanced can expose hidden-network entry and actual connection details such as IP, signal and security. Show only supported configuration options; do not introduce nonfunctional IP/DNS controls.

## Category organization

| Current category | Compact main view | Secondary details / actions |
| --- | --- | --- |
| Wi-Fi | Current connection, compact join form, available/saved lists | Saved-network management, hidden network, actual connection details |
| Location & Units | ZIP, units, resolved location | Explanation of ZIP/ham-grid precedence; preserve actual current behavior |
| Alerts | Master controls, sound/volume, access to Ham Alerts | Existing rule and per-vessel policy editors rather than an endless form |
| Ham Station | Callsign and grid together, derived RF location | Short contextual help; no unnecessary duplicate inputs |
| AIS Provider | Key, saved/connection status | Fingerprint, coverage explanation and diagnostics |
| Contact Lookup | Callbook provider/credentials plus compact WSJT-X address/port | Provider-specific help and connection details; keep QRZ XML credentials distinct from Logbook API key |
| Logbook | Saved QRZ link state, API key, Sync Now | Full resync, local maintenance and detailed status; avoid primary stacks of maintenance buttons |
| APRS | Enabled, server/port, receive radius/expiry, inherited station summary | Existing diagnostics/help; preserve receive-only semantics |
| Fleet History | Watch/history settings, budget/usage and existing retention information | Detailed archive status and history navigation |
| Storage | Mounted-card status and usage | Format only behind its existing explicit destructive confirmation |
| Device & Firmware | Version and ordinary device actions | Reset/maintenance behind clear confirmation |
| Spotting Sources | Cluster enabled/host/port/login and existing provider toggles in paired rows | Operator/source explanations and detailed errors |
| POTA Account | Connection status and relevant account action | Show a verification-code field only if requested; renewal/details/disconnect as secondary controls |

The APRS concept demonstrates the reusable compact form: one server/port row, one radius/expiry row, and inherited station identity shown read-only. No duplicate station identity fields or oversized paragraphs.

## Inspection findings

Current `settings_shell_field()` assigns each field 104 vertical pixels, a 694-pixel-wide control and a page-heading font. Category construction then adds long help notes and 674-pixel-wide action buttons. This is the main source of wasted vertical space and unnecessary scrolling.

Current Wi-Fi settings scan only after an explicit action and display results as another stack of full-width buttons. The driver uses `WIFI_STORAGE_FLASH` for the active station configuration; an application-managed list of remembered profiles and priority reconnection is not present in the inspected code. It will require functional work alongside the design.

## Mockup files and generation

- `wifi-concept.png`: compact join form with automatic discovery and prioritized saved networks.
- `aprs-concept.png`: compact form example, with the sidebar corrected to follow the Wi-Fi concept.
- `gallery.html`: concepts and the previous native Wi-Fi fixture capture.

Created with the built-in image-generation tool. See `prompts.md` for the design/generation specifications. Concepts are visual proposals; a future implementation must use native LVGL and actual state at 1024×600, retain touch-sized hit areas and render actual screenshots for verification. Do not use the generated image as a firmware page background or copy its sample connection states.
