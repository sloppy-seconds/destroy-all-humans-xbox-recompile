#!/bin/bash
# Start the window build, wait for the presenter to report its window, then
# snapshot the address space before the guest gets far enough to die.
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
export WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=/run/user/1000 RECOMP_FB_WINDOW=1
: > /var/tmp/win2.log
./build/dah_recomp > /var/tmp/win2.log 2>&1 &
pid=$!
for _ in $(seq 1 200); do
    grep -q "FBWIN" /var/tmp/win2.log && break
    sleep 0.05
done
sleep 0.05
if kill -0 "$pid" 2>/dev/null; then
    cp "/proc/$pid/maps" /var/tmp/maps-window.txt 2>/dev/null && echo "captured window maps pid=$pid"
fi
wait "$pid" 2>/dev/null
echo "exit=$?"
grep -E "FBWIN|Contiguous window|Tiled aperture|Xbox VA of fault" /var/tmp/win2.log | head -6 | cut -c1-95
