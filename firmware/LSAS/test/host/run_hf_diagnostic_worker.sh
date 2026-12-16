#!/bin/sh
# macOS host-only ASan/UBSan suite. Invoke from SportsTracker with an absolute
# directory containing both pinned .t13 files; never reads or changes panel SD.
set -eu
: "${1:?Supply the absolute pinned antenna-pilot-v1 directory}"
test_binary=$(mktemp /private/tmp/mc-hf-worker-test-XXXXXX)
trap 'rm -f "$test_binary"' EXIT
real_data_flag=""
if [ "$#" -eq 2 ]; then real_data_flag="-DMC_HF_REAL_DATA_DIAGNOSTIC=1"; fi
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -O2 \
    -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations \
    -fsanitize=address,undefined -DMC_HF_DIAGNOSTIC=1 -DMC_HF_DIRECTIONAL_DIAGNOSTIC=1 $real_data_flag \
    -I test/host/hf_service -I test/host -I test/itu_port -I main \
    test/host/test_hf_diagnostic_worker.c test/host/hf_directional_fixture.S test/itu_port/*.c \
    main/hf_diagnostic.c main/hf_ionosphere.c main/hf_noise_data.c main/hf_variability.c \
    main/hf_antenna.c main/hf_pilot_check.c main/hf_directional_query.c \
    main/hf_directional_snapshot.c main/hf_directional_antenna.c main/hf_antenna_model.c \
    main/hf_asset_verifier.c main/hf_coeff_snapshot.c main/hf_cell_plan.c main/hf_request.c main/hf_mode_policy.c -o "$test_binary"
for scenario in nominal queuedcancel loadcancel indexcancel runcancel repeatcancel \
    memory busy task missing corrupt allocation deadline rundeadline reserve sdtimeout
do
    "$test_binary" "$scenario" "$@"
done
if [ "$#" -eq 2 ]; then
    "$test_binary" coeffmissing "$@"
    "$test_binary" coeffcorrupt "$@"
fi
