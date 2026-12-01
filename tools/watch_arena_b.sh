#!/usr/bin/env bash
# Watch who writes the 3 MB bitmap arena's base field (guest 0x0025F3F0+8).
#
# Same key sequence and rasterizer as tools/run_newgame.sh, but under gdb with a
# value-filtered hardware watchpoint, so it is far slower: the timeout is generous
# and the frame dump / self-profiler are dropped to keep the run lean. The write we
# want happens during level setup, long before the first mission frame.
#
# Usage: tools/watch_arena_b.sh [outdir] [seconds] [gdb-script]
#
# The third argument selects the gdb script (default tools/gdb/watch_arena_b.gdb, the arena-B
# base watchpoint). tools/gdb/watch_ctor_stacks.gdb is the other consumer: it prints a full
# C backtrace for each of the five arena constructions.
set -u
OUT=${1:-/var/tmp/ab}
SECS=${2:-900}
SCRIPT=${3:-tools/gdb/watch_arena_b.gdb}
PROJ=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$OUT"

cd "$PROJ" || exit 1
pkill -x dah_recomp 2>/dev/null; sleep 1

timeout "$SECS" env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 \
  RECOMP_HEADLESS=1 RECOMP_VBLANK=immediate ${EXTRA_ENV:-} \
  RECOMP_KEY_PRESS="0x0D:2:14" \
  gdb -batch -x "$SCRIPT" --args ./build/dah_recomp \
  >"$OUT/gdb.log" 2>&1 </dev/null
echo "exit=$?"
echo "--- gdb result (script: $SCRIPT):"
grep -E '^\[AB\]|^\[RW\]|^\[DB\]|^\[SA\]|^\[OBJ\]|^\[ARB|^\[F4B8\]|^\[HB\]|^\[LOW\]|^\[HIGH\]|^\[IAT\]|^\[PROBE\]|^\[SPAN\]|^\[BIG\]|^\[NBR\]|^\[ARENA\]|^=== CTOR|^#[0-9]+ ' "$OUT/gdb.log" | head -200
