# BAND ACTIVITY / HF FORECAST integration

## Implemented first stage

BAND ACTIVITY / HF FORECAST (formerly LIVE SPOTS) has the original-style band activity table: 160m through 6m,
relative activity bars, matching report counts and farthest known-grid sender
in kilometres. All modes remain selectable. Aggregates are collected across
the returned PSK feed (maximum 500 reports in its requested last-hour window),
not just the 40 detail records. They are observed receptions, not predictions
or an inventory of all global PSK activity. Missing sender grids cannot win
the farthest comparison. No additional PSK requests were added.

The enlarged service and UI snapshots use PSRAM. New snapshots use schema 3
and `radio/spots_v2.bin`. The previous `spots_v1.bin` is retained and can be
restored as an explicitly labelled partial detail sample; new live data
replaces it in memory and writes the new file. Other RF caches are unchanged.

The right panel provides an eight-band, 24-hour UTC chart, with the current
UTC column outlined. It is one custom-drawn object rather than 192 widgets.
All cells are neutral/blank: no reliability, MUF or LUF is fabricated.
The current build explicitly says ITU ENGINE / FEASIBILITY TESTING. The table
and settings were flashed in batch eighteen; the current rename/reader build
has not been flashed.

Chart SETTINGS stores destination name and 4/6-character Maidenhead grid,
operating mode, transmit watts, TX/RX antenna types and heights, and short/long
path. TX location reuses Ham Station configuration. Defaults are SSB, 100 W,
dipoles at 10 m, short path, and no destination. Inputs are validated before
an explicit NVS save in the separate `voacap/settings_v1` key. The keyboard
shrinks the settings scroller so the focused field remains accessible.

## Required next stage

### User constraint: independent of the Mac

The user explicitly chose standalone operation. Do not implement a local Mac
engine or require a companion computer. A permitted hosted source remains an
option, but no suitable approved API has been established in this investigation.

The user approved evaluating ITU Study Group 3's C implementation of
ITU-R P.533/P.372. It predicts HF circuit reliability and exposes the engine
separately from its desktop CLI wrapper. This is NOT the VOACAP model. The
approved chart label is HF PATH FORECAST / ITU:
https://github.com/ITU-R-Study-Group-3/ITU-R-HF

Panel feasibility is not confirmed. Assess its coefficient/antenna/noise data
working set, dynamic allocation and floating-point runtime, then run upstream
reference cases on a host. Any embedded port must preserve reference results,
load data from SD/PSRAM, run in a low-priority bounded worker and yield between
individual band/hour calculations. Do not run model calculations on the LVGL
thread or disturb the confirmed touch/network stability baseline. Benchmark
on the P4 before advertising standalone real-time predictions.

Source audit: `P533/Src/P533/PathMemory.c` allocates two ionospheric maps with
24x241x121x2 float values, using deeply nested allocations. The raw float data
alone is 11197824 bytes (about 10.7 MiB), before pointer tables, allocator
overhead, antenna patterns and P372 noise data. The unmodified desktop memory
layout is not suitable for blindly adding to this firmware. A port must use
bounded contiguous PSRAM storage or reference-validated SD paging, replace
desktop dynamic-library loading with static linking, and handle all allocation
failures without changing prediction mathematics. Official engine code was
downloaded and built in an isolated temporary directory for host testing;
an isolated calculation port now lives in test/itu_port for host testing only.
None of that engine code is linked into firmware. An unused SD block reader
and bounded 32-block cache are compiled with firmware. The cache uses 3,360
bytes on the host. Direct and cached reads matched all 33,593,472 values
across twelve monthly map files bit-for-bit against the official loader. This
does not establish prediction equivalence or the whole engine's working set.
See test/host/ITU_FEASIBILITY.md for reproducibility and limitations.

P372 coefficient loading now also has a fixed flat block (26,120 bytes on
the host), with no allocation during loading and explicit month/validity
checks. All twelve months match the official reader; 69,120 official noise
calculations using the new storage match reference outputs exactly. This is
storage compatibility testing, not an enabled embedded noise calculator.

The remaining variability coefficients now load into a fixed 65,672-byte
host block and match all official values. Standard Type 14 axisymmetric
antenna storage uses 22,088 bytes instead of replicating rows across 360
bearings; sampled gains match the reference exactly. Antenna tests use
synthetic fixtures, not validated user presets. Directional Type 13 assets
and mapping settings to real physical patterns remain outstanding. No
runtime calculation engine has been enabled.

The host-only static P533/P372 port now uses these bounded readers in complete
circuit calculations. All 24,576 isotropic cases and 512 synthetic compact
antenna cases match 24 reference output doubles bit-for-bit (602,112
comparisons), including 6,503 isotropic cases with positive reliability.
ASan/UBSan cover the new port and harness, not the official reference libraries.
This is sampled reference equivalence, not physical antenna or mode calibration.
Missing-data aborts and invalid inputs are tested. Embedded compilation,
stack/runtime profiling, verified SD assets and real antenna/mode input mapping
remain gates before enabling any panel predictions.

Isolated P4 compilation now succeeds using the actual panel SDK/ABI flags,
at both O2 and the current Og setting. The initial 122 KB long-path automatic
frame was moved into a 112,896-byte exclusive caller-owned workspace intended
for PSRAM. Largest individual compiled frames are now 9,216 bytes at O2 and
4,848 at Og; these are not complete call-chain bounds. Fixed model blocks
total 257,180 bytes with two compact antennas, excluding stack/stdio/results.
No model math is linked into the active firmware. P4 execution time,
high-water stack use and target numerical fixtures remain unmeasured.

An opt-in MC_HF_DIAGNOSTIC image has now passed eight official reference
fixtures on the P4. This is a delayed, yielding, one-shot test—not the chart
service. Short cases took 342–412 ms; long cases 4,411–5,110 ms including
yields/virtual-file overhead. Measured stack use was 10,956 bytes for those
analog/isotropic cases. No SD writes, user-setting changes or prediction
publishing occurred. Default builds still exclude the engine. See the later
embedded-diagnostic section of test/host/ITU_FEASIBILITY.md for measurements
and limits. Next: reference-safe reuse of expensive long-path work, broader
target cases and actual SD assets/input mapping before enabling the chart.

Complete the standalone ITU feasibility work before filling cells. VOACAP is a real
HF circuit model, not a solar-flux/Kp-to-colour heuristic. Its public website
explicitly prohibits automated access without prior permission:
https://www.voacap.com/

Potential sources are an approved prediction API, or a separately hosted
licensed/compatible VOACAP engine with exported results. Do not introduce a
mandatory Mac process without the user's agreement. Offline SD import of
precomputed predictions is another option but is not implemented yet.

Use an independent service/result model following existing network-gate,
PSRAM snapshot and SD cache patterns. A result should contain 8x24 reliability
percentages with explicit missing-cell values, model identity/version,
generation timestamp, prediction month, SSN provenance and the exact circuit
input identity. Never restore a different destination/mode/antenna/power
cache as the active prediction. Unknown required model inputs should be
requested in settings; noise environment and documented mode-specific SNR
requirements remain to be added when the engine contract is known.

Do not treat instantaneous SFI or Kp as a substitute for the model's SSN
input, and do not label heuristic output VOACAP or ITU-R P.533. The initial
chart covers 80m through 10m; the activity table's 160m/6m rows do not imply
VOACAP predictions outside its published HF operating range.

Validate prediction parsing/cache identity with host fixtures before network
integration. Validate table clipping, keyboard/save behaviour, UTC highlight
and navigation on the panel before calling this UI visually verified.
