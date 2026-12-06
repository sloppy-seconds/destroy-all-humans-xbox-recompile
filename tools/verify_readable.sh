#!/usr/bin/env bash
# Headless shadow-mode verification run on a route (docs/routines/README.md).
#   tools/verify_readable.sh <outdir> [seconds=300] [route=tools/routes/farm_from_title.txt]
# Extra environment via EXTRA_ENV="DAH_READABLE_BREAK=0x... DAH_READABLE=on".
set -u
cd "$(dirname "$0")/.."
OUT=${1:?outdir}; SECS=${2:-300}; ROUTE=${3:-tools/routes/farm_from_title.txt}
rm -rf "$OUT"; mkdir -p "$OUT"
# shellcheck disable=SC2086
env -u WAYLAND_DISPLAY -u DISPLAY RECOMP_HEADLESS=1 DAH_GPU_NOWIN=1 \
    DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 RECOMP_MISSING_FILES=1 DAH_INTRO=0 \
    DAH_ROUTE="$ROUTE" DAH_SHOT_DIR="$OUT" DAH_SHOT_LOOP=3571,6000 \
    DAH_COVERAGE="$OUT/coverage.tsv" DAH_READABLE=shadow ${EXTRA_ENV:-} \
    timeout "$SECS" ./build/dah_recomp > "$OUT/log" 2>&1
echo "exit $? after ${SECS}s; mismatches: $(grep -c 'MISMATCH' "$OUT/log"); Warning lines: $(grep -c 'Warning:' "$OUT/log")"
# last periodic summary per routine (a timeout kill skips the at-exit one)
grep '\[READABLE\] summary' "$OUT/log" | awk '{last[$4] = $0} END {for (k in last) print last[k]}' | sort -k4
