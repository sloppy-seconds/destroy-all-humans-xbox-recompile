#!/usr/bin/env bash
# Build the whole game -- the lifted code, the toolkit's runtime and our own
# src/ -- as one wasm module that runs headless in node (issue 052,
# docs/physics-step-plan.md § "wasm"). The same sources as the native link
# (build.ninja's dah_recomp), with three differences, each stated where it is made:
#   * the lifted code's memory accesses rewritten by tools/wasm/memops.py so device
#     registers reach their models without a page trap (tools/wasm/xbox_wasm_memops.h);
#   * the toolkit's host memory layout replaced by its __EMSCRIPTEN__ branches
#     (branch feat/wasm-runtime of third_party/xboxrecomp: guest VA == wasm address);
#   * the host front ends (SDL3 window, audio out, pads; the GPU draw path) left out:
#     tools/wasm/boot_stubs.c says what each stub answers.
# Output: build/wasm-boot/dah.js + dah.wasm.  Run: tools/wasm_boot_run.sh
set -eu
cd "$(dirname "$0")/.."
OUT=build/wasm-boot; G=$OUT/gen
mkdir -p "$G" "$OUT/o"
TP=third_party/xboxrecomp/src

# 1. the lifted code, rewritten (only files whose source is newer)
n=$(grep -c '^#define XBOX_PTR(addr) ((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset)$' src/recomp/gen/recomp_types.h)
[ "$n" = 1 ] || { echo "XBOX_PTR line not found exactly once ($n)"; exit 1; }
for f in src/recomp/gen/*.c src/recomp/gen/recomp_types.h; do
  b=$(basename "$f")
  if [ ! "$G/$b" -nt "$f" ] || [ ! "$G/$b" -nt tools/wasm/memops.py ]; then
    .venv/bin/python tools/wasm/memops.py "$f" "$G/$b" >> "$OUT/memops.log" &
  fi
done
wait
for f in src/recomp/gen/*.h; do [ "$(basename "$f")" = recomp_types.h ] || ln -sf "$PWD/$f" "$G/"; done
# the one line of recomp_types.h that changes: XBOX_PTR, now the fold + LD/ST
sed -i -e '/^#define XBOX_PTR(addr) ((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset)$/{r tools/wasm/xbox_wasm_memops.h' -e 'd}' "$G/recomp_types.h"
grep -q 'xbox_wasm_va((uint32_t)(addr))' "$G/recomp_types.h" || { echo "memops header not in place"; exit 1; }

INC="-I$G -Isrc -Isrc/recomp -Ithird_party/xboxrecomp/include -I$TP -I$TP/kernel -I$TP/platform \
 -I$TP/d3d -I$TP/audio -I$TP/apu -I$TP/input -I$TP/usb -I$TP/nv2a -I$TP/video -Ithird_party/pl_mpeg"
CFLAGS="-O2 -std=gnu11 -ffp-contract=off -msimd128 -msse2 -pthread -w -DNDEBUG -DNOMINMAX -DWIN32_LEAN_AND_MEAN"

# 2. the runtime: the native link's toolkit sources, minus the SDL3 front ends
RT="$TP/platform/host_time.c $TP/platform/win32_compat.c $TP/platform/recomp_exit_hook.c
 $TP/apu/apu_core.c $TP/apu/apu_dsp.c $TP/apu/apu_mmio_hook.c $TP/apu/apu_vp.c $TP/apu/apu_wav.c
 $TP/audio/dsound_device.c $TP/audio/wma_decoder.c
 $TP/input/input_map.c $TP/input/keyboard.c
 $(ls $TP/kernel/*.c)
 $TP/nv2a/nv2a_core.c $TP/nv2a/nv2a_mmio_hook.c
 $TP/usb/ohci.c $TP/usb/usb_gamepad.c
 $TP/video/video_player.c $TP/video/video_pump.c"
# 3. ours: the native GAME_SOURCES minus the GPU draw path and the intro movie
OURS="src/main.c src/recomp_manual.c src/dah_route.c src/dah_vr_input.c src/dah_vr_input_source.c src/dah_vr_view.c src/dah_vr_math.c src/dah_coverage.c tools/wasm/boot_paths.c
 src/dah_settings.c $(ls src/readable/*.c) src/dah_lua_selftest.c src/dah_lua_eval.c
 src/dah_lua_trace.c src/dah_scene_trace.c src/dah_capture.c src/dah_fb_stub.c tools/wasm/boot_stubs.c
 src/dah_gpu_webgl.c src/dah_rc_glsl.c"

compile() {  # compile <src> : object name from the path, rebuilt when older
  local s=$1 o
  o=$OUT/o/$(echo "$s" | tr '/' '_' | sed 's/\.c$/.o/')
  if [ ! "$o" -nt "$s" ] || [ ! "$o" -nt "$G/recomp_types.h" ]; then
    emcc -c $CFLAGS $INC "$s" -o "$o" 2> "$o.err" || echo "FAIL $s"
  fi
}
export -f compile; export OUT G CFLAGS INC
printf '%s\n' $G/recomp_*.c $RT $OURS | xargs -P "$(nproc)" -I{} bash -c 'compile {}'
echo "compile errors: $(cat "$OUT"/o/*.err | grep -c 'error:' || true)"

# 4. link: 4 GB - 64 KB of shared memory, the module's own data from 0x84000000,
#    so guest RAM, the contiguous window and the apertures sit at their own VAs
emcc -O2 -pthread -sPROXY_TO_PTHREAD -sMAX_WEBGL_VERSION=2 -sMIN_WEBGL_VERSION=2 -lGL -sPTHREAD_POOL_SIZE=64 -sPTHREAD_POOL_SIZE_STRICT=0 \
  -sINITIAL_MEMORY=4294901760 -sMAXIMUM_MEMORY=4294901760 -sGLOBAL_BASE=$((0x84000000)) \
  -sSTACK_SIZE=8MB -sDEFAULT_PTHREAD_STACK_SIZE=2MB -sNODERAWFS=1 -sEXIT_RUNTIME=1 \
  -sERROR_ON_UNDEFINED_SYMBOLS=1 -sALLOW_BLOCKING_ON_MAIN_THREAD=1 \
  --pre-js tools/wasm/boot_pre.js "$OUT"/o/*.o -o "$OUT/dah.js" 2>&1 | grep -v "warning:" | head -60 || true
ls -la "$OUT/dah.wasm" 2>/dev/null || echo "link failed"

# 5. the browser link (WEB=1): the same objects, run in a Worker the page creates;
#    the disc and saves come from the dev server (tools/wasm/web_pre.js). Output
#    build/wasm-web/dah.js + dah.wasm, served by web/render's dev server at /wasm/.
if [ "${WEB:-0}" = 1 ]; then
  mkdir -p build/wasm-web
  emcc -O2 -pthread -sPROXY_TO_PTHREAD -sMAX_WEBGL_VERSION=2 -sMIN_WEBGL_VERSION=2 -lGL -lidbfs.js -sPTHREAD_POOL_SIZE=${WEB_POOL:-64} -sPTHREAD_POOL_SIZE_STRICT=0 \
    -sINITIAL_MEMORY=4294901760 -sMAXIMUM_MEMORY=4294901760 -sGLOBAL_BASE=$((0x84000000)) \
    -sSTACK_SIZE=8MB -sDEFAULT_PTHREAD_STACK_SIZE=2MB -sENVIRONMENT=worker -sFORCE_FILESYSTEM=1 \
    -sERROR_ON_UNDEFINED_SYMBOLS=1 -sALLOW_BLOCKING_ON_MAIN_THREAD=1 \
    -sEXPORTED_FUNCTIONS=_main,_dah_web_pad_addr,_dah_web_frame_addr,_dah_web_audio_addr \
    --pre-js tools/wasm/web_pre.js "$OUT"/o/*.o -o build/wasm-web/dah.js 2>&1 | grep -v "warning:" | head -60 || true
  ls -la build/wasm-web/dah.wasm 2>/dev/null || echo "web link failed"
fi
