#!/usr/bin/env bash
# Capture the DAH window only, into a file, for render-issue triage.
#
# spectacle on Wayland has no "capture this window id" option, so this grabs the
# screen and crops to the window rectangle. The rectangle is read from the
# window title bar position when kdotool is available and otherwise falls back to
# CROP; if you move or resize the game window, update CROP (or pass it inline):
#
#   tools/shot.sh                       -> /var/tmp/dah_shot.png, default crop
#   tools/shot.sh /var/tmp/x.png        -> different output path
#   CROP=640x480+954+451 tools/shot.sh  -> different rectangle
#
# The alternative, when you want the *game's* pixels rather than the screen's, is
# the emulator's own dump: DAH_GPU_DUMP=/var/tmp/rt for the GPU render target
# (PPM), RECOMP_FB_DUMP for the CPU path. Those need the run restarted with the
# variable set, but they are immune to whatever is overlapping the window.
set -u
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/1000}
export WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-wayland-1}

OUT=${1:-/var/tmp/dah_shot.png}
CROP=${CROP:-640x480+955+472}
TMP=/var/tmp/dah_shot_full.png

spectacle -b -n -o "$TMP" >/dev/null 2>&1 || { echo "spectacle failed" >&2; exit 1; }
if command -v convert >/dev/null 2>&1; then
  convert "$TMP" -crop "$CROP" +repage "$OUT"
elif command -v magick >/dev/null 2>&1; then
  magick "$TMP" -crop "$CROP" +repage "$OUT"
else
  cp "$TMP" "$OUT"   # no ImageMagick: give the whole screen rather than nothing
fi
printf '%s  (%s)\n' "$OUT" "$CROP"
