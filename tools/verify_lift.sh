#!/usr/bin/env bash
#
# Re-lift from the recorded inputs and diff the result against src/recomp/gen/.
#
# Why this exists: gen/ is now tracked in git, which makes any change to it visible --
# but a plain diff cannot tell you *what kind* of change it was. A lift change (new
# translator, new disasm artifacts, different flags) and a hand edit look identical.
# That distinction matters here: an unmarked hand edit -- a duplicated dereference at
# guest 0xDEBE9 -- sat in the lifted code long enough to produce five wrong theories
# before a fresh-lift control caught it. See docs/arena-double-booking.md 4r and 4s.
#
# This script answers that question directly. It re-lifts to a scratch directory from
# the same inputs and classifies every difference:
#
#   marked    -- carries a THROWAWAY / DIAGNOSTIC marker, or calls a dah_* probe
#   unmarked  -- everything else. This is the category that caused the crash.
#
# Exits 1 if there are unmarked differences, so it can gate a build or a PR.
#
# Usage:
#   tools/verify_lift.sh                 # re-lift to a fresh scratch dir
#   tools/verify_lift.sh /path/to/gen    # diff against an existing lift, skip re-lifting
#
# Note on inputs: this deliberately does NOT re-run steps 1-5 of
# scripts/rerun_with_seeds.sh (disasm, func_id, abi_analysis, Ghidra name merge, libc
# renames). Those write disasm/output/functions.json, and holding them fixed is what
# makes the comparison a clean control for "did the translator emit this". If you want
# to test a pipeline change, run rerun_with_seeds.sh and then this.

set -euo pipefail

GAME_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOOL_DIR="$GAME_DIR/third_party/xboxrecomp"
PY="$GAME_DIR/.venv/bin/python"
XBE="$GAME_DIR/game_files/default.xbe"
GEN="$GAME_DIR/src/recomp/gen"

# A hand edit is anything that is not one of these. The marker vocabulary is small on
# purpose: the rule is that every hand edit into lifted code carries one, and the whole
# point of this script is to enforce it.
MARKED_RE='THROWAWAY|DIAGNOSTIC|dah_|_sv_e|SKIPBAD'

if [ -n "${1:-}" ]; then
    FRESH="$1"
    echo "== using existing lift: $FRESH"
else
    FRESH="$(mktemp -d /var/tmp/verify_lift.XXXXXX)"
    echo "== re-lifting to $FRESH (this takes a couple of minutes)"
    [ -x "$PY" ] || { echo "ERROR: $PY not found -- need the project venv (capstone)" >&2; exit 2; }
    ( cd "$TOOL_DIR" && "$PY" -m tools.recomp "$XBE" --all --split 250 \
        --gen-dir "$FRESH" --game-name dah ) >/var/tmp/verify_lift.log 2>&1 \
        || { echo "ERROR: lift failed, see /var/tmp/verify_lift.log" >&2; tail -5 /var/tmp/verify_lift.log >&2; exit 2; }
fi

[ -d "$FRESH" ] || { echo "ERROR: no such directory: $FRESH" >&2; exit 2; }

identical=0
marked=0
unmarked=0
declare -a unmarked_files=()

for f in "$GEN"/*.c "$GEN"/*.h; do
    [ -e "$f" ] || continue
    b="$(basename "$f")"
    if [ ! -f "$FRESH/$b" ]; then
        echo "MISSING IN LIFT: $b"
        unmarked=$((unmarked + 1))
        unmarked_files+=("$b (absent from lift)")
        continue
    fi
    if diff -q "$FRESH/$b" "$f" >/dev/null; then
        identical=$((identical + 1))
        continue
    fi
    # Lines added or changed in the tracked tree relative to the lift.
    added="$(diff "$FRESH/$b" "$f" | grep -E '^>' || true)"
    if [ -z "$added" ]; then
        # Only deletions -- still a hand edit unless every removed line was marked.
        removed="$(diff "$FRESH/$b" "$f" | grep -E '^<' || true)"
        bad="$(printf '%s\n' "$removed" | grep -vE "$MARKED_RE" | grep -vE '^[<] *$' || true)"
    else
        bad="$(printf '%s\n' "$added" | grep -vE "$MARKED_RE" | grep -vE '^[>] *$' || true)"
    fi
    if [ -n "$bad" ]; then
        unmarked=$((unmarked + 1))
        unmarked_files+=("$b")
        echo "--- UNMARKED edit in $b:"
        printf '%s\n' "$bad" | head -12
    else
        marked=$((marked + 1))
    fi
done

echo
echo "== summary"
echo "   identical to lift : $identical"
echo "   marked hand edits : $marked"
echo "   UNMARKED edits    : $unmarked"

if [ "$unmarked" -gt 0 ]; then
    echo
    echo "FAIL: unmarked differences between src/recomp/gen/ and a fresh lift."
    echo "Either add a THROWAWAY/DIAGNOSTIC marker to each, or revert it and put the"
    echo "change in the translator. Files: ${unmarked_files[*]}"
    exit 1
fi

echo "OK: every difference from a fresh lift is marked."
