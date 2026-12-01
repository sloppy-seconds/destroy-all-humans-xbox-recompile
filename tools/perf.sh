#!/usr/bin/env bash
# perf, without a reboot, on an ostree system.
#
# This machine is Bazzite: rpm-ostree, so `dnf install perf` is not a thing and
# `rpm-ostree install perf` means a reboot. Homebrew cannot help either -- perf is
# tied to the kernel's perf_event ABI and Linuxbrew does not package it.
#
# So: download the RPM, unpack it into /var/tmp, run the binary. Nothing is
# installed and nothing outside /var/tmp is touched.
#
# Usage:
#   tools/perf.sh record -p $(pgrep -x dah_recomp) -- sleep 30
#   tools/perf.sh report -i /var/tmp/dah.data --stdio --no-children | head -30
#
# Two things worth knowing before you waste time on it:
#
# 1. Call graphs do NOT work here. perf_event_paranoid is 2, which allows sampling
#    your own process but refuses the stack dumps that -g needs:
#        Failure to open any events for recording.
#    The flat profile is still enough to answer "where does the frame go". For
#    call graphs, either raise perf_event_paranoid or layer the real package with
#    `rpm-ostree install perf` and reboot.
#
# 2. The perf version should be at least as new as the kernel. It is picked from
#     the live repo, so it tracks the system; if the kernel is newer than the repo
#     perf, re-run after an update rather than guessing.
set -u
ROOT=${PERF_ROOT:-/var/tmp/perfroot}
RPM_DIR=${PERF_RPM_DIR:-/var/tmp/perfrpm}
BIN="$ROOT/usr/bin/perf"

if [ ! -x "$BIN" ]; then
  mkdir -p "$ROOT" "$RPM_DIR" || exit 1
  echo "downloading perf RPM..." >&2
  ( cd "$RPM_DIR" && dnf download --destdir . perf ) >&2 || exit 1
  rpm=$(ls -t "$RPM_DIR"/perf-*.rpm 2>/dev/null | head -1)
  [ -n "$rpm" ] || { echo "no perf RPM downloaded" >&2; exit 1; }
  echo "extracting $rpm -> $ROOT" >&2
  ( cd "$ROOT" && rpm2cpio "$rpm" | cpio -idmu --quiet ) || exit 1
  [ -x "$BIN" ] || { echo "extracted but no $BIN" >&2; exit 1; }
  miss=$(ldd "$BIN" 2>&1 | grep "not found" || true)
  [ -n "$miss" ] && { echo "missing libraries:" >&2; echo "$miss" >&2; exit 1; }
fi

exec "$BIN" "$@"
