#!/bin/bash
# Do the kick marker (5:0310) and the semaphore release (0:1D70) actually reach
# the method dispatcher on the new-game path?
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
pkill -x dah_recomp 2>/dev/null; sleep 1
export RECOMP_HEADLESS=1 RECOMP_KEY_PRESS="0x0D:2:14" RECOMP_FRAME_TRACE=2 RECOMP_FRAME_TRACE_METHODS=1
: > /var/tmp/meth.log
timeout 45 ./build/dah_recomp > /var/tmp/meth.log 2>&1
echo "methods traced: $(grep -c '\[FTRACE\]   m ' /var/tmp/meth.log)"
echo "--- 5:0310 (kick marker) count: $(grep -c 'm 5:0310' /var/tmp/meth.log)"
grep 'm 5:0310' /var/tmp/meth.log | head -3 | cut -c1-70
echo "--- 0:1D70 (semaphore release) count: $(grep -c 'm 0:1D70' /var/tmp/meth.log)"
grep 'm 0:1D70' /var/tmp/meth.log | head -3 | cut -c1-70
echo "--- FENCEW ---"; grep FENCEW /var/tmp/meth.log | head -3 | cut -c1-100
