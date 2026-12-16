#!/bin/sh
# Host-only real-data saved-cell worker, no panel or SD writes.
set -eu
: "${1:?Absolute antenna folder required}" "${2:?Absolute coefficient folder required}"
test_binary=$(mktemp /private/tmp/mc-hf-cell-test-XXXXXX)
trap 'rm -f "$test_binary"' EXIT
env DEVELOPER_DIR=/Library/Developer/CommandLineTools clang -std=gnu11 -O2 \
    -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -fsanitize=address,undefined \
    -I test/host/hf_service -I test/host -I test/itu_port -I main \
    test/host/test_hf_cell_probe.c test/itu_port/*.c main/hf_cell_probe.c main/hf_cell_plan.c \
    main/hf_request.c main/hf_mode_policy.c main/hf_ionosphere.c main/hf_noise_data.c main/hf_variability.c \
    main/hf_antenna.c main/hf_pilot_check.c main/hf_directional_query.c main/hf_directional_snapshot.c \
    main/hf_directional_antenna.c main/hf_antenna_model.c main/hf_asset_verifier.c main/hf_coeff_snapshot.c \
    -o "$test_binary"
for scenario in nominal restart inputchange queuedcancel queuedstale loadcancel loadstale runcancel runstale finishcancel finishstale \
    memory reserve busy task missing corrupt allocation deadline rundeadline sdtimeout \
    expired pressure rotation month warmcancel warmstale reapertask idleexpiry invalidrestart warmmode warmhour parity sdremoved \
    batch batchcw batchcancel batchstale batchdeadline batchlatecancel batchlatestale batchbudget
do
    "$test_binary" "$scenario" "$@"
done
