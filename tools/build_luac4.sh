#!/usr/bin/env bash
# Build the Lua 4.0 compiler that tools/lua4_roundtrip.py proves decompiled scripts with.
#
#   tools/build_luac4.sh            -> build/luac4/luac   (prints its path)
#
# It must compile exactly as the game's compiler did:
#   * LUA_NUM_TYPE=float: the game's chunks declare 4-byte numbers;
#   * no luaU_optchunk: stock luac merges duplicate constants before dumping, and the
#     game's chunks keep them (lparser.c's string_constant() makes one whenever a
#     nested function reuses a string), so their compiler skipped that pass.
#
# Source: Lua 4.0.1 from lua.org (MIT), fetched once into references/ (gitignored)
# and checked against its SHA-256. LUA4_SRC=<dir> uses an existing lua-4.0.x tree.
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/.." && pwd)
SHA=df746e149cf6939e90009d2e540eee918d585b4d1bc6d68b19316a050d484d2a
SRC=${LUA4_SRC:-$PROJ/references/lua-4.0.1}
if [ ! -f "$SRC/src/lparser.c" ]; then
  tgz=$PROJ/references/lua-4.0.1.tar.gz
  [ -f "$tgz" ] || curl -fsSL -o "$tgz" https://www.lua.org/ftp/lua-4.0.1.tar.gz
  echo "$SHA  $tgz" | sha256sum -c --quiet
  tar xzf "$tgz" -C "$PROJ/references"
fi
OUT=$PROJ/build/luac4
rm -rf "$OUT"; mkdir -p "$OUT/obj"
cp -r "$SRC/src" "$SRC/include" "$OUT/"
# the one change: do not run luaU_optchunk
grep -q '^ if (dumping) luaU_optchunk(tf);' "$OUT/src/luac/luac.c"
sed -i 's|^ if (dumping) luaU_optchunk(tf);| /* no luaU_optchunk: the game was compiled without it */|' "$OUT/src/luac/luac.c"
CC=${CC:-cc}
for f in "$OUT"/src/*.c; do
  "$CC" -O1 -w -DLUA_NUM_TYPE=float -I"$OUT/include" -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
# the core goes in an archive so luac's stubs.c wins over its definitions at link time
ar rcs "$OUT/liblua.a" "$OUT"/obj/*.o
"$CC" -O1 -w -DLUA_NUM_TYPE=float -I"$OUT/include" -I"$OUT/src" "$OUT"/src/luac/*.c \
  "$OUT/liblua.a" -lm -o "$OUT/luac"
echo "$OUT/luac"
