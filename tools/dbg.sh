#!/bin/bash
# Run the recomp under gdb and print a C backtrace if it faults.
export XDG_RUNTIME_DIR=/run/user/1000
export WAYLAND_DISPLAY=wayland-1
export SDL_VIDEODRIVER=wayland
export SDL_ASSERT=ignore
export DAH_RAM_ACK=0x80774810:3
export DAH_GPU_SDL3=1
export DAH_GPU_DRAW=1
export RECOMP_HEADLESS=1
export RECOMP_VBLANK=paced
export DAH_GPU_DUMP=/var/tmp/gt
export DAH_GPU_DUMP_EVERY=3000
export DAH_GPU_DUMPTEX=1
[ -n "$1" ] && export DAH_GPU_BATCH_LOG="$1"
cd /var/home/paul/Projects/agents/dah/my_xbox_game
exec gdb -batch -ex run -ex "bt 20" -ex "info registers rip" --args ./build/dah_recomp
