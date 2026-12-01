#!/usr/bin/env bash
# GPU bisect runner -- docs/gpu-device-loss-plan.md
# usage: gpurun.sh <case> [KEY=VAL ...]      env: RUN_SECS (default 45)
set -u
case="$1"; shift || true
proj=/var/home/paul/Projects/agents/dah/my_xbox_game
log=/var/tmp/dbg_${case}.log
pkill -x dah_recomp 2>/dev/null; sleep 1
mark=$(date '+%Y-%m-%d %H:%M:%S')
cd "$proj" || exit 1
nohup env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 \
  RECOMP_HEADLESS=1 RECOMP_VBLANK=paced \
  "$@" \
  ./build/dah_recomp >"$log" 2>&1 &
sleep "${RUN_SECS:-45}"
alive=$(pgrep -x dah_recomp | wc -l)
pkill -x dah_recomp 2>/dev/null; sleep 1
echo "=== case=$case extra=$* alive=$alive log=$log"
echo "lost=$(grep -c 'DEVICE_LOST' "$log")"
grep -E "presented [0-9]+ frames|no swapchain" "$log" | tail -3
echo "--- validation (first 6)"
grep -E "Validation|VUID" "$log" | head -6
echo "--- gpu-draw tail"
grep -E "\[GPU-DRAW\]" "$log" | tail -4
echo "--- NVRM since $mark"
journalctl -k --no-pager --since "$mark" 2>/dev/null | grep -i NVRM | tail -4
