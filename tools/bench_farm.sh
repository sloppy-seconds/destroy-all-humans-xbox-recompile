#!/usr/bin/env bash
# Frame-rate benchmark for the farm, measured under play.sh's conditions.
#
# Why not run_newgame.sh: it pulses START forever (the pause menu strobes, so it measures
# the menu over the level) and dumps a ~900 KB bitmap every flip. play.sh's 5 Enters are
# not enough either: they stop at the hangar, which needs A ("INVADE!") and A again
# (Turnipseed Farm). This uses run_farm.sh's scripted path (DAH_KEYS: Enter x3 for
# title / LOAD GAME / save, then z = A repeatedly) with play.sh's environment and no
# RECOMP_FB_DUMP. The A presses run to 120 s because real back-pressure makes the menus
# slower than when run_farm.sh's timings were set. The score line says whether the farm
# packages were opened: a run that did not reach the farm is not a farm measurement.
#
# Score: flips between T0 and T1 seconds after launch, divided by (T1-T0). Boot, menu and
# level load are excluded by T0. Compare builds only at the same T0/T1, and repeat: one run
# is not a measurement.
#
# Throughput, not game speed: flip pacing (on by default in main.c since 12-05, which
# holds the game to its 30 fps) is off here unless PACING=1.
#
# Usage: tools/bench_farm.sh outdir [T0=150] [T1=270]
set -u
OUT=${1:?outdir}; T0=${2:-150}; T1=${3:-270}
PROJ=$(cd "$(dirname "$0")/.." && pwd)
rm -rf "$OUT"; mkdir -p "$OUT"; cd "$PROJ" || exit 1
pkill -x dah_recomp 2>/dev/null; sleep 1
K="enter@15000-15200,enter@25000-25200,enter@35000-35200"
for t in $(seq 45 5 120); do K="$K,z@${t}000-${t}300"; done

# Headless, GPU-drawn, no window. Measured 12-04, in this script's unit (flips/s):
# ~7.3 in a desktop window against ~25.5 headless -- the compositor throttles a
# window nobody is looking at. RECOMP_VBLANK=immediate vs default made no
# difference headless. NB the log's own "N fps" line is a different measure
# (about half this number); compare like with like. WINDOW=1 for the old
# windowed measurement.
if [ "${WINDOW:-0}" = 1 ]; then
  DISP="XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 SDL_VIDEODRIVER=wayland"
else
  DISP="-u WAYLAND_DISPLAY -u DISPLAY RECOMP_HEADLESS=1 DAH_GPU_NOWIN=1"
fi
# shellcheck disable=SC2086
env $DISP SDL_ASSERT=ignore \
  DAH_GPU_SDL3=1 DAH_GPU_DRAW=${GPU_DRAW:-1} RECOMP_FLIP_PACING=${PACING:-0} \
  RECOMP_MISSING_FILES=1 DAH_KEYS="$K" ${EXTRA_ENV:-} \
  DAH_INTRO=0 ./build/dah_recomp >"$OUT/log" 2>&1 </dev/null &
PID=$!
flips() { grep -oE 'fps \(([0-9]+) flips\)' "$OUT/log" | tail -1 | grep -oE '[0-9]+ flips' | cut -d' ' -f1; }
start=$(date +%s)
until [ $(( $(date +%s) - start )) -ge "$T0" ] || ! kill -0 $PID 2>/dev/null; do sleep 1; done
f0=$(flips)
until [ $(( $(date +%s) - start )) -ge "$T1" ] || ! kill -0 $PID 2>/dev/null; do sleep 1; done
f1=$(flips); alive=$(kill -0 $PID 2>/dev/null && echo yes || echo NO)
kill $PID 2>/dev/null; wait $PID 2>/dev/null; rc=$?
# A process that died on its own (not our SIGTERM, 143) is a crash: say so, with where.
if [ "$alive" = NO ]; then
  echo "CRASHED rc=$rc -- last fatal fault:" | tee -a "$OUT/score"
  n=$(grep -nE '^\[CRASH\] signal' "$OUT/log" | tail -1 | cut -d: -f1)
  [ -n "$n" ] && sed -n "${n},$((n+3))p;$((n+8)),$((n+14))p" "$OUT/log" | tee -a "$OUT/score"
fi
farm=$(grep -ci 'sites.farm' "$OUT/log")
echo "farm_refs=$farm flips@${T0}s=${f0:-?} flips@${T1}s=${f1:-?} alive=$alive" \
     "fps=$(awk -v a="${f0:-0}" -v b="${f1:-0}" -v d=$((T1-T0)) 'BEGIN{printf "%.2f",(b-a)/d}')" \
  | tee "$OUT/score"
