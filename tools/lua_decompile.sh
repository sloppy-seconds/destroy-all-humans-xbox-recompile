#!/usr/bin/env bash
# Decompile the game's Lua scripts from YOUR OWN disc, and prove each one.
#
#   tools/lua_decompile.sh            extract, decompile, round-trip; prints counts
#
# 1. tools/lua_extract.py    discard.pkg -> game_files/scripts/<group>/<path>.luac
# 2. tools/lua4dec.py        -> game_files/scripts_src/<group>/<path>.lua
# 3. tools/lua4_roundtrip.py recompiles each .lua with the luac tools/build_luac4.sh
#    builds (the game's compiler settings) and compares it with the original chunk:
#    every instruction, constant, nested function and local variable. PROVEN or not.
#
# Everything it writes is the game's content and stays under game_files/, which is
# gitignored. Never commit it, and never paste script source into docs, issues or
# commits.
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/.." && pwd); cd "$PROJ"
PY=.venv/bin/python
LUAC=${LUAC:-build/luac4/luac}
[ -x "$LUAC" ] || LUAC=$(tools/build_luac4.sh)
$PY -I tools/lua_extract.py
$PY -I tools/lua4dec.py --all
$PY -I tools/lua4_roundtrip.py --luac "$LUAC"
