#!/bin/bash
# Watch how far the recompiler reads into the level packages.
# The guest opens farm.dir / resident.pkg / stream.pkg / discard.pkg; if the
# load stalls, the fd position stops advancing while the screen is black.
PID=$1
for i in $(seq 1 40); do
    sleep 5
    kill -0 "$PID" 2>/dev/null || { echo "process exited at $((i*5))s"; exit 0; }
    line="t=$((i*5))s"
    rc=$(awk '/^rchar/{print $2}' /proc/$PID/io 2>/dev/null)
    line="$line rchar=$rc"
    for fd in /proc/$PID/fd/*; do
        tgt=$(readlink "$fd" 2>/dev/null)
        case "$tgt" in
          *sites/farm*)
            name=$(basename "$tgt")
            pos=$(awk '/^pos:/{print $2}' "${fd%/*}/$(basename $fd)" 2>/dev/null)
            pos=$(awk '/^pos:/{print $2}' /proc/$PID/fdinfo/$(basename "$fd") 2>/dev/null)
            line="$line $name@${pos}"
            ;;
        esac
    done
    echo "$line"
done
