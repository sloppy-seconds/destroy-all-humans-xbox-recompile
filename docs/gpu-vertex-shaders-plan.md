# Plan: run NV2A vertex programs on the GPU (2026-12-05)

## Why

Measured 12-05 (farm, headless GPU path, `tools/bench_farm.sh` 150-270 s, n=1):
**15.23 flips/s** (~7.6 game fps against a 30 fps target).

`perf record -e cycles:u` over 15 s in the farm:
- **Main thread:** spin samples (`D3DDevice_GetVisibilityTestResult` 45.8% plus its caller
  `sub_000EA0D0` 19.5%) are 65.3% of *all* samples, while the main thread as a whole is 63.6%.
  So essentially all of its time goes to waiting. The game's own code is under 2%.
- **Executor thread:** ~95% of a core. Of its time, ~45% is the CPU vertex-program interpreter
  (`run_mac`, `vsh_run_decoded`, `dec_read`), ~15% is repacking vertices and building draws
  (`dah_gpu_draw`, `ddg_vertices`, `pack_color`, `backend_from_xf`), and ~6% is CPU
  clipping/triangle setup (`raster_xf_*`).
- Over the run: 2.2 M vertex-program batches and 669 M vertices, essentially all programmable.

The frame rate is the executor's throughput. The vertex work is embarrassingly parallel
and the GPU is idle, so moving it off the CPU is the main lever.
(`sub_000EA0D0` is the title's render-list interpreter. Command `0x11635904` reads a sun-flare
occlusion query and spins until it is ready. Decoupling that query is pointless while the
executor is the bottleneck. See "Not in scope".)

## Design

Today `raster_batch_program()` transforms every index on the CPU (`transform_vertex` →
`nv2a_vsh_run`), clips at the near plane, and hands the back end finished triangles in
surface pixels (`Nv2aBatch` / `Nv2aVertex`, `nv2a_backend.h`).

New path, per batch, when the back end accepts it:
1. **Executor (toolkit):** fetch each referenced vertex's inputs as float4 with the existing
   `fetch_attr`, so all attribute-format conversion stays in one place and inputs are
   bit-identical to today. Expand the primitive into a triangle-list index array. Hand the back end a
   *program batch*: inputs, indices, the program (decoded, or a hash plus generated GLSL),
   the 192 constants, plus the same surface, state, texture and combiner data as today.
   No `nv2a_vsh_run`, no CPU clip.
2. **GLSL generator (toolkit, portable C, `nv2a_vsh_glsl.c`):** the program becomes a GLSL
   function, instruction by instruction, mirroring `vsh_run_decoded`. Same read-before-write
   rule, masks, R1 pairing, a0 rounding (`floor(x+0.001)`), out-of-range constants reading
   c[0], RCC clamps, LOG/EXP/LIT definitions, and colour clamp in `vsh_finish`.
   Cached by program hash.
3. **Back end (`src/dah_gpu_draw.c`):** one vertex shader per program, made of the generated
   function plus a fixed epilogue that reproduces the current CPU post-processing:
   `backend_from_xf` (fog factor, texcoord normalisation per stage) and `ddg_vertices`
   (pixels → NDC with the y flip, per-vertex `ddg_depth_norm` clamp, `ndc*w` for perspective).
   It writes the same varyings the current fragment shaders read, so the fragment side is
   untouched. Constants go in as a 3 KB vertex uniform block per draw.
4. **Fallback:** the back end's `accepts_program()` decides up front, as `accepts()` does now.
   A refused batch takes today's CPU route unchanged. Refused initially:
   - `cxt_write` programs (they write c[] and their results depend on order)
   - batches with zpass counting on (occlusion query: only the CPU rasteriser counts pixels;
     see the defect note)
   - points and lines
   - fixed-function batches (essentially absent from the farm)

### Clipping difference to verify
The CPU path drops triangles with any w <= 0 and clips the rest at the near plane
(`raster_xf_clipped`, `xf_clip_poly`). The GPU clips in clip space (0 <= z <= w). These are
equivalent for normal geometry but must be compared on close-up geometry: phase 4's
screenshot diff covers this.

## Phases, each verified before the next

1. **Generator + differential test.** `RECOMP_VSH_CAPTURE=dir` makes the interpreter save each
   unique program it runs (words, start slot, constants, sample inputs and its own outputs).
   A standalone test tool compiles the generated GLSL into a compute shader, runs the captured
   inputs, and compares with the interpreter's outputs. Pass: exact on MOV/MUL/ADD/MAD/DP*/
   MIN/MAX/SLT/SGE paths; within a stated relative tolerance on RCP/RSQ/EXP/LOG/LIT (GPU
   transcendentals are not IEEE-exact). Every captured farm program must pass.
   **DONE 12-05.** `third_party/xboxrecomp/src/kernel/nv2a_vsh_glsl.{c,h}` (submodule branch
   `feat/vsh-glsl`, commit `7a89830`), `RECOMP_VSH_CAPTURE` in `nv2a_vsh_interp.c`, and
   `tools/vsh_gpu_check.c` (build line in its header; run headless with
   `SDL_VIDEODRIVER=offscreen`). Farm capture (`bench_farm.sh` to 200 s): **20 programs,
   3,675 records. All 20 match. Both plain-arithmetic programs match bit for bit (192/192).**
   The ILU programs differ only by GPU rounding: 113-176 of 192 records exact; the rest are
   within 1-64 ULP in `pos` (the epilogue's RCC; 64 ULP at x≈640 is 0.004 px). One program
   reaches 416 ULP in t1.x, but that is -0.00321793 vs -0.00321803: 1e-7 absolute after
   cancellation, invisible. Capture once per new area (hangar, other missions) before
   trusting coverage.
2. **Toolkit interface:** the program-batch hook in `nv2a_backend.h`, on a submodule branch
   (rule 3). Toolkit side only. With no hook registered nothing changes, checked by a bench.
   **DONE 12-05.** `Nv2aProgramBatch` and the optional `Nv2aBackend.draw_program` hook in
   `nv2a_backend.h`. `raster_batch_program_gpu()` in `nv2a_pb_exec.c` runs first in
   `raster_batch_program`, and a 0 return from it means the CPU path runs unchanged. It hands
   over one input set per distinct index (fetched like `transform_vertex`, cached like the xf
   cache), a triangle-list index array in the CPU loop's order and winding (strip
   alternation honoured), and the parameters of everything the CPU does after the program.
   It declines CXT_WRITE, `zpass_enable`, points and lines, programs with no FINAL, and
   anything `accepts()` refuses. `RECOMP_VSH_GPU=0` turns it off on the toolkit side. A back
   end without the hook (the clears-only one) is unaffected.
3. **Back end draws program batches.** Behind `DAH_GPU_VSH=1` (default off).
   **DONE 12-05**, in `dah_gpu_draw_program` (`src/dah_gpu_draw.c`). It compiles one vertex
   shader per program hash: the generated function plus an epilogue repeating
   transform_vertex (w fix-up, AA scale), raster_xf_clipped (the two planes as
   `gl_ClipDistance`, in the same clip space, so clipped vertices interpolate like the CPU's),
   backend_from_xf (8-bit colour quantisation, fog factor, texcoord scales) and ddg_vertices
   (NDC, depth map, ndc*w). Then it runs the normal `dah_gpu_draw` with a 256-byte/vertex
   input buffer, a 32-bit index buffer and a 3.2 KB vertex uniform block. The pipeline caches
   key on the program hash too. The rc cache now has a hash index and room for 4096 entries:
   it holds combiner × program pairs now, and its linear scan would have grown with them.
   `ddg_zalias` batches (stencil value taken from vertex 0's colour) are handed back to the
   CPU path. First run: all 20 farm programs compiled, nothing refused, no `Warning:` lines.
4. **Picture parity.** Headless runs with `DAH_SHOT_AT`, `DAH_GPU_VSH=0` vs `1`, same times
   (title, hangar, farm). Compare the shots; investigate every visible difference.
   **DONE 12-05** (`tools/gpu_shots.sh` at 30/60/150/200 s, shots in `/var/tmp/dah-shot-vsh{0,1}`).
   Pixels differing by more than 3%: 31, 331, 3237 and 5508 of 307,200. The diff images show
   no edges on static geometry (fence, trees, character, HUD), so positions agree to the pixel.
   Every difference is time-dependent: animated clouds, wind-swayed grass, and one projectile
   and its shadow. The two runs are at different points in play by then, because one is twice
   as fast. Not yet compared: close-up geometry crossing the near plane.
5. **Bench and default on.** `tools/bench_farm.sh` ×2 each way at 150-270 s, crash check at
   >= 400 s (rule 11). Flip the default only when parity holds.
   **DONE 12-05.** flips/s over 150-270 s: `DAH_GPU_VSH=0` 24.04 and 24.07; `=1` 63.93 and
   70.07 (**about 2.8×**). Crash check: `=1` alive at **420 s** (68.95 flips/s over 150-420 s).
   No crash markers or `Warning:` lines in any log. In that run, 11.5 M program batches went
   to the GPU and 446 k went to the CPU (CXT_WRITE, zpass, zalias). **Default is now on**;
   `DAH_GPU_VSH=0` restores the CPU route. Default run after the flip: 68.24 flips/s (150-200 s).

### Still open
- Near-plane clipping on close-up geometry has not been compared against the CPU route.
  Clip distances are used so it should match, but it has not been looked at.
- Capture and check (`RECOMP_VSH_CAPTURE` + `tools/vsh_gpu_check`) in other areas. Only the
  farm's 20 programs have been verified. A program that fails to translate falls back to the
  CPU path and logs `vsh: ... FAILED`.
- The next bottleneck has not been profiled. The sun-query spin (`docs/visibility-spin-brief.md`)
  may matter now that the executor is no longer saturated.
- Nothing committed. The toolkit changes are on submodule branch `feat/vsh-glsl`.

## Defect found while planning (pre-existing, not caused by this work)
With `DAH_GPU_DRAW=1`, program triangles go to the back end before the CPU rasteriser runs
(`raster_xf_triangle`, `nv2a_pb_exec.c:3435`), and only the CPU rasteriser increments
`zpass_count`. The sun-flare query therefore probably always reads 0 visible pixels on the
GPU path. SDL3 GPU has no occlusion queries. Likely fix: route zpass-enabled batches (tiny
quads) through the CPU rasteriser for counting, as phase 3's fallback already does. Unverified.

## Not in scope
- Answering the sun query from the previous frame. That gives no gain while the executor is the
  bottleneck, and it would mask the separate visibility-freeze bug (`docs/visibility-spin-brief.md`).
- Raw vertex buffers decoded on the GPU (step after this one, if `fetch_attr` shows up).
- Multithreading the interpreter (the alternative this replaces).
