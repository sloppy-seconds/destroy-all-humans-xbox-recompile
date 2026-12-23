#!/usr/bin/env bash
# Run the wasm build of the game (tools/wasm_boot_build.sh) headless in node, on a
# route, as tools/verify_readable.sh runs the native build: the same variables,
# a scratch copy of the player's saves (never the real ones), the disc folder.
#   tools/wasm_boot_run.sh <outdir> [seconds] [route] -- log in <outdir>/log
# NATIVE=1 runs build/dah_recomp instead, with the same variables: the reference.
set -u
cd "$(dirname "$0")/.."
OUT=${1:?outdir}; SECS=${2:-300}; ROUTE=${3:-tools/routes/farm_from_title.txt}
rm -rf "$OUT" "$OUT.saves"; mkdir -p "$OUT"
cp -r ~/.local/share/SloppySeconds/DestroyAllHumans/saves "$OUT.saves"
env -u WAYLAND_DISPLAY -u DISPLAY RECOMP_HEADLESS=1 DAH_GPU_NOWIN=1 \
    RECOMP_MISSING_FILES=1 DAH_INTRO=0 DAH_ROUTE="$ROUTE" \
    DAH_GAME_DISC="$PWD/game_files" DAH_SAVE_DIR="$(realpath "$OUT.saves")" ${EXTRA_ENV:-} \
    timeout "$SECS" $( [ "${NATIVE:-0}" = 1 ] && echo ./build/dah_recomp || echo node build/wasm-boot/dah.js ) \
    > "$OUT/log" 2>&1
echo "exit $? after ${SECS}s; route $(grep -oE '\[ROUTE\] loop +[0-9]+' "$OUT/log" | tail -1); Warning lines: $(grep -c 'Warning:' "$OUT/log")"
