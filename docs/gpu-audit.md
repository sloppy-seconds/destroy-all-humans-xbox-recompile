# GPU draw path audit: ours vs the SDL3 toolkit vs xemu

Started 2026-12-04, after the first GPU-path run since the pushbuffer fix
(`docs/session-log-2026-12-04.md` entry 33): the farm loads at ~14 fps, but colour is
washed out everywhere and much geometry is missing. The pushbuffer fix did not cure it,
so the defects are in our renderer.

## The three implementations

| | where | size | role |
|---|---|---|---|
| ours | `src/dah_gpu_draw.c`, `src/dah_gpu_sdl3.c` | ~4,300 lines | what runs (`DAH_GPU_DRAW=1`) |
| SDL3 toolkit | `references/sdl3-xboxrecomp/src/kernel/sdlgpu/` (+ `docs/sdl-gpu-renderer.md`) | ~4,500 lines | same API, same executor contract, newer: LRU surfaces, ownership model, GPU vertex programs |
| xemu | `references/xemu-src/hw/xbox/nv2a/pgraph/` (`glsl/psh.c`, `vk/`, `texture.c`, `surface.h`) | large | **gold standard** for NV2A semantics; not usable directly |

Rule for disagreements: xemu decides *what the hardware does*; the toolkit is a guide
to *how to do it in SDL3 within the executor contract*. The CPU rasteriser
(`nv2a_combiner.c`, `sample_tex`) is a third, runnable, reference: it renders this
title correctly.

## Findings

| # | area | finding | evidence | status |
|---|---|---|---|---|
| 1 | combiner GLSL | the alpha-replicate input (`0x10` channel bit, RGB portion) read **red** (`.xxx`), not alpha | xemu `psh.c:get_input_var` `.aaa`; CPU `nv2a_combiner.c:82` `in.alpha ? r[3]` | fixed (`.www`) |
| 2 | render targets | 8 slots, never released; a 9th distinct surface **drops every draw to it** (`out of render target slots`, 299,534 times in one farm session) | `dah_gpu_draw.c:ddg_targets`; toolkit `sdlgpu_surface.inc.c` evicts LRU and downloads first; xemu keeps a surface list | fixed: 32 slots, LRU eviction keyed by (address, size) like the toolkit, released through the fence-deferred retire queue. Farm: 0 refusals, 0 evictions (it uses 9-32 surfaces). No download before eviction yet |
| 3 | texture formats | 6 NV2A formats mapped (A8R8G8B8/X8R8G8B8, A4R4G4B4, A8, DXT1/3/5); any other draws **untextured** (seen: 0x3A). R5G6B5, X1R5G5B5, A1R5G5B5, L8, AL8, etc. absent | `ddg_tex_format`; CPU `sample_tex` covers more; xemu `texture.c` format table | measured: **0** stage-0 draws refused in the farm; the one format seen, 0x3A SZ_A8B8G8R8 on a later stage, added. Not a farm problem |
| 5 | texcoords | the back-end vertex carries **one** `u,v`; all four stages sample with stage 0's coordinates, normalised by stage 0's size. Lightmaps, detail and environment maps on stages 1-3 land wrong | `nv2a_backend.h` `Nv2aVertex`; our shader `texture(sK, vUV)`; the CPU path and xemu use per-stage texcoords; the toolkit's newer `sdlgpu_xf`/`sdlgpu_vp` run the vertex stage itself | done: executor passes `tc[4][4]`; the combiner shader samples each stage by its `stage_program` mode (NONE -> 0,0,0,1; PROJECT2D/3D -> s/q,t/q; PASSTHRU -> coords). Unhandled modes seen: 3 (cube map) and 15 (dependent AR) on stage 1, drawn as 2D. **No visible change in the farm** (`docs/img/gpu-farm-stages-2026-12-04.png`) |
| 8 | surface size / clip | the back end got only the **clip** size, no origin, and sized its target from it: every HUD element drawn with a narrowed clip became a private tiny texture (120x107, 574x25, 135x54, 68x36, 150x18, 55x32 at the back-buffer addresses), never presented and drawn off its edge | stats run `render targets:` list; toolkit sizes `clip_x + clip_w` and scissors to the clip (`sdlgpu_surface.inc.c:181`, `sdlgpu_draw.inc.c:267`); xemu `surface_shape.clip_x` | fixed: executor passes `clip_x/clip_y`; one target per address sized to the whole buffer (pitch width, largest clip height), scissor = clip. Farm: 6 targets instead of ~18; HUD bars, radar, beam reticle back |
| 6 | surface aliasing | the title draws a 640x480 back buffer and a 55x32 surface **at the same address** every frame. On hardware the small one writes the corner of the same memory; we keep two textures. (Evicting by address alone recreated the back buffer several times a frame: 6.9 fps, contents lost; reverted) | gpufix2 run log | resolved by finding 8: the 55x32 was a HUD clip of the back buffer |
| 7 | texture upload | **swizzled textures were uploaded raw**, as if linear: every SZ_ format (0x06, 0x07, 0x04...) reached the GPU scrambled -- average colour kept, detail lost | no unswizzle anywhere in `dah_gpu_draw.c`; CPU `sample_tex` unswizzles (`d3d8_format_is_swizzled` -> `swizzle_offset`); xemu `texture.c` unswizzles on upload | fixed: `xbox_unswizzle_rect` into the transfer buffer in `ddg_tex_upload` (both first upload and re-upload) |
| 9 | interpolation | positions sent with w = 1, so every attribute interpolated linearly in screen space (affine texture warp) | xemu/Vulkan: clip-space w | done: (ndc*w, w) from rhw; `DAH_GPU_PERSP=0` reverts. No visible change in the farm frame |
| 10 | texture formats | 16-bit formats mapped straight onto SDL formats (A4R4G4B4 -> B4G4R4A4, likely different nibble order) | toolkit decodes every format to BGRA8 with the CPU sampler | done: all but 32-bit/DXT decoded via `nv2a_backend_decode_texture`. No visible change on the title screen |
| 11 | **depth** | depth buffer **cleared at the start of every render pass = every batch**, so depth only worked within a batch | `ddg_depth_clear_each` default 1; comments say "per frame" | **fixed** (default 0). Title: purple band inside the saucer gone, saucer matches CPU. Farm: **character, big tree, fence, grass now drawn** |
| 12 | **clears** | title's depth/stencil (and mid-frame colour) clears never reached the GPU target; once in, more than half (5.7k of 10.8k per farm run) were clip-rectangle clears, which a render-pass clear cannot do | `dah_clear` only stored the colour; hardware clears the clip rectangle | **fixed, default on**: whole-target clears via render-pass load op, clip rectangles by a scissored triangle writing the clear values (`ddg_clear_rect`). With finding 13: **HUD bars, radar, sky, saucer and beam back** (`docs/img/gpu-farm-clears-2026-12-04.png`, xemu / clears without rectangles / with). The HUD depends on the title's small depth clears. `DAH_GPU_DRAW_CLEARS=0` turns them off |
| 13 | **pipeline cache** | combiner pipelines cached on the combiner program **only**; an SDL pipeline also fixes blend, depth test/write, cull and write mask, so the first batch with a program fixed those for every later batch with it | `ddg_pipeline` rc branch | **fixed**: fixed-function key mixed into the hash. **This, not the shader generator, was most of the visible gain** (below) |
| 14 | **fog** | the back-end vertex's `fog` was the raw fog coordinate in all four channels. The combiner's fog register is rgb = `SET_FOG_COLOR`, alpha = fog factor (fog mode + params); final combiner `fog.a*(v1+r0) + (1-fog.a)*fog.rgb` then pulled fogged pixels to **black** | batch log at 150 s: the black band above the hills is 32x32 DXT1 hill batches with `fog=0x00000000`; CPU rasteriser builds `fogc` + `vfog` (`nv2a_pb_exec.c` rasterize_triangle) | **fixed** in the executor (`backend_fog`, submodule `0fa0d00`): band gone, far hills drawn, GPU frame matches the CPU path (RMSE 0.032 vs 0.041; mean colour within 0.002). `docs/img/gpu-farm-fog-2026-12-04.png` (before / after / CPU) |
| 15 | **render-target feedback** | a texture that is also one of our render targets was read from **guest memory** (never written on the GPU path) instead of the target: off by default since an early, pre-finding-13 run made the title darker | jetpack smoke drew opaque black squares; batch log: heat-haze quads sample `0x80DBE000` 640x480 (a scene copy the title renders); `DAH_SHOT_VA` dump: GPU path A=FF RGB=0 everywhere, CPU path holds the scene + a 320x240 glow | **fixed, default on** (`DAH_GPU_FEEDBACK=0` reverts): smoke/haze correct, title gains its sun bloom and Earth glare (mean 0.450 vs 0.428). `docs/img/gpu-farm-jetpack-feedback-2026-12-04.png`, `gpu-title-feedback-2026-12-04.png` |
| 16 | **stencil** | no draw pipeline enabled the stencil test (and the CPU rasteriser has none). The farm's full-screen shadow overlay -- 50% alpha, colour 0x05080A, `stencil NOTEQUAL 128` -- darkened and blue-tinted the whole frame on both paths | batch log at 150 s: one stencil batch per frame, full screen | **fixed**: stencil func/masks/ops in the pipeline key and state, reference set at bind. `DAH_GPU_STENCIL=0` reverts |
| 17 | **stencil written as colour** | the title marks shadows by drawing into its own depth/stencil buffer **as a colour surface** (colour va == zeta va `0x80F68000`), blue only, additive: in Z24S8 memory blue is the stencil byte. We keep colour and depth/stencil apart, so the marks went into a dummy colour texture | batch log with `zeta=`: 19 batches `surf=0x80F68000 zeta=0x80F68000 mask=0x00000001 blend 1/1` | **fixed**: such a batch is redirected to the colour target that last used that zeta buffer, colour writes off, the write turned into stencil REPLACE (255 additive, v0 blue otherwise). Saucer and tree shadows appear. **2026-12-05: now OFF by default** (`DAH_GPU_ZALIAS=1` restores, key 8 toggles live): in play the redirect made long dark bands pointing at the player that xemu does not show; batch log (`DAH_GPU_ZALIAS_LOG=1`) shows these are blend ONE/ONE ADD, blue FF, depth GREATER, no cull -- not plain shadow stamps. Needs a proper look at what reads that stencil |
| 18 | colour mask 0 | a colour mask of 0 (depth-only pre-pass) was read as "all channels" | `ddg_mask_code`, state capture; CPU path treats 0 as none | **fixed** |
| 19 | **gamma ramp** | the title's `SetGammaRamp` ramp (applied by the video DAC at scanout) was never applied. In play it is ramp 1: 64->49, 128->117, 192->189 on all channels | xemu farm capture: brightest sky equal, midtones darker -- a gamma curve; ramp read from the D3D device (`dah_gpu_sdl3.c:gamma_lut`) | **fixed**: applied to the presented/screenshotted frame, not to guest memory. With 16-18: farm median pixel 37/38/17 vs xemu 37/37/17 (`docs/img/gpu-farm-colour-2026-12-04.png`: xemu / fog fix only / +stencil / +gamma). `DAH_GAMMA=0` reverts |
| 4 | frame dumps | `DAH_GPU_DUMP` writes all-black frames while the window shows a picture | gpu1 run | worked around 12-04: `DAH_SHOT_DIR`/`DAH_SHOT_AT` save PNGs of the presented frame, headless (`tools/gpu_shots.sh`) |

## Result after fixes 1, 2, 3, 7 (one build, so not separable)

`docs/img/gpu-farm-before-after-2026-12-04.png` (left: before, right: after, farm at
~200 s): the rainbow-noise patch is gone (sky and trees draw there), the health bar
appears, the ground lost its pink cast. Still wrong: the player character (black shapes
only), a black vertical bar, a black square above the character. fps unchanged (log
counter ~6.5-7; the window title's 13.9 counts differently).

## Against xemu, same spot in the farm (user's xemu capture, 12-04)

`docs/img/gpu-farm-xemu-vs-ours-2026-12-04.png` (left xemu, right ours, after fixes 1-3, 7):

| element | xemu | ours | suspect |
|---|---|---|---|
| ground | dirt texture, grass patches, shadows | flat grey-violet, one noise-like layer | multi-texture terrain: stages 1-3 (finding 5) |
| player character | fully textured | black fragments only | skinned mesh; textures/stage setup |
| lighting | warm sunset tint | cool, desaturated | vertex colour / v1 / combiner constants / fog |
| HUD bars (health, top-right) | framed, green bar | frame missing, red bar only | texture missing on HUD quads |
| HUD icons | dim, translucent | bright, opaque | alpha / blend on those quads |
| radar circle | drawn | missing (only diamond + arrow) | texture missing |
| tractor beam | translucent purple glow | opaque dark-purple bar | blend mode or texture (additive) |
| large tree, left | present | missing | -- |

Common thread: textured things come out untextured, black or opaque.

Measured (DAH_GPU_STAT=1, farm): 0 texture skips, 0 batches rejected; **99.5% of batches
have textures on stages 1-3** (`texs[i].valid` = ever set, not stage enabled). After
finding 8 (`docs/img/gpu-farm-xemu-before-after-hud-2026-12-04.png`, xemu / before /
after): HUD bars, radar and beam reticle match xemu. Still wrong: ground, character,
lighting, beam glow, tree on the left -- the multi-texture / per-stage work (finding 5).

## Decision 12-04: port xemu's pixel-shader generator

User's call, after the above: stop hand-writing the renderer; port xemu's `psh.c` directly
(GPL-2, `third_party/xemu-psh/`, compiles standalone) and see whether it works. What the
generated shader needs from us: vertex outputs (vtxD0/D1/B0/B1/Fog/T0-3), per-triangle
depth data (vtxPos0-2, triMZ -- xemu's geom.c, to be computed on the CPU), a uniform
block (consts[18] = c0/c1 per stage + final, alphaRef, fogColor, clipRange,
surfaceScale, texScale, depthFactor/Offset...), samplers in SDL's set 2 / UBO in set 3.

## xemu port: tried, kept on a branch, not on master (12-04)

xemu's pixel-shader generator (GPL-2.0) was ported directly to test it; it lives on
branch **`xemu-psh-port`** (commit `7790677`) and is not on master. The test landed
together with finding 13, and the A/B afterwards shows finding 13 did most of the work:

- `docs/img/gpu-title-cpu-xemu-ours-2026-12-04.png` -- CPU / xemu port / our combiner,
  both GPU paths with finding 13: the title screen is indistinguishable between them.
- `docs/img/gpu-farm-xemu-port-ours-2026-12-04.png` -- xemu (real) / xemu port / ours:
  same textured ground, character and lighting; both miss the radar circle and the top
  bars (ours shows the red bar).

So the re-implementation starts from our own combiner (written against the toolkit's
MIT CPU combiner, `nv2a_combiner.c`, which renders this title correctly), not from
scratch. Remaining work is the features neither GPU path draws yet. Reference rule for
it: the MIT CPU combiner and the hardware docs are the source; xemu stays a black-box
comparison (run it, compare pictures), its source is not transcribed.

## Areas still to compare

- [x] combiner input mapping (m0..m7 match xemu), output mapping, mux, final combiner
      sum/EF/flags -- match apart from finding 1
- [x] combiner: v1 (specular) and fog really populated by the executor? -- fog was not (finding 14)
- [ ] texture stage program (`stage_program`): which stages sample, dot-product /
      bump-env modes, projective textures
- [ ] texture formats and swizzle (finding 3), linear vs swizzled, palette (P8)
- [ ] sampler: wrap/clamp/border modes, filtering, LOD/mipmaps (we upload 1 level)
- [x] UVs: per-stage texcoords -- finding 5
- [ ] render targets: eviction + ownership (finding 2), 16-bit targets, swizzled targets
- [ ] blend: factors, equations, constant colour
- [x] depth/stencil: stencil ops and compare funcs (findings 16, 17); depth mapping, polygon offset still to compare
- [ ] alpha test, colour write mask, cull/front face
- [ ] present: which surface is presented at flip (gamma ramp: finding 19)
- [ ] clears: colour/depth/stencil, scissor
