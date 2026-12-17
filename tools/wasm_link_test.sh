#!/usr/bin/env bash
# Compile every lifted file in src/recomp/gen to wasm32 and link them, with the stub
# runtime in tools/wasm/rt_linktest.c, into one module. Measures whether the game's
# own code goes to wasm unchanged (issue 047, docs/physics-step-plan.md § "wasm").
# Prints: compile errors, the runtime symbols the code needs, the module size.
set -eu
cd "$(dirname "$0")/.."
OUT=${1:-build/wasm-linktest}
mkdir -p "$OUT"
FLAGS="-O1 -msimd128 -msse2 -ffp-contract=off -w -Isrc/recomp/gen -Ithird_party/xboxrecomp/src/kernel -Ithird_party/xboxrecomp/src"
ls src/recomp/gen/*.c | xargs -P "$(nproc)" -I{} sh -c \
  'b=$(basename {} .c); emcc -c '"$FLAGS"' {} -o '"$OUT"'/$b.o 2> '"$OUT"'/$b.err || echo "FAIL $b"'
echo "compile errors: $(cat "$OUT"/*.err | grep -c 'error:' || true)"
for o in "$OUT"/recomp_*.o; do llvm-nm "$o"; done > "$OUT/nm.txt"
awk '$2 ~ /^[TDBt]$/ {print $NF}' "$OUT/nm.txt" | sort -u > "$OUT/def.txt"
awk '$1=="U" {print $2}' "$OUT/nm.txt" | sort -u > "$OUT/und.txt"
comm -23 "$OUT/und.txt" "$OUT/def.txt" > "$OUT/need.txt"
echo "runtime symbols needed: $(wc -l < "$OUT/need.txt") (game functions among them: $(grep -c '^sub_' "$OUT/need.txt" || true))"
emcc -c $FLAGS tools/wasm/rt_linktest.c -o "$OUT/rt_linktest.o"
emcc -O1 -msimd128 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=256MB --no-entry \
  -sERROR_ON_UNDEFINED_SYMBOLS=1 -sEXPORTED_FUNCTIONS=_sub_0012B2F0 \
  "$OUT"/recomp_*.o "$OUT/rt_linktest.o" -o "$OUT/dah_game.js" 2>&1 | grep -v 'warning' || true
ls -la "$OUT/dah_game.wasm"
