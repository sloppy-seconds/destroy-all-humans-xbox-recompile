#!/bin/bash
# Does claiming the whole guest window up front stop the contiguous-window
# mapping from colliding with SDL/GL?
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
export WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=/run/user/1000 RECOMP_FB_WINDOW=1
for v in "" "1"; do
    pkill -x dah_recomp 2>/dev/null; sleep 1
    : > /var/tmp/ext.log
    if [ -n "$v" ]; then export RECOMP_EXT_VMA=1; else unset RECOMP_EXT_VMA; fi
    ./build/dah_recomp > /var/tmp/ext.log 2>&1 &
    pid=$!
    sleep 25
    kill -0 "$pid" 2>/dev/null && alive="ALIVE" || alive="died"
    echo "RECOMP_EXT_VMA=${v:-unset}: $alive  $(grep -oE '[0-9.]+ fps \([0-9]+ flips\)' /var/tmp/ext.log | tail -1)"
    grep -E "contiguous window at|could not map|Contiguous window" /var/tmp/ext.log | head -3 | sed 's/^/    /' | cut -c1-95
    kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
done
