# HF P4 diagnostic fixture — not forecast data

`hf_october.bin` is generated from the same pinned ITU-R-HF commit described
in ../itu_port/NOTICE.md. SHA256:
`387261262504e290eb0cf3764d0525e1bf31e7459f36ce419a60d0a39e52db6e`.
It is 250,496 bytes: October P372 coefficients, variability factors, eight
official reference cases and 1,580 traced ionosphere blocks. Original software
and data provenance remain ITU-R-HF; no general publication license is inferred.

Inputs are fixed for diagnostics: October 2026, SSN 80, residential noise,
100 W, analog 3 kHz/20 dB required SNR and zero-gain isotropic antennas.
TX is 42.79 N, 83.63 W; RX is 40 N, 74 W or 50 N, 10 E. Each destination
has short/long paths at 7.1 MHz/06 UTC and 14.1 MHz/12 UTC. Seven expected
outputs per case are calculated by the pinned official libraries, not by
the embedded port: distance, BMUF, receiver power, SNR, BCR, OCR and OCRs.
The generator requires exact equality with the port before writing the asset.

Format (little-endian binary64/u32): magic HFP4FX01, map-record count,
case count, 3,264 noise doubles, 8,208 variability doubles, eight cases of
eleven doubles (RX latitude/longitude radians, MHz, hour+24*path, seven
outputs), then sorted records of u32 map-file offset plus 96 original bytes.
Only requested map blocks are stored. A test-only FILE backend synthesizes
the two map headers/tails and serves traced blocks; any other cell read fails.
It does not synthesize missing propagation data or allocate a full 11 MB map.

Reproduce from the firmware workspace (official reference libraries must
already be built; temporary paths refer to the documented pinned checkout):

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -O2 -fsanitize=address,undefined -include SportsTracker/test/host/hf_fixture_trace.h -I SportsTracker/test/itu_port -I SportsTracker/main SportsTracker/test/host/generate_hf_fixture.c SportsTracker/test/itu_port/*.c SportsTracker/main/hf_ionosphere.c SportsTracker/main/hf_noise_data.c SportsTracker/main/hf_variability.c SportsTracker/main/hf_antenna.c -o /private/tmp/mc_generate_hf_fixture
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Linux:/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux /private/tmp/mc_generate_hf_fixture /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/ITURHFProp/Data/ SportsTracker/test/fixtures/hf_october.bin
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -O2 -fsanitize=address,undefined -I SportsTracker/test/itu_port -I SportsTracker/main SportsTracker/test/host/test_hf_fixture.c SportsTracker/test/itu_port/*.c SportsTracker/main/hf_ionosphere.c SportsTracker/main/hf_noise_data.c SportsTracker/main/hf_variability.c SportsTracker/main/hf_antenna.c -o /private/tmp/mc_test_hf_fixture
/private/tmp/mc_test_hf_fixture SportsTracker/test/fixtures/hf_october.bin
```

The host suite checks all 56 expected doubles exactly, yield checkpoints,
unsupported reads, invalid magic and truncated size. The P4 diagnostic uses
absolute 1e-6 + relative 1e-8 tolerance for different compiler/libm arithmetic.
It runs at priority 1, with a 48 KiB PSRAM task stack and PSRAM-owned model
blocks, after a 90-second startup delay. Every fourth control point yields
10 ms; each case aborts after 20 seconds or below the internal-memory reserve.
It logs wall time (including yields/virtual-file overhead), stack high-water,
memory and comparison results. Storage is released when the one-shot run ends.

Build with `idf.py -B build/hf-diagnostic-p4 -DMC_HF_DIAGNOSTIC=ON build` from
SportsTracker. Default builds leave this option OFF. The opt-in image performs
no network/SD writes, reads no user's HF settings, publishes no predictions
and changes no service intervals. It runs once per boot, not on a timer.
This does not measure SD performance, compact physical antennas, digital mode
behavior or every possible circuit. A Mac is only used for development/tests;
the flashed diagnostic is self-contained.

The magnetic-property reuse experiment adds a fixed 48-entry, per-circuit
cache in caller-owned workspace (2,320 additional bytes on P4). Only bitwise
identical latitude/longitude coordinates reuse the two fixed-height magnetic
results; solar/ionosphere calculations and yield callbacks are unchanged.
The fixture checks cached magnetic values directly against fresh magfit calls,
cache bounds and reset counters. Its eight circuits use 320 magnetic
calculations and 2,576 cache hits, versus 2,896 calculations without reuse.
Diagnostic CASE logs now include magnetic hit/calculation counts. This is a
reduction in repeated work, not a measured P4 wall-time improvement; the
updated diagnostic needs a separate requested flash and hardware measurement.

The subsequent long-path loop-locality experiment initializes each independent
control-point pair over all 24 hours before moving to the next pair, then fills
the two endpoint control points over all hours. Later matrix consumers and
per-cell arithmetic are unchanged. The same 32-block cache now records 41,986
hits / 4,350 loads in the eight-case fixture (previously 770 / 45,566), with
unchanged magnetic counts and 2,896 yield checkpoints. The fixture enforces
these reuse bounds. No cache/workspace size increase; real P4 timing remains
pending hardware verification of this revision.
