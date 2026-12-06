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
# No keys are injected by default: the game is yours from the first frame.
# Automated menu navigation is opt-in, with a COUNTED Enter pulse (the :count
# field of RECOMP_KEY_PRESS, VK:hold_ms:period_ms:count). An uncounted pulse
# keeps firing START forever and strobes the pause menu. For example:
#   KEY='0x0D:120:12000:5' tools/play.sh  five presses over ~48 s: PRESS START,
#                                         then NEW GAME
#
# Widescreen: RECOMP_VIDEO_WIDESCREEN=1 sets the console's "widescreen TV" bit, so the
# title renders anamorphic 16:9 into its 640x480 frame (sub_000E06F0 stores 4:3 / 16:9).
# The frame must be stretched to 16:9 to look right. WIDESCREEN=0 turns it off.
#
KEY=${KEY-}
#
# Graphics enhancements (docs/graphics-improvement-plan.md). Each is off in every
# other script, so verification runs and xemu comparisons see the console's output.
# ENHANCE=0 turns them all off; any one can be overridden in the environment.
#   DAH_GPU_RES_SCALE  internal resolution, 1-4 x 640x480     DAH_GPU_MSAA  2/4/8 samples
#   DAH_GPU_ANISO      anisotropic filtering, up to 16        DAH_GPU_TRILINEAR  mip chains
#   DAH_GPU_FXAA       edge smoothing at present              DAH_GPU_CAS   sharpening 0-1
#   DAH_LOD_BIAS       detail levels: 2 = high-detail models one octave further out.
#                      Experimental, off: it also thins the objective beam (the plan, phase 5)
if [ "${ENHANCE:-1}" = 1 ]; then
  : "${DAH_GPU_RES_SCALE:=2}" "${DAH_GPU_MSAA:=4}" "${DAH_GPU_ANISO:=16}"
  : "${DAH_GPU_TRILINEAR:=1}" "${DAH_GPU_FXAA:=0}" "${DAH_GPU_CAS:=0.4}" "${DAH_LOD_BIAS:=1}"
  export DAH_GPU_RES_SCALE DAH_GPU_MSAA DAH_GPU_ANISO DAH_GPU_TRILINEAR DAH_GPU_FXAA \
         DAH_GPU_CAS DAH_LOD_BIAS
fi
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
  DAH_GPU_SDL3=1 DAH_GPU_DRAW=${GPU_DRAW:-1} \
  RECOMP_VIDEO_WIDESCREEN=${WIDESCREEN:-1} \
  RECOMP_VBLANK=immediate RECOMP_KEY_PRESS="$KEY" \
  ${EXTRA_ENV:-} \
  DAH_INTRO=0 ./build/dah_recomp 2>&1 | tee "$LOG"
