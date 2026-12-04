#!/bin/sh
set -eu

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_root"
mode=${1:-}
case "$mode" in
    "") ;;
    release|performance|diagnostic|stages) ;;
    *) printf '%s\n' "Usage: $0 [release|performance|diagnostic|stages]" >&2; exit 2 ;;
esac

build_dir="$repo_root/firmware/build-metalio4plus"
sdkconfig="$build_dir/sdkconfig"
if [ -n "$mode" ]; then
    build_dir="$repo_root/build/firmware-metalio4plus-$mode"
    sdkconfig="$build_dir/sdkconfig"
fi

if [ -n "${IDF_PATH:-}" ] && [ -f "$IDF_PATH/tools/idf.py" ]; then
    PATH="$IDF_PATH/tools:$PATH"
    export PATH
fi

if ! command -v idf.py >/dev/null 2>&1; then
    printf '%s\n' "Activate an ESP-IDF 6.1 environment first (idf.py not found in PATH)." >&2
    exit 1
fi

defaults="$repo_root/firmware/board_metalio_e_ink4_plus/sdkconfig.defaults"
if [ -n "$mode" ]; then
    defaults="$defaults;$repo_root/firmware/configs/$mode.defaults"
fi

idf.py -C firmware -B "$build_dir" \
    -D "PICO_PAGE_BOARD=metalio_e_ink4_plus" \
    -D "SDKCONFIG=$sdkconfig" \
    -D "SDKCONFIG_DEFAULTS=$defaults" \
    reconfigure build
