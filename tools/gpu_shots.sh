#!/usr/bin/env bash
#
# Run the farm path on the GPU renderer and take desktop screenshots at fixed
# times, for eyeballing renderer changes (DAH_GPU_DUMP writes black frames,
# docs/gpu-audit.md finding 4, so the desktop capture is the only picture).
#
#   tools/gpu_shots.sh <outdir> [seconds...]      default: 40 150 200
#
# Same key path as tools/bench_farm.sh. Extra environment: EXTRA_ENV="A=1 B=2".
# WRAP="cmd --" prefixes the binary (e.g. perf record ... --).
# GPU_DRAW=0 renders with the CPU rasteriser instead (the reference picture).
# Runs from the project root (the binary opens game_files/ relative to cwd).
# Times are measured from launch, not from any file's mtime.
set -u
cd "$(dirname "$0")/.."
OUT=${1:?outdir}; shift
TIMES=${*:-40 150 200}
rm -rf "$OUT"; mkdir -p "$OUT"

K="enter@15000-15200,enter@25000-25200,enter@35000-35200"
for t in $(seq 45 5 120); do K="$K,z@${t}000-${t}300"; done

# shellcheck disable=SC2086
env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 DAH_GPU_SDL3=1 DAH_GPU_DRAW=${GPU_DRAW:-1} RECOMP_VBLANK=immediate RECOMP_MISSING_FILES=1 \
    DAH_KEYS="$K" ${EXTRA_ENV:-} DAH_INTRO=0 ${WRAP:-} ./build/dah_recomp > "$OUT/log" 2>&1 &
P=$!
T0=$(date +%s)

for t in $TIMES; do
    while [ $(( $(date +%s) - T0 )) -lt "$t" ]; do
        kill -0 $P 2>/dev/null || { echo "game exited early (see $OUT/log)"; exit 1; }
        sleep 1
    done
    env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
        spectacle -b -n -o "$OUT/shot$t.png"
done
sleep 3        # spectacle -b writes asynchronously
kill $P 2>/dev/null; wait $P 2>/dev/null
echo "shots: $(ls "$OUT"/shot*.png 2>/dev/null | wc -l)  rt_refusals=$(grep -c 'out of render target' "$OUT/log")  last: $(grep -oE '[0-9.]+ fps \([0-9]+ flips\)' "$OUT/log" | tail -1)"
