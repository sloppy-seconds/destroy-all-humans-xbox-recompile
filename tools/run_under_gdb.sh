#!/usr/bin/env bash
# Run the recompiler under gdb with the same environment tools/run_newgame.sh uses.
#
# Kept separate from run_newgame.sh because a gdb run needs SIGSEGV to be caught by gdb rather than
# dumped, and because the timeout has to wrap gdb, not the binary.
#
# Usage: tools/run_under_gdb.sh <outdir> <seconds> <gdb-script>
set -u
OUT=${1:-/var/tmp/gdbrun}
SECS=${2:-120}
GDBSCRIPT=${3:-tools/gdb/crash_site.gdb}
PROJ=$(cd "$(dirname "$0")/.." && pwd)
rm -rf "$OUT"; mkdir -p "$OUT"

cd "$PROJ" || exit 1
pkill -x dah_recomp 2>/dev/null; sleep 1

timeout -s INT "$SECS" env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 \
  RECOMP_HEADLESS=1 RECOMP_VBLANK=immediate \
  RECOMP_KEY_PRESS="0x0D:2:14" \
  RECOMP_FB_DUMP="$OUT/f" RECOMP_SELF_PROFILE=20000 ${EXTRA_ENV:-} \
  gdb -batch -x "$GDBSCRIPT" -ex "detach" -ex "quit" \
     ./build/dah_recomp >"$OUT/gdb.log" 2>&1 </dev/null
echo "exit=$?"
