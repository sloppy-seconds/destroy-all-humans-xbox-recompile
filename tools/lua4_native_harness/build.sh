#!/usr/bin/env bash
# Build the stock Lua 4.0 side of the VM differential test (docs/lua-vm-validation.md).
#
#   tools/lua4_native_harness/build.sh     -> build/lua4_native/lua4_harness (prints its path)
#
# Lua 4.0 (2000-11-06, the release the game links, not 4.0.1) from lua.org (MIT),
# fetched once into references/lua40-dl/ (gitignored) and checked against its SHA-256.
# LUA40_SRC=<dir> uses an existing lua-4.0 tree. Built with LUA_NUM_TYPE=float, as the
# game is, with a 32-bit `long` (below). Only the libraries the game links:
# base, string, math.
#
# GAME=1 builds build/lua4_native_game/lua4_harness instead: the same, plus
# tools/lua4_game_patch.sh and web/lua4/csrc/msvc_crt.c, i.e. the VM as the game
# has it (unary minus, the MSVC CRT's number text and float -> int). Its output
# should equal the game's line for line, except the math library (x87 at single
# precision, docs/lua-vm-validation.md).
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
SHA=b476abc737bf82781cb215e59a259bf23adbdc82425907b51f37ba29c0e71337
SRC=${LUA40_SRC:-$PROJ/references/lua40-dl/lua}
if [ ! -f "$SRC/src/lvm.c" ]; then
  mkdir -p "$PROJ/references/lua40-dl"
  tgz=$PROJ/references/lua40-dl/lua-4.0.tar.gz
  [ -f "$tgz" ] || curl -fsSL -o "$tgz" https://www.lua.org/ftp/lua-4.0.tar.gz
  echo "$SHA  $tgz" | sha256sum -c --quiet
  tar xzf "$tgz" -C "$PROJ/references/lua40-dl"
  SRC=$PROJ/references/lua40-dl/lua
fi
grep -q '"Lua 4.0"' "$SRC/include/lua.h"
GAME=${GAME:-0}
OUT=$PROJ/build/lua4_native
[ "$GAME" = 1 ] && OUT=$PROJ/build/lua4_native_game
rm -rf "$OUT"; mkdir -p "$OUT/obj"
cp -r "$SRC/src" "$SRC/include" "$OUT/"
SRC=$OUT
[ "$GAME" = 1 ] && "$PROJ/tools/lua4_game_patch.sh" "$SRC"
# The one change: on this 64-bit host `long` is 64 bits, on the Xbox 32 (ILP32). Lua 4.0
# keeps instructions, string hashes and the GC counters in `unsigned long`, so they are
# made `unsigned int` here, as the game has them. Without this, an instruction that
# overflows (`-33554431' compiles to one) wraps differently and collectgarbage(n)
# clamps every threshold to -1 (lapi.c: GCscale(ULONG_MAX)).
grep -q '^typedef unsigned long Instruction;' "$SRC/src/llimits.h"
sed -i 's/unsigned long/unsigned int/g; s/ULONG_MAX/UINT_MAX/g; s/(long)/(int)/g' \
  "$SRC"/src/*.c "$SRC"/src/*.h
CC=${CC:-cc}
# -ffp-contract=off: no fused multiply-add, so each float operation rounds as the
# game's SSE code does
CFLAGS="-O1 -w -ffp-contract=off -DLUA_NUM_TYPE=float -I$SRC/include -I$SRC/src"
for f in "$SRC"/src/*.c "$SRC"/src/lib/lauxlib.c "$SRC"/src/lib/lbaselib.c \
         "$SRC"/src/lib/lstrlib.c "$SRC"/src/lib/lmathlib.c; do
  [ "$(basename "$f")" = ltests.c ] && continue
  $CC $CFLAGS -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
EXTRA=""
[ "$GAME" = 1 ] && EXTRA="$PROJ/web/lua4/csrc/msvc_crt.c"
$CC $CFLAGS "$PROJ/tools/lua4_native_harness/harness.c" $EXTRA "$OUT"/obj/*.o -lm -o "$OUT/lua4_harness"
echo "$OUT/lua4_harness"
