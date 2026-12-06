#!/usr/bin/env bash
# Run the Windows build under Wine (the WineZGUI flatpak's Wine), in a prefix of
# its own under /var/tmp so no other Wine setup is touched. EXE picks the binary:
# build-win/dah_recomp.exe (default) or build-win-rel/dah_recomp.exe (Release).
#   tools/windows/wine_run.sh [seconds] [extra args to the game]
# Environment: anything in EXTRA_ENV (space-separated VAR=value) is passed in.
# Log: /var/tmp/dah-wine/log
set -u
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
SECS=${1:-120}; shift || true
mkdir -p /var/tmp/dah-wine
# The desktop session's X server (KDE runs XWayland on :0); Wine draws there.
# Flatpak mounts the X socket only when DISPLAY is set for the flatpak command
# itself, so these go in its environment, not through --env. A prefix first
# created with no display stays without a display driver: delete it.
P=$(pgrep -u "$(id -u)" -x plasmashell | head -1)
export DISPLAY=${DISPLAY:-:0}
export XAUTHORITY=${XAUTHORITY:-$(tr '\0' '\n' < /proc/"$P"/environ 2>/dev/null | sed -n 's/^XAUTHORITY=//p')}
# Wine's Wayland driver, not X11: through XWayland the Vulkan swapchain offers
# only FIFO, which KWin holds to ~21 fps; on Wayland it has MAILBOX and runs at
# the game's own rate. Wine picks the driver from the prefix's registry.
export WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-$(tr '\0' '\n' < /proc/"$P"/environ 2>/dev/null | sed -n 's/^WAYLAND_DISPLAY=//p')}
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
if ! grep -q '"Graphics"="wayland' /var/tmp/dah-wine/prefix/user.reg 2>/dev/null; then
  flatpak run --socket=x11 --socket=wayland --filesystem=/var/tmp/dah-wine \
    --env=WINEPREFIX=/var/tmp/dah-wine/prefix --env=WINEDEBUG=-all \
    --command=wine io.github.fastrizwaan.WineZGUI \
    reg add 'HKCU\Software\Wine\Drivers' /v Graphics /d wayland,x11 /f >/dev/null 2>&1
  flatpak kill io.github.fastrizwaan.WineZGUI 2>/dev/null; sleep 1
fi
ENVS=(--env=WINEPREFIX=/var/tmp/dah-wine/prefix --env=WINEDEBUG=${WINEDEBUG:--all}
      --env=DAH_GPU_SDL3=1 --env=DAH_GPU_DRAW=1 --env=SDL_ASSERT=ignore --env=DAH_INTRO=0)
for kv in ${EXTRA_ENV:-}; do ENVS+=(--env="$kv"); done
timeout "$SECS" flatpak run --socket=x11 --socket=wayland --filesystem="$PROJ" --filesystem=/var/tmp/dah-wine \
    "${ENVS[@]}" --command=wine io.github.fastrizwaan.WineZGUI \
    "$PROJ/${EXE:-build-win/dah_recomp.exe}" --game-disc "$PROJ/game_files" "$@" \
    > /var/tmp/dah-wine/log 2>&1
rc=$?
# timeout stops `flatpak run`, not the Wine processes inside the sandbox; a
# game left running there keeps its wineserver and the GPU, and the next run
# joins it. flatpak kill stops every running instance of the app: this assumes
# WineZGUI is not in use for anything else meanwhile. (Not pkill -f: a pattern
# also matches any shell whose command line mentions the path.)
flatpak kill io.github.fastrizwaan.WineZGUI 2>/dev/null
echo "exit $rc after ${SECS}s; log /var/tmp/dah-wine/log"
