#!/usr/bin/env bash
# Run the arm64 build on this x86-64 machine through qemu-aarch64 (user mode),
# headless, with the sysroot tools/arm64/build.sh exported.
#   tools/arm64/run.sh [seconds] [extra args to the game]
# EXE picks the binary (default build-arm64/dah_recomp); EXTRA_ENV adds
# variables (space-separated VAR=value). Log: /var/tmp/dah-arm64/log
#
# qemu emulates the CPU faithfully enough for code generation questions (FMA,
# float-to-int, the SSE fallbacks, the arm64 trap decoder) but is many times
# slower than hardware, and its pages are the host's 4 KB, not Apple's 16 KB:
# timing and page-size questions still need a Mac.
set -u
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
SECS=${1:-300}; shift || true
SYS=/var/tmp/dah-arm64/sysroot
mkdir -p /var/tmp/dah-arm64
cd "$PROJ" || exit 1
env -u WAYLAND_DISPLAY -u DISPLAY RECOMP_HEADLESS=1 RECOMP_MISSING_FILES=1 \
    DAH_INTRO=0 ${EXTRA_ENV:-} \
    timeout "$SECS" qemu-aarch64-static -L "$SYS" "${EXE:-build-arm64/dah_recomp}" "$@" \
    > /var/tmp/dah-arm64/log 2>&1
echo "exit $? after ${SECS}s; log /var/tmp/dah-arm64/log"
