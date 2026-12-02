#!/usr/bin/env bash
# Launch the game in a real window so a human can play it.
#
# This is tools/run_newgame.sh's environment with exactly two things removed:
#
#   RECOMP_KEY_PRESS   the headless harness pulses Enter ("0x0D:2:14" = held 2 ms every 14 ms)
#                      to clear PRESS START and select NEW GAME. Left running it fires START
#                      forever, so the pause menu strobes and the game is unplayable. A human
#                      pressing Enter is strictly better.
#   RECOMP_FB_DUMP     writes a ~900 KB bitmap every flip. It is a large part of the measured
#                      frame cost and serves no purpose when someone is watching the window.
#
# NOTE ON THE NAMING, because it is genuinely confusing: RECOMP_HEADLESS=1 does NOT mean
# "no window" -- the visible window comes from the SDL3 back end (src/dah_gpu_sdl3.c) and
# appears regardless. What RECOMP_HEADLESS actually does is select SDL's DUMMY AUDIO DRIVER
# and skip the toolkit's SDL2 framebuffer window. So it must NOT be set for interactive play:
# silent, and the DirectSound deferred-command queue then has nothing consuming it, which
# shows up as a fault in CMcpxAPU_ServiceDeferredCommandsLow a minute or two in.
# The headless recipes in tools/ set it because they are measuring, not playing.
#
# Do NOT "fix" this by dropping DAH_GPU_SDL3: per docs/gpu-diagnostics.md that variable means
# "use the SDL3 GPU device and window", not "render on the GPU" (that is DAH_GPU_DRAW). Without
# it there is no presenter compiled into this binary at all -- src/dah_fb_stub.c replaces the
# toolkit's SDL2 window with an inert xbox_HostWindowMain(), see CMakeLists.txt:67-75.
#
# Controls, from third_party/xboxrecomp/src/input/keyboard.c:
#   W / S / A / D   left stick (walk)      arrows   D-pad
#   Enter           START                  Backspace BACK
#   Shift           left stick click       Ctrl     right stick click
#
# Menu navigation is automated with a COUNTED Enter pulse, which is the whole
# point of the :count field in RECOMP_KEY_PRESS:
#   VK:hold_ms:period_ms:count
# Five presses spread over ~48 s clears PRESS START and selects NEW GAME, then
# the key stays up and the game is yours. An uncounted pulse keeps firing START
# forever, which strobes the pause menu and makes the game unplayable -- that is
# what the first interactive attempts were doing. Override or disable with:
#   KEY='' tools/play.sh                 no injected keys at all
#   KEY='0x0D:120:8000:3' tools/play.sh  a different schedule
#
KEY=${KEY-'0x0D:120:12000:5'}
#
# Never set RECOMP_VBLANK=paced: it freezes flips at 0.00 fps through Wayland occlusion.
#
# Usage: tools/play.sh [logfile]
set -u
PROJ=$(cd "$(dirname "$0")/.." && pwd)
LOG=${1:-/var/tmp/play.log}

cd "$PROJ" || exit 1
pkill -x dah_recomp 2>/dev/null; sleep 1

echo "launching; log at $LOG"
exec env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 \
  RECOMP_VBLANK=immediate RECOMP_KEY_PRESS="$KEY" \
  ${EXTRA_ENV:-} \
  ./build/dah_recomp 2>&1 | tee "$LOG"
