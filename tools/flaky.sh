#!/bin/bash
# How far does the window path get, repeatedly? Flips reached is the measure.
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
export WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=/run/user/1000 RECOMP_FB_WINDOW=1
for i in 1 2 3 4; do
    pkill -x dah_recomp 2>/dev/null; sleep 1
    : > /var/tmp/wr.log
    ./build/dah_recomp > /var/tmp/wr.log 2>&1 &
    pid=$!
    sleep 25
    if kill -0 "$pid" 2>/dev/null; then
        alive="ALIVE"
    else
        alive="died"
    fi
    f=$(grep -oE "[0-9.]+ fps \([0-9]+ flips\)" /var/tmp/wr.log | tail -1)
    where=$(grep -oE "in sub_[0-9A-F]+\+0x[0-9A-F]+" /var/tmp/wr.log | tail -1)
    echo "run$i: $alive  ${f:-no-fps}  ${where}"
    kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
done
