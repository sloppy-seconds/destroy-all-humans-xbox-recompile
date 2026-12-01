#!/usr/bin/env bash
# 60s liveness + screenshot check -- docs/gpu-device-loss-plan.md definition of done
set -u
case="$1"; shift || true
proj=/var/home/paul/Projects/agents/dah/my_xbox_game
log=/var/tmp/dbg_${case}.log
png=/var/tmp/dbg_${case}.png
pkill -x dah_recomp 2>/dev/null; sleep 1
mark=$(date '+%Y-%m-%d %H:%M:%S')
cd "$proj" || exit 1
nohup env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 \
  RECOMP_HEADLESS=1 RECOMP_VBLANK=paced \
  "$@" \
  ./build/dah_recomp >"$log" 2>&1 &
sleep 40
DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus XDG_RUNTIME_DIR=/run/user/1000 \
  WAYLAND_DISPLAY=wayland-1 timeout 20 spectacle -b -n -o "$png" 2>/dev/null
shot=$?
echo "screenshot rc=$shot -> $png ($(stat -c %s "$png" 2>/dev/null) bytes)"
sleep 25
alive=$(pgrep -x dah_recomp | wc -l)
echo "=== case=$case alive_at_65s=$alive"
echo "lost=$(grep -c 'DEVICE_LOST' "$log")"
grep -E "presented [0-9]+ frames" "$log" | tail -3
grep -E "fps" "$log" | tail -2
echo "--- NVRM since $mark"
journalctl -k --no-pager --since "$mark" 2>/dev/null | grep -i NVRM | tail -4
pkill -x dah_recomp 2>/dev/null
