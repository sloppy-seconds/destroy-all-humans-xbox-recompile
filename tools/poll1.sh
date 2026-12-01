#!/bin/bash
# One-line status for the long level-load run.
PID=$(cat /var/tmp/long/pid)
if ! kill -0 "$PID" 2>/dev/null; then echo "PROCESS EXITED"; exit 0; fi
start=$(stat -c %Y /var/tmp/long/pid)
el=$(( $(date +%s) - start ))
pos=$(for fd in /proc/$PID/fdinfo/*; do
        t=$(readlink /proc/$PID/fd/$(basename "$fd") 2>/dev/null)
        case "$t" in *stream.pkg*) awk '/^pos:/{print $2}' "$fd" 2>/dev/null;; esac
      done | head -1)
n=$(ls /proc/$PID/task 2>/dev/null | wc -l)
flips=$(grep -oE 'presented [0-9]+ frames' /var/tmp/long/log | tail -1 | awk '{print $2}')
waits=$(grep -c 'timeout=4294967295' /var/tmp/long/log)
echo "t=${el}s stream_pos=${pos:-none} threads=$n flips=${flips:-0} inf_waits_completed=$waits"
