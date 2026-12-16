# Physical antenna feasibility pilots

## Exact-band full-direction candidates (October 12, batch64)

Eight new `dipole-40m-full-{soil,pec}{61,121}.nec` and
`dipole-10m-full-{soil,pec}{61,121}.nec` decks cover all360azimuths/91elevations.
Frequencies are exactly7.1 and28.1MHz, respectively; horizontal lossless1mm
wire half-wave dipoles at10m, centre fed. Soil epsilon13/0.005S/m or ideal PEC.
These are assumed geometries, not measured installed antennas.
All four models converge within0.01dB at simulator report precision, excluding
deep nulls below-100dB from the convergence statistic only. Null samples remain
in the export. Broadside121segment cuts match prior independent cuts exactly.

Archive: `build/hf-multiband-audit-mzk8ia/`. Regenerate raw reports using the
pinned `build/hf-physical-pilot-IhCDBS/onec` and the new decks, then audit:

```sh
python3 test/host/hf_multiband_audit.py build/hf-multiband-audit-mzk8ia build/hf-exact-10m-1095rh --export NEW_DIRECTORY
python3 test/host/test_hf_nec_patterns.py
python3 test/host/test_hf_multiband_audit.py
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -I main test/host/test_hf_multiband_reader.c main/hf_directional_antenna.c -o /private/tmp/mc_multiband_reader
/private/tmp/mc_multiband_reader NEW_DIRECTORY/dipole-40m-10m-soil.t13 NEW_DIRECTORY/dipole-40m-10m-soil.t13.oracle 7.1
```

Repeat the reader command for each ground/band, using28.1 for10m. Each passed
325800 original-NEC oracle comparisons across five rotations, including
midpoint interpolation and wrong-frequency rejection (1,303,200total).
Eleven parser/export tests and three audit-gate tests pass. `.oracle` files are
host tests only, never panel assets. Exports are new-directory-only and do not
install to SD. The manifest pins report/model hashes and engine commit.
Full propagation-circuit checks and panel resource/touch validation are still
required before these candidates enter the forecast resolver. Firmware remains
20m-only; no other band, height or type is inferred or substituted.

Offline generator: [OpenNEC](https://github.com/maurymarkowitz/OpenNEC), pinned
commit `b85a6aabf8c1e2ec57d5f63d7e2128c6ec315599`. Built in temporary storage
with `make -j4 BACKEND=original OPENMP=0 RELEASE=1`, using CommandLineTools.
No system-wide install, remote prediction service or panel dependency added.
The simulator's MIT notice is preserved with the archived binary. Its source
is not incorporated into the firmware. These are locally authored NEC decks,
not copies of the simulator examples or broadcast curtain arrays.

## Assumptions (not calibrated installation models)

Frequency: exactly 14.1 MHz. Lossless wire, 1 mm radius, perfect conducting
ground. No feedline loss, impedance mismatch, finite radial or real soil loss.
Dipole: half-wave total length 10.630938227 m, horizontal X axis at 10 m height,
centre feed; exported broadside mapped to bearing zero. Vertical: quarter-wave
length 5.3154691135 m, ground mounted, base feed; azimuth-independent. Saved
antenna-height settings are not silently mapped to the vertical's physical
length or to this fixed 10 m dipole.

31- versus 61-segment runs: maximum total-gain difference 0.01 dB among
samples above -100 dB. Deep nulls are excluded from the dB convergence metric
but retained unchanged in exports. Reports print gain to two decimal places;
this bounds comparison precision and does not prove mathematical convergence.
Dipole broadside peak 8.03 dBi at 33 degrees elevation; vertical peak rounds
to 5.18 dBi near the horizon. These are simulated values under ideal ground,
not measured gain or promises of practical station performance.

The full 61-segment dipole hemisphere has 360 x 91 samples. Its broadside
cut matches the separate 61-segment cut exactly at report precision. Export
rotates native phi=90 to model bearing zero, and reverses NEC theta to elevation.
Vertical export repeats its phi=0 elevation cut for all azimuths, appropriate
only to this symmetric idealized geometry. Neither pattern may be extrapolated
from 14.1 MHz to other bands or reused for arbitrary dipole heights.

## Reproduce

Use the pinned `onec` executable and decks under `antenna_decks/`. Run:

```sh
onec -o dipole31.out antenna_decks/dipole_20m_10m_31.nec
onec -o dipole61.out antenna_decks/dipole_20m_10m_61.nec
onec -o vertical31.out antenna_decks/vertical_20m_31.nec
onec -o vertical61.out antenna_decks/vertical_20m_61.nec
onec -o dipole-full.out antenna_decks/dipole_20m_10m_full.nec
python3 hf_nec_patterns.py RESULTS_DIRECTORY --export NEW_DIRECTORY
python3 test_hf_nec_patterns.py
```

Exporter rejects wrong/multiple frequencies, missing ground/table, duplicate/
missing samples, nonfinite values, angle-grid mismatch and coarse/fine delta
above 0.1 dB. The manifest records model assumptions, source commit, pilot flag
and asset SHA256s. New output directory only; does not install/overwrite SD.
Eight parser/export unit tests passed. Both exported tables also passed the
ASan/UBSan directional-reader harness against pinned P533 ReadType13 and
BilinearInterpolation, 374400 comparisons per run including the synthetic
reference fixture. These checks validate parsing/interpolation, not real soil
model accuracy or full-circuit forecasts.

Archive: `build/hf-physical-pilot-IhCDBS/` has simulator/license, raw reports and
hashed pilot tables. No firmware changes or flash in this stage; no SD files
modified and no physical preset enabled.

## Remaining gates

- Real-soil/radial assumptions and their explicit UI disclosure.
- Band-specific patterns, supported height range and antenna orientation policy.
- Yagi geometry/pattern validation rather than assigning nominal gain.
- Verified asset selection tied to all saved parameters, stream ownership and
  generation-tagged worker integration; no fixture or wrong-band fallbacks.
- Full model-output comparisons and P4 runtime/stack/touch measurements.

## Soil elevation preview (batch 39)

Additional 14.1 MHz planning decks use Sommerfeld ground, dielectric 13 and
conductivity 0.005 S/m. These are assumed values, not measured local soil.
The dipole retains the fixed 10 m height and broadside cut. A bare
ground-mounted vertical failed the 61/121-segment comparison (2.74 dB);
its reports/decks are retained for audit but excluded from the preview.
The accepted vertical explicitly models four horizontal quarter-wave radials
at 0.3 m height, fed at the vertical base. Lossless wire remains an assumption.

Maximum gain differences above -100 dBi: dipole soil 0.01 dB, radial vertical
soil 0.08 dB, identical radial vertical over perfect ground 0.07 dB. The
acceptance gate is 0.1 dB at the report's two-decimal precision. This is a
segmentation check, not validation against a measured antenna installation.

`hf_antenna_preview.py RESULTS_DIRECTORY` emits four 91-point centi-dB arrays
with source-report SHA256s. Generated data matches `main/hf_antenna_preview.inc`.
Nine parser tests and three preview-gate tests pass. Deep nulls are floored
at -120 dBi in display storage and -20 dBi on the chart. No chart data is
used as a forecast input. Peak values come from the displayed soil samples.

HF Settings offers Antenna Pattern Preview: cyan assumed soil, amber perfect
ground, common elevation/gain axes. No runtime simulations, networking, SD
writes, timers or saved-preset changes. Production predictions remain disabled.
Band/height/orientation mappings, losses and worker integration still remain.

## Height comparison preview (batch 40)

User confirmed batch 39 charts fit. Added independent 5 m and 15 m dipole
models, retaining exactly 14.1 MHz, half-wave length, broadside phi=90,
lossless 1 mm radius wire, and the same assumed soil/PEC comparison.
All four 61/121-segment comparisons differ by at most 0.01 dB above -100 dBi.
Soil peak: 5 m 5.88 dBi at 66 degrees; 15 m 7.54 dBi at 20 degrees.
These are simulated fixed-height samples, not measured antenna performance.

Eight decks `antenna_decks/dipole_20m_{5,15}m_{soil,pec}_{61,121}.nec`
produce `dipole-{5,15}m-{soil,pec}{61,121}.out` using the same pinned `onec`.
`python3 hf_height_preview.py RESULTS_DIRECTORY` audits frequency, ground,
one-wire geometry/height/segmentation, broadside cut and convergence before
emitting four 91-point display tables with report SHA256s. Six height tests
pass, as do existing nine parser and three preview tests; generated include
matches the audited reports exactly. Reports/firmware/include are archived
in `build/hf-height-preview-mAB24s/`.

The preview opens at 10 m. Buttons select only the displayed dipole height;
the four-radial vertical remains fixed, clearly labeled at 0.3 m base height.
No persistence, solver, network/SD access or new background work. New data
adds 728 bytes. Production height/band selection, full directional patterns,
loss handling and worker model-output checks still remain. No interpolation
between heights or wrong-band fallback is implemented; forecasts disabled.

## Band comparison preview (batch 41)

Added independent 40m (7.1MHz) and 10m (28.2MHz) fixed-frequency models.
Each dipole is a half-wave free-space length at its own frequency, still
lossless 1mm-radius wire and at 5/10/15m physical heights. These are generic
planning geometries, not resonance-tuned measured station installations.
All twelve new dipole soil/PEC comparisons (61/121 segments) differ at most
0.01dB above -100dBi. The 40m four-radial vertical at 0.3m base height
differs 0.07dB soil / 0.06dB PEC. It uses band-specific quarter-wave lengths.

The 10m radial vertical's initial 61/121 soil difference was 0.10dB; a further
121/241 comparison was 0.12dB, failing the 0.10dB gate. Its reports/decks
are retained for audit, but **neither 10m vertical ground model is exported**.
The UI explicitly shows validation pending; no 20m/other-band substitute.

New decks use names `{dipole,vertical}-{40,10}m-HEIGHTm-{soil,pec}SEG.nec`.
Run pinned `onec -o STEM.out antenna_decks/STEM.nec`, then
`python3 hf_band_preview.py RESULTS_DIRECTORY` to audit and emit data.
Generator validates declared single frequency, ground, wire count/endpoints/
radius/tags/segmentation, cut and convergence. A 1e-9 dB tolerance only
avoids binary-float roundoff at the 0.10dB boundary of two-decimal reports.
The older parser defaults to 14.1MHz; new callers must pass their exact MHz.

Six new generator tests pass, including wrong frequency/geometry/cut/ground,
nonconverged rejection and 10m vertical exclusion. Prior eighteen parser/
height/preview tests pass. Include identity verified against raw reports.
Fourteen new read-only 91-point int16 tables total 2548 bytes; no on-panel
solver, timers, settings mutation or SD/network work. The preview band
dropdown preserves the displayed height; entry defaults remain 20m/10m.
Full 3D directional assets, other bands, parameter mapping, loss policies
and validated worker forecasts remain future gates. Predictions disabled.
Archive: `build/hf-band-preview-jY0l9r/` reports, include and firmware.

## Fixed-feed 10m vertical preview (batch 42)

Extended-kernel trials with the original five-wire feed did not improve
refinement differences: soil 121/241 0.12dB, 241/481 0.13dB; PEC 0.11/0.12dB.
These remain rejected and archived. This is not proof of the underlying cause.

A distinct ten-wire geometry retains quarter-wave vertical/radial endpoints,
1mm radius and 0.3m base, but fixes five 25mm junction sections. Feed is
the single vertical junction segment, with fixed centre height 0.3125m.
This keeps feed position/junction discretization fixed while refining the
remaining wires. No EK is used for the accepted geometry. It is a different
planning model, not an unchanged re-export of the rejected five-wire model.

Coarse trials still fail: soil 61/121 0.21dB, 121/241 0.14dB; PEC 0.21/0.13dB.
Two successive finer comparisons pass at the unchanged 0.10dB gate:
241/481 soil 0.09dB, PEC 0.10dB; 481/721 both 0.05dB. As before, samples
above -100dBi and two-decimal report precision; this does not prove physical
accuracy or asymptotic convergence. Thin-wire/kernel/impedance and measured
installation validation remain necessary before production model use.

`hf_vertical_preview.py RESULTS_DIRECTORY` verifies ten-wire geometry,
fixed feed/junctions, segmentation/tags, exact 28.2MHz, ground, phi=0 cut,
and both refinement gates. Emitted 721-segment elevation cuts are display
only. Soil peak -0.21dBi at 25 degrees; PEC 4.94dBi at the horizon.
Eight generator tests pass (both gate failures, wrong feed/frequency/cut/
ground and nonfinite geometry), plus the prior 24 parser/preview tests. Source/include identity
verified. SHA256s of all six acceptance reports appear in the generated file.

UI 10m vertical now uses this explicitly labeled fixed-feed model; older
five-wire exports remain excluded. Two read-only tables add 364 bytes.
No solver, worker, timers, networking, SD writes or saved-setting changes.
Forecasts disabled. Archive `build/hf-vertical-refine-oeCIdN/` contains
rejected and accepted reports, emitted include and firmware. Reproduce
using pinned `onec` and `vertical-10m-fixedfeed-{soil,pec}{241,481,721}.nec`.

## Exact chart-frequency 10m preview (batch 47, October 11)

New independently simulated decks in `antenna_decks/28p1/` use the chart's
28.1MHz rather than the earlier 28.2MHz. Quarter/half-wave geometry is rebuilt
for 28.1MHz; physical dipole heights remain 5/10/15m. Vertical base remains
0.3m, five fixed 25mm junction sections and four quarter-wave radials, 1mm
radius/lossless wire. Existing 28.2MHz decks and archived reports are retained,
not edited or reused under a different frequency label.

All six dipole soil/PEC 61/121 comparisons pass at 0.01dB. Fixed-feed vertical
241/481 comparisons pass at 0.10dB for soil and PEC; 481/721 both 0.05dB.
Unchanged <=0.10dB gate, two-decimal reports, samples above -100dBi and 1e-9
roundoff tolerance. This is numerical refinement evidence, not measured
calibration or proof of physical model accuracy. Soil vertical peak -0.21dBi
at 25 degrees; PEC 4.93dBi at 1 degree.

Run pinned `onec -o RESULTS/STEM.out antenna_decks/28p1/STEM.nec` for all
18 new decks. Copy unchanged 40m reports from the batch41 archive to RESULTS
for `hf_band_preview.py`; then run both updated band/vertical generators.
Both enforce exactly 28.1MHz and corresponding geometry; new tests reject
legacy 28.2MHz reports. All 34 parser/preview tests pass. Generated source
identity verified. Archive `build/hf-exact-10m-1095rh/` contains all acceptance
reports, generated includes and firmware. Existing tables replaced, no extra
arrays, workers, timers or persistent/SD changes. Display label and inspector
coverage updated; full directional patterns and saved-antenna mapping remain
pending, production predictions disabled.

## Full 20m dipole direction pilot (batch 48, October 11)

Four new `dipole-20m-full-{soil,pec}{61,121}.nec` decks simulate every integer
azimuth 0..359 and elevation 0..90 at 14.1MHz, a lossless 1mm-radius half-wave
dipole 10m above ground. Both complete-hemisphere 61/121 comparisons have
maximum difference 0.01dB above -100dBi, unchanged <=0.10dB gate. Independent
earlier broadside reports match within the stricter 0.01dB gate. No physical
calibration claim. Only this frequency, geometry and height are covered.

`hf_azimuth_preview.py RESULTS --export NEW_DIRECTORY` requires complete
hemispheres, exact geometry/frequency/ground, full-grid refinement and agreement
with independent `dipole-soil121.out`/`dipole61.out` broadside references.
It exports offline Type13 pilot files with azimuth0=NECphi90 (dipole broadside),
not geographic north. All gains retained in Type13; display cuts alone floor
deep nulls at -120dBi. Each soil/PEC pilot passes the existing pinned Type13
reader reference harness: 374400 comparisons per run including synthetic
fixture, integer samples, rotation/wrap and fractional interpolation.

Firmware displays only three closed 361-point cuts per ground at 10/30/60deg
elevation, 4332 bytes, not the full pattern. HF Settings → Dipole Direction
Preview selects elevation and relative 90deg rotation. These controls never
save antenna orientation, read SD or execute the solver; full patterns remain
offline. Chart floor -20dBi, explicit relative-axis label and planning/loss
assumptions. Existing elevation previews unchanged. Production forecasts off.

Eight new Python tests cover cut closure/broadside mapping/null floor, missing
angles, unsupported elevation, full audit, off-broadside refinement failure and
independent-cut mismatch. 42 total parser/preview tests pass. ASan/UBSan C test
checks all 129960 display rotation indices plus invalid arguments. Generated
include matches raw audited reports. Archive `build/hf-direction-preview-06NTNC/`
contains raw reports, references, Type13 exports, include and firmware.

## Full directional circuit reference check (batch 53, October 11)

`test_hf_directional_circuit.c` checks the two pinned 20m/14.1MHz dipole
patterns at exactly 10m against the unchanged upstream P533 Type13 engine.
Both patterns are copied into private memory, then their pinned descriptors
verify the same bytes retained by the query streams. This is a host harness,
not a production SD lease, worker, user prediction or measured installation.

3072 complete circuits cover all twelve months, four geographic circuits,
four UTC hours, both short/long paths, analog/digital engine branches and
four independent TX/RX soil/PEC/rotation/loss profiles. Rotations include
0/37/90/91/179/203/359 degrees; explicit loss includes 0/1.3/2.7/20dB.
SSN80/160 and 100/1000W vary with profile (not an independent full cross
product). Digital branch comparison is mathematical regression only; it
does not validate operational FT8/FT4/WSPR SNR policy. The upstream integer
rotation is selected using a quarter-degree guard against its rounded R2D
cast; neither pattern is physically rotated by a fractional angle.

24 native output fields per circuit are checked with fixed absolute 1e-8
tolerance (no relative scaling). The tolerance accounts for subtracting
loss before upstream interpolation versus after embedded interpolation.
Observed maximum difference:1.28e-13. 407 cases had positive BCR; this is
not calibration or a forecast-performance claim. Three successful restarts
add72 comparisons, for73800 total. Wrong frequency, failure during callback,
missing RX stream and loss>20dB abort rather than fall back; restart recovers.
The port/harness use ASan/UBSan; upstream dynamic libraries are uninstrumented.

Reproduce from SportsTracker using the existing pinned upstream libraries:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -dynamiclib -I test/itu_port -I main test/itu_port/*.c main/hf_ionosphere.c main/hf_noise_data.c main/hf_variability.c main/hf_antenna.c main/hf_cell_plan.c main/hf_request.c main/hf_mode_policy.c main/hf_pilot_check.c main/hf_directional_query.c main/hf_directional_antenna.c main/hf_antenna_model.c main/hf_asset_verifier.c -o /private/tmp/mc_itu_directional_port.dylib
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -fsanitize=address,undefined -I test/host -I test/itu_port -I main test/host/test_hf_directional_circuit.c test/itu_port/hf_request_bridge.c main/hf_cell_plan.c main/hf_request.c main/hf_mode_policy.c main/hf_pilot_check.c main/hf_directional_query.c main/hf_directional_antenna.c main/hf_antenna_model.c main/hf_asset_verifier.c main/hf_ionosphere.c main/hf_noise_data.c main/hf_variability.c -o /private/tmp/mc_test_hf_directional_circuit
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Linux:/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux /private/tmp/mc_test_hf_directional_circuit /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/ITURHFProp/Data/ /private/tmp/mc_itu_directional_port.dylib build/hf-private-pilot-aMjh0y/antenna-pilot-v1
```

Production predictions remain OFF. Immutable monthly coefficient ownership,
both antenna snapshots retained throughout a circuit, generation-tagged
publication, and complete P4 stack/runtime/touch validation remain gates.
No band/height substitution or expansion of supported models is introduced.

### Fixed-profile P4 validation (October 11, batches54–55)

Batch54 retained both SHA-verified private soil/PEC streams through8 directional
circuits on the P4. All56 reference values passed absolute1e-8 tolerance;
worst1.7053e-13, maximum wall time2896ms and minimum unused stack36020bytes
of49152.180-second capture had no further reset and user confirmed responsive
navigation. This is one fixed October14.1MHz development profile, not general
production stack/runtime coverage or a live forecast. Monthly coefficient
ownership and generation-tagged forecast publication remain required.

Batch55 combines three deliberate long-path interruptions at checkpoints
1/32/128 with two8-case sweeps on the same retained owners/workspace. Host
ASan/UBSan worker tests also cover16 failure/admission/cancellation scenarios.
The fixed fixture contains only traced reference map blocks and fails on
unknown reads; it must never supply a user forecast. No new model coverage,
monthly coefficient lease or antenna calibration is claimed.
Combined P4 run subsequently passed all3 interruptions and16 reference cases:
worst absolute1.7053e-13, max2355ms/circuit, minimum36004 unused stack bytes
of49152. An earlier operator Cancel during case12 released the worker without
reboot. User confirms responsive navigation. These bounded observations do not
replace production monthly-data/publication/complete-input validation gates.

### Combined private monthly data and antenna gate (batch58)

Opt-in `MC_HF_REAL_DATA_DIAGNOSTIC` retains all three real October coefficient
buffers and both verified 14.1MHz soil/PEC antenna buffers through the calculation
and repeated interruption/reference checks. All readers consume the same private
bytes that were hashed. The embedded fixture now provides only the fixed inputs
and expected outputs in this mode; there is no model-data fallback. Combined
memory admission includes all owners/workspace/stack and largest-map margin.
Host sanitizer tests pass 18 real-data failure/cancel/admission scenarios and
all 16 reference cases after three controlled interruptions. No new band, height,
antenna, month or user-input coverage is claimed; production predictions remain
OFF pending generation-safe publication and complete supported-input validation.

P4 combined run passed all16 references/3 interruption probes, absolute error
at most1.70530257e-13, maximum2607ms per circuit and35988 unused stack bytes.
All five owners were released after the repeated sweep. User reports stable
responsive navigation. This validates only the fixed development profile;
it does not expand supported antenna models or enable live predictions.
