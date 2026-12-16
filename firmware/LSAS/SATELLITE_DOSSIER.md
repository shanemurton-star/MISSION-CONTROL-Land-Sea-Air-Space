# Satellite dossier

Each visible pass row opens a dossier keyed to NORAD catalog, not sorted rank.
The existing satellite timer copies its nonblocking snapshot; the modal shows
sample age, pointing and predicted rise/peak/set in local time. It does not
calculate orbits, fetch metadata or allocate a worker on tap. Radio information
is a scrollable built-in reference, separate from prediction availability.
Close/page teardown clears modal references; repeat taps cannot open duplicates.

Nominal frequencies are not Doppler-corrected. Above the horizon is NOT proof
of an active transmitter. Sunlight, current mode and operating status are not
calculated/fetched. References checked October12,2026:

- [AMSAT FM](https://www.amsat.org/live-fm-satellites/): SO-50 access tones/timer.
- [AO-91 operator update](https://www.amsat.org/two-way-satellites/ao-91/):
  sunlight-only and no CTCSS; do not reuse obsolete tone requirements.
- [AMSAT linear](https://www.amsat.org/live-linear-satellites/):
  AO-7 dual modes, FO-29 and RS-44 passbands/beacons.
- [ARISS](https://www.ariss.org/contact-the-iss.html):
  repeater, packet and crew-voice receive frequencies; modes vary.
- [NOAA retirement](https://www.nesdis.noaa.gov/news/legacy-orbit-noaa-decommissions-the-poes-satellite-constellation):
  NOAA-18/19 no longer listed as operating radio services.

No RF transmission, tuning control, radio-status polling or cache schema change.
Radio catalog tests check all eight mappings and unknown fallback. Dossier
layout, row sorting while open, scrolling and Close still need device tests.

## Sluggish-touch capture before this change

User reports Satellites sluggishness cleared after reboot. Three-minute read-only
capture: one initial POWERON, no subsequent reset/panic/assert/brownout/watchdog.
At122s UI-delay peak249ms, satellite steady-render peak346ms, internal free84043,
sampled minimum78783, largest32768bytes, RX rejections2. These logs do not
measure physical touch latency or reproduce a multi-second stall. No stability
fix is claimed; longer-session reproduction remains needed.
