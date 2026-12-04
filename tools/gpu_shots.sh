#!/usr/bin/env bash
#
# Run the farm path on the GPU renderer, headless, and save screenshots at
# fixed times. The game writes them itself (DAH_SHOT_DIR / DAH_SHOT_AT,
# src/dah_gpu_sdl3.c), out of the frame it is about to present, so no desktop,
# compositor, focus or awake screen is involved.
#
#   tools/gpu_shots.sh <outdir> [seconds...]      default: 40 150 200
#
# Same key path as tools/bench_farm.sh. Extra environment: EXTRA_ENV="A=1 B=2".
# EXTRA_KEYS="z@160000-160150,z@160350-163000" adds scripted keys (DAH_KEYS
# syntax, ms from start) after the farm path -- that one is a jump then a
# held A, i.e. the jetpack.
# WRAP="cmd --" prefixes the binary (e.g. perf record ... --).
# GPU_DRAW=0 renders with the CPU rasteriser instead (the reference picture).
# WINDOW=1 opens the window on the desktop as well (needs Wayland).
# Runs from the project root (the binary opens game_files/ relative to cwd).
set -u
cd "$(dirname "$0")/.."
OUT=${1:?outdir}; shift
TIMES=${*:-40 150 200}
rm -rf "$OUT"; mkdir -p "$OUT"

K="enter@15000-15200,enter@25000-25200,enter@35000-35200"
for t in $(seq 45 5 120); do K="$K,z@${t}000-${t}300"; done
[ -n "${EXTRA_KEYS:-}" ] && K="$K,$EXTRA_KEYS"
LAST=0; AT=""
for t in $TIMES; do AT="${AT:+$AT,}$t"; [ "${t%.*}" -gt "$LAST" ] && LAST=${t%.*}; done

if [ "${WINDOW:-0}" = 1 ]; then
    DISP="XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1"
else
    DISP="-u WAYLAND_DISPLAY -u DISPLAY RECOMP_HEADLESS=1 DAH_GPU_NOWIN=1"
fi

# shellcheck disable=SC2086
env $DISP DAH_GPU_SDL3=1 DAH_GPU_DRAW=${GPU_DRAW:-1} RECOMP_MISSING_FILES=1 \
    DAH_KEYS="$K" DAH_SHOT_DIR="$OUT" DAH_SHOT_AT="$AT" ${EXTRA_ENV:-} \
    DAH_INTRO=0 ${WRAP:-} ./build/dah_recomp > "$OUT/log" 2>&1 &
P=$!
T0=$(date +%s)
# Done once the last shot is written (or a few seconds past its time, in case
# no frame was flipped after it).
until [ -s "$OUT/shot$LAST.png" ] || [ $(( $(date +%s) - T0 )) -gt $((LAST + 20)) ]; do
    kill -0 $P 2>/dev/null || { echo "game exited early (see $OUT/log)"; break; }
    sleep 1
done
sleep 1
kill $P 2>/dev/null; wait $P 2>/dev/null
echo "shots: $(ls "$OUT"/shot*.png 2>/dev/null | wc -l)  rt_refusals=$(grep -c 'out of render target' "$OUT/log")  last: $(grep -oE '[0-9.]+ fps \([0-9]+ flips\)' "$OUT/log" | tail -1)"
