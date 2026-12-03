#!/usr/bin/env bash
# Start the game, attach gdb once it is up, and hardware-watch the guest word
# that the deterministic fault finds holding PCM instead of a channel index.
#
# The fault is deterministic (same registers, same guest addresses, every run),
# so a hardware watchpoint on the victim word names the writer's host RIP, which
# is what the page-protection watch in src/main.c was built for but cannot do on
# a hot page: making the page read-only single-steps every store to it.
#
#   tools/watch_run.sh [guest-va]
#
# Output: /var/tmp/dah-watch/<stamp>/{game.log,gdb.log}
set -u
PROJ=$(cd "$(dirname "$0")/.." && pwd)
cd "$PROJ" || exit 1
GVA=${1:-0x80D580F4}
STAMP=$(date +%H%M%S)
OUT=/var/tmp/dah-watch/$STAMP
mkdir -p "$OUT"

pkill -KILL -x dah_recomp 2>/dev/null
pkill -f 'gdb .*dah_recomp' 2>/dev/null
sleep 1

sed "s/0x80D580F4/$GVA/" "$PROJ/tools/watch_clobber.gdb" > "$OUT/watch.gdb"

nohup env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
    SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
    DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 RECOMP_VBLANK=immediate \
    RECOMP_KEY_PRESS='0x0D:120:12000:5' \
    ${EXTRA_ENV:-} \
    ./build/dah_recomp >"$OUT/game.log" 2>&1 &
pid=$!
disown
echo "game pid=$pid  out=$OUT"

# Wait for the process to be past init before ptracing it.
for _ in $(seq 1 60); do
    sleep 1
    grep -q "flips" "$OUT/game.log" 2>/dev/null && break
done
if [ ! -d "/proc/$pid" ]; then echo "game died before attach"; exit 1; fi

echo "attaching gdb to $pid"
gdb -p "$pid" -batch -x "$OUT/watch.gdb" >"$OUT/gdb.log" 2>&1 &
gpid=$!

# Let it run; the fault is ~1100 flips in.
for _ in $(seq 1 240); do
    sleep 1
    [ -d "/proc/$pid" ] || break
done
grep -q "CLOBBER" "$OUT/gdb.log" && echo "CLOBBER captured" || echo "no CLOBBER in gdb.log"
pkill -KILL -x dah_recomp 2>/dev/null
kill "$gpid" 2>/dev/null
echo "gdb log: $OUT/gdb.log"
grep -c "CLOBBER" "$OUT/gdb.log" 2>/dev/null
