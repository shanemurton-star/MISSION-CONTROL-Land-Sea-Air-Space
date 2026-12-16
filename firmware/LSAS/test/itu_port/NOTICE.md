# Isolated host feasibility port — not active firmware

Calculation sources and interfaces are derived from ITU-R Study Group 3
ITU-R-HF commit `82017594a1c6cacfaa7e86954c4ae7b3a5825a3d`:
https://github.com/ITU-R-Study-Group-3/ITU-R-HF

The upstream P533.c/Noise.c software notice states that these software
methods, developed collaboratively by participants in ITU-R Study Group 3,
may be used by implementers in their implementations of the Recommendations
and revisions, free from copyright assertions. They are provided as-is,
without warranties, and ITU disclaims liability. The original notice is
retained in Noise.c. No general license for other ITU publications is inferred.
Upstream Common.h has a separate restrictive publication notice and is NOT
copied; our replacement declares mathematical constants independently.

Local changes:

- P533 entry flow is reproduced in hf_port.c with static P372 calls; no dlopen,
  exit-on-library-failure, desktop readers or nested allocators are used.
- P533.h retains the original struct prefix, adding per-circuit bounded inputs
  and an abort target. No active firmware ABI or dependency changes.
- CalculateCPParameters uses the validated SD cache/interpolation accessor;
  the unused full-map IonosphericParameters function is omitted.
- MUFVariability uses checked fixed-block variability reads.
- InitializePath calls statically linked InitializeNoise directly.
- AntennaGain uses compact Type 14, explicit test isotropic gains, or the
  caller's exact-frequency directional callback. No production preset mapping.
- ValidatePath checks bounded-data handles in place of desktop full-map
  pointers. hf_port_calculate adds finite-input checks and aborts a circuit on
  missing coefficients. Partial results must never be published after failure.
- Noise.c omits the desktop allocating ReadFamDud implementation. The noise
  mathematics and remaining propagation mathematics retain upstream order.
- Empty DLLEXPORT fallback supports isolated ESP32-P4 cross-compilation.
- Long-path control-point scratch retains its array shape and arithmetic but
  uses an exclusive caller-owned workspace instead of a large automatic array.
  The entry point rejects a missing workspace; no allocation or shared global
  scratch is introduced. Intended embedded placement is PSRAM, not task stack.
- Optional caller-provided yield checkpoint in CalculateCPParameters permits
  the diagnostic worker to yield/abort without changing mathematical inputs.
- hf_port restores captured UTC hour after a checkpoint abort, since the
  long-path matrix temporarily assigns other hours. Failed partial output is
  still unpublishable; restart retains the original input rather than drifting.
- Fixed 48-entry magnetic cache reuses only exact-coordinate dip/gyrofrequency
  values at the two fixed heights. It resets each circuit; time-dependent
  ionosphere/solar calculations and yield checkpoints still run on every call.
- Long-path matrix initialization visits all hours of a control-point pair
  together so its neighborhoods fit the existing 32-block ionosphere cache.
  Cell arithmetic and later matrix consumers are unchanged; no extra storage.
- hf_fixture.c is a locally authored bounded, read-only diagnostic stream.
  It is not a production map backend or a source of user predictions.
- Optional `hf_gain` callback accepts exclusively owned verified directional
  streams through a caller context. MHz/true-bearing/elevation are passed to
  the query; failure or nonfinite gain aborts with no fallback. Isotropic and
  callback sources cannot both be selected. With no callback, prior behavior
  remains unchanged. Hook fixture tests are synthetic dispatch/equivalence
  checks. A separate host harness compares complete circuits using the pinned
  full 20m/10m dipole soil/PEC patterns against the upstream Type13 engine.
  Neither test provides a live worker, measured antenna calibration or P4
  full-circuit runtime validation.

All state is caller-owned. Default firmware excludes the calculation engine.
An explicit MC_HF_DIAGNOSTIC build adds a one-shot reference test only; no live
prediction service is enabled. Sampled full
circuit equivalence is documented in ../host/ITU_FEASIBILITY.md. Broader input
coverage, realistic antenna assets, model input policy, and ESP32 runtime/
stack profiling are gates before enabling a production service.
