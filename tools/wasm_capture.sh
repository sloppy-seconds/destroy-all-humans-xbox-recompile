#!/usr/bin/env bash
# Capture one guest routine's calls in the live game under gdb (tools/wasm/capture.py),
# on a route, with scratch saves (the user's saves are runtime input only).
#   tools/wasm_capture.sh <out dir> <lifted symbol> <hits,...> [route] [timeout s]
# Example: tools/wasm_capture.sh /var/tmp/dah-wasm/cap sub_0012B2F0 1500,4000
set -eu
cd "$(dirname "$0")/.."
O=$1; FN=$2; HITS=$3; ROUTE=${4:-tools/routes/farm_jetpack_steer.txt}; SECS=${5:-500}
rm -rf "$O" "$O.saves"; mkdir -p "$O"
cp -r ~/.local/share/SloppySeconds/DestroyAllHumans/saves "$O.saves"
env -u WAYLAND_DISPLAY -u DISPLAY CAP_FN="$FN" CAP_HITS="$HITS" CAP_OUT="$O" DAH_SAVE_DIR="$O.saves" \
  RECOMP_HEADLESS=1 DAH_GPU_NOWIN=1 DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 RECOMP_MISSING_FILES=1 \
  DAH_INTRO=0 DAH_ROUTE="$ROUTE" timeout "$SECS" \
  gdb -q --batch -x tools/wasm/capture.py --args ./build/dah_recomp > "$O/gdb.log" 2>&1 </dev/null || true
grep -E "ALIAS|CAPTURED|Traceback|Error" "$O/gdb.log"
