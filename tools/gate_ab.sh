#!/usr/bin/env bash
# DIAGNOSTIC driver: measure the intermittent APU-walk crash with the toolkit's
# one-CPU DISPATCH gate off, then on. See docs/apu-list-corruption.md.
#
#   RECOMP_DISPATCH_GATE=1 makes a thread's raise to DISPATCH_LEVEL take a
#   process-wide gate so DPCs and threads are serialised the way the console's
#   single CPU serialises them (third_party/xboxrecomp/src/kernel/kernel_hal.c).
#   It is off by default and, as of writing, appears nowhere in docs/.
set -u
PROJ=$(cd "$(dirname "$0")/.." && pwd)
N=${MAXRUN:-6}
OUTDIR=${OUTDIR:-/var/tmp/dah-crashloop}
mkdir -p "$OUTDIR"

MAXRUN="$N" TAG=gate0 OUTDIR="$OUTDIR" \
    "$PROJ/tools/crashloop.sh" 2>&1 | tee "$OUTDIR/arm-gate0.sum"

MAXRUN="$N" TAG=gate1 OUTDIR="$OUTDIR" \
    EXTRA_ENV='RECOMP_DISPATCH_GATE=1' "$PROJ/tools/crashloop.sh" 2>&1 | tee "$OUTDIR/arm-gate1.sum"

echo "CRASHLOOP DONE rc=$?"
