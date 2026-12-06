# Rasterizer paths — which one, and why it matters

There are **two** rasterizers and they are not equivalent. Confusing them has
already produced a false "regression" report here.

- **CPU** — `third_party/xboxrecomp/src/kernel/nv2a_pb_exec.c`. This is **the one
  to use.** It is what `RECOMP_FB_DUMP` reads, and it renders the game correctly:
  blue Earth, the title-screen saucer with its laser, the hanger scene.
- **GPU** — `src/dah_gpu_sdl3.c` + `src/dah_gpu_draw.c`, SDL3/Vulkan, enabled by
  `DAH_GPU_DRAW=1` (see `dah_gpu_sdl3.c:963`). **Deprioritized** while the farm
  mission start is being chased on CPU. It has real defects the CPU path does not:
  desaturated Earth, and the title-screen saucer missing with a black rectangle
  where it should be. Those are GPU-path bugs, not regressions.

## Two traps

1. `DAH_GPU_DRAW=1` leaves the CPU surface empty, so `RECOMP_FB_DUMP` writes **pure
   black** frames. A black dump means the wrong renderer was on, not that nothing
   rendered. `tools/run_farm.sh` deliberately omits `DAH_GPU_DRAW` for this reason.
2. Never compare a `RECOMP_FB_DUMP` frame (CPU) against a `spectacle` screenshot
   (GPU) and conclude something broke. Different renderers, different output.

## The run command

Since 12-05 the normal way to play is the Vulkan path (`DAH_GPU_DRAW=1`). It is where vertex
programs run on the GPU (`docs/gpu-vertex-shaders-plan.md`), and where the window presents
straight from the GPU at the game's own 30 fps (`docs/frame-pacing-and-present.md`).
`tools/play.sh` does this (`GPU_DRAW=0` for the CPU rasteriser):

```bash
cd /var/home/paul/Projects/agents/dah/my_xbox_game
env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 SDL_VIDEODRIVER=wayland \
  SDL_ASSERT=ignore DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 \
  RECOMP_VBLANK=immediate ./build/dah_recomp
```

The CPU rasteriser (no `DAH_GPU_DRAW`) is still the reference for `RECOMP_FB_DUMP` and the
two traps above. The section above calls the GPU path deprioritised; that predates the
12-04/12-05 colour, fog, stencil and gamma work, which matched the farm to xemu.

Flip pacing is on by default (`src/main.c`). It uses the paced vblank schedule that once froze
under Wayland occlusion. That did not reproduce on 12-05 with the window minimised: see
`docs/frame-pacing-and-present.md` before reaching for `RECOMP_VBLANK=paced` notes elsewhere.

## Open latent defect on the GPU path: the BINK intro freeze

Working on the GPU path introduced a freeze on the boot movies that the CPU path
does not have. It was "fixed" once by changing AC'97 `CR` deposit semantics --
**that was a mask, not a fix, and it has been reverted** (control run: CPU path
reaches the same point with and without it). A rasterizer switch has no plausible
causal path to AC'97 register semantics, so the real mechanism is most likely
timing or thread scheduling somewhere in the GPU path.

**If the intro freeze reappears on GPU, diagnose it from scratch; do not re-apply
the archived change** (`archive/ac97-unverified` in the submodule). See
`docs/boot-freeze-bink-audio.md` § *Correction*.
