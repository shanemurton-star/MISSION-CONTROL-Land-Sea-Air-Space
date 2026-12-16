#!/bin/sh
# Build only: never opens a serial port or flashes a panel.
set -eu
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$project_dir"
if [ -z "${IDF_PATH:-}" ] || ! command -v idf.py >/dev/null 2>&1; then
    echo 'Activate the installed ESP-IDF 6.1 environment first.' >&2
    exit 1
fi
case "$(idf.py --version)" in
    *'v6.1'*|*' 6.1'*) ;;
    *) echo 'This source baseline requires ESP-IDF 6.1; see docs/DEVELOPMENT.md.' >&2; exit 1 ;;
esac
build_dir=${LSAS_BUILD_DIR:-build}
config_file=${LSAS_SDKCONFIG:-sdkconfig}
exec idf.py -B "$build_dir" \
    -D "SDKCONFIG=$config_file" \
    -D "SDKCONFIG_DEFAULTS=$project_dir/sdkconfig.defaults;$project_dir/sdkconfig.defaults.panel" \
    -D MC_DISPLAY_DIRECT_TRIAL=ON \
    -D MC_POTA_CONNECTION_PROBE=OFF build
