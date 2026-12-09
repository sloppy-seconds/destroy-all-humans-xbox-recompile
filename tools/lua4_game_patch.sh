#!/usr/bin/env bash
# Make a copy of the Lua 4.0 source behave as the game's VM does, where it differs
# from stock (docs/lua-vm-validation.md, "Matching the game"). Edits <dir>/src and
# <dir>/include in place; link web/lua4/csrc/msvc_crt.c with the result.
#
#   tools/lua4_game_patch.sh <copied lua-4.0 dir, holding src/ and include/>
#
#   * unary minus is 0 - x (OP_MINUS, OP_PUSHNEGNUM): -(+0) is +0, a NaN keeps its sign
#   * number <-> text through the game's CRT: msvc_sprintf, msvc_strtod
#   * float -> int through the game's _ftol (64-bit truncate, low 32 bits), and
#     lua_getn's SSE cvttss2si
# Every edit is checked to apply exactly once.
set -euo pipefail
D=${1:?lua-4.0 dir}
CSRC=$(cd "$(dirname "$0")/../web/lua4/csrc" && pwd)
edit () {   # file, sed expression, text that must exist once before
  local f=$D/$1
  [ "$(grep -cF -- "$3" "$f")" = 1 ] || { echo "lua4_game_patch: '$3' not found once in $1" >&2; exit 1; }
  sed -i -e "$2" "$f"
}
edit src/lvm.c 's/nvalue(top) = -tf->knum\[GETARG_U(i)\];/nvalue(top) = 0 - tf->knum[GETARG_U(i)];/' \
  'nvalue(top) = -tf->knum[GETARG_U(i)];'
edit src/lvm.c 's/nvalue(top-1) = -nvalue(top-1);/nvalue(top-1) = 0 - nvalue(top-1);/' \
  'nvalue(top-1) = -nvalue(top-1);'
edit src/llimits.h 's/sprintf((s), NUMBER_FMT, (n))/msvc_sprintf((s), NUMBER_FMT, (n))/' \
  'sprintf((s), NUMBER_FMT, (n))'
edit src/llimits.h 's/strtod((s), (p))/msvc_strtod((s), (p))/' 'strtod((s), (p))'
edit src/llimits.h 's|^typedef LUA_NUM_TYPE Number;|#include "msvc_crt.h"\ntypedef LUA_NUM_TYPE Number;|' \
  'typedef LUA_NUM_TYPE Number;'
edit include/lauxlib.h 's/((int)luaL_check_number(L, n))/msvc_ftol(luaL_check_number(L, n))/' '((int)luaL_check_number(L, n))'
edit include/lauxlib.h 's/((long)luaL_check_number(L, n))/msvc_ftol(luaL_check_number(L, n))/' '((long)luaL_check_number(L, n))'
edit include/lauxlib.h 's/((int)luaL_opt_number(L, n,d))/msvc_ftol(luaL_opt_number(L, n,d))/' '((int)luaL_opt_number(L, n,d))'
edit include/lauxlib.h 's/((long)luaL_opt_number(L, n,d))/msvc_ftol(luaL_opt_number(L, n,d))/' '((long)luaL_opt_number(L, n,d))'
edit include/lauxlib.h 's|^#include "lua.h"|#include "lua.h"\n#include "msvc_crt.h"|' '#include "lua.h"'
edit src/lapi.c 's/return (int)nvalue(value);/return msvc_cvttss2si(nvalue(value));/' 'return (int)nvalue(value);'
edit src/lapi.c 's/return (int)max;/return msvc_cvttss2si(max);/' 'return (int)max;'
edit src/ltable.c 's/h = (unsigned long)(long)nvalue(key);/h = (unsigned long)msvc_ftol(nvalue(key));/' \
  'h = (unsigned long)(long)nvalue(key);'
edit src/lib/lstrlib.c 's/(unsigned int)luaL_check_number(L, arg)/(unsigned int)msvc_ftol(luaL_check_number(L, arg))/' \
  '(unsigned int)luaL_check_number(L, arg)'
sed -i 's/\bsprintf(buff, form,/msvc_sprintf(buff, form,/' "$D/src/lib/lstrlib.c"
[ "$(grep -c 'msvc_sprintf(buff, form,' "$D/src/lib/lstrlib.c")" = 4 ]
[ "$(grep -c 'msvc_ftol(luaL_' "$D/include/lauxlib.h")" = 4 ]
cp "$CSRC/msvc_crt.h" "$D/include/"
