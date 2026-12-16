# Standalone ITU HF model: first feasibility stage

Source: https://github.com/ITU-R-Study-Group-3/ITU-R-HF
Pinned commit: `82017594a1c6cacfaa7e86954c4ae7b3a5825a3d`.
The host checkout used for this investigation is
`/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF`.
This is a development test, not a deployed Mac service. No official model
code has been added to the firmware and predictions remain disabled.

## Reproduce on this development Mac

From the upstream checkout:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools make -B -j4 -C Linux
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Linux:/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux ./ITURHFProp/Linux/ITURHFProp -s -c /Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/test/host/itu_smoke.in /private/tmp/mc-itu-feasibility-r9UKQU/smoke.csv
```

The custom smoke fixture computes 192 frequency/hour combinations with
isotropic antennas, October 2026, SSN 80, 100 W, analog 3 kHz bandwidth,
required SNR 20 dB, residential noise and a short path of 7905.47 km.
It is NOT an upstream validation case. It completed successfully in about
0.084 seconds on the host, with measured child peak RSS 42,958,848 bytes
(about 41 MiB). All BCR values were zero for this demanding example; these
results do not demonstrate useful model calibration. Host timing/RSS do not
measure the ESP32-P4 runtime or prove embedded feasibility.

October coefficient SHA256:
`2a32b327d7fcc12bfa53e4668dcbf66a8b686bc6f0022de7617ca2802237b50a`.
Smoke CSV SHA256:
`343db0827a69266af1ebd50fc0bfc312b31a2831a3974f1b7a3903d7944957c4`.

From the firmware workspace:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/main -I /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Src/P533 SportsTracker/test/host/test_hf_ionosphere.c SportsTracker/main/hf_ionosphere.c -o /private/tmp/mc_test_hf_ionosphere
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Linux:/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux /private/tmp/mc_test_hf_ionosphere /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/ITURHFProp/Data/
```

The harness accepts an optional month argument (1..12, default October).
It now compares direct and cached reads with every float in both maps for
all twelve months: 33,593,472 values in each reading path, all bit-for-bit
equal. Run the second command above twelve times with month arguments 1..12.
It also checks invalid indices, null arguments, short files, FIFO eviction,
reuse across hours, rebind invalidation, changed-file values, and truncated
media failures that preserve cached state and caller output. ASan/UBSan
instrument the adapter and harness, not the official dynamic libraries.

The official desktop library initializes its noise cleanup callbacks inside
P533(), not AllocatePathMemory(). The harness first calls P533() with an
invalid year, expecting RTN_ERRYEAR, to initialize those callbacks before
allocating/loading/freeing reference maps. Upstream sources are unchanged.

## Firmware adapter boundaries

`main/hf_ionosphere.c` checks exact file length and each map's record framing,
then reads one 24-hour/96-byte block by map, SSN level and grid coordinate.
It decodes little-endian binary32 without allocating full coefficient maps.
The caller exclusively owns the FILE. Structural validation is not a content
checksum; a future SD installer must verify official file hashes.

The source is included in the firmware build but no service calls it yet.
The 96-byte read buffer is NOT the total memory requirement of a ported model.
The existing desktop map allocation alone stores 11,197,824 bytes of float
data, plus nested pointers and allocator overhead.

## Bounded cache stage

The caller-owned cache holds 32 blocks, 3,360 bytes on the host, with no heap
allocation. A miss reads one 96-byte block into temporary storage, publishing
it only after a successful complete read. A hit avoids file access, and FIFO
replacement has bounded work. Successful hit/load counters are diagnostic.
The fixed capacity can hold two 16-block neighborhoods (four corners, two
maps, two SSN levels), with all 24 hours in each block. Actual circuit hit
rate and SD latency remain to be measured; this is not an LRU claim.

Bind validates and clears all old coefficients, including on failure. The
future worker must rebind on every month/data-file change and exclusively
own the stream/cache. Cached blocks surviving a read failure are not proof
the complete forecast is available; the model must abort missing-input jobs.

Additional allocation audit, from pinned upstream source: P372's four double
coefficient arrays total 26,112 bytes before pointers/allocator overhead;
P1239 foF2 variability data totals 65,664 bytes before that overhead.
One full antenna frequency slice has 360x91 doubles (262,080 bytes), and a
30-frequency pattern has 7,862,400 bytes per antenna before overhead. Compact
contiguous noise/variability storage and frequency-bounded antenna access
are therefore still required. These figures are source layout arithmetic,
not measurements of a completed embedded engine. Existing dipole/vertical/
Yagi settings are not yet mapped to validated physical antenna patterns.

## Required next stage

1. Connect the completed cache/interpolation accessor to a ported model;
   compare complete circuit outputs with the host reference.
2. Audit and adapt antenna patterns, P372 noise data and remaining allocation
   paths; replace desktop dynamic loading with embedded static linking.
3. Establish meaningful reference circuits and documented mode/SNR/noise/SSN
   inputs. Do not substitute instantaneous SFI or Kp for model SSN.
4. Package verified SD data once, handle missing/corrupt data gracefully, and
   bind saved results to the exact circuit/settings/model identity.
5. Benchmark memory and runtime on the P4 using a yielding low-priority worker,
   never LVGL. Preserve touch responsiveness and existing service cadences.

Only after these checks should chart cells display predicted reliability.

## Reference-compatible interpolation stage

`hf_ionosphere_parameters()` uses bounded-cache corner reads to calculate
foF2 and M(3000)F2, preserving the pinned engine's rounded D2R constant,
quadrant fractions, edge rollover and double-precision operation order.
Inputs are radians, UTC hour 0..23 and SSN 0..160; nonfinite/out-of-range
inputs and missing coefficient reads fail without changing the result.
Cache contents may advance during a partially successful input read.

The host harness calls the official `IonosphericParameters` export and checks
both doubles bit-for-bit for 11 latitude values, 11 longitudes, all 24 hours
and SSN 0/49/80/100/160. Across twelve months that is 174,240 interpolations.
Samples include poles, date-line edges, all quadrants, grid boundaries and
points immediately adjacent to zero. All pass under adapter/harness
ASan/UBSan. These samples do not prove every coordinate, and this is not a
comparison of complete P533 circuit outputs or an enabled panel prediction.

## Contiguous noise-data stage

`main/hf_noise_data.c/.h` load P372's four coefficient arrays directly into
a caller-owned flat block: 26,120 bytes on the host including validity/month
metadata. Loading allocates nothing and uses a 256-byte line buffer. Future
firmware storage belongs in PSRAM, not a task stack. No runtime caller is
enabled, and the actual P372 calculation code is not linked into firmware.

The reader matches the pinned COEFFxxW text layout. It checks the expected
month header, bounded preamble reads, ordered section dimensions, exact
per-line numeric counts, finite doubles and complete input. Missing/corrupt
files invalidate the old month before reading; partially overwritten arrays
must never be used when valid is false. Structural checks do not replace
official data-file checksum verification by the future SD installer.

Reproduce the new host suite from the firmware workspace:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/main -I /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Src/P372 SportsTracker/test/host/test_hf_noise_data.c SportsTracker/main/hf_noise_data.c -o /private/tmp/mc_test_hf_noise_data
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux /private/tmp/mc_test_hf_noise_data /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Data/
```

All 39,168 coefficients across twelve months match the official loader
bit-for-bit. A host-only pointer view exposes the flat arrays to the official
Noise function without its nested coefficient allocations. All twelve output
doubles match bit-for-bit for 69,120 calculations: twelve months, five sample
locations, all 24 UTC hours, eight chart frequencies and six noise environments.
This validates storage compatibility using the official calculation, not a
new port of the calculation or every possible circuit. ASan/UBSan instrument
the new reader/harness, not the official dynamic library.

Failure tests include wrong month, malformed headers/section order, overlong
lines, truncation, missing/extra/non-separated numeric fields, garbage suffixes,
NaN/Inf and numeric overflow/underflow. Next is fixed-layout variability data,
frequency-bounded antenna access, then the static model calculation port and
complete-circuit output comparisons before on-panel timing checks.

## Variability and compact Type 14 antenna stage

`hf_variability.c/.h` load all 8,208 P1239 decile factors into one flat block
(65,672 bytes including validity metadata on the host). All values match the
official ReadP1239 loader bit-for-bit. The reader checks the pinned file's
title (which says P.1239-2 despite the -3 filename), season/SSN/decile order,
24 hour headings, descending latitude labels, positive finite factors, and
complete rows. Both pinned single-byte and UTF-8 degree signs are accepted.
Reload failure invalidates the block; indexed reads preserve caller output on
failure. Bounds, truncation, wrong headings/order/latitude, missing columns,
NaN/Inf/zero, overlong lines and excess trailing data are tested.

`hf_antenna.c/.h` support the standard 30-frequency Type 14 axisymmetric
pattern in 22,088 bytes including frequency list and validity metadata.
The official loader replicates each elevation row across 360 bearings; the
compact representation retains one row. Gain queries retain nearest-frequency
selection, first tie winner, and the exact four-term bilinear order. This
avoids storing 7,862,400 bytes of repeated gain doubles per antenna, excluding
the official nested-pointer/allocator overhead.

The Type 14 test uses two SYNTHETIC reference fixtures (gain offset zero and
3.25 dB), not calibrated physical antenna assets. All 1,965,600 repeated gain
values match the official decoder; 2,560 gain queries match AntennaGain
bit-for-bit, covering frequencies/ties, elevations, four circuits, short/long
paths and both directions. Corrupt type/frequency sequence, NaN, truncation,
extra data and invalid queries are rejected. Fixed-width adjacent negative
gains are supported as in the reference reader. Header comments are allowed;
asset checksum verification is still required.

This compact representation is NOT suitable for directional Type 13 patterns.
It does not map the existing dipole/vertical/Yagi/height settings to actual
physical patterns. Directional assets require a separate bounded storage
path. These functions are compiled but have no firmware runtime callers.

Reproduce from the firmware workspace:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/main -I /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Src/P533 SportsTracker/test/host/test_hf_variability.c SportsTracker/main/hf_variability.c -o /private/tmp/mc_test_hf_variability
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Linux:/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux /private/tmp/mc_test_hf_variability /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/ITURHFProp/Data/
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/main -I /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Src/P533 SportsTracker/test/host/test_hf_antenna.c SportsTracker/main/hf_antenna.c -o /private/tmp/mc_test_hf_antenna
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Linux:/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux /private/tmp/mc_test_hf_antenna
```

ASan/UBSan cover new code/tests, not official libraries. The next calculation
port must connect these bounded inputs to static P533/P372 math, compare full
circuits with nonzero reliability examples, verify actual antenna assets and
SD files, then measure P4 runtime/memory before exposing live predictions.

## Isolated complete-circuit calculation port

`test/itu_port/` contains a host-only static P533/P372 calculation experiment
derived from the same pinned upstream commit. See its NOTICE.md for provenance,
software terms and the narrow adapter changes. It is not in the firmware build.
The desktop dynamic loader, nested memory allocator and full coefficient-map
readers are excluded. Per-circuit math uses the bounded ionosphere cache,
flat noise/variability blocks and compact antenna accessor. The original
PathData ABI prefix is retained for reference testing; adapter inputs follow it.

The entry point rejects nonfinite input and invalid adapter flags; missing
coefficient reads abort the current circuit with a data error and clear its
abort target. A failed noise bind clears old pointers. Never publish partially
calculated outputs after an error. Binding and calculation perform no explicit
heap allocation; this is not yet a measured embedded stack/working-set claim.

Reproduce from the firmware workspace after building the pinned reference
libraries using the earlier instructions:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -O2 -fvisibility=hidden -fsanitize=address,undefined -dynamiclib -I SportsTracker/test/itu_port -I SportsTracker/main SportsTracker/test/itu_port/*.c SportsTracker/main/hf_ionosphere.c SportsTracker/main/hf_noise_data.c SportsTracker/main/hf_variability.c SportsTracker/main/hf_antenna.c -o /private/tmp/mc_itu_port.dylib
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -O2 -fsanitize=address,undefined -I SportsTracker/test/itu_port -I SportsTracker/main SportsTracker/test/host/test_hf_circuit.c SportsTracker/main/hf_ionosphere.c SportsTracker/main/hf_noise_data.c SportsTracker/main/hf_variability.c SportsTracker/main/hf_antenna.c -o /private/tmp/mc_test_hf_circuit
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Linux:/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux /private/tmp/mc_test_hf_circuit /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/ITURHFProp/Data/ /private/tmp/mc_itu_port.dylib
```

The reference and port are loaded separately with RTLD_LOCAL; hidden port
symbols prevent interposition. The test checks the reference PathData size
against the adapter-prefix boundary and nulls old map/pattern pointers in
the port inputs, so unintended use of the desktop layout cannot silently pass.

Results: 24,576 isotropic circuits (6,503 with positive BCR) plus 512 compact
Type 14 circuits; all 602,112 compared output doubles match bit-for-bit.
Isotropic coverage: twelve months, four circuits, four UTC hours, eight bands,
100/1,000 W, SSN 80/160, short/long paths and analog/generic digital parameters.
Alternating months use zero or nonzero TX/RX isotropic gains. Compact coverage
uses synthetic elevation-varying TX/RX patterns in October, four circuits,
four hours, eight bands, both paths and modulation types. Compared fields
include distance, basic/operational MUFs, receiver power/gain, SNR, BCR/OCR/OCRs
and all twelve noise output doubles.

NaN, missing cache handle, failed noise rebinding and mid-job truncated SD
data tests pass. ASan/UBSan instrument the port, bounded readers and harness;
the official reference libraries are not instrumented. These are sampled
software comparisons, not validation of real antenna presets, FT8/FT4/WSPR
parameters, all possible paths or scientific prediction accuracy.

Next gates: embedded compilation, stack and P4 runtime measurements, actual
asset checksum verification/installation, physical antenna mapping and explicit
SSN/noise/mode input policy. Keep calculations off LVGL, use bounded yielding
work and immutable input-keyed results; no model worker is enabled yet.

## ESP32-P4 compile-only checks and off-stack scratch

Run from the firmware workspace with the existing panel build available:

```sh
python3 SportsTracker/test/host/check_hf_p4.py
python3 SportsTracker/test/host/check_hf_p4.py --optimization Og
```

This script reuses the hf_antenna.c entry in build/compile_commands.json for
the actual SDK/architecture/ABI flags, with -fstack-usage and the selected
optimization. It builds the experiment and four bounded readers in a fresh
temporary directory, combines their objects with a relocatable link, and
reports undefined references, individual compiler stack frames and target ABI
storage sizes. It does not edit CMake/sdkconfig, link an application or flash.
Upstream warnings are visible but not fatal in this feasibility check. A
desktop loader/heap-allocation dependency, dynamic stack frame or individual
frame above 16 KiB fails the check. This is not a whole-call-chain stack bound.

The first O2 check exposed a 122,112-byte automatic long-path stack frame.
Its 28x24 ControlPt array now lives in an exclusive caller-owned workspace;
indexing and model math are unchanged. The caller must allocate this block
off-stack (PSRAM for the eventual P4 worker) and retain exclusive ownership
until calculation completes, including error unwinding. A missing workspace
is rejected. Scratch is reused between circuits without per-circuit allocation.

After this change, largest individual O2 frame is 9,216 bytes (long-path
function), versus 4,848 bytes at Og (FindMUFsandfM). Nested PathData-by-value
calls remain, as do libc/math/file-I/O frames not measured by this compile
check. Choose a worker stack only after call-chain analysis and hardware
high-water measurements; do not infer a 9 KiB task stack would be sufficient.

P4 ABI block sizes: workspace 112,896; PathData 4,224; ionosphere cache 3,352;
noise data 26,120; noise pointer view 740; variability 65,672; each antenna
22,088 bytes. These total 257,180 bytes with two antennas, excluding stdio,
worker stack/metadata, result snapshots and SD/system overhead. Intended
PSRAM placement has not been tested on hardware. Combined relocatable object
text/rodata is 89,839 bytes at O2, 90,357 at Og; zero data/BSS. This is not the
incremental linked firmware size because runtime libraries and link GC differ.
Undefined symbols are standard libc/math and software-double compiler helpers;
no model-internal, desktop loader or allocation symbols remain. Double math
uses software helpers on this target: hardware timing is still essential.

The full host comparison rerun starts workspace with nonzero scratch bytes,
reuses it through all circuits, and tests missing-workspace rejection in
addition to the existing missing/truncated-data checks. Cross-compilation is
not numerical equivalence on the P4: run reference fixtures on target before
publishing predictions. The active firmware remains unchanged.

## One-shot embedded reference diagnostic

An explicit MC_HF_DIAGNOSTIC=ON image now links the engine for a one-shot
diagnostic only. Default builds keep this OFF and expose no forecast worker.
The 250,496-byte embedded fixture holds eight official reference cases and
only the 1,580 October ionosphere blocks those cases request. Its read-only
virtual FILE backend fails on absent blocks; no SD/network assets are installed
or downloaded. See ../fixtures/README.md for provenance, format and commands.

The diagnostic waits 90 seconds after startup, uses priority 1, a 48 KiB PSRAM
stack and PSRAM-owned fixed working blocks, and yields every fourth control
point. It aborts a case after 20 seconds or if internal memory falls below
the diagnostic reserve. No calculation runs on LVGL and no result is published
to the chart or saved settings. The optional callback changes scheduling only;
the full host comparison rerun still matches all 602,112 output doubles.
The fixture suite matches all 56 expected values exactly and verifies its
2,896 yield checkpoints, unavailable cells and malformed/truncated input.

ESP32-P4 results for the diagnostic image: eight of eight passed at absolute
1e-6 + relative 1e-8 tolerance, maximum observed absolute difference
5.68434189e-14. Case wall times in order: 411, 412, 5,071, 5,110, 394, 342,
4,437 and 4,411 ms. These include explicit yields and the unbuffered virtual
stream overhead, not real SD I/O. Lowest unused task-stack space was 38,196
bytes, i.e. 10,956 bytes used from 49,152 for these analog/isotropic cases.
Fixed diagnostic working allocation was 213,048 bytes; no antenna storage
is needed for isotropic fixtures. The working blocks are freed before STOP;
the task stack is released on task exit. Future production inputs and nested
digital/antenna paths may have different stack/runtime requirements.

The bounded cache logged 770 hits and 45,566 block loads across eight cases.
Repeated long-path control-point calculations are an important optimization
candidate, but reuse must be keyed/invalidation-safe and reference-tested.
Do not assume this diagnostic's timings will scale acceptably to a full
192-cell chart, and do not switch to heuristic forecast values. Real asset
installation, physical antennas and input policy are still required.
