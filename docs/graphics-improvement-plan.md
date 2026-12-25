# Graphics improvement plan (2026-12-06)

Goal: make the game look better on a modern PC than it did on the console, without
losing the ability to check it against the console.

## Ground rules

1. **Every improvement is a switch, and its off position is today's output.** The
   default build, the headless verification runs (`tools/verify_readable.sh`) and every
   xemu comparison run with all of them off. A regression must stay visible as a
   difference from xemu, which only works if the comparison path doesn't move.
2. **Interactive play turns them on**: since 12-07 the defaults live in the binary
   (`src/dah_settings.c`) and the F1 menu changes them, saved in `settings.ini`. They
   apply only to an interactive run on the GPU path (`DAH_GPU_SDL3` and
   `DAH_GPU_DRAW` on, no `RECOMP_HEADLESS` or `DAH_GPU_NOWIN`), and never when
   `DAH_ENHANCE=0` (`ENHANCE=0 tools/play.sh`). A variable already in the
   environment always wins. Scripts and headless runs are untouched.
3. **Accuracy fixes come before enhancements.** Where the console does something we
   don't do yet (mipmaps, below), we fix that first, on by default, and verify it
   against xemu like any other renderer fix.
4. **Each phase states its observation window and its cost**: the farm route for 300 s
   with 0 mismatches and no `Warning:` lines, plus frame time from
   `tools/bench_farm.sh` before and after.

## Status (2026-12-06)

All six phases have a switch. **Observation window for every result below: the farm
route (`tools/verify_readable.sh`), 300 s, shadow mode, 0 mismatches and 0 `Warning:`
lines**, unless a line says otherwise. Runs: `/var/tmp/dah-mips1` (phase 0 default),
`dah-gfx-off2` (every switch off, final build), `dah-gfx-enh` (2x + aniso),
`dah-gfx-all` (2x + MSAA 4 + aniso 16 + trilinear + LOD bias 2, `DAH_READABLE=on`).

`play.sh` column: the interactive default (`src/dah_settings.c`, F1 menu "D"), which
`play.sh` used to set itself before 12-07.

| switch | default | `play.sh` | state |
|---|---|---|---|
| `DAH_GPU_MIPS` | 1 | 1 | done: the game's own chains and filter modes |
| `DAH_GPU_ANISO` | 0 | 16 | done |
| `DAH_GPU_TRILINEAR` | 0 | 1 | done: GPU-generated chains, 512 of 529 textures |
| `DAH_GPU_RES_SCALE` | 1 | 2 | done; downscaled frames match native in content |
| `DAH_GPU_MSAA` | 1 | 4 | done |
| `DAH_GPU_A2C` | 0 | 0 | done 2026-12-24: alpha to coverage under MSAA, as in the browser build. On in the Android build; not yet looked at on the PC |
| `DAH_GPU_MIP_BIAS` | 0 | 0 | levels added to the game's own bias, against shimmer. 0.5 in the Android build |
| `DAH_GPU_WARM` | on | on | shaders and pipelines of the last run, made ahead on a thread (`gpu-shaders.bin` beside `settings.ini`; `0` off, a path names another file). Changes no pixel |
| `DAH_GPU_RC_BAKED` | 0 | 0 | 1: combiner colours as literals in the shader, the old way, to compare |
| `DAH_GPU_FXAA`, `DAH_GPU_CAS` | off | off, 0.4 | written, shader compiles; **not yet seen on screen** (headless runs never present) |
| `DAH_LOD_BIAS` | 1 | 1 | works, **changes the objective beam**: experimental, off |

**Frame cost** (`tools/bench_farm.sh`, headless, pacing off, flips/s between 150 s and
270 s; one run each, so a first reading, not a measurement):

| setting | flips/s |
|---|---|
| everything off | 71.0 |
| `play.sh` set: 2× + MSAA 4 + aniso 16 + trilinear | 44.8 |
| same at 4× | 28.0, below the game's 30: not a default |

**Correction (12-08): the 4× number above measured the benchmark, not the game.** With
no window (`DAH_GPU_NOWIN`, which `bench_farm.sh` sets) every flip went through
`dah_gpu_draw_download`: a fence wait, a full-size read-back and a CPU box filter of
scale² samples per pixel, there only to feed a CPU window that does not exist. A
player's window presents from the GPU and never runs it. A profile (perf `cycles:u`,
60 s from 170 s on the farm) put it at about a third of the executor thread at 4×; the
game thread spent ~¾ of its time polling `GetVisibilityTestResult` from its render loop
(`sub_000EA0D0`), i.e. waiting on the executor. With no window the download now runs
only for a screenshot or write-back (`src/dah_gpu_sdl3.c`, flip path). Same benchmark,
one run each, MSAA 4 + aniso 16 + trilinear:

| setting | flips/s before | after |
|---|---|---|
| 2× | 52.2 | 64.3 |
| 4× | 27.3 | 39.5 |

At 4× the executor thread is CPU-busy ~60% of the samples; the rest is not yet
accounted for (a wait on the GPU is the first thing to check).

## Browser (WebGL2 back end, 2026-12-18)

`src/dah_gpu_webgl.c` (issue 055) takes the same switches with the same meanings, read
from the worker's environment; the page (`tools/wasm/web_pre.js`) sets `play.sh`'s
values and `?enhance=0` leaves them all off. Query values: `?scale= ?msaa= ?aniso=
?trilinear=`.

| switch | browser |
|---|---|
| `DAH_GPU_RES_SCALE` | targets `w*N x h*N`; viewport and scissor scaled; positions already normalised by the guest size |
| `DAH_GPU_MSAA` | a multisampled renderbuffer twin per target, resolved (blit) before the target is sampled or presented; capped by `GL_SAMPLES` |
| `DAH_GPU_MIPS` | the title's chain, decoded level by level; sampler objects from the filter word (xemu's mapping) |
| `DAH_GPU_TRILINEAR` | `glGenerateMipmap` for packed power-of-two textures, as the desktop |
| `DAH_GPU_ANISO` | `EXT_texture_filter_anisotropic` on the sampler |
| gamma ramp | the present pass, as the desktop (`DAH_GAMMA=0` off) |

Differences, from WebGL2: no LOD bias on a sampler (the filter word's bias is
ignored); a multisampled framebuffer cannot be blitted into, so a target that grows
under MSAA keeps its colour (drawn in) and loses depth and stencil (logged).

**Distant shimmer, fixed 2026-12-19.** The executor passes CONTROL1's pitch with every
texture, but it is a row pitch for linear formats only: swizzled and DXT textures carry
whatever the last linear texture set (one farm texture was seen with 256, 512 and 2560).
The WebGL back end took a non-zero pitch to mean "linear" and made no mip chain, so with
`DAH_GPU_TRILINEAR` on, nearly every world texture still had one level and distant
fields crawled (reported by the user). Both back ends now drop the pitch of a swizzled
or compressed texture at their entry (`tex_for`, `ddg_texture`); the desktop's generated
chains were already decided by format, but its title-chain test and cache key used the
stale pitch. After, `DAH_WEBGL_CHECK=1` logs a texture left with one level: on
`farm_loco` to 110 s only linear formats remain (0x12, 0x1D, 0x1E: screen-sized and HUD
images). High-frequency energy in the distant band of one farm frame, 2x: 69 -> 46
(`?trilinear=0` -> on); the farm still at 30. Not yet seen in motion by the user;
desktop rebuilt, not rerun.

Past `play.sh` (2026-12-18): **alpha to coverage** (`DAH_GPU_A2C`, `?a2c=`, on when
enhanced): under MSAA, an alpha-tested draw (GREATER/GEQUAL, no blending: foliage,
fences) turns its alpha into coverage, `(a*255 - ref) / fwidth + 0.5`, so a cut-out edge
is antialiased instead of stair-stepped; the discard at zero coverage keeps depth as the
test left it. **FXAA and CAS** are in the present pass, ported from `dah_gpu_draw.c`:
`?fxaa=` (0/1, off), `?cas=` (0-1, 0.4 when enhanced). Cost with all of it, the farm:
30 flips/s, 2-8 ms drawing a flip. The frame leaves as an ImageBitmap at the target's size, so
present needs no readback. Cost (`farm_loco`, headless Chromium on the RTX): 30.0
flips/s, drawing ~9.6 ms a flip, against ~5 ms at 1x with the readback.

## Where the renderer was (before this plan)

| fact | where |
|---|---|
| The game renders **640×480**, both back buffers (0x80204000, 0x80330000) | `dah_gpu_draw.c:1727` |
| Widescreen is the game's own: `RECOMP_VIDEO_WIDESCREEN=1` sets the console's widescreen bit and the game renders anamorphic 16:9 into the same 640×480 frame (aspect values stored at `sub_000E06F0`). Present stretches it back. | `tools/play.sh:38`, `ddg_p_aspect` (`dah_gpu_draw.c:4318`) |
| In 16:9, 640 columns cover a picture 853 pixels wide: horizontal detail is about 75% of vertical | — |
| **Textures have one level: no mipmaps.** Every texture and render target is created with `num_levels = 1`, although the game supplies mip chains (`Nv2aTexture.levels`) and filter modes (`.filter`) | `dah_gpu_draw.c:1828, 2914, 3361, 3370, 4377`; `nv2a_backend.h:58` |
| Samplers: nearest or linear, mip mode nearest, no anisotropy | `dah_gpu_draw.c:3296` |
| Render targets single-sampled | `dah_gpu_draw.c:1829` |
| Positions reach the GPU **normalised by the surface size** (`x / width * 2 - 1`), not in pixels | `dah_gpu_draw.c:2069` |
| Viewport, scissor and partial clears are set in surface pixels | `dah_gpu_draw.c:3421, 3687-3705, 4126-4137` |
| The game is a fixed-step **30 fps** game (presentation interval 2), held to the vblank | `docs/frame-pacing-and-present.md` |
| A present shader already runs every frame (gamma ramp, aspect) | `dah_gpu_draw_present` |

The missing mipmaps matter most: distant ground, fences and roofs shimmer and crawl
because every far texel is sampled from the full-size image. The console doesn't do
this, so it's an accuracy bug as much as a quality one.

## Phase 0: mipmaps (accuracy fix, on by default)

- [x] Upload the game's own mip chain (`ddg_mip_levels`, `ddg_upload_mips`): each
      level decoded the same way as level 0.
- [x] Map the NV2A filter word onto the sampler (`ddg_sampler_for`, cache of 256).
      Mapping from xemu `pgraph/vk/texture.c`: MIN 1/2 = level 0 only, 3/4 = nearest
      mip, 5/6 = linear mip, 7 = convolution (linear); MAG 1 = nearest.
- [x] LOD bias from the filter word's low 13 bits, clamped to ±2.
- [x] Render targets used as textures stay single-level.
- [x] DXT chains: each level is its own block grid (`ddg_level_bytes`).
- [x] **Verified**, 300 s: 0 mismatches. Same frame as before and as xemu
      (`/var/tmp/dah-xemu-run3/loop3571.png`).

**What the console actually does, measured.** The accuracy gain is small, because
the game hardly ever ships mip chains: of 529 textures made in 120 s on the farm, **527
have one level** (format word `MIPMAP_LEVELS` = 1) and 2 have a chain. Filter use over
300 s: `min2/mag2` (linear, level 0 only) 11.4 M samples, `min6/mag2` (trilinear)
1.2 M, `min2/mag1` 2.7 k. So the distant shimmer is the console's own; on the original
hardware those textures shimmer too. Removing it is an enhancement: `DAH_GPU_TRILINEAR`
(below, phase 1).

## Phase 1: anisotropic filtering (`DAH_GPU_ANISO`)

- [x] `DAH_GPU_ANISO=0|2|4|8|16` sets `enable_anisotropy`/`max_anisotropy` on every
      sampler that filters linearly. Default 0; `play.sh` sets 16.
- [x] Needs mip levels, which the game rarely gives (phase 0), so it comes with
      **`DAH_GPU_TRILINEAR=1`**: chains generated on the GPU from level 0
      (`SDL_GenerateMipmapsForGPUTexture`) for packed sources (swizzled, or DXT decoded
      to RGBA here), power-of-two only, and every sampler gets linear mips. 512 of 529
      textures get a chain (100 s run, 0 mismatches).
- [x] **Verified**: distant field and fence calmer, leaves softer; no other change in
      the frame.

## Phase 2: higher internal resolution (`DAH_GPU_RES_SCALE`)

The biggest visible gain, and in widescreen it fixes the horizontal softness too.
The game keeps believing it draws 640×480; our render targets are N times larger.

Because positions reach the GPU normalised by the surface size, a larger target with
the same normalised positions already draws the scene at the higher resolution. The
work is in everything set in pixels:

- [x] `ddg_targets`: create the colour and depth targets at `w*N × h*N` (`ddg_scale`,
      1-4). The guest size stays the key.
- [x] Viewport, scissor and partial-clear rectangles multiplied by N.
- [ ] **Render targets read as textures** (bloom, smoke, the stencil-as-colour shadow
      pass, render-target feedback): normalised coordinates scale by themselves. Find
      any draw that addresses a target in pixels (linear/"rect" formats, the
      texcoord scales near `dah_gpu_draw.c:2140`) and scale those coordinates.
- [ ] **Effects that step one texel** (blur kernels in bloom): at N× their step covers
      1/N of the distance. List them first, by watching which passes sample a target
      with small offsets. Either scale the offsets or run those passes at native size.
- [x] **Anything that leaves the GPU**: `dah_gpu_draw_download` box-filters back to
      native size, so screenshots and the CPU snapshot are 640×480 as before. (There
      is no `DAH_GPU_WRITEBACK` in this renderer; the download is the only exit.)
- [ ] Lines and points, if the game draws any: widths ×N.
- [ ] Present: already filters the target onto the window; check that the stretch to
      16:9 uses linear filtering at N×.
- [x] **Verified** at 2×, 300 s, 0 mismatches: the downscaled frame matches native in
      content (bloom strength, shadow edges, HUD position, fog), with smoother edges.
      The render-target-as-texture and one-texel-step items above showed no visible
      difference at 2×, so they stay unchecked: not audited, not observed broken.
- [ ] 4×: 28 flips/s on this machine (status table), frames not yet compared.

## Phase 3: MSAA (`DAH_GPU_MSAA`)

- [x] Multisampled colour and depth targets; the count steps down to what the device
      offers for both B8G8R8A8 and D24S8 (`SDL_GPUTextureSupportsSampleCount`).
- [x] **Resolve before any read**, simpler than a flag: draws go to a multisampled
      twin (`ddg_ms`) and every pass ends `RESOLVE_AND_STORE` into the single-sampled
      `ddg_rt`, so `ddg_rt` is always current for sampling, present and download.
- [x] **Verified**, 300 s at 4× with 2× scale: 0 mismatches; beam, HUD and bloom
      unchanged (100 s MSAA-only run compared too).
- [ ] Alpha-tested foliage and fences get little from MSAA alone; alpha-to-coverage is
      the follow-up, for draws with alpha test on.
- [ ] **Verify**: fences, power lines and the saucer's edges; frame time at 4× with
      Phase 2 at 2×.

## Phase 4: post-processing at present (`DAH_GPU_POST`)

The present shader already runs on every frame, so these are extra passes there:

- [x] FXAA (the compact console form) in the present shader, `DAH_GPU_FXAA=1`. SMAA
      needs extra passes and lookup textures; not done.
- [x] CAS sharpening, `DAH_GPU_CAS=0..1`, after FXAA and before the gamma ramp.
- [x] Off by default; `play.sh` sets CAS 0.4 and leaves FXAA off (MSAA at 2× covers
      the edges; FXAA is the option for slow machines).
- [ ] **Not yet seen on screen**: the shader compiles in every run, but headless runs
      never present. Needs a windowed look.

## Phase 5: game-side detail (`DAH_LOD_BIAS`)

Changes inside the game's code, which the readable C makes possible.

- [x] `lod_index` (0x000F34D0): `level = trunc((exponent(d / s) - 126) * factor)`,
      clamped to `[0, count-1]`, with `s = global_scale * size + global_offset`, capped.
      One level per octave of distance-over-size, times a per-object factor (+0x40).
      `lod_blend` (0x000F6ED0) stores the level and, with flag 0x40, returns the
      fraction within the octave.
- [x] `DAH_LOD_BIAS=b` multiplies `s` after the cap, in both routines, which then run
      readable (`registry.c` turns them on, never in shadow mode). 1.0 is exact.
- [ ] **Finding: the level is not only model detail.** At 2.0 the objective beam over
      the farm loses its glow and becomes a thin line (`/var/tmp/dah-gfx-lod`): the
      same routines choose its look. Experimental, off in `play.sh`, until the callers
      are read and the bias limited to mesh selection.
- [ ] Watch for game logic tied to the detail level (animation or AI that only runs
      at high detail would then run more often).
- [ ] **Verify**: performance on the busiest scene, and that the shadow run stays at 0
      mismatches with the bias off.

## Research, not scheduled yet

- **More than 30 fps.** The game advances one fixed step per frame, so running faster
  speeds it up (already seen once, at 1.7×). A higher frame rate means interpolation:
  render extra frames between two game steps, interpolating object transforms. That
  needs the transforms identified in the game's data first. Investigate before
  promising anything.
- **Texture replacement packs: built for the browser (2026-12-18, issue 024).** A
  texture's name is a hash of level 0's guest bytes with its format and size, 16 hex
  digits. `?texdump=1` keeps every decoded texture; F4 downloads them as
  `<name>.png` in a zip (618 by the farm). The static page's picker takes a folder of
  `<name>.png` as a pack: decoded on the page, used instead of the game's texture at its
  own size with a generated chain. Checked: 20 magenta test PNGs named for the farm's
  largest textures turned sky, ground and hills magenta, the farm at 30. Not in the
  desktop back ends yet. Packs carry art made from the player's disc; none is shipped,
  and distributing one is a legal question for whoever makes it.
- **Higher-resolution shadow and reflection targets** follow from Phase 2 if those
  targets are scaled with the rest. Check which targets the game sizes itself.

## Order

| phase | why this order | size |
|---|---|---|
| 0 mipmaps | an accuracy bug, and 1 depends on it | medium |
| 1 anisotropic | one sampler field once 0 is done | small |
| 2 internal resolution | biggest gain | medium to large |
| 3 MSAA | needs 2's per-target bookkeeping | medium |
| 4 post-processing | independent, can go any time | small to medium |
| 5 LOD bias | game-side, needs reverse engineering | unknown |

## The F1 menu (2026-12-07)

`src/dah_settings.c` holds the settings table (key in `settings.ini`, the variable
it feeds, the options, the interactive default) and the menu. At start-up, for an
interactive GPU run, every variable not already set is set from `settings.ini` or
the default; everything downstream still reads the environment. The menu draws an
RGBA panel on the CPU with a public-domain 8x8 font (`src/dah_font8x8.h`) and the
present pass blends it over the frame (`dah_gpu_draw_overlay`).

| setting | applies |
|---|---|
| anisotropic, trilinear | next draw: the draw thread empties its sampler cache (`ddg_filter_pick_up`). Textures already made keep their mip levels; trilinear newly on reaches a chainless texture at its next load |
| FXAA, sharpening | next present |
| detail distance | next frame: `dah_lod_bias`. The two detail-level routines run readable whenever `DAH_LOD_BIAS` is set, 1 included, so the menu can change it |
| resolution, MSAA, widescreen | next start (render targets and the console's video flags are fixed at boot); the menu marks a changed one "restart" |

Checked 12-07, windowed (desktop captures): the panel draws upright and centred,
values change and are saved, a changed MSAA is marked; a fresh start used the saved
MSAA 8 and detail 1.5; `DAH_GPU_MSAA=2` on the command line won over the file;
`ENHANCE=0` and a headless run read nothing. `DAH_KEYS` accepts `f1` and drives the
menu (arrows, `escape`, `d` while it is open) for scripted checks.

## First-start defaults from the display (12-08)

SDL3 can report the GPU's name and driver (`SDL_GetGPUDeviceProperties`), the MSAA
levels it supports (already used: an unsupported count falls back), anisotropy support,
the display mode and system RAM. It cannot report VRAM or speed, so it cannot rank a
GPU. What it can say is how many pixels the screen has, and rendering above that mostly
wastes work. So when the player has not chosen an internal resolution (nothing in
`settings.ini`, no `DAH_GPU_RES_SCALE`), `dah_settings_display()` takes the largest
scale whose 480-line frame fits the primary display's height: 2× on 1080p, 3× on
1440p, 4× on 4K, never below 2×. It is not saved, so it follows the monitor until the
player picks one in the F1 menu. Checked on this machine (1440p): fresh settings give
3×; a saved `resolution=4` and a command-line `DAH_GPU_RES_SCALE=2` both still win.

A double-clicked binary also needs no variables now: `main()` sets `DAH_GPU_SDL3=1`
and `DAH_GPU_DRAW=1` unless the run is headless (`RECOMP_HEADLESS`, `DAH_GPU_NOWIN`).

Not done: stepping down automatically when a first run measures under 30 fps.
