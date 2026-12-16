# Saved HF input preparation

`main/hf_request.c` builds a copied, caller-owned request for a single HF chart
cell. It performs no filesystem/network reads, allocation, worker creation,
or propagation calculation. Existing `voacap` NVS settings remain unchanged.

Inputs include saved mode, antenna choices/heights, power and short/long path.
Station Maidenhead grid takes priority over ZIP latitude/longitude; an invalid
explicit station grid is rejected rather than silently falling back. Destination
uses its configured grid centre. Four- and six-character locators are accepted,
case-insensitively, and coordinates remain degrees until the model adapter.
Power is converted to P533 dB relative to one kilowatt (100 W = -10 dBkW).
UTC date selects year/month; the selected cell supplies hour and representative
band frequency. The frequency table matches the current feasibility suite.
An invalid clock, missing destination, identical TX/RX location, invalid
settings or cell produces an explicit error with caller output unchanged.

The dashboard uses a lightweight preflight on opening (20 m/current UTC hour)
to distinguish prepared inputs from missing settings. It does not submit a
calculation or publish chart results; reopening rechecks settings/clock.

Before a production worker may run an arbitrary selected cell:

- Install and verify complete monthly ionosphere/noise and variability assets.
  The embedded October fixture contains only traced diagnostic locations; it
  must never serve an arbitrary user's request or fabricate missing cells.
- Define the SSN source and local noise-environment settings. Current solar
  service exposes flux, not the 12-month smoothed SSN (R12) required by this model; fixed test
  SSN 80/residential noise must not be silently reused for live forecasts.
- Validate physical antenna patterns and mode-specific model parameters.
  Saved dipole/vertical/Yagi choices are not yet calibrated gain mappings;
  CW/FT8/etc. must not be presented as the analog diagnostic's 3 kHz/20 dB case.
- Add a bounded PSRAM worker with generation-tagged requests/results, abort
  checkpoints, SD ownership, stale-result rejection and no LVGL calls.

Host test:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/test/host -I SportsTracker/main SportsTracker/test/host/test_hf_request.c SportsTracker/main/hf_request.c -o /private/tmp/mc_test_hf_request
/private/tmp/mc_test_hf_request
```

Tests cover all 192 cells, locator precedence/centres/case/boundaries, geographic
fallback, UTC month independence across time zones, power units, saved-input
preservation and unchanged output on invalid input. No hardware test implied.

## Coefficient staging

`hf_asset_bundle.py stage SOURCE OUTPUT` stages only the 12 original ionosphere
maps, 12 monthly noise text files and variability file. Output must not exist.
It copies in bounded chunks, checks source/destination hashes, and creates a
versioned manifest. `verify OUTPUT` enforces exact filenames/order, sizes and
SHA256 hashes, rejecting missing files, symlinks, duplicates and traversal.
Hashes detect corruption, not authenticity; verify the source checkout's
commit and clean data directory separately. Never overwrite a previous bundle.
This is a development provisioning utility, not a running Mac dependency.

The checked pinned source produced `build/hf-assets-v1/`: 25 files totaling
137,270,856 bytes (130.91 MiB), excluding manifest. All files were then accepted
by the actual bounded model readers under ASan/UBSan, using
`validate_hf_assets.c`. This verifies layouts/parsing, not physical prediction
accuracy or the authenticity of a subsequently edited manifest.

No SD installation path or live service is enabled yet; do not copy the bundle
onto an arbitrary mounted volume. SD provisioning must use the panel's existing
storage ownership and a dedicated validated location in a later stage. Assets
are not embedded in firmware and no third-party antenna illustrations or
unverified directional patterns are included.

```sh
python3 SportsTracker/test/host/test_hf_asset_bundle.py
python3 SportsTracker/test/host/hf_asset_bundle.py verify SportsTracker/build/hf-assets-v1
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/main SportsTracker/test/host/validate_hf_assets.c SportsTracker/main/hf_ionosphere.c SportsTracker/main/hf_noise_data.c SportsTracker/main/hf_variability.c -o /private/tmp/mc_validate_hf_assets
/private/tmp/mc_validate_hf_assets SportsTracker/build/hf-assets-v1
```

## Incremental firmware integrity verifier

`hf_asset_verifier` contains a generated fixed catalog of the 25 expected
names, sizes and SHA256 values. It never trusts a card's editable manifest.
`hf_asset_bundle.py catalog BUNDLE` reproduces the catalog from a verified
staged package; provenance must still be checked separately before generating.
The P4 backend uses the project's existing PSA crypto dependency; host tests
use macOS CommonCrypto. No new firmware library is required.

Initialize one exclusive caller-owned verifier off-stack, begin a catalog
index, and call step with a freshly opened file while holding the existing
SD lock. Each step reads/hashes at most 4 KiB and retains no FILE. Close the
file, release the SD lock, then yield/check cancellation/internal-memory budget
before the next step. Cancel/restart explicitly discards the old digest.
Terminal failure cannot become success without a new begin operation.

The verifier does NOT install files, acquire storage itself, start a task,
grant a lasting file lease or load model coefficients. VERIFIED describes
the bytes read, not a later reopened/modified file. A future production loader
must verify and consume the same locked file/version before publishing inputs;
formatting/replacement must invalidate any loaded generation. Do not hold an
SD lock across an entire long hash loop or execute it from LVGL.

Host ASan/UBSan test verifies all 25 hashes via 33,522 bounded/reopened steps
and tests corrupted bytes, truncated size, missing streams, invalid indexes,
terminal states, cancellation and restart. P4 compilation passes; the PSA
runtime and SD transfer/read performance still need hardware verification.

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/main SportsTracker/test/host/test_hf_asset_verifier.c SportsTracker/main/hf_asset_verifier.c -o /private/tmp/mc_test_hf_asset_verifier
/private/tmp/mc_test_hf_asset_verifier SportsTracker/build/hf-assets-v1
```

## On-demand panel check

HF settings now includes a scrollable model-data section with **VERIFY HF DATA**.
It checks the current UTC month's map/noise plus shared variability. No
automatic task starts at boot. Tap again to cancel; navigating away is safe
because the worker owns no LVGL objects. The existing one-second UI refresh
copies a small status snapshot only. A successful check does not enable the
forecast engine or confer trust on future file reads.

The priority-1 worker owns its verifier in PSRAM, with a 12 KiB PSRAM task
stack. It takes the existing SD lock for at most one 4 KiB read/hash operation,
closes the file and releases the lock before yielding each chunk. Lock waits
are limited to 20 ms per attempt; the whole check has a 180-second deadline,
an internal-DMA reserve guard and explicit cancellation. Result distinguishes
missing files, corruption, storage error, low memory, timeout and worker error.
Cleanup releases crypto/job/task storage on every tested exit path. Task setup
requires at least 48 KiB free internal 8-bit memory.

Install the staged file contents under **SD-root/missioncontrol/hf/coeff-v1/**
while the card is safely removed from the powered-down panel. Do not format
the card or replace unrelated MissionControl folders. No automatic download
or installation feature exists yet; this stage is read-only verification.
The package remains `SportsTracker/build/hf-assets-v1/` on the development Mac.
An existing coefficient package must not be overwritten while the panel uses
the card. No Mac process is required after provisioning.

Host worker test uses simulated FreeRTOS/storage locks/time/memory with real
coefficient reads and hashes. It verifies month completion, 2,813 lock leases,
single-job admission, missing files, cancellation, storage/task failures,
low-memory abort and timeout, with allocation/lock cleanup assertions.
This is not a physical concurrency, SD performance or PSA runtime test.

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/test/host/hf_service -I SportsTracker/main SportsTracker/test/host/test_hf_asset_service.c SportsTracker/main/hf_asset_service.c SportsTracker/main/hf_asset_verifier.c SportsTracker/main/hf_antenna_selftest.c SportsTracker/main/hf_directional_antenna.c -o /private/tmp/mc_test_hf_asset_service
/private/tmp/mc_test_hf_asset_service /Users/smurton/GithubProjects/MissionControl/firmware/SportsTracker/build/hf-assets-v1
```
# Explicit environment settings

`hf_model_settings` uses a separate `hf_model/inputs_v1` namespace so the
    existing path settings blob is not migrated. Manual smoothed SSN must be
explicitly entered (0-160, including zero); an empty entry is not a default
solar value. Receiver noise choices map to P.372 city/residential/rural/quiet
rural indices 0-3. No solar flux to SSN conversion is used.

`hf_request_set_environment` copies only valid, explicitly configured inputs
and leaves the request unchanged on rejection. This is input preparation,
not permission to run the model. Antenna and operating-mode mappings remain
pending; the chart must not publish fixture-based predictions.

Host persistence tests use mocked NVS and do not claim power-loss behavior:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/test/host/hf_settings -I SportsTracker/test/host -I SportsTracker/main SportsTracker/test/host/test_hf_model_settings.c SportsTracker/main/hf_model_settings.c -o /private/tmp/mc_test_hf_model_settings
/private/tmp/mc_test_hf_model_settings
```

## SSB/CW planning policy (not a prediction enablement)

`hf_mode_policy` explicitly converts spectral required SNR to required SNR
within the receiver bandwidth: `SNR_dB = SNR_dBHz - 10*log10(BW_Hz)`.
The [VOACAP Online manual, 16 July 2024, printed page 16](https://www.voacap.com/2023/documents/VOACAP_Online_User_Manual_16_July_2024.pdf)
provides thresholds 38 dB-Hz for SSB and 19 dB-Hz for CW. Local planning
bandwidth assumptions are 3000 Hz and 500 Hz respectively, yielding
3.2287874528 dB and -7.9897000434 dB. These are SNR-only analog BCR planning
profiles, not receiver-specific calibration or full waveform modeling, and
are not currently passed to a production calculation worker. Digital saved
mode indices fail closed; no FT8/FT4/RTTY/WSPR thresholds are invented.

The pinned P533 PathData documents SSN as 12-month smoothed R12; settings
labels now clarify that rather than suggesting daily solar flux. Existing
saved numbers are preserved; users should enter the intended smoothed value.

Antenna audit: the current Type 14 reader repeats gain for all azimuths.
It cannot faithfully represent directional dipole/Yagi presets, and no
verified quarter-wave vertical asset is installed. Existing height choices
are not applied to an unrelated pattern. Physical antenna modeling remains
an explicit gate before chart calculations.

## Directional Type 13 reader

The active chart now offers a read-only selected-cell inspector. Its band/hour
selection uses bounded `hf_grid_pick`; `hf_request_frequency` is the common
source of chart frequencies. The inspector snapshots saved inputs without
starting a calculation or reading coefficient files. Missing environment and
digital mode policy remain explicit. The 10m chart request and current offline
previews use 28.1MHz. Older 28.2MHz reports remain archived and are rejected
by the updated generators, not relabeled as 28.1MHz. Preview cuts
are not complete patterns for saved antenna choices. Production forecasts
remain disabled pending full model, asset ownership and worker validation.

The inspector's touch-sized band/hour controls use `hf_grid_step`, tested
across all 768 transitions and their inverses. Each axis wraps independently.
UTC hour wrap is not day/month navigation: the request remains in the current
UTC month. These controls inspect inputs only and never save configuration.

Band Activity and HF Path Forecast are separate full-screen pages with direct
switch buttons and Ham Radio entries. Forecast settings/inspector Close return
to the forecast page. The input matrix is 864x240px (36x30px cells), retains the
same 192 requests and shared-boundary renderer, and labels every UTC hour.
Its hour outline updates through the existing UI refresh timer independently
of PSK data availability. Opening the forecast does not start the PSK service.
The forecast remains explicitly validation-pending with no calculated results.

HF Settings now includes a Dipole Direction Preview: one fixed 20m/14.1MHz,
10m-high lossless dipole, full-hemisphere audited offline, displayed as three
elevation-specific azimuth cuts. Rotation is relative to unrotated broadside,
not station compass bearing. Full Type13 pilots stay offline; the firmware
uses small read-only display tables only. No production antenna mapping, coefficient
lease or production calculation is enabled by opening this preview.

`hf_antenna_model_match` is an explicit pilot-geometry coverage check, not a
production selector or asset handle. Only type Dipole, physical height10m,
exact14.1MHz matches the audited full directional pilot. Other types, bands
and heights remain separate pending statuses; elevation-only cuts do not count
as full models. No rounding, interpolation or nearest-height/band substitution.
HF Settings → Antenna Model Coverage displays both TX/RX for all eight chart
bands; the cell inspector applies the same check to its selected frequency.
Values come from the normal configuration loader, whose unset case supplies
standard defaults; the coverage page calls them inputs, not proof of stored
settings. Geometry match grants no production permission: explicit broadside
orientation, ground/loss policy, asset ownership and worker validation remain.

`hf_directional_antenna` indexes a single-frequency 360 x 91 table without
allocating its full gain array. Caller-owned index is 2904 bytes on this host;
query scratch holds two 91-double rows. Header initialization and 360
single-row indexing steps allow a future low-priority worker to yield between
steps. No streams are retained and no worker, UI call or network fetch is
added. Caller must hold exclusive file ownership and separately verify an
unchanged asset. A parsed index is not a file hash or lasting SD lease.

Integer-truncated orientation matches pinned ReadType13, including azimuth
wrap. Max-gain and efficiency header values are parsed but not applied, matching
that reference reader. Gain interpolation preserves reference arithmetic.
Unlike the permissive desktop reader, this adapter rejects a frequency other
than the file's declared frequency: a one-band pattern cannot silently serve
all eight chart bands. On a failed query caller output is unchanged.

Host harness compares one synthetic directional fixture plus one official
curtain-array asset over five orientations, all integer gain samples and
fractional/wrapped samples: 374400 comparisons per run. Neither fixture is
a validated dipole, quarter-wave vertical or three-element Yagi preset.
The reader is compiled but not called by the active firmware or calculation
port; SD package/catalog and saved antenna selections are unchanged.

Update: HF Settings now exposes **TEST ANTENNA READER**, an on-demand
synthetic-only diagnostic. It generates a table in a 300 KiB PSRAM buffer,
then validates 72 rotated/interpolated gains using a read-only memory stream.
No physical asset, SD write, chart result or production calculation is used.
It shares single-job admission with Verify HF Data, so tests cannot overlap.
Priority-1 worker uses a 12 KiB PSRAM stack; 1512 bounded checkpoints yield,
check cancellation, a 60-second deadline and a 24 KiB internal DMA reserve.
Starting requires 48 KiB internal free; all allocations/stream/task are cleaned
up on completion/error. Latest status is the most recent check (coefficient
verification may be rerun after the reader test). UI polls small snapshots
through its existing timer; the worker never calls LVGL. No automatic test.

Host synthetic-stream tests cover completion, interruption/restart and short
buffer rejection. Mock worker tests additionally exercise busy admission,
task/allocation failures, memory/time cancellation and verify no SD accesses
from the antenna diagnostic. Physical P4 runtime/touch still needs checking.

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/main -I /private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Src/P533 SportsTracker/test/host/test_hf_directional_antenna.c SportsTracker/main/hf_directional_antenna.c -o /private/tmp/mc_test_hf_directional_antenna
env DYLD_LIBRARY_PATH=/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P533/Linux:/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/P372/Linux /private/tmp/mc_test_hf_directional_antenna '/private/tmp/mc-itu-feasibility-r9UKQU/ITU-R-HF/ITURHFProp/Data/Antenna/T13 Files/216-4_0.t13'
```

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I SportsTracker/main SportsTracker/test/host/test_hf_mode_policy.c SportsTracker/main/hf_mode_policy.c -o /private/tmp/mc_test_hf_mode_policy
/private/tmp/mc_test_hf_mode_policy
```

### Explicit antenna assumptions (batch 50)

`hf_antenna_settings` uses independent NVS namespace `hf_antenna`, key
`inputs_v1`. Existing path/environment blobs are untouched. Defaults are
inactive: both broadside bearings (true degrees, not wire-axis direction),
both generic modeled ground choices and total feedline+mismatch losses must
be entered explicitly. Zero loss is valid but blank is not zero. Soil means
epsilon 13/conductivity 0.005 S/m; PEC is ideal, not measured station ground.

The dedicated scrollable Antenna Assumptions page saves all six inputs
together. Coverage and cell details show them without changing preview curves
or activating predictions. `hf_request_set_antenna_inputs` attaches a validated,
configured copy to an immutable request; invalid input leaves it unchanged.
No production model selection, file lease, gain/loss application or worker
execution is claimed by this stage.

Host ASan/UBSan tests cover all 360 bearings and 201 tenth-dB losses, strict
parsing and unchanged outputs on failure, inactive/malformed blobs, NVS
round trips and read/write/commit failures. The request test covers explicit
attachment and atomic rejection, alongside the existing 192-cell checks.

### Private verified antenna pilot (batch 51)

`hf_pilot_check` resolves exactly 14.1 MHz dipoles at 10 m, independently for
TX/RX. Two fixed descriptors pin the soil/PEC Type 13 exports from batch 48.
No other band/height/type or missing assumptions are substituted. This is a
diagnostic resolver, not a production forecast selector. Antipodal/coincident
or invalid coordinate bearings reject; long-path diagnostic bearings reverse
the independent TX/RX great-circle bearings by 180 degrees.

On-demand `hf_asset_service_check_pilot` shares admission/cancel with existing
HF checks. Inputs copy at admission, never reread from UI/NVS. Priority-1
12 KiB PSRAM-stack worker reads at most 4 KiB per 20 ms SD lease from
`/missioncontrol/hf/antenna-pilot-v1/`, closes/releases before yielding, and
fills a private PSRAM snapshot (largest 219058 bytes). Hash verification,
360-row indexing and gain queries all consume that SAME unchanged memory
buffer through a read-only memory stream. No post-verification SD reopening
or dependence on an earlier diagnostic status. Row/chunk checkpoints enforce
cancellation, 60-second deadline and 24 KiB internal DMA reserve; admission
requires 48 KiB internal free. Workspace is PSRAM, not task stack. Each side's
buffer is released before the next. Both sides must pass before any samples
publish. Every failure releases buffer/stream/hash/job/task and admission.

Explicit loss is subtracted once from directional gain at sample elevations
10/30/60 degrees. These are not actual modeled propagation takeoff angles,
SNR/reliability or live forecasts. UI labels LAST CHECK/captured assumptions
and instructs a recheck after edits; it never applies diagnostics to the chart.
The package is staged locally with provenance/copy instructions, not written
to a connected SD card. Missing/unsupported inputs are safe visible outcomes.

Fresh ASan/UBSan tests validate pinned hashes, independently generated display
cuts/rotations, zero/max-loss boundaries, hash/size rejection, cancellation
during hashing/indexing and restart, immutable requests, busy admission and
all failure cleanup. RX interruption/corruption leaves both sample outputs
unpublished. The pinned desktop reader harness passes 374400 comparisons for
each ground asset; all 25 coefficient hashes still pass the generic verifier.

### Directional query and elevation diagnostic (batch 52)

The same checked stream now supplies every integer elevation 0..90 along the
captured path bearing. Raw peak and first-tie elevation are retained without
clipping; display curves store centi-dB values limited to -120..40 dBi and the
chart visually clips below -20 dBi. They must NEVER become calculation input.
`hf_directional_net_gain` and pair callback query the original indexed Type 13
stream at exact frequency and subtract an explicit bounded loss once. Wrong
frequency, missing stream/index or loss >20 dB rejects with output unchanged.
The adapter does not acquire ownership or prove a hash; callers must retain
the immutable verified bytes and exclusively own the stream for a circuit.

Isolated `test/itu_port` gains optional `hf_gain`/context dispatch. Callback
failure/nonfinite output aborts, no Type 14/isotropic fallback. Simultaneous
isotropic/callback selection rejects before calculation. Default firmware
still excludes this engine; a dispatch hook is not a forecast worker. Eight
synthetic traced circuits preserve 56 exact outputs with the new hook;
physical directional full-circuit reference comparisons remain a gate.
P4 isolated O2 compilation passes with static individual frames <=9232 bytes
and no imported allocating/desktop engine dependency. This is NOT measured
full call-chain stack consumption or permission to use a 12 KiB engine stack.

Pilot UI splits captured inputs/peaks and TX/RX elevation chart. Completion
ID, local timestamp and elapsed time identify the last diagnostic. Fieldwise
relevance matching checks coordinates/path/geometry/ground/rotation/loss on
page entry and check submission (not repeated NVS access in UI polling).
Changed/invalid relevant settings hide old curves and say STALE / RECHECK;
time/hour/mode/power are deliberately irrelevant to an antenna-only sweep.
No automatic prediction, new timer, SD write, package change or silent rerun.
Series update only when a completed check ID changes. Failed/interrupted
checks still publish neither side; buffers/streams/hash/job/task are cleaned.

### Elevation inspector and complete directional comparisons (batch 53)

The verified pilot chart adds a vertical cursor with -5/+5degree, TX PEAK and
RX PEAK controls. Independent peaks select only a displayed elevation, never
a recommended takeoff angle. `hf_pilot_inspector.h` owns a bounded copy of
quantized display samples; no UI control reads SD/NVS/network or runs a solver.
Probe displays 0.01dB-rounded samples, explicitly marking storage floor/cap
as <=-120 / >=40dBi, independent of the chart's -20dBi visual floor.
Controls disable at elevation boundaries and whenever a result is pending,
stale, unsupported, interrupted or failed. Page cleanup resets pointers/state;
the existing service polling timer is reused. No new task, timer or SD files.

Pure host tests cover all91 elevation steps, 0/90boundaries, independent peak
selection, captured-sample ownership, malformed ranges/peaks, stale/failed
load and recovery. The unchanged pilot/worker failure suites still pass.
Separate physical full-circuit host comparisons now pass3072 circuits/73800
native output comparisons using both pinned soil/PEC assets; details and
fixed tolerance are in HF_PHYSICAL_ANTENNAS.md. Existing24576 isotropic and
512 compact-antenna circuits still pass602112 bit-exact output comparisons.
P4 isolated compilation now includes the directional query/index sources.
None of these checks enables predictions or establishes a production worker
lease, measured real-world antenna calibration or on-panel engine timing.

### Retained owners and P4 directional validation (batch 54)

`hf_directional_snapshot` retains a verified memory stream and indexed pattern
until explicit close. The caller owns immutable bytes and descriptor for its
whole lifetime; it cannot replace an open owner. Hash/index/query consume the
same private bytes, not an earlier verified/reopened SD file. Independent TX
and RX owners can survive together, including when using the same asset.
This does not reserve SD, select presets or provide monthly coefficient data.

New development-only HFP4DX01 fixture records eight fixed14.1MHz reference
circuits with real soil/PEC dipoles and explicit orientation/loss. Its virtual
map contains only1580 actually accessed blocks; unknown input fails closed.
It is NOT a general map file or user-prediction source. Existing isotropic
fixture remains HFP4FX01. Host tests compare56 native outputs and abort/restart
at three checkpoints. Long-path temporary hour is restored even after abort,
so the retry does not drift away from its immutable input hour.

Explicit CMake options `MC_HF_DIAGNOSTIC=ON` and
`MC_HF_DIRECTIONAL_DIAGNOSTIC=ON` select a one-shot P4 test90s after startup.
Both options defaultOFF; turning off diagnostics requires bothOFF. Test uses
fixed reference inputs, never saved station assumptions or UI forecast cells.
Priority1/48KiB PSRAM-stack worker retains BOTH private verified antenna
streams, yields on control-point and gain callbacks, checks memory/deadlines,
and shares existing HF admission. Busy checks skip. Read-only SD copies use
4KiB chunks/20ms leases; all streams/buffers/claims/tasks release on exit.
Engine Validation page under HF Settings provides progress, runtime, stack
headroom and Cancel using existing polling. Closing it leaves the test running.
Batch54 hardware run passed8/8 at worst absolute1.7053e-13, max2896ms/circuit,
minimum36020 unused stack bytes of49152.180-second capture had no later reboot
and user confirms responsiveness. These measurements apply only to this fixed
profile, not full production inputs. Production forecasts remainOFF.

Batch55 combines deliberate interruption at checkpoints1/32/128 with two
successive8-case sweeps on the same retained owners/workspace. Engine Validation
reports16 reference cases plus3 abort probes; only complete agreement passes.
Host worker mock suite now covers16 admission/cancellation/SD/timeout/allocation
scenarios under ASan/UBSan, with complete resource release and one-shot start.
Mock time and stack values do not measure the panel. Reproduce from SportsTracker:

```sh
sh test/host/run_hf_diagnostic_worker.sh /absolute/path/to/antenna-pilot-v1
```

Combined image successfully flashed (ELF67268c3d2f44ce63). Operator cancellation
after11 passed cases stopped/released the worker without reboot. A subsequent
uninterrupted run passed all3 abort probes and16 reference cases, worst absolute
1.7053e-13, max2355ms/circuit, minimum36004 unused stack bytes. These are fixed
diagnostic-profile measurements, not a general live-model admission guarantee.
Both-OFF build remains byte-identical to batch54 and is archived separately;
that batch used the opt-in combined diagnostic image. Subsequent normal builds
have both optionsOFF, so the reference worker does not run at everyday startup.

### Private monthly coefficient ownership (batch57)

`hf_coeff_snapshot` owns three memory streams, a bound map cache and parsed
noise/variability arrays. Caller exclusively owns immutable buffers throughout
the lifetime; close invalidates all views BEFORE those buffers are freed.
Only the pinned catalog and explicit month1..12 are accepted. Exact size and
SHA checks consume the same bytes subsequently read by the model readers.
No earlier SD verification is treated as a lease. An open owner cannot be
overwritten; failure closes all streams and invalidates partial parser state.
Checked noise/variability readers add bounded cancellation/yield checkpoints;
legacy APIs delegate with no callback and preserve mathematical data.

On-demand HF Settings → Check Monthly Snapshot shares existing HF admission,
copies current UTC month's map/noise/variation in4KiB SD leases, and releases
SD before every yield. Priority1/12KiB PSRAM-stack task reserves48KiB internal,
a largest-map allocation plus1MiB margin, and protects24KiB internal DMA at
checkpoints.180s deadline, Cancel, missing/changed/corrupt storage, allocation
and parsing failure all release streams/buffers/task/admission. Progress covers
copy then private hash/parse. A fixed0N0E/12UTC/SSN80 interpolation samples the
verified map; it is a DIAGNOSTIC, not a station forecast. No predictions, saved
settings, network requests, model downloads or SD writes.

Host ASan/UBSan tests cover all12 months, legacy-reader byte agreement, each
file's corruption, hash/noise/variation interruption, size/month rejection,
overwrite protection, close/restart and invalidated caches. Shared worker
suite adds nominal/cancel/partial-copy/low-memory/deadline/allocation/task
paths. Reproduce the owner test from SportsTracker:

```sh
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -fsanitize=address,undefined -I main test/host/test_hf_coeff_snapshot.c main/hf_coeff_snapshot.c main/hf_asset_verifier.c main/hf_ionosphere.c main/hf_noise_data.c main/hf_variability.c -o /private/tmp/mc_test_hf_coeff_snapshot
/private/tmp/mc_test_hf_coeff_snapshot build/hf-assets-v1
```

This establishes the reusable monthly owner, not a production forecast worker.
Next integration must retain it alongside both antenna owners for calculation,
admit their combined memory, generation-tag outputs and discard stale results.
Complete input/model coverage and on-panel runtime validation remain gates.
Normal batch57 firmware flashed successfully (ELF184f02a0e1c18614). On-panel
October private snapshot check passed all3 files and fixed map query in26403ms,
then released all owners. A prior cancelled check released storage after2117ms.
This validates monthly loading only, NOT a full live-model calculation. Fresh
noise reader comparisons match39168 coefficients and69120 official calculations
bit-for-bit. Both development engine options remainOFF.

### Combined real-data development gate (October 11, batch58)

`MC_HF_REAL_DATA_DIAGNOSTIC` is default OFF and requires both existing engine
and directional diagnostic options. It substitutes privately copied, SHA-verified
October map/noise/variation owners for the fixture model views, retains both
soil/PEC antenna owners, and runs three interruption probes plus two eight-case
reference sweeps on one workspace. The fixture supplies fixed inputs and expected
values only; missing or corrupt SD data never falls back to fixture model reads.
Admission includes all five buffers, workspace, stack and a 1MiB PSRAM margin.
The coefficient stage has a 180s deadline; antenna loading and individual
calculations keep the 20s bound and 24KiB internal-DMA reserve. All storage,
streams, task and shared admission are released on every exit. This is a fixed
October/14.1MHz diagnostic, not the saved station's forecast.

Host ASan/UBSan worker suites pass 16 fixture-mode and 18 real-data scenarios,
including missing/corrupt coefficients, retained-owner allocation failures,
cancellation, deadline, admission, reserve and SD timeout. Mock timing/stack
are not P4 performance evidence. Run the real-data suite from SportsTracker:

```sh
sh test/host/run_hf_diagnostic_worker.sh "$PWD/build/hf-private-pilot-aMjh0y/antenna-pilot-v1" "$PWD/build/hf-assets-v1"
```

The on-demand monthly button now scrolls its progress/Cancel row into view.
Production predictions remain OFF. Next work must use an immutable actual
station request, admit only supported model combinations, and generation-tag
results so stale work cannot publish after settings changes. General runtime
coverage and digital operational policy remain gates.

P4 combined gate passed16/16 and all3 interruptions using real private model
views; max circuit2607ms, minimum unused stack35988/49152bytes, worst reference
error1.70530257e-13. All storage released after completion. User confirms
stable responsive navigation. Coefficient loading/verification took48.7s,
so this does not justify doing repeated SD/model work on the UI thread or
predicting arbitrary inputs synchronously. Cached immutable owners, bounded
background scheduling and stale-result rejection are still required.

### Saved station single-cell development worker (batch59, October 12)

Default-OFF `MC_HF_STATION_PROBE` adds an on-demand Saved Cell Check in HF
Settings. It is separate from the fixed reference startup checks: no automatic
startup model run, no chart publication, no saved-setting edits. UI prepares an
immutable 20m/current-UTC-hour request from existing station grid/ZIP coordinates,
destination, power, month, mode, explicit environment and antenna assumptions.
Worker reads no NVS/UI objects. Only exact 14.1MHz, 10m-high dipoles with validated
soil/PEC assets and SSB/CW analog SNR planning are admitted. SSN0 remains saved
but is rejected here because P533 ValidatePath requires SSN>=1; it is never
clamped. Digital decoder/dispersion policy and other antenna assets remain pending.

Pure hf_cell_plan validates and semantically compares all request inputs; the
isolated hf_request_bridge maps UTC month1..12 to engine0..11, degrees to native
radians, watts to dB-kW, and SSB/CW bandwidth/SNR policy without replacing owned
model views. CW uses ANALOG SNR-only planning, not the DIGITAL waveform branch.
Failure leaves path unchanged. Both native and port agree across3072 saved-policy
circuits/73800 values/all12months, four noise classes, both modes/directions,
four geometries and four soil/PEC/rotation/loss profiles: max error1.56e-13 under
absolute1e-8 tolerance. Pure ASan/UBSan test covers2304 mappings, owner preservation,
atomic rejection and input changes. No additional libraries were added.

Read-only worker reuses monthly/antenna owners and shared HF admission. It checks
combined workspace/buffer/stack memory with1MiB margin, uses48KiB PSRAM stack at
priority1,4KiB SD reads/20ms acquisition/yield and24KiB internal-DMA reserve.
Monthly copy/hash/parse has180s deadline; each antenna and circuit has20s budget.
Only finite successful output reaches the development result: distance, basic
MUF, median SNR, receiver power and SNR-only BCR. These are modeled planning
metrics, not live propagation observations. All owners close before freeing
buffers; claim/task release precedes a retry.

Each start gets a monotonically increasing generation. Cancel/invalidation is
checked during loading/calculation and at final publication. Saving HF path,
environment, antenna assumptions, station grid or changing ZIP invalidates old
results. Visible page also compares current inputs/month against the result;
STALE hides values. A newer generation cannot start until the old worker cleans
up, and an invalidated generation cannot republish progress or a completed result.
Host ASan/UBSan worker suite covers21 scenarios, including original caller mutation
after queueing, invalidation queued/loading/calculating/at final publication,
late cancellation, retry, missing/corrupt data, allocation/task/admission/memory,
deadline and SD timeout. Host clocks/stack are mocks, not P4 performance proof.

```sh
sh test/host/run_hf_cell_probe.sh "$PWD/build/hf-private-pilot-aMjh0y/antenna-pilot-v1" "$PWD/build/hf-assets-v1"
```

Production forecast chart remains disabled. User-request runtime/stack/touch
coverage, additional supported antenna models, and scheduling/caching many cells
without repeatedly reloading SD are still gates before chart publication.

Batch60 retains successful private verified model snapshots for at most120 idle
seconds, not prior numeric answers. Month, exact TX/RX assets and rotations
must match; fresh power, mode, hour, noise, SSN, path and losses are rebound for
every calculation. Settings invalidation expires the cache immediately even
if a new worker starts before cleanup runs. Cancellation/failure cannot retain
owners. A priority1/4KiB PSRAM reaper checks every250ms and frees idle owners on
expiry or internal-DMA<32KiB / PSRAM<2MiB pressure. Worker admission/checkpoints
remain mandatory on cache hits. Cleanup-task creation failure releases all
owners in the worker. Shared HF admission is not held while the cache is idle.
The32 host scenarios additionally cover warm mode/hour/power, cache expiry,
asset/rotation mismatch, invalidation races, warm cancel/stale and reaper failure.
Run now explains unsupported FT8/digital inputs rather than silently disabling.

Offline extension:34 scenarios now include16 paired cached/fresh computations
(80 metric comparisons within1e-9). All four noise classes, SSB/CW, power, hour,
year, SSN, losses and destination changes must yield the same result as a fresh
model load with unchanged allocation count and no extra SD leases on cache hits.
A temporary-fixture-removal case verifies copied snapshots have no dependency
on source files; invalidation frees them and the subsequent missing-file load
fails, rather than publishing an old result. These are host correctness/resource
tests, not device latency or touch-response measurements.

Batch61 adds an on-demand six-cell UTC00/04/08/12/16/20 check using the same
immutable saved month/path and privately verified owners. Public progress and
failed/stale/cancelled results contain no partial predictions; only all-six
success publishes the sample array. Per-cell20s deadline and yielding/memory
checks remain.38 host scenarios now compare each batch cell to a fresh single
and exercise cancellation/staleness/deadline on cell3. This does not enable
the production forecast chart or broaden supported bands/antennas/modes.

Batch62 expands the development batch to all24 UTC hours, with90s aggregate
calculation budget as well as20s per cell.42 scenarios include independent
fresh comparisons of all24 hours for both SSB and CW, and interrupted cell23
(no partial day).
Separate full-day preview plots SNR-only BCR and supports hour selection;
invalid inputs/results hide it. Main forecast publication stays disabled.

Batch63 makes the same experimental 20m day accessible from the main forecast
page when MC_HF_STATION_PROBE is ON. It reuses the worker/snapshot unchanged:
manual Calculate/Cancel only, no page-entry/startup job, exact supported inputs,
all24-or-none publication and current semantic-input matching. Default-OFF
retains the matrix. This is not full multi-band or digital-mode enablement.
The42 host scenarios pass again; main-page controls require device confirmation.
