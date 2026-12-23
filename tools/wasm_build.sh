#!/usr/bin/env bash
# Build the lifted game (src/recomp/gen) twice from the same sources with the wasm
# address translation (tools/wasm/xbox_ptr_fold.h): once to wasm32 with emcc, once
# natively with clang, each linked with tools/wasm/harness.c, so one routine can be
# run on a captured state by both and the outputs compared (issue 047,
# docs/physics-step-plan.md § "wasm"). Outputs in build/wasm (gitignored):
#   harness-native            native executable, the host CPU's rcpss/rsqrtss estimates
#                             (as the live game on this machine): compare with a capture
#   harness-native-exact      native, with the exact rcpss/rsqrtss wasm has: compare with wasm
#   harness.js / harness.wasm run with: node build/wasm/harness.js <args>
set -eu
cd "$(dirname "$0")/.."
OUT=build/wasm; G=$OUT/gen
mkdir -p "$G" "$G-exact" "$OUT/o-wasm" "$OUT/o-native" "$OUT/o-exact"
for f in src/recomp/gen/*.c src/recomp/gen/*.h; do ln -sf "$PWD/$f" "$G/"; done
# The one change: XBOX_PTR. Exactly one line must match, or stop.
rm -f "$G/recomp_types.h"
n=$(grep -c '^#define XBOX_PTR(addr) ((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset)$' src/recomp/gen/recomp_types.h)
[ "$n" = 1 ] || { echo "XBOX_PTR line not found exactly once ($n)"; exit 1; }
sed -e '/^#define XBOX_PTR(addr) ((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset)$/{r tools/wasm/xbox_ptr_fold.h' -e 'd}' \
    src/recomp/gen/recomp_types.h > "$G/recomp_types.h"
for f in src/recomp/gen/*.c src/recomp/gen/*.h; do ln -sf "$PWD/$f" "$G-exact/"; done
rm -f "$G-exact/recomp_types.h"
.venv/bin/python tools/wasm/exact_rcp.py "$G/recomp_types.h" "$G-exact/recomp_types.h"
KINC="-Ithird_party/xboxrecomp/src/kernel -Ithird_party/xboxrecomp/src"
COMMON="-O1 -msse2 -ffp-contract=off -w"
build() {  # build <compiler> <objdir> <extra flags> [gen dir]
  local G=${4:-$G}
  ls "$G"/recomp_*.c | xargs -P "$(nproc)" -I{} sh -c \
    'b=$(basename {} .c); [ '"$2"'/$b.o -nt {} ] && [ '"$2"'/$b.o -nt '"$G"'/recomp_types.h ] || '"$1"' -c '"$COMMON -I$G $KINC $3"' {} -o '"$2"'/$b.o 2> '"$2"'/$b.err || echo "FAIL $b"'
  for s in tools/wasm/rt_linktest.c tools/wasm/harness.c; do
    $1 -c $COMMON -I$G $KINC $3 "$s" -o "$2/$(basename "$s" .c).o"; done
}
build emcc "$OUT/o-wasm" "-msimd128"
build clang "$OUT/o-native" ""
build clang "$OUT/o-exact" "" "$G-exact"
echo "compile errors: wasm $(cat "$OUT"/o-wasm/*.err | grep -c 'error:' || true), native $(cat "$OUT"/o-native/*.err "$OUT"/o-exact/*.err | grep -c 'error:' || true)"
emcc -O1 -msimd128 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=256MB -sSTACK_SIZE=16MB \
  -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sERROR_ON_UNDEFINED_SYMBOLS=1 \
  "$OUT"/o-wasm/*.o -o "$OUT/harness.js" 2>&1 | grep -v warning || true
clang -O1 "$OUT"/o-native/*.o -lm -o "$OUT/harness-native"
clang -O1 "$OUT"/o-exact/*.o -lm -o "$OUT/harness-native-exact"
ls -la "$OUT/harness.wasm" "$OUT/harness-native" "$OUT/harness-native-exact"
