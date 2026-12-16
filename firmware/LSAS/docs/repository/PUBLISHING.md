> Archived MC-0004 preparation. The independent repository is established by MC-0005; the current presentation is the root README. Original future-tense text below is retained for provenance.

# Future repository identity and publishing notes

- **Display/README title:** MISSION CONTROL - Land Sea Air Space
- **Proposed GitHub repository name:** `MISSION-CONTROL-Land-Sea-Air-Space`
- **Suggested About description:** RF Operations and situational awareness for a
  seven-inch ESP32-P4 touchscreen: amateur radio, spotting, APRS, POTA, logbook,
  weather, maritime, aircraft and satellites. Runs on the panel.
- **Suggested topics:** `esp32-p4`, `esp-idf`, `lvgl`, `amateur-radio`, `ham-radio`,
  `aprs`, `pota`, `psk-reporter`, `ads-b`, `ais`, `satellite-tracking`, `touchscreen`
- **Visibility:** not selected for creation; private was the prior recommendation.
- **Remote/creation state:** none created; original MissionControl remote unchanged.

GitHub repository names permit ASCII letters, digits, periods, hyphens and
underscores, up to 100 characters; spaces in the requested display title therefore
become hyphens in the proposed repository name. [GitHub naming documentation](https://docs.github.com/en/repositories/creating-and-managing-repositories/creating-a-new-repository).
Availability of the proposed name has not been checked or reserved.

The adjacent [README draft](README.md) leads with RF Operations, explains the
implemented modules and target hardware, and embeds six actual native test captures.
They are **host fixtures**, not screenshots of current live traffic or new hardware
captures. Their original bytes and provenance are retained in
`screenshot-provenance.json`; no generated concept art is presented as implementation.

Before publishing the independent repository:

1. Confirm owner and visibility and create the separately authorized repository.
   Preserve the original repository/remote, rather than repointing it by accident.
2. Move/copy the agreed source baseline and continuity into a coherent standalone
   layout. Promote the README to the new root and adjust its image/guide links for
   that layout; copy the screenshot bundle rather than linking into ignored builds.
3. Review asset/provider attributions and choose the project's license deliberately;
   do not apply a blanket license to third-party code, map data or historical artwork.
4. Recheck private/generated exclusions and the staged-content guard. Carry the
   local hook setup across with paths appropriate to the new repository.
5. Verify local README links/images, source completeness and a clean-checkout build.
   Keep provider limitations and the image fixture captions intact.
6. Push only with owner authorization; creation, commit, push and flash remain
   separate actions. No guessed clone URL or installation link is published here.
