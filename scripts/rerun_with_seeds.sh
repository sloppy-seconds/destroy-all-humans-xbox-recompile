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
FUNCS="$TOOL_DIR/tools/disasm/output/functions.json"

cd "$TOOL_DIR"

echo "== 1/6 disasm (seeds: $SEEDS)"
"$PY" -m tools.disasm "$XBE" --text-only -v --seed-functions "$SEEDS"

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
"$PY" -m tools.recomp "$XBE" --all --split 250 \
    --gen-dir "$GAME_DIR/src/recomp/gen" --game-name dah

echo "== done. Now: cmake --build build -j\$(nproc)"
