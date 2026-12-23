#!/usr/bin/env bash
# Build Lua 4.0 as WebAssembly, configured and patched to behave as the game's VM,
# for web/lua4.
#
#   tools/build_lua4_wasm.sh     -> build/lua4wasm/lua4.mjs + lua4.wasm
#                                   build/lua4wasm/lua4native (native, for the tests)
#
# The game links Lua 4.0 (2000-11-06), not 4.0.1, with LUA_NUM_TYPE=float
# (docs/lua-api.md, "The Lua VM in the executable"). Its configuration, and how it
# is reproduced here:
#   * libraries base, string, math only; no io, no debug    -> web/lua4/csrc/lua4_shim.c
#   * math without random/randomseed                        -> the one source edit below
#   * print/_ALERT and lstate.c's errormessage go to a host  -> the shim re-registers them
#   * lua_dofile asks a host file hook for a buffer          -> -Dlua_dofile=... on ldo.c
#   * the allocator is the default (realloc/free)            -> nothing to do
#   * unary minus as 0 - x; the MSVC CRT's number <-> text and float -> int
#                                                            -> tools/lua4_game_patch.sh
#                                                               + csrc/msvc_crt.c
#   * the math library as the x87 computes it at 24-bit precision
#                                                            -> csrc/x87_math.c
# The last two lines are what the game measurably does differently from stock 4.0
# (docs/lua-vm-validation.md, "Matching the game").
# The shim also hooks lua_error (-Dlua_error=... on ldo.c) to record each error's
# message for the host; stock behaviour is unchanged.
#
# The one source edit: lmathlib.c's registration table loses its "random" and
# "randomseed" entries. The game's table lacks them, and removing them after
# registration (setting the globals to nil) would leave different keys in the
# globals table's hash part, which `next` order can show.
#
# Source: Lua 4.0 from lua.org (TeCGraf licence, permissive), fetched once into
# references/ (gitignored) and checked against its SHA-256. LUA4_SRC=<dir> uses an
# existing unpacked lua-4.0 tree (the directory holding src/ and include/).
# Needs emcc (brew install emscripten) and cc.
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/.." && pwd)
SHA=b476abc737bf82781cb215e59a259bf23adbdc82425907b51f37ba29c0e71337
SRC=${LUA4_SRC:-$PROJ/references/lua-4.0/lua}
if [ ! -f "$SRC/src/lparser.c" ]; then
  tgz=$PROJ/references/lua-4.0.tar.gz
  [ -f "$tgz" ] || curl -fsSL -o "$tgz" https://www.lua.org/ftp/lua-4.0.tar.gz
  echo "$SHA  $tgz" | sha256sum -c --quiet
  mkdir -p "$PROJ/references/lua-4.0"
  tar xzf "$tgz" -C "$PROJ/references/lua-4.0"   # unpacks to lua/
fi
grep -q 'Lua 4.0"' "$SRC/include/lua.h" || { echo "not Lua 4.0: $SRC" >&2; exit 1; }

EMCC=${EMCC:-$(command -v emcc || echo /home/linuxbrew/.linuxbrew/bin/emcc)}
CC=${CC:-cc}
SHIM=$PROJ/web/lua4/csrc
OUT=$PROJ/build/lua4wasm
rm -rf "$OUT"; mkdir -p "$OUT/obj-wasm" "$OUT/obj-native"
cp -r "$SRC/src" "$SRC/include" "$OUT/"

# the one source edit: drop random/randomseed from the math library's table
M=$OUT/src/lib/lmathlib.c
grep -q '^{"random",     math_random},$' "$M"
grep -q '^{"randomseed", math_randomseed}$' "$M"
sed -i -e '/^{"random",     math_random},$/d' -e '/^{"randomseed", math_randomseed}$/d' "$M"
! grep -q '"random' "$M"

"$PROJ/tools/lua4_game_patch.sh" "$OUT"

CORE="lapi lcode ldebug ldo lfunc lgc llex lmem lobject lparser lstate lstring ltable ltm lundump lvm lzio"
LIBS="lauxlib lbaselib lstrlib lmathlib"
DEFS="-DLUA_NUM_TYPE=float"
# math_random/math_randomseed are now unreferenced statics: that warning is expected.
flags_for () {
  case $1 in
    ldo) echo "-Dlua_dofile=lua4_stock_dofile -Dlua_error=lua4_stock_error";;
    lmathlib) echo "-Wno-unused-function";;
  esac
}
srcfile () { case " $CORE " in *" $1 "*) echo "$OUT/src/$1.c";; *) echo "$OUT/src/lib/$1.c";; esac; }

# --- wasm ---
for f in $CORE $LIBS; do
  # shellcheck disable=SC2046
  "$EMCC" -O2 -Wall $DEFS $(flags_for "$f") -I"$OUT/include" -I"$OUT/src" \
    -c "$(srcfile "$f")" -o "$OUT/obj-wasm/$f.o"
done
"$EMCC" -O2 -Wall $DEFS -I"$OUT/include" -I"$OUT/src" -c "$SHIM/lua4_shim.c" -o "$OUT/obj-wasm/lua4_shim.o"
"$EMCC" -O2 -Wall -I"$OUT/include" -c "$SHIM/msvc_crt.c" -o "$OUT/obj-wasm/msvc_crt.o"
"$EMCC" -O2 -Wall -ffp-contract=off -I"$OUT/include" -c "$SHIM/x87_math.c" -o "$OUT/obj-wasm/x87_math.o"

EXPORTS=_malloc,_free,_lua4_open,_lua_close,_lua_gettop,_lua_settop,_lua_pushvalue,\
_lua_insert,_lua_stackspace,_lua_type,_lua_tonumber,_lua_tostring,_lua_strlen,\
_lua_touserdata,_lua_tag,_lua_topointer,_lua_pushnil,_lua_pushnumber,_lua_pushlstring,\
_lua_newtable,_lua_ref,_lua_getref,_lua_unref,_lua4_pushhost,_lua4_pushusertag,\
_lua4_call,_lua4_gettable,_lua4_settable,_lua4_next,_lua4_getglobal,_lua4_setglobal,\
_lua4_gc,_lua4_dobuffer,_lua4_load,_lua4_clearerror,_lua4_errmsg,_lua4_errtrace,\
_lua_getgccount,_lua_getgcthreshold
"$EMCC" -O2 "$OUT"/obj-wasm/*.o -o "$OUT/lua4.mjs" \
  -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createLua4Module \
  -sENVIRONMENT=node,web -sFILESYSTEM=0 -sALLOW_MEMORY_GROWTH=1 \
  -sSUPPORT_LONGJMP=emscripten \
  -sEXPORTED_FUNCTIONS="$EXPORTS" -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAP32

# --- native, for the comparison tests (stock print/_ALERT to stdout/stderr) ---
for f in $CORE $LIBS; do
  # shellcheck disable=SC2046
  "$CC" -O2 -Wall $DEFS $(flags_for "$f" | sed 's/-Dlua_[a-z]*=[a-z0-9_]*//g') \
    -I"$OUT/include" -I"$OUT/src" -c "$(srcfile "$f")" -o "$OUT/obj-native/$f.o"
done
"$CC" -O2 -Wall -ffp-contract=off $DEFS -I"$OUT/include" "$SHIM/native_runner.c" "$SHIM/msvc_crt.c" "$SHIM/x87_math.c" "$OUT"/obj-native/*.o -lm \
  -o "$OUT/lua4native"

ls -l "$OUT/lua4.mjs" "$OUT/lua4.wasm" "$OUT/lua4native" | awk '{print $5, $NF}'
