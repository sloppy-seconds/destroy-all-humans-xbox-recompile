# GPU diagnostic switches

Everything here is read from the environment by `src/dah_gpu_draw.c` and
`src/dah_gpu_sdl3.c`. Names are given exactly as the source spells them; the
behaviour column is what the switch actually does, which is not always what the
name suggests.

A default run of the GPU path emits two log lines. Add `DAH_GPU_STAT=1` for the
per-frame counters, or `DAH_GPU_TEX_LOG=1` for per-texture detail.

## Running the paths

| switch | effect |
|---|---|
| `DAH_GPU_SDL3=1` | use the SDL3 GPU device and window |
| `DAH_GPU_DRAW=1` | render batches on the GPU; unset falls back to the CPU rasteriser |
| `DAH_GPU_NOWIN=1` | create no window (headless rendering experiments) |
| `DAH_GPU_SCALE=n` | window scale factor |
| `DAH_GPU_DEBUG=1` | SDL GPU validation / debug device |
| `DAH_GPU_SELFTEST=1` | run the built-in draw self-test; pair with `DAH_GPU_DUMP` |

## Reading back what was rendered

Measurement is by readback, not screenshots: the window can land on another
workspace and a capture will silently show the desktop instead.

| switch | effect |
|---|---|
| `DAH_GPU_DUMP=<prefix>` | write the render target as PPM per flip |
| `DAH_GPU_DUMP_EVERY=n` | dump every n-th frame (dumps are slow; 1200-2000 is sane) |
| `DAH_GPU_DUMPTEX=1` | also dump textures, named by guest address |
| `DAH_GPU_DUMP_TARGET=<va>` | read a chosen target back immediately after a draw into it, which separates "nothing landed" from "landed and then overwritten" |
| `DAH_GPU_PROBE=x,y` | log every batch covering a pixel, with interpolated UVs and stage addresses |
| `RECOMP_FB_DUMP=<prefix>` | the CPU rasteriser's equivalent, BMP per flip — the ground truth for comparison |

`tools/texaudit.sh` compares GPU-decoded textures against the CPU decode by guest
address. `tools/uvsample.py <log> <x> <y>` samples decoded textures at the probe
pixel's UV instead of taking a whole-image mean.

## Rendering state

| switch | effect |
|---|---|
| `DAH_GPU_STAT=1` | per-frame counters: draws, verts, textures, rejects, stage histogram, render-target list |
| `DAH_GPU_BLEND_STATE=0` | stop honouring per-batch blend state; use the old fixed state |
| `DAH_GPU_COMBINE_RC=0` | stop translating the register combiner; use the guessed shader |
| `DAH_GPU_V1=1` | alias secondary vertex colour to primary (wrong, but it shows the term's size) |
| `DAH_GPU_V0_WHITE=1` | force vertex colour white — a discriminator, not a mode |
| `DAH_GPU_MAX_TEX=n` | cap stages per pipeline (defaults to 4) |
| `DAH_GPU_DEPTH_MAP=0` | stop mapping depth through `SET_CLIP_MIN/MAX` |
| `DAH_GPU_DEPTH_CLEAR=v` | depth clear value (assumed 1.0; not read from the title) |
| `DAH_GPU_DEPTH_CLEAR_EACH=0` | stop clearing depth per frame — **this is a trap**: depth then persists across frames and keeps the nearest value ever written |
| `DAH_GPU_NO_DEPTH=1` | disable depth test and write |
| `DAH_GPU_ATEST=0` | disable the alpha-test discard (it is on by default; on this title it is inert because nearly every fragment is opaque) |
| `DAH_GPU_ATEST_FUNC=0x204` | force the alpha-test function. The way to tell "implemented and inert" from "silently not wired up": force `0x204` with ref 254 and watch the frame lose pixels |
| `DAH_GPU_ATEST_REF=n` | force the alpha-test reference, 0..255 |
| `DAH_GPU_CULL=1` | honour `cull_enable`. **Off by default**: both front-face conventions darken the frame equally, so the arriving winding is inconsistent rather than reversed |
| `DAH_GPU_DW=0` | ignore `depth_write` and always write depth (the old hardcoded behaviour) |
| `DAH_GPU_FACE=0|1|2` | 0 = always counter-clockwise (old behaviour), 1 = honour `front_face`, 2 = force clockwise |
| `DAH_GPU_PIPE_NOCACHE=1` | create a fresh graphics pipeline for every draw instead of caching |
| `DAH_GPU_NO_BLEND=1` | disable blending |
| `DAH_GPU_NO_TEX=1` | draw everything untextured |
| `DAH_GPU_CLEARS=1` | pass the title's clear requests through instead of skipping them |
| `DAH_GPU_FORCE_CLEAR=<v>` | force a specific clear |

## Textures

| switch | effect |
|---|---|
| `DAH_GPU_TEX_LOG=1` | per-texture creation lines, plus blend-state lines |
| `DAH_GPU_TEX_NOCACHE=1` | bypass the texture cache entirely. Surfaces we rasterise into change every frame, so a cached copy is stale by construction; this is the switch that proves it |
| `DAH_GPU_SURFACE_NOCACHE=1` | bypass the cache only for textures matching a render-target address |
| `DAH_GPU_TEX_RAW=1` | upload raw bytes without swizzle/format conversion |
| `DAH_GPU_BC_RAW=1` | upload block-compressed bytes without decoding (produces garbage deliberately) |
| `DAH_GPU_TEX_DUP=1` | bind stage 0 into every stage slot — isolates binding problems from texture-content problems |
| `DAH_GPU_TEX_FLAT=1` | flat shading in the shader |
| `DAH_GPU_TEX_PATTERN=1` | upload a synthetic pattern instead of guest bytes |
| `DAH_GPU_TEX_NOUPLOAD=1` | create textures but never upload pixels |
| `DAH_GPU_TEX_NOREL=1` | disable the zombie-parking release path (use-after-free experiments) |
| `DAH_GPU_UV_DEBUG=1` | encode UVs into the output colour to verify mapping |
| `DAH_GPU_COL_FLAT=1` | flat vertex colour output |

## Isolating one draw or surface

| switch | effect |
|---|---|
| `DAH_GPU_ONLY_TEX=<va>` | draw only batches whose stage 0 is `<va>`. **Not** "the same draws minus one texture": it returns NULL from the texture lookup, which changes the stage count and therefore the compiled pipeline |
| `DAH_GPU_SKIP_TEX=<va>` | skip whole batches whose stage 0 is `<va>` — the clean isolation, since every other batch's pipeline is untouched |
| `DAH_GPU_SKIP_MULTI=1` | skip multi-stage batches |
| `DAH_GPU_SKIP_ADDITIVE=1` | skip batches with blending on and src = dst = ONE |
| `DAH_GPU_SKIP_BLIT=1` | skip blit quads |
| `DAH_GPU_SKIP_DRAW=1` | skip all drawing (global latch) |
| `DAH_GPU_SKIP_VB=1` | skip vertex-buffer binding |
| `DAH_GPU_BATCH_LOG=n` | log the first n batches |
| `DAH_GPU_BATCH_EVERY=n` | log every n-th batch |
| `DAH_GPU_BATCH_OF=<va>` | log the full batch and combiner block for batches whose stage 0 is `<va>`, and count how many actually reach `SDL_DrawGPUPrimitives` |
| `DAH_GPU_BATCH_TARGET=<va>` | log batches rasterising into `<va>`. Combined with `BATCH_OF` it ANDs, which is how the front-buffer wipes were found |
| `DAH_GPU_BIND_LOG=1` | log texture binds |
| `DAH_GPU_VERT_LOG=1` | per-batch window-space bounds, rhw range, off-surface count, clip z range, depth function; `=2` also logs the first batch into every distinct surface |
| `DAH_GPU_TEX_MAX=<n>` | cap texture dumps |

## Surface coherence (the ocean problem)

These are the switches that were built to attack the empty-surface problem. None of
them fixes it; see the plan document for why.

| switch | effect |
|---|---|
| `DAH_GPU_FEEDBACK=1` | bind a live render target when a batch samples an address we rasterise into at the same size. Defaults off: binding `0x80606000` live drops the frame mean from 0.0996 to 0.0096 |
| `DAH_GPU_FEEDBACK_ONLY=<va>` | restrict feedback to one surface — the bisect that localised the catastrophe |
| `DAH_GPU_FEEDBACK_NOT=<va>` | exclude one surface from feedback |
| `DAH_GPU_FEEDBACK_DUMP=1` | dump a target at bind time, which distinguishes an ordering problem from a read-while-written hazard |
| `DAH_GPU_RT_PERSIST=1` | keep colour targets loaded across frames instead of clearing |
| `DAH_GPU_WRITEBACK=1` | write the downloaded frame back into guest memory at flip. Lands correctly but is structurally too late for in-frame reads |

## Framebuffer overrides

`DAH_GPU_FB_VA`, `DAH_GPU_FB_W`, `DAH_GPU_FB_H`, `DAH_GPU_FB_PITCH` override the
assumed front-buffer address and geometry.

## Habits that these switches exist to enforce

- **A switch that cannot express "off" is worse than no switch.** `ddg_env()` returns
  0 for both unset and set-to-zero, so a default written as `ddg_env(X) ? ddg_env(X)
  : 1` silently turns an explicit `0` back into `1`. Several controls in this
  investigation were actually running the feature they claimed to disable, which is
  why four supposedly different configurations produced four identical numbers.
  Presence of the variable decides; its value selects.

- **Change one switch at a time.** Two switches in one run interact and produce
  results that look like the thing under test.
- **Run a control.** Before a measurement becomes a diagnosis, take the same
  measurement on unrelated input. It costs one command.
- **A truncated grep is not absence.** `grep | head -N` stopping early has twice
  looked like missing code that was present.
- **A partial total is not a total.** Reading the first periodic log line as the
  final answer once reported "zero feedback binds" where the real count was 176,848.
- **Verify every crop.** Render the crop next to the full frame and look at it
  before trusting its numbers.
- **Global latches are dangerous.** `ddg_skip_draw` is global; assigning to it from
  per-batch code latches it off for every later batch in the run. Per-batch skips
  use a local.
