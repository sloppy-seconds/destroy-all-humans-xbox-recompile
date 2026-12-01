#!/bin/bash
# Per-thread state + kernel wait channel during the stall.
PID=$1
for t in /proc/$PID/task/*; do
    tid=$(basename "$t")
    st=$(awk '/^State/{print $2}' "$t/status" 2>/dev/null)
    wc=$(cat "$t/wchan" 2>/dev/null)
    nm=$(awk '/^Name/{print $2}' "$t/status" 2>/dev/null)
    # user-time delta tells running-spinning from parked
    ut=$(awk '{print $14+$15}' "$t/stat" 2>/dev/null)
    echo "$tid $nm state=$st utime=$ut wchan=$wc"
done
