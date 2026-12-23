# Game speed and the window frame rate (2026-12-05)

## Symptom
After vertex programs moved to the GPU (`docs/gpu-vertex-shaders-plan.md`), the window
showed about 20 fps while the character ran visibly fast.

## Two causes, both measured
1. **Flips were not held to the vblank.** The title swaps with presentation interval **2** on
   every swap (the flip hold's `iv2` counter) and advances a fixed step per frame. It is a
   30 fps game. Unheld, it flipped 50 times a second in the window and ran at about 1.7×
   speed. Before the vertex work it could not flip faster than about 24, so the bug was hidden.
2. **The window could not present faster than ~23/s.** With the default VSYNC (FIFO)
   swapchain under KWin, `SDL_AcquireGPUSwapchainTexture` waited **42.35 ms** for every image
   (steady, not a multiple of the 59.95 Hz refresh). Separately, each flip downloaded the frame
   to the CPU with a full GPU wait, under the lock the window thread needs, and the window
   uploaded it again.

## Fixes
- `src/main.c` defaults `RECOMP_FLIP_PACING=1` (toolkit flip hold: release at last + interval
  vblanks) and, when pacing is on and `RECOMP_VBLANK` is unset, `RECOMP_VBLANK=immediate`.
  Without a vblank setting the toolkit runs no vblanks and the hold never engages: measured
  `holds 0` at 67 flips/s. `RECOMP_FLIP_PACING=0` turns it off. `tools/bench_farm.sh`
  turns it off unless `PACING=1`, because it measures throughput.
- `src/dah_gpu_draw.c` `dah_gpu_draw_publish` / `dah_gpu_draw_present`: at a flip the
  target is copied GPU-to-GPU into a 3-slot ring (no wait). The window thread draws the newest
  slot to the swapchain and applies the title's gamma ramp in the shader. The CPU download now
  happens only for a due screenshot or `DAH_GPU_WRITEBACK`. Headless runs (`DAH_GPU_NOWIN=1`)
  keep the old download path. `DAH_GPU_PRESENT=0` restores the snapshot route.
- `src/dah_gpu_sdl3.c`: swapchain present mode **MAILBOX** by default
  (`DAH_GPU_PRESENT_MODE=mailbox|vsync|immediate`). The image wait dropped from 42.35 ms to
  0.08 ms.

## Results (windowed on the desktop, farm, `bench_farm.sh WINDOW=1 PACING=1`)
| | flips/s | presents per flip | image wait |
|---|---|---|---|
| before (unpaced, FIFO, CPU snapshot) | 50 | ~0.4 (20/s shown) | 42.35 ms |
| after (defaults) | 30.10 | 1.0 (300 per 300) | 0.08 ms |

No hold timeouts, no `Warning:` lines. Observation window: 150-200 s (220 s for the
minimise test).

## Correction (2026-12-18): the DMA walk never fed the hold its vblank
The 30.10 above is an average, and it hid a fault. The hold measures each flip from the
vblank its walk began at (`nv2a_pb_exec_walk_begin`), and only the segment walk recorded
it; the default DMA walk (`RECOMP_PB_WALK=dma`, `src/main.c`) did not, so every flip was
measured from vblank 0. No flip was ever late, so none restarted the schedule from the
count: each target was the last plus the interval. After any stall the title ran
unheld until the targets caught the clock up -- a slowdown, then a burst, then 30. In
the browser build the farm flipped at 34-35/s for a minute after the level load (the
targets 750 vblanks behind). Fixed in the toolkit (`nv2a_pb_scan.c`, feat/wasm-runtime
f7fee8f): farm 29.8-30.4/s. The native build runs the same walk, so it had the same
bursts after a stall; not measured natively.

## The `RECOMP_VBLANK=paced` warning
Flip pacing switches the toolkit to the paced 60 Hz vblank schedule (`kernel_vblank_mode`:
`paced_wanted`), the mode the older notes say froze flips under Wayland occlusion
(`docs/level-load-stall.md`). Tested 12-05 with the new present path: the window was minimised
through a KWin script from 162 s to 192 s and flips kept going at **30.07/s**
(6617 → 7519); the run ended alive at 220 s. The executor no longer waits on anything the
window does, which is the likely reason. Still: if flips ever freeze at 0.00 fps with the
window hidden, try `RECOMP_FLIP_PACING=0` first.
