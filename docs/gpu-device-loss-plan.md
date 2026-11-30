# GPU device-loss debug plan (autonomous loop)

Goal: make `DAH_GPU_DRAW=1` show a **visible window with real presents** and no
`VK_ERROR_DEVICE_LOST`. Work this file top to bottom, in a loop, without
stopping for status reports. Only stop for: a hang you cannot clear, a
destructive action, a secret, or a decision only Paul can make.

**Do not commit until the window is visibly working.** Paul said so explicitly.

---

## Definition of done

A run is a **win** when all four hold:

1. `[GPU] presented N frames` appears with N > 0 (this is the only honest present
   counter — see "Traps" below).
2. No `VK_ERROR_DEVICE_LOST` anywhere in the log.
3. A game window is visible on the Wayland desktop (verify with a screenshot).
4. It stays up for 60 s.

A run is a **measurement**, not a win, when it only tells you which switch
matters. Record it and continue.

---

## Current facts (measured, do not re-derive)

- CPU rasterizer path (`DAH_GPU_DRAW` unset): works, ~1.5 fps, window visible.
  This is the known-good fallback. Never lose it.
- GPU draw path: draws fine (3500 batches, 1.38 M verts, ~56 fps of *flips*),
  then the Vulkan device dies. After that no swapchain image ever comes back:
  `[GPU] no swapchain image: window 640x480, error=vkDeviceWaitIdle
  VK_ERROR_DEVICE_LOST`.
- Validation (`DAH_GPU_DEBUG=1`) prints **nothing** before the loss. It dies at
  `vkQueueSubmit`. So SDL is not catching the misuse — it is a driver-level
  violation.
- Already ruled out by removing each one and re-running (all still lost):
  1. releasing a fence after a timed-out `SDL_WaitForGPUFences`
  2. releasing render targets when the surface changes size (640x480 → 320x240)
  3. releasing `ddg_vb` / `ddg_vtb` when a larger batch arrives
- The fence is currently **disabled** (`if (0 && ddg_fence)` in
  `dah_gpu_draw_present`, and `if (ddg_fence || 1)` at the submit). Old targets
  and old vertex buffers are **leaked on purpose** now.
- Suspicious and unverified: only **2 textures uploaded for 3500 draws** — the
  texture cache key `t->offset ^ t->color` is colliding. DXT upload size/padding
  is the least-verified code in the file.
- The game separately stalls at the Bink movie (DirectSound play cursor). That
  is a **different, pre-existing** bug. Do not chase it here; reaching it means
  the GPU path got that far, which is fine.

## Files

- `src/dah_gpu_draw.c` — the GPU path. Shaders, pipeline cache, targets, vertex
  upload, texture upload, present blit.
- `src/dah_gpu_sdl3.c` — window, window thread, `present_fb`, backend struct.
- `third_party/xboxrecomp/src/kernel/nv2a_backend.h` — the seam, incl. the new
  `accepts` hook.
- `third_party/xboxrecomp/src/kernel/nv2a_pb_exec.c` — executor; has temporary
  `[PB]` one-shot probes to remove later.

---

## Ground rules

- **Never edit a file with a heredoc, `python - <<EOF`, or `sed -i`.** `write`
  for new files, `edit` for changes. No exceptions for appends. This has burned
  this project twice.
- Verify every edit by reading the changed lines back.
- **One `dah_recomp` at a time.** `pkill -x dah_recomp; sleep 1` before every
  run. The guest window is fixed-address and cannot map twice.
- Always `SDL_ASSERT=ignore` in the env. SDL's assertion dialog is modal, blocks
  the process, and spams Paul's desktop. A blocked process has already been
  mistaken for a deadlock once.
- Logs go to `/var/tmp/`, never `/tmp` (tmpfs = RAM).
- Build: `cmake --build build -j$(nproc)` from the project root.
- Generated code in `src/recomp/gen/` is not tracked by git; probes there must
  be hand-reverted.
- If a command hangs, say what hung and stop. Do not try variants.

## Run command

```sh
cd /var/home/paul/Projects/agents/dah/my_xbox_game && pkill -x dah_recomp; sleep 1
nohup env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 \
  RECOMP_HEADLESS=1 RECOMP_VBLANK=paced \
  ./build/dah_recomp >/var/tmp/dbg_<case>.log 2>&1 &
sleep 45
```

Verdict one-liner:

```sh
grep -cE "DEVICE_LOST" /var/tmp/dbg_<case>.log; grep -E "presented|no swapchain" /var/tmp/dbg_<case>.log | tail -3
```

Screenshot (proves the window exists — the log cannot):

```sh
DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus XDG_RUNTIME_DIR=/run/user/1000 \
  WAYLAND_DISPLAY=wayland-1 timeout 20 spectacle -b -n -o /var/tmp/dbg_<case>.png
```

## Traps that already cost hours

- `[GPU] N fps (M flips)` is the **toolkit's flip rate**, not presents. It read
  56 fps while zero frames were ever presented. Trust `s_presents` /
  `[GPU] presented N frames` only.
- `ddg_targets(...) failed` sets nothing fatal now, but the caller used to latch
  `ddg_failed = 1` on any failure and silently kill the path. Transient refusal
  must never be fatal.
- `SDL_GPU_CheckGraphicsBindings` release-asserts when a pipeline declares more
  samplers than the pass binds. `num_samplers` must match what each stage
  actually samples (0 vertex, 0 plain fragment, 1 textured fragment).
- Cancelling a command buffer after a swapchain texture was acquired is illegal.
  Submit instead.
- Aperture reads are plain loads; `nv2a_mmio_read` never sees them.
- An empty grep is a fact about the query, not the code. Before concluding
  absence, search by a second independent attribute.

---

## Phase 1 — bisect the device loss

Add these env switches to `dah_gpu_draw()` in `src/dah_gpu_draw.c`. Each skips
one part of the pass while keeping the submit, so the loop keeps running.
Default off = current behaviour.

| Switch | Skips |
|---|---|
| `DAH_GPU_SKIP_DEPTH` | depth attachment (colour-only render pass) |
| `DAH_GPU_SKIP_TEX` | the `SDL_BindGPUFragmentSamplers` call (use the untextured pipeline) |
| `DAH_GPU_SKIP_DRAW` | `SDL_DrawGPUPrimitives` (begin + end an empty pass) |
| `DAH_GPU_SKIP_VB` | the vertex upload copy (bind the buffer, draw nothing new) |

Run the matrix in this order, one run each, ~45 s, kill between runs. Record
`DEVICE_LOST` count and whether presents appear.

1. baseline (no switches) — expect loss
2. `SKIP_DRAW=1` — if **no loss**, the violation is in the draw itself
   (pipeline/vertex-layout/depth), not the uploads
3. `SKIP_DEPTH=1` — if **no loss**, `D24_UNORM_S8_UINT` or the depth load ops
4. `SKIP_TEX=1` — if **no loss**, the texture path (upload size, DXT padding,
   binding an in-flight texture, or the cache-key collision)
5. `SKIP_VB=1` — if **no loss**, the vertex upload / transfer buffer

If **every** case still loses, the violation is in something unconditional —
the render target format/usage, the pipeline creation, or the present blit.
Then bisect those the same way (`SKIP_BLIT`, colour target without
`TEXTUREUSAGE_SAMPLER`, pipeline without depth-stencil state).

Report each run as one line: `case | lost=N | presented=N | note`.

## Phase 2 — fix, then re-enable incrementally

Once the culprit is named:

1. Fix it properly (no "skip it forever" — the switch stays as a diagnostic,
   defaulting off).
2. Re-run with all switches off. Confirm no loss and `presented > 0`.
3. Screenshot to confirm the window is visible and shows the game, not black.
4. Only then consider committing, and only if Paul has seen the window.

## Phase 3 — after the window works

In order:

1. **Texture cache key collision.** 2 textures for 3500 draws is wrong. Key on
   something that separates distinct textures (`offset ^ (color<<3) ^ (w*h)`, or
   store the tuple and compare). Verify by counting distinct uploads.
2. **Re-enable the fence** correctly, or drop it for good. If re-enabled: never
   release a fence that was not confirmed signalled; never wait/release across
   threads unless proven safe.
3. **Remove the temporary probes**: `[PB]` one-shots in `nv2a_pb_exec.c`, the
   stage one-shots and `exit N` logs in `dah_gpu_draw.c`.
4. **Speed check**: GPU path vs the 1.5 fps CPU baseline, measured in the same
   session.
5. Then, separately, the Bink / DirectSound play-cursor stall.

## Where the GPU picture stands (title screen)

All four original criteria hold: `[GPU] presented 900 frames`, zero
`VK_ERROR_DEVICE_LOST`, a visible window, and alive past 60 s at 19.6 fps. The
CPU fallback is unchanged and still renders the full title at 15.9 fps.

What is left is fidelity, not stability. The GPU window shows the saucer, the
Earth, the console and `PRESS START` in the right places, but the Earth is brown
instead of blue and the sky is painted with vertical coloured stripes.

The cause is settled and it is not in this file:

Two concrete causes, both measured rather than guessed:

1. **The texture cache was releasing live textures (fixed).** On eviction it
   called `SDL_ReleaseGPUTexture` immediately. With four stages per batch the
   cache churns on nearly every batch, so a later stage's creation could evict a
   texture an earlier batch was about to bind, and the bind then named a
   destroyed `VkImage`. Vulkan does not raise: the descriptor write comes out
   invalid and *every* sampler in that set reads black. Retirements are now
   parked per ring slot and destroyed in `ddg_ring_slot` once that slot's fence
   has signalled. A real bug on its own, worth keeping either way.
2. **The extra stages sample surfaces nothing in this process ever fills.**
   Read back off the GPU, the stage-1/2/3 textures of the scene batches are
   `640x448 fmt=0x1E` -- framebuffer-sized, surface-backed -- and they are 100%
   black, while all ten stage-0 DXT1 maps in the same frame read back clean
   (99.7-100% non-black, correct averages). The uploaded *source* bytes, copied
   straight out of guest memory before the transfer, are also 100% black, so the
   upload is not at fault: those addresses are simply empty. Nothing renders
   into them. The CPU rasterizer does -- it rasterises intermediate surfaces
   into guest RAM as it goes, which is exactly why the software path composites
   correctly and this one cannot. `nv2a_pb_exec.c` adds the wrinkle that
   `SET_SURFACE_COLOR_OFFSET` is a DMA-object offset rather than a guest VA, and
   `surface_write_refused` deliberately refuses writes that would land on the
   loaded image.

   So this is architectural, not a bug: a GPU back end has to render the
   intermediate surfaces itself and offer them back as textures.

Supporting measurements:

- 98801 of 103207 title-screen batches carry four stages, and those batches *are*
  the scene -- dropping them (`DAH_GPU_SKIP_MULTI=1`) leaves only the HUD.
- Binding stage 0 into *every* slot (`DAH_GPU_TEX_DUP=1`) makes the four-sampler
  pipeline draw normally, which is what pointed at the second texture's contents
  rather than at the pipeline, the descriptor sets or the bindings.
- A probe that ignores the samples and writes flat magenta covers the whole
  window, confirming the geometry rasterises.

`nv2a_backend.h` states the other half of the gap: *“register-combiner state and
texture stages 1-3 are not passed on: a back end sees stage 0 and the diffuse
colour. Extend `Nv2aBatch` when that matters rather than adding callbacks.”* The
combiner program -- the thing that says how four stages become one colour --
never reaches a GPU back end. The CPU rasterizer is correct precisely because it
implements that program.

So there are two things to build, not one, and the first is upstream:

1. Extend `Nv2aBatch` to carry the combiner. The toolkit already has a complete,
   portable implementation in `nv2a_combiner.c/h` -- `Nv2aCombiner` is just the
   raw ICW/OCW/factor/control registers and `nv2a_rc_eval` evaluates one pixel --
   filled at `s_gpu.rc` from the method writes in `nv2a_pb_exec.c`. Passing a
   pointer through is a few lines; translating it into shader variants is the
   real work, and xemu's `pgraph/glsl/psh.c` is the reference the toolkit's own
   comments cite.
2. Give the surface-backed stages something to sample: copy the render target
   into a texture when a batch reads the surface it is drawing to. Without this
   the combiner work would still show black.

Until then `DAH_GPU_MAX_TEX` defaults to 1 and the multi-stage shaders sit behind
it, documented in `dah_gpu_draw.c`.

The anomaly that used to sit in this spot is now closed, and it was the blend
bug below all along: forcing `SRC_ALPHA` on passes the title wanted additive is
what painted the multi-stage path black. With blending correct it draws
normally -- what comes out is simply wrong, because neither guessed combine is
the right one. Retested after the blend fix:

| combine | result |
|---|---|
| product (the D3D MODULATE default) | black -- the extra stages are mostly zero, so a product annihilates stage 0 |
| maximum | lights up, but with dense static |
| stage 0 alone (the default) | the recognisable scene |

`DAH_GPU_MAX_TEX` picks how many stages are sampled; `DAH_GPU_TEX_DUP=1` binds
stage 0 into every slot, which is how the pipeline and bindings were cleared.

## Blend state (fixed)

Every blended batch used to get `SRC_ALPHA / ONE_MINUS_SRC_ALPHA / ADD`. The
title also asks for additive (`ONE / ONE`) on some passes, and forcing alpha
blending on those is not neutral: a pass that *adds* black leaves the frame
alone, while the same pass alpha-blended *overwrites* it with black. With the
scene's stage-0 content still wrong, that was painting whole regions out of the
frame -- 0.7% of the window interior lit with the fixed state, 100% with the
per-batch one. The mapping follows `blend_factor()` in `nv2a_pb_exec.c`; note
SDL's factors are the same OpenGL values in a different order, so it is a table
rather than an offset. `DAH_GPU_BLEND_STATE=0` restores the old behaviour.

`SDL_SetGPUBlendConstants` must only be called for states that name
`CONSTANT_COLOR` -- setting it on pipelines that do not declare the dynamic state
blacked the scene out on this driver.

## Register combiner (done)

The blocker for a long time, and it turned out to be tractable once the state was
plumbed through. `ddg_rc_emit()` in `dah_gpu_draw.c` walks an `Nv2aCombiner` and
emits a fragment shader mirroring `nv2a_rc_eval` statement for statement: the
16-entry register file as a local array, one stage per iteration computing
`A*B + C*D` with the ICW input mappings and OCW output scale/bias, the
dot-product and mux modes, destination writes including blue-to-alpha, then the
final combiner. Constants are baked into the source; the pipeline is cached on a
hash of the register block.

Render target at the title screen, before -> after: mean pixel value 0.65 ->
0.38, and the saucer, console panel and PRESS START come out as objects instead
of static. With the combiner in play the stage-count guess stops mattering --
identical output at one texture and four -- so `DAH_GPU_MAX_TEX` now defaults to
4. `DAH_GPU_COMBINE_RC=0` falls back to the guessed shader.

Two known gaps, both because the vertex path does not carry the input: **v1**
(secondary vertex colour) aliases v0, and **fog** reads as zero. A program that
leans on either is wrong. Colour is still washed out because the textures
themselves are not fully decoded.

## Measuring against the CPU rasteriser

The CPU path is the reference, and it can be dumped: `RECOMP_FB_DUMP=<prefix>`
makes the executor write the rendered surface as a BMP per flip. That gives a
number to aim at instead of an opinion -- mean pixel value of the title screen
as it fades in runs 0.06 -> 0.24.

Use `DAH_GPU_DUMP=<prefix>` on the GPU side for the matching frame, and compare
means. Two bugs were found this way that screenshots had hidden:

| | mean | |
|---|---|---|
| CPU reference | 0.24 | ground truth |
| GPU, combiner, v1 = 0 | 0.202 | within 16% |
| GPU, combiner, v1 = v0 | 0.383 | 60% too bright |
| GPU, stage 0 only | 0.65 | the old default |

Screenshots also proved unreliable here: the window can land on another
workspace and the capture silently shows the desktop. Readback does not care.

## Correcting myself: the "untextured Earth" conclusion was a bad crop

An earlier commit here states that the Earth batch draws untextured, measured by
cropping a 200x140 box off the render-target dump and finding it neutral where
the Earth map is blue.

The box was not the Earth. It was the console panel and the PRESS START text,
which are bright and neutral for reasons of their own. Re-cropped onto the actual
dome, and measured across both the combiner path and the plain single-sampler
path, the region is still neutral rather than the blue of the Earth map -- but
that is an observation about a region I have not positively identified, not proof
about how a batch is drawing. The diagnosis does not survive.

What does survive: the Earth batch is identified (`batch 1482`, stage 0 = the
Earth map at `0x8277BF00`, one combiner stage reading only `t0`, so the Earth is
`v0 * t0`); the map itself is blue (r 0.274 g 0.502 b 0.680); and the two logging
fixes.

The methodological point is the useful one. Every colour measurement in this
document has been a crop, and a crop is only as good as knowing what is inside it.
Render the crop next to the full frame and look at it before trusting its
numbers -- that costs one command and would have caught this immediately.

## Texel-direct rendering: what it shows, and a confound that invalidated the first reading

`DAH_GPU_TEX_ONLY` replaces the fragment shader with `oCol = texture(t0, vUV)` --
no vertex colour, no combiner -- so what appears on screen is literally the texel
each batch sampled.

The first run of this also set `DAH_GPU_NO_BLEND`, and came back black apart from
PRESS START. That was read as "the samplers return black" and committed as a
finding. It was wrong. The black was the no-blend switch: with blending disabled a
late full-screen pass writes opaquely over everything, and the frame goes black
whatever the samplers do. Re-run with blending left on, the same texel-direct
shader gives mean 0.79 and a recognisable scene -- saucer, console, PRESS START.

So the samplers are not returning black. They return content, and that content is
bright and noisy: the texel-direct frame is washed out and full of the same static
seen in the decoded-texture dumps. Which is consistent with the rest of the
measurements: the Earth map at `0x8277BF00` specifically is verified correct (our
raw bytes decode to the CPU's exact mean), but a lot of *other* textures in the
frame are arriving as noise.

The lesson is about switching combinations, not about this bug: two diagnostic
switches in one run can interact, and the interaction can look exactly like the
thing being tested. Change one switch at a time, and when a result is surprising,
look for the other switch before believing it.

## The re-upload bug, and what it explains

`ddg_texture`'s cache-hit path had two bugs that compounded. It re-uploaded the
guest's raw compressed bytes into a texture created as B8G8R8A8 -- block data read
as pixels, which is the static. And the change check hashed those compressed bytes
against a hash recorded over decoded RGBA, so it never matched: every compressed
texture re-uploaded every frame, overwriting correct pixels with garbage one frame
after they were right. It also read `slot->bytes` (the decoded length) from a buffer
holding compressed data, hashing four times past the end of the texture.

Fixed by factoring the decode into `ddg_decode_bc` and using it on both paths, so
hash and upload always see the same representation.

Verified the way the earlier confusion required: raw bytes and decoded output
captured at the same instant in one run, decoded offline, compared.

| Earth map | offline decode | in-app decode | CPU rasteriser |
|---|---|---|---|
| 0x8277BF00 | 0.469048 | 0.469048 | 0.469048 |
| 0x8278BF00 | 0.530079 | 0.530079 | 0.530079 |
| 0x82793F00 | 0.400462 | 0.400462 | 0.400462 |

All three agree to six decimal places, so the GPU now holds texture content matching
the CPU's. Stability after the fix: 1200 presents over 60 s, no device loss; CPU
fallback unaffected at 300 presents.

The title screen went from washed-out static to a legible scene: the DESTROY ALL
HUMANS logo renders crisply with its texture, Press START in yellow, the Earth dome
with its atmospheric limb, space and lights behind it.

**Still open:** the Earth shows no ocean. The texture is now provably correct and
provably uploaded, so the question is which texture the sphere samples and with what
UVs -- and it is now being asked against a clean frame rather than noise, with three
earlier red herrings (bad crop, `NO_BLEND` artifact, re-upload garbage) identified
and cleared.

## Correction: the degenerate-triangle count is not an Earth signal

The previous commit called 12.8M degenerate/NaN triangles the tell. It is not.
Isolating two unrelated textures gives the same shape -- 5,499,225 and 5,524,850 --
and all three report "0 drawn, pixels 0 written, x 0..0 y 0..0". That line is the
CPU rasteriser's own instrumentation, and in GPU-draw mode the CPU rasteriser never
draws anything, so it reports zero pixels written for every configuration, and its
degenerate count is a property of the counter, not of the batch under test.

What still stands, and is all that round needs to say:

- Both offscreen surfaces read back as exactly black (mean 0.0000) while the front
  buffer reads 0.1526. Measured by GPU readback, so not a capture artifact.
- Batches whose stage 0 is a blue Earth map are submitted -- 1500 draws, 144,000
  vertices, 0 rejected -- and produce no pixels in the front buffer.

So the Earth geometry reaches the GPU and yields nothing, and the offscreen surfaces
stay empty. Still a geometry-side conclusion, but resting on two readbacks rather
than on a stat line that was never observing the GPU path.

Sixth self-correction this session, and the failure mode is consistent: a number that
looks like a measurement of the thing under test, taken from a source that is not
observing that thing. The control run -- same measurement, unrelated input -- costs
one command and is the only reason this got caught rather than built on.

## Closing the rhw lead, and a metric that answered the wrong question

The toolkit answers the `rhw` convention in its own words, in the near-plane
clipping code: "the D3D epilogue has already divided x, y and z by w and applied the
viewport, leaving w alone", with "screen = clip / w * scale + offset". The x,y,z a
back end receives are finished screen coordinates. Not dividing by w is correct, so
the contradiction between the two producer sites does not affect a back end that
treats positions as screen space. The rhw lead is closed: there is nothing to divide.

That leaves z, which the same comment says is divided and viewport-offset too -- yet
arrives around 1,048,400 here. A depth-range question on its own, not a projection one.

The other thing is a misreading of my own number. "40 perspective batches logged, 0
on-surface" counted batches where `off-surface == 0` -- batches whose vertices are
ALL inside the surface. A batch partly inside still rasterises; the example batch has
356 of 1482 vertices on-surface and should draw the visible part. Large geometry
running off an edge is normal, not a symptom. The statistic measured "how many
batches fit entirely on screen", which was never the question, and the "the entire 3D
scene never rasterises" conclusion drawn from it is not supported.

What is still solid, from readbacks rather than statistics: both offscreen surfaces
read back exactly black; the blue Earth textures are uploaded correctly; and the front
buffer shows HUD and untextured geometry but no ocean-blue pixel anywhere, against
7.13% of the CPU frame.

Eighth correction. The failure was a metric answering a different question than the
one being asked, and reading as a clean binary result -- which made it feel more
conclusive than a fuzzy one would have.

## Depth rejection is real, but it is not the Earth

`DAH_GPU_NO_DEPTH=1` changes the ocean-blue pixel count from 0 to 6,237, which looks
like the breakthrough until the pixels are located: bounding box x=300..593,
y=73..236. That is the logo, not the planet. Some geometry really was being depth-
rejected and now draws -- a genuine bug -- but the Earth region is unchanged to the
last decimal (r 0.302965 g 0.275283 b 0.263245 with and without the depth test,
against the CPU's r 0.0747 g 0.1961 b 0.3168).

So depth is a separate defect, and the z value is the likely cause: perspective
vertices arrive with z around 1,048,400 and the GPU path clamps to [0,1], parking
everything on the far plane. `Nv2aRenderState` exposes `depth_min` and `depth_max`
(`SET_CLIP_MIN`/`MAX`) and we ignore both; mapping through them instead of clamping is
the fix, and it should also settle the logo geometry.

The Earth itself is still unexplained. What has now been ruled out, each by
measurement rather than argument: texture decode, texture upload, the re-upload path
(fixed), colour transform, vertex colour, blend state, the combiner, surface feedback
(surfaces read back black because nothing draws into them), the `rhw` convention (the
toolkit already divides by w), and now depth rejection in the Earth region.

## Depth: the compare op we hardcode is already the right one

Measured across the perspective batches: `depth_func=0x203 write=1 test=1
zeta=0x8045C000`. 0x203 is GL_LESS_OR_EQUAL, which is exactly what the pipeline
hardcodes, so the compare op is not the problem and does not need to be threaded
through from state.

The CPU rasteriser is the authority on the rest, and it says something worth noting:
it interpolates z straight from the raw screen-space vertex values -- the 1,048,400
ones -- and compares those against a float depth buffer, never normalising. So the
comparison is scale-invariant there, and the only thing that has to agree is the clear
value. Our path normalises into Vulkan's [0,1] with a clear of 1.0, which is fine in
principle, but the game's own depth clear value is not exposed in `Nv2aRenderState`
and we never read it.

So the depth question is now down to one unknown: what does the title clear depth to,
and does our per-target clear happen at the same points the title expects. Everything
else about depth -- range, compare op, write enable -- has been measured and matches.

## Housekeeping owed


- Working tree has uncommitted changes (present-path fix, fence/target/buffer
  safety changes, probes). Do not commit before the window works.
- `DAH_GPU_NO_TEX=1` refuses all textured batches (CPU draws them) — useful A/B.
- `DAH_GPU_TEX_DUP=1` binds stage 0 into every sampler slot; it proved the
  multi-sampler pipeline is healthy and pointed straight at the texture contents.
- `DAH_GPU_MAX_TEX=n` caps the stages sampled (1 = current default).
  `DAH_GPU_SKIP_MULTI=1` drops multi-stage batches; it leaves only the HUD, which
  is how it was established that they are the scene. `DAH_GPU_BATCH_LOG=n` now
  also dumps every stage's descriptor, which is where the pitch anomaly for DXT
  textures showed up (the toolkit ignores `pitch` for block formats and derives
  the row stride from the width; the GPU path matches it).
- `Nv2aBackend.accepts` (toolkit `4af286c`) is the sanctioned way to hand a
  batch back to the CPU. Use it rather than latching anything off.

## 2026-06-29 — the ocean, narrowed then partly walked back

**What holds.** The title's texture wrap modes were never read; both samplers were
`CLAMP_TO_EDGE`. Fixing that gave the Earth its cloud layer (`cf84de1`). The offscreen
surfaces receive a single 6-vertex blit quad each — the 3D scene goes straight to the
front buffers, so "rendered offscreen then composited" was never true (`ae82947`).
Sampling the decoded texture at the probe pixel's interpolated UV, the four covering
textures are `(0,8,16)`, `(16,16,16)`, `(0,0,0)` and — the ocean — `(229,236,243)`
(`f3fb664`, `6030a7f`). Draw order and blend per hit: opaque dark, **opaque ocean**,
then three additive passes. Additive cannot darken, so the ocean should survive; it does
not, and the pixel lands at `(16,15,14)` — within a unit or two of the grey the last
additive pass samples. With the register combiner off that pixel is `(148,118,94)`,
close to the CPU's `(139,163,190)` (`916d400`).

**What does not hold.** "Opaque passes write nothing, additive carries the image"
(`ecc3505`) is contradicted by its own control: `ONLY_TEX=0x826EDE00` gives mean
0.0175981 with and without `SKIP_ADDITIVE`, identical to six decimals, so that bright
pixel comes from an opaque pass. Both measurements are real and cannot both mean what
was claimed. The probable cause is that `ONLY_TEX` filters by returning a NULL texture,
which changes `ntex` and therefore the pipeline chosen — so it is not "the same draws
minus one texture". Two switches in one run producing a result that looks like the
thing under test is the failure mode written up above, and I hit it anyway.

**Next step.** A discriminator that drops one named texture from the draw without
altering how the remaining batches compile — not `ONLY_TEX`. Then re-test whether the
last additive pass overwrites instead of adding. The combiner translator remains the
other live suspect, since disabling it restores the pixel.

## Root of the ocean chain: the surfaces are empty in guest memory

Dumped what each surface contains when a batch samples it and `ddg_texture` uploads it
from guest RAM. All four are `mean 0.0000` — front buffers and offscreen alike.

In CPU mode the software rasteriser writes the framebuffer into guest RAM, so a blit
sampling a surface gets real pixels. In GPU mode we render into SDL textures and never
write back, so the same blit uploads zeros. That one fact explains everything measured
since: the blits into `0x80606000`/`0x80799000` copy nothing, those surfaces read black
at flip *and* immediately after a draw (not a clear, not a race — there was never
anything to write), and the ocean, which modulates against `0x80799000`, outputs zero.
"Contributes exactly nothing, not darkened" was literal.

It reframes `DAH_GPU_FEEDBACK`. It was disabled for making the frame worse (0.0096 vs
0.0995), but with guest memory known-empty, binding the render target is the only way
these surfaces can ever be non-empty — so "worse" means the implementation is wrong,
not the idea. Likely specific: the game blits the front buffer early in the frame,
before the scene is drawn into it, so the copy captures a freshly cleared target rather
than the previous frame's image the CPU path sees in guest RAM. If so this is a
previous-frame effect (motion blur / afterimage), and feedback needs per-frame
persistence and correct ordering rather than deletion.

Narrow next test: with feedback on, dump the target being sampled at bind time — empty
means ordering, full means the wrong texture is bound.

## Conclusion: the missing ocean is a coherence problem, not a bug to find

Several rounds were spent on "the Earth shows no ocean". It is now closed as fully
characterised, and the answer is not a bug in the renderer.

**The chain, measured end to end.** The Earth's ocean is drawn by a four-texture batch
(stage 0 `0x826EDE00`, ~1,526 instances) whose stages 1 and 2 sample the offscreen
surface `0x80799000`. That surface is filled by a blit from `0x80606000`, which is in
turn filled from the front buffers and from `0x80799000`. In GPU mode all four surfaces
are **empty in guest memory** — the CPU rasteriser is idle, so nothing writes the
framebuffer back — so every blit in that chain copies nothing, and the ocean modulates
against black and outputs zero.

**Why the obvious fixes are not available.**

- *Writeback at flip* (`DAH_GPU_WRITEBACK`) lands correctly in guest memory, verified by
  readback, but is structurally too late: the title clears, draws and blits within one
  frame, all before the flip.
- *Cache bypass* (`DAH_GPU_TEX_NOCACHE`) does refresh stale empty surface copies — it
  moved one probe pixel from (33,30,29) to (100,93,88) — but the Earth crop stays
  red-dominant (`r 0.124 g 0.104 b 0.105`) against the CPU's blue-dominant
  (`r 0.075 g 0.196 b 0.317`). No ocean.
- *Live-target binding* (`DAH_GPU_FEEDBACK`) is the only mechanism that can supply
  in-frame contents. Bisected with `DAH_GPU_FEEDBACK_ONLY`, exactly one surface makes it
  catastrophic: binding `0x80606000` live drops the frame mean 0.0996 → 0.0096, while
  binding the other three is harmless. The reason is 1,036 six-vertex full-screen quads
  that sample `0x80606000` and write the front buffer, some with blending disabled —
  they paint the near-empty texture opaquely over the whole scene.
- Excluding that one surface (`DAH_GPU_FEEDBACK_NOT`) keeps the frame whole and changes
  nothing about the ocean.

**The circularity.** The surface whose live contents would complete the blit chain is the
same surface whose live contents wipe the frame. Filling the chain and not destroying the
scene are one problem: the composite passes must produce real contents, and they cannot,
because their inputs are their own outputs. Fixing it needs a design decision about
in-frame surface coherence — for example making the composite passes render correctly
before anything samples them, or keeping guest framebuffers coherent by running the CPU
rasteriser alongside, which costs the performance the GPU path exists to gain.

**What was fixed on the way, all of it real:** texture wrap modes now honoured (the Earth
gained its cloud layer), a DXT re-upload that overwrote correct textures with garbage, a
transfer-buffer and texture-cache use-after-free, depth ordering, per-batch blend state,
the register-combiner translator, and a combiner pipeline cache that returned a silently
wrong program on overflow.

## Performance: rendering is not the bottleneck, so GPU submission tuning would gain nothing

Measured with wall-clock timing over 45-60 s runs, counting presented frames:

| vblank | GPU path | CPU path |
|---|---|---|
| paced | 14.9 fps | 14.9 fps |
| immediate | 13.2 fps | 13.3 fps |

The two renderers are indistinguishable, and the vblank mode barely matters. So the frame
rate is set by the recompiled game code's own execution rate, upstream of anything this
file does. An earlier note in this document claimed roughly 35 fps GPU against 15.9 fps
CPU; that is not reproducible and should be treated as wrong.

The obvious-looking optimisation -- one command buffer and submit per frame instead of per
batch -- was considered and dropped on the evidence. There are about 64 draws per frame,
the per-batch fence is stored rather than waited on, and texture uploads are rare (77
textures for a whole run, so the cache is working). With the renderer not on the critical
path, restructuring submission would risk the ring-slot and use-after-free fixes that took
considerable effort to land, for no measurable gain.

If throughput ever matters, the place to look is the emulated game loop, not the renderer.
