#!/bin/bash
# During the level-load stall: how many guest threads exist, and what are they doing?
PID=$1
for i in $(seq 1 20); do
    sleep 5
    kill -0 "$PID" 2>/dev/null || { echo "exited at $((i*5))s"; exit 0; }
    n=$(ls /proc/$PID/task 2>/dev/null | wc -l)
    st=$(awk '/^State/{print $2}' /proc/$PID/status 2>/dev/null)
    pos=$(for fd in /proc/$PID/fdinfo/*; do
            f=/proc/$PID/fd/$(basename $fd)
            t=$(readlink "$f" 2>/dev/null)
            case "$t" in *stream.pkg*) awk '/^pos:/{print $2}' "$fd" 2>/dev/null;; esac
          done | head -1)
    echo "t=$((i*5))s threads=$n state=$st stream_pos=$pos"
done
