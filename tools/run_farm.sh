#!/usr/bin/env bash
# Drive the game from boot to the Turnipseed Farm level load, unattended.
#
# The flow, with what each press is for:
#   THQ -> PANDEMICOLOR -> title ("PRESS START")   enter = Start
#   main menu -> LOAD GAME                        enter = Start
#   save list -> pick the save                    enter = Start
#   hanger -> "INVADE! [A]"                       z = A
#   destination select -> Turnipseed Farm         z = A
#
# Dumps land every 100 flips, so dump N is roughly N*100 frames in at ~15 fps.
# Reference: a good run shows destination select at d9 (~900 frames) and the
# farm packages opening at the same point.
#
# Usage: tools/run_farm.sh [outdir] [seconds]
set -u
OUT=${1:-/var/tmp/farm}
SECS=${2:-150}
PROJ=$(cd "$(dirname "$0")/.." && pwd)
rm -rf "$OUT"; mkdir -p "$OUT"

# Presses are early enough that the destination select is up before frame 900.
K="enter@15000-15200,enter@25000-25200,enter@35000-35200"
for t in 45 50 55 60 65 70 75 80 85 90; do K="$K,z@${t}000-${t}300"; done

cd "$PROJ" || exit 1
setsid nohup env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 RECOMP_HEADLESS=1 RECOMP_VBLANK=paced \
  DAH_KEYS="$K" RECOMP_MISSING_FILES=1 RECOMP_FB_DUMP="$OUT/f" ${EXTRA_ENV:-} \
  ./build/dah_recomp >"$OUT/log" 2>&1 </dev/null &
PID=$!
echo "pid=$PID out=$OUT"

# The level load is measured by how far the farm's own stream.pkg gets read.
# Match on the farm path specifically: the menu has a stream.pkg too, and
# watching "stream.pkg" in general reports the menu's file going idle and looks
# exactly like a stalled level load.
stream_pos() {
  local fd t
  for fd in /proc/$1/fdinfo/*; do
    t=$(readlink /proc/$1/fd/$(basename "$fd") 2>/dev/null)
    case "$t" in *farm/stream.pkg*) awk '/^pos:/{print $2}' "$fd"; return;; esac
  done
  echo -
}

for i in $(seq 1 $((SECS / 5))); do
  sleep 5
  kill -0 $PID 2>/dev/null || { echo "t=$((i*5))s EXITED (crash)"; break; }
  farm=$(grep -ci 'sites\\farm' "$OUT/log" 2>/dev/null)
  farm=${farm:-0}
  flips=$(grep -oE 'presented [0-9]+ frames' "$OUT/log" | tail -1)
  echo "t=$((i*5))s farm=$farm stream=$(stream_pos $PID) $flips"
  if [ "${farm:-0}" -gt 0 ] && [ "$i" -eq $((SECS / 5)) ]; then
    echo "farm packages opened:"
    grep -i 'sites\\farm' "$OUT/log" | head -4
  fi
done
kill $PID 2>/dev/null
echo "dumps: $(ls "$OUT"/*.bmp 2>/dev/null | wc -l)"
