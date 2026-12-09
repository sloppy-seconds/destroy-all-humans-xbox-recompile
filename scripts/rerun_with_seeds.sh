#!/usr/bin/env bash
# Re-run the analysis pipeline with extra function seeds.
#
# Why this script exists: re-running tools.disasm rewrites functions.json and
# silently drops every name that merge_names.py applied. The restore steps are
# not optional and their order matters, so they live here rather than in shell
# history.
#
# Usage (from anywhere):  scripts/rerun_with_seeds.sh <seed-file.json>
set -euo pipefail

GAME_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOOL_DIR="$GAME_DIR/third_party/xboxrecomp"
PY="$GAME_DIR/.venv/bin/python"
XBE="$GAME_DIR/game_files/default.xbe"
SEEDS="${1:?usage: rerun_with_seeds.sh <seed-file.json>}"

# Resolve the seed path against the caller's cwd, not $TOOL_DIR. The script `cd`s to
# $TOOL_DIR below before invoking the tools, so a repo-relative path like
# `analysis/seeds_none.json` silently failed to resolve and the disassembler died with
# "No such file or directory" -- confusing, because the usage line implies any path works.
# Failing here with a clear message beats a disasm log nobody is watching.
case "$SEEDS" in
    /*) ;;
    *) SEEDS="$PWD/$SEEDS" ;;
esac
[ -f "$SEEDS" ] || { echo "ERROR: seed file not found: $SEEDS" >&2; exit 1; }
FUNCS="$TOOL_DIR/tools/disasm/output/functions.json"

# Executable sections the XBE does not mark as code, so the sweep skips them
# unless named. Without these the disassembler warns on every run and the
# consequences cascade: unswept section -> nothing inside is `reachable` ->
# tail-jump closure skips it -> functions truncate at their own tail jmp ->
# shared epilogues never run -> callers return with esp/ebx/esi/edi wrecked.
# That is what caused the boot hang. Do not remove sections from this list.
EXTRA_SECTIONS="D3D,XGRPH,DSOUND,XPP,XMV,BINK"

cd "$TOOL_DIR"

echo "== 1/6 disasm (seeds: $SEEDS; extra sections: $EXTRA_SECTIONS)"
DISASM_LOG="${TMPDIR:-/var/tmp}/dah-disasm.log"

# The disassembler names, in its own warning, every code section it skipped.
# Absorb those and re-run until it stops complaining rather than hand-maintaining
# a list: the XBE carries a dozen BINK* codec sections that no one is going to
# remember by name. Failing closed if it cannot converge -- an unswept section
# silently produces truncated functions whose symptoms appear far away.
for attempt in 1 2 3; do
    # --force: the result cache does not key on --extra-sections, so a cached run
    # from before the sections were added would silently be reused and the sweep
    # would look applied while it was not.
    "$PY" -m tools.disasm "$XBE" --text-only -v --force \
        --extra-sections "$EXTRA_SECTIONS" --seed-functions "$SEEDS" > "$DISASM_LOG" 2>&1

    # `|| true` is load-bearing: grep exits 1 when nothing matches, and under
    # `set -euo pipefail` that kills the script on the success path.
    new=$(grep -oE 'unswept code section [A-Za-z0-9_]+' "$DISASM_LOG" \
          | awk '{print $4}' | sort -u | paste -sd, - || true)
    if [ -z "$new" ]; then
        break
    fi
    echo "   pass $attempt: adding sections the sweep skipped: $new"
    EXTRA_SECTIONS="$EXTRA_SECTIONS,$new"
done

if [ -n "$new" ]; then
    echo "ERROR: disassembler still reports unswept code sections after 3 passes:" >&2
    grep -E "Warning:.*unswept code section" "$DISASM_LOG" | sort -u >&2
    exit 1
fi
echo "   swept sections: $EXTRA_SECTIONS"
grep -E "Warning|Realigned|functions" "$DISASM_LOG" | tail -8 || true

echo "== 2/6 func_id"
"$PY" -m tools.func_id "$XBE" -v

echo "== 3/6 abi_analysis"
"$PY" -m tools.abi_analysis "$XBE" -v

echo "== 4/6 restore applied names (disasm wiped them)"
"$PY" tools/ghidra_naming/merge_names.py \
    --names-json "$GAME_DIR/analysis/ghidra_names_flat.json" --apply
"$PY" tools/ghidra_naming/merge_names.py \
    --names-json "$GAME_DIR/analysis/ghidra_names_xbe.json" --apply

echo "== 5/6 rename guest symbols that would shadow host libc"
"$PY" "$GAME_DIR/scripts/rename_libc_collisions.py" --functions "$FUNCS"

echo "== 6/6 recompile"
# The guarded indirect calls in gen/ ("/* indirect call, guarded N */") come from
# tools/recomp/output/icall_sites.json, which is gitignored. analysis/icall_sites_lifted.json
# holds exactly the sites gen/ was lifted with (rebuilt from gen/ itself, 2026-12-09), so
# a re-lift reproduces gen/ byte for byte. To take in new runtime observations instead,
# merge them (python -m tools.recomp.icall_feedback merge ...) and update that file on
# purpose: it changes the guarded calls in gen/.
cp "$GAME_DIR/analysis/icall_sites_lifted.json" "$TOOL_DIR/tools/recomp/output/icall_sites.json"
"$PY" -m tools.recomp "$XBE" --all --split 250 \
    --gen-dir "$GAME_DIR/src/recomp/gen" --game-name dah

echo "== done. Now: cmake --build build -j\$(nproc)"
