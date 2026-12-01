#!/usr/bin/env bash
# Catch the farm level-load stall at the instant it freezes, before the
# downstream crash, and dump host backtraces for every thread.
#
# The freeze is deterministic (stream.pkg stops at 16,712,197 of 18,364,424)
# and the crash follows a few seconds later, so a fixed sleep either misses the
# window or lands after the process is gone. This polls the fd position and
# attaches as soon as it has stopped moving.
set -u
OUT=${1:-/var/tmp/g9}
PROJ=/var/home/paul/Projects/agents/dah/my_xbox_game
rm -rf "$OUT"; mkdir -p "$OUT"

K="enter@15000-15200,enter@25000-25200,enter@35000-35200"
for t in 45 50 55 60 65 70 75 80 85 90; do K="$K,z@${t}000-${t}300"; done

cd "$PROJ" || exit 1
setsid nohup env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 RECOMP_HEADLESS=1 RECOMP_VBLANK=paced \
  DAH_KEYS="$K" ${EXTRA_ENV:-} \
  ./build/dah_recomp >"$OUT/log" 2>&1 </dev/null &
PID=$!
echo "pid=$PID out=$OUT"

stream_pos() {
  local fd t
  for fd in /proc/$1/fdinfo/*; do
    t=$(readlink /proc/$1/fd/$(basename "$fd") 2>/dev/null)
    case "$t" in *farm/stream.pkg*) awk '/^pos:/{print $2}' "$fd"; return;; esac
  done
  echo -
}

prev=""; stable=0
for i in $(seq 1 240); do
  sleep 0.5
  kill -0 $PID 2>/dev/null || { echo "DIED at $((i/2))s"; exit 1; }
  p=$(stream_pos "$PID")
  if [ "$p" != "-" ] && [ "$p" = "$prev" ]; then
    stable=$((stable + 1))
  else
    stable=0
  fi
  prev=$p
  if [ "$stable" -ge 6 ]; then
    echo "FROZEN at pos=$p after $((i / 2))s; attaching"
    break
  fi
done

gdb -p "$PID" -batch -ex 'thread apply all bt 12' >/var/tmp/bt_stall.txt 2>&1
echo "backtraces: $(grep -c '^Thread' /var/tmp/bt_stall.txt) threads -> /var/tmp/bt_stall.txt"

# One snapshot cannot distinguish "stuck" from "happened to be sampled here".
# Sample the main thread repeatedly: a stack that never changes is a wedge; a
# stack that moves is a live loop, and then the stall is downstream of it.
for s in 1 2 3; do
  sleep 4
  echo "--- sample $s  flips=$(grep -oE 'presented [0-9]+ frames' "$OUT/log" | tail -1)"
  gdb -p "$PID" -batch -ex 'thread 1' -ex 'bt 8' 2>/dev/null \
    | grep -oE 'in sub_[0-9A-Fa-f]+' | tr '\n' ' '
  echo
done
kill "$PID" 2>/dev/null
