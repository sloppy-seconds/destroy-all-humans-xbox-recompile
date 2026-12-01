# Boot freeze at the BINK intro movies (2026-12-01)

New failure mode, **earlier** than the farm level-load stall in `level-load-stall.md`.
Both are open. This one appeared after the APU MMIO decoder fix made audio actually run.

## Symptom

Interactive runs (no scripted keys) freeze on the boot movies: THQ logo, then
"Filmed in PanDeMiCoLoR", then the PANDEMIC logo. Where it stops varies between runs.

**The tell (Paul's observation, 2026-12-01):** audio now plays, and **the sound gets
caught in a loop at the freeze**. Previous builds played no sound at all.

Not a crash. The process stays alive with the **main thread at 99.5 % CPU, state R**:

```
2468736  R  99.5%  dah_recomp   <- spinning
2468738  S   0.0%
2468745  S   0.0%  SDLPwAu
2468748  S   0.0%  SDLAudi
```

Earlier capture of the same hang showed the kernel signature:

```
ordinal 234 (NtWaitForSingleObjectEx)  x30,257,686
ordinal 221 (NtReleaseMutant)         x30,257,638
```

Nearly equal counts, ~30 M iterations: a **poll-mutant-with-timeout-zero / release loop**.
`RECOMP_WAIT_LOG` shows nothing here because it traces events, not mutants.

## Self-profiler result

`RECOMP_SELF_PROFILE=20` (ms between samples; prints at exit, so `kill -TERM` to get it):

```
[SELFPROF] 2951 samples, 76 functions
   59.54%  sub_001F6F0C
   22.43%  (outside any function)
    1.19%  sub_000B41DB
    0.98%  QueryPerformanceCounter
    0.91%  dah_gpu_draw
    0.91%  sub_0020EBF0
    0.91%  sub_0020C950
    0.88%  sub_0020AB70
    0.85%  kernel_thunk_dispatch
    0.71%  sub_000B40B4
    0.71%  wait_single
    0.68%  sub_002136A0
```

Caveat printed by the tool: `+offset is the sampled block's host address, not a guest
offset` — only the function name is trustworthy.

`sub_001F6F0C` is called from `sub_001F0Dxx` in `src/recomp/gen/recomp_0048.c`
(lines 1435, 1447, 1532).

## Why audio is the leading suspect

The intro screens are **BINK movies**. The XBE sections include
`BINK VA=0x0020AA40 vsize=52284` and `BINK32 VA=0x00217680`, and several hot functions
(`sub_0020EBF0`, `sub_0020C950`, `sub_0020AB70`, `sub_002136A0`) live in that range.

Two candidate readings, **not yet distinguished**:
1. **Slow decode** — BINK decode is genuinely heavy and the recompiled code is slow, so
   the movie crawls and the audio buffer loops behind it.
2. **Audio-buffer handshake** — the video side waits on an audio buffer completion that
   never arrives, so it spins while the same audio chunk replays.

The looping sound favours (2), and it is the reason audio must be treated as a prime
suspect rather than a cleared one.

## Correction: the earlier "audio ruled out" was overstated

`level-load-stall.md` records audio as ruled out. That was wrong as stated, and the
error is worth naming:

- The evidence was gathered **when audio was effectively dead**. Before the POSIX MMIO
  decoder fix (ALU/TEST group), `SECTL`/`SSL` were unpopulated and the APU was disarmed.
  Of course audio was not the cause — it was not running. The conclusion was scoped to a
  broken emulator state and then carried forward as if general.
- The specific evidence was **single-instant snapshots**: `voice_locked` all zeros led to
  "game dies before it plays anything". One sample read as a permanent fact — the exact
  mistake the project notes warn about ("a count read at one instant is not a total").

What was genuinely disproven, and still stands, is narrower: the **audio wedge theory**
(main thread stuck in `KeStallExecutionProcessor` / `DirectSoundDoWork`) and the idea
that APU interrupt delivery was missing. The toolkit already delivers APU IRQs
(`update_irq()`, `apu_call_isr()`, `xbox_IrqPost(XBOX_IRQ_APU)`, vector 5, IRQL gating).
`KeStallExecutionProcessor(0x2710)` in `DirectSoundDoWork` is a normal 10 ms per-frame
stall. None of that means the audio path is innocent.

## Environment notes learned this session

- **`RECOMP_VBLANK=paced` currently freezes flips at 0.00 fps** (Wayland stops frame
  callbacks for an occluded/unmapped window). Use `RECOMP_VBLANK=immediate`.
- **Build and test are separate steps.** A failed build silently reuses the old binary and
  produces plausible-looking output. Validate the build (exit code + binary mtime), then
  run.
- `tools/run_farm.sh` drives the scripted-key farm repro and still reaches the farm stall
  with `EXTRA_ENV="RECOMP_VBLANK=immediate"` plus z-presses extended to ~150 s.
- Interactive run command (no scripted keys, real keyboard):
  ```
  env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 SDL_VIDEODRIVER=wayland \
      SDL_ASSERT=ignore DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 \
      RECOMP_VBLANK=immediate ./build/dah_recomp
  ```
- Useful knobs: `RECOMP_SELF_PROFILE=<ms>` (names the spin), `RECOMP_WAIT_LOG=1`
  (event waits/signals), `RECOMP_WATCHDOG_SECS=<s>` (guest esp at a stall; prints little),
  `DAH_KEYS="enter@15000-15200,..."` (scripted input).

## Next steps

1. **Distinguish slow-decode from audio handshake.** Let a frozen run sit for several
   minutes: does the movie ever advance? Then read `sub_001F6F0C` and its caller
   `sub_001F0Dxx` (`recomp_0048.c`) and decide whether it is a decode inner loop or a
   poll/wait loop.
2. **Check the BINK audio buffer path.** Find what the movie player waits on between
   audio chunks (mutant or event), and whether the APU ever advances its write pointer
   or posts the completion the player expects. The mutant spin (234/221 pairs) is the
   loop to identify.
3. **Compare against xemu** for the same movies: `flatpak run app.xemu.xemu`, reference
   recording at `~/Videos/Screencasts/Screencast_20261201_062921.webm`.
4. Do not confuse this with the farm stall (`level-load-stall.md`): different stage,
   different mechanism (mutant spin vs event ping-pong), same title.

## Related open items

- Farm level-load stall: gate is a dispatcher walking the function-pointer table at
  `0x0022B510`; `sub_0005A3C0` is one slot at `0x0022B548`. See `level-load-stall.md` §26.
- Non-deterministic wild-pointer crashes (e.g. `0xD285118B` in `sub_00081A30+0x66`).
- Earth ocean: closed as a circular surface-coherence problem; needs a design decision.
- Throwaway probes are still in `src/recomp_manual.c` and generated files; remove when
  the stalls are fixed.

## Correction: the AC'97 "fix" was never load-bearing (2026-12-01)

An earlier claim in this session's reporting was that this freeze was fixed by applying
AC'97 bus-master `CR` semantics at deposit time in `ac97_posix_wr` (xemu's
`if (val & CR_RR) reset_bm_regs(...)` behaviour). **That claim was wrong and has been
reverted.**

The control run settles it. CPU rasterizer, AC'97 change reverted, versus the run with it
applied:

| | flips | resource-loop hits | fatal |
|---|---|---|---|
| with the change | 537 | 10 | 1 |
| **change reverted** | **541** | **10** | **1** |

Identical. The intro plays without it. The basis for calling it a fix was "I made this change
and then the movies played" -- no control was run, and the CPU rasterizer path never had this
freeze in the first place.

**Two things worth keeping straight:**

1. **The register semantics in xemu are real and the address map is correct** -- `hw/audio/ac97.c`
   does model `CR_RR`/`reset_bm_regs`, and `SO_CR` really is at guest `0xFEC0017B`. That reference
   material is fine and stays in `AGENTS.md`. What was wrong was asserting that a *window* in our
   deposit path was this freeze's cause.
2. **The cause of the freeze is not established.** Switching a rasterizer has no plausible causal
   path to AC'97 register semantics, so if the freeze is real on some path the mechanism is
   probably timing or scheduling, not register state. Applying the deposit-time change to make the
   symptom vanish would hide that defect behind a clean-looking history.

**If this freeze comes back -- particularly on the GPU rasterizer: do not re-apply the AC'97
change as a fix.** The commit is preserved as the tag `archive/ac97-unverified` in the submodule
for reference only. Treat a recurrence as an open defect in whatever path shows it.
