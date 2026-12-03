#!/usr/bin/env bash
# Run the game repeatedly and classify every run, so an intermittent fault can be
# counted rather than noticed.
#
# The two faults in docs/apu-list-corruption.md are intermittent and neither
# needs input, which makes "it did not happen this time" worthless on its own.
# This drives N runs and prints one classified line per run plus a tally, so a
# change can be compared against a rate instead than against a vibe.
#
# Classification, first match wins:
#   CRASH      process died and the last [CRASH] block was not "attributed to MMIO"
#              (a fatal fault: the handler re-raised after reporting)
#   APUWALK    CRASH whose host backtrace names the deferred-command walk
#   FREEZE     flip counter did not advance for STALL s
#   OK         flips still advancing when RUN_SECS expired
#   GONE       process exited with no crash report
#
# Usage:
#   tools/crashloop.sh                      # 6 runs, default env
#   MAXRUN=8 EXTRA_ENV='RECOMP_DISPATCH_GATE=1' TAG=gate tools/crashloop.sh
#
# Env: MAXRUN RUN_SECS STALL TAG EXTRA_ENV OUTDIR KEY
set -u
PROJ=$(cd "$(dirname "$0")/.." && pwd)
cd "$PROJ" || exit 1

MAXRUN=${MAXRUN:-6}
RUN_SECS=${RUN_SECS:-240}
STALL=${STALL:-20}
TAG=${TAG:-base}
OUTDIR=${OUTDIR:-/var/tmp/dah-crashloop}
KEY=${KEY-'0x0D:120:12000:5'}
mkdir -p "$OUTDIR"

classify() { # $1 = log
    local log=$1 sig att
    sig=$(grep -c '^\[CRASH\] signal' "$log")
    att=$(grep -c '^\[CRASH\] attributed to MMIO' "$log")
    if [ "$sig" -gt "$att" ]; then
        if grep -q 'sub_001F0C3E' "$log"; then echo APUWALK; else echo CRASH; fi
    else
        echo GONE
    fi
}

declare -A tally
for i in $(seq 1 "$MAXRUN"); do
    pkill -KILL -x dah_recomp 2>/dev/null
    sleep 2
    log="$OUTDIR/$TAG.$i.log"
    nohup env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
        SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
        DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 RECOMP_VBLANK=immediate \
        RECOMP_KEY_PRESS="$KEY" ${EXTRA_ENV:-} \
        ./build/dah_recomp >"$log" 2>&1 &
    pid=$!
    disown

    last=-1 still=0 verdict=
    for _ in $(seq 1 $((RUN_SECS / 2))); do
        sleep 2
        if [ ! -d "/proc/$pid" ]; then
            verdict=$(classify "$log")
            break
        fi
        cur=$(grep -oE '\([0-9]+ flips\)' "$log" | tail -1 | tr -dc '0-9')
        cur=${cur:-0}
        if [ "$cur" = "$last" ]; then
            still=$((still + 2))
        else
            still=0; last=$cur
        fi
        if [ "$still" -ge "$STALL" ]; then
            verdict=FREEZE
            pkill -KILL -x dah_recomp 2>/dev/null
            break
        fi
    done
    if [ -z "$verdict" ]; then
        verdict=OK
        pkill -KILL -x dah_recomp 2>/dev/null
    fi
    tally[$verdict]=$(( ${tally[$verdict]:-0} + 1 ))

    flips=$(grep -oE '\([0-9]+ flips\)' "$log" | tail -1 | tr -dc '0-9')
    echo "[$TAG] run $i: $verdict  flips=${flips:-?}  log=$log"
    if [ "$verdict" = APUWALK ] || [ "$verdict" = CRASH ]; then
        grep -A2 '^\[CRASH\] signal' "$log" | tail -12
    fi
    if grep -q 'SPINS HERE' "$log"; then
        echo "[$TAG] run $i: also SPINS HERE"
        grep 'SPINS HERE' "$log" | head -3
    fi
done

echo "[$TAG] tally: ${tally[*]:-none}"
