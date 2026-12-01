#!/usr/bin/env bash
# Reproduce "start a new game" headlessly and report where it stops.
#
# Enter clears PRESS START, the next Enter selects the highlighted NEW GAME.
# This is the entry point for the first-mission work; docs/newgame-plan.md is the
# running analysis.
#
# Rasterizes on the CPU (DAH_GPU_SDL3=1 without DAH_GPU_DRAW) -- see AGENTS.md
# "Which rasterizer, and why it matters". Never RECOMP_VBLANK=paced here: it
# freezes flips at 0.00 fps through Wayland occlusion.
#
# Usage: tools/run_newgame.sh [outdir] [seconds]
set -u
OUT=${1:-/var/tmp/newgame}
SECS=${2:-90}
PROJ=$(cd "$(dirname "$0")/.." && pwd)
rm -rf "$OUT"; mkdir -p "$OUT"

cd "$PROJ" || exit 1
pkill -x dah_recomp 2>/dev/null; sleep 1

timeout "$SECS" env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 \
  RECOMP_HEADLESS=1 RECOMP_VBLANK=immediate \
  RECOMP_KEY_PRESS="0x0D:2:14" \
  RECOMP_FB_DUMP="$OUT/f" RECOMP_SELF_PROFILE=20000 ${EXTRA_ENV:-} \
  ./build/dah_recomp >"$OUT/log" 2>&1 </dev/null
echo "exit=$?"

# PROGRESS METRIC: use the flip count below, NOT the number of .bmp dumps.
# A run that dies early can still dump 2 frames, and a run that gets far into the
# level can also dump only 2 -- the dump count is not a measure of how far the game
# got. Measured: a baseline run died at ~2 frames of dumps while a patched run
# reached 547 flips, both reporting "dumps: 2". Flips are the real signal.
echo "last: $(grep -oE '[0-9.]+ fps \([0-9]+ flips\)' "$OUT/log" | tail -1)"
echo "farm refs: $(grep -ci 'sites.farm' "$OUT/log")"
echo "crash lines:"
grep -E "^\[CRASH\]|Unhandled exception" "$OUT/log" \
  | grep -v "attributed to MMIO" | head -4 | cut -c1-110
echo "dumps: $(ls "$OUT"/*.bmp 2>/dev/null | wc -l)"
