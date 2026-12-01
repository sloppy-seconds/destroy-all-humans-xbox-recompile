# tools/

Repro and diagnostic drivers. **Scripts live here, not in `/var/tmp`** — `/var/tmp` is for
output (logs, frame dumps, cores) only. See AGENTS.md rule #7.

Most of these were recovered from `/var/tmp` on 2026-12-01, where they had accumulated
untracked and unfindable.

## Canonical drivers

| Script | What it does |
|---|---|
| `run_newgame.sh [out] [secs]` | PRESS START then select **NEW GAME**. Entry point for first-mission work. Analysis: `docs/newgame-plan.md`. |
| `run_farm.sh [out] [secs]` | LOAD GAME path to the Turnipseed Farm level load, scripted keys. Pass `EXTRA_ENV="RECOMP_VBLANK=immediate"`. Analysis: `docs/level-load-stall.md`. |

These two use **different key sequences**. The farm script will not start a new game.

## Level-load / stall diagnosis

| Script | What it does |
|---|---|
| `catch_stall.sh` | Catch the farm stall at the instant it freezes, before the downstream crash; dumps host backtraces for every thread. |
| `iopoll.sh` | How far the recompiler has read into the level packages (`farm.dir` / `resident.pkg` / `stream.pkg` / `discard.pkg`). |
| `poll1.sh` | One-line status line for a long level-load run. |
| `thrdump.sh` | Per-thread state + kernel wait channel during the stall. |
| `thrpoll.sh` | How many guest threads exist during the stall, and what each is doing. |

## Crash / stack diagnosis

| Script | What it does |
|---|---|
| `dbg.sh` | Run under gdb and print a C backtrace if it faults. |
| `esp-scan.sh` | First milestone at which guest `esp` has already left the stack region. |
| `esp-chain.sh` | Walk the `Direct3D_CreateDevice` chain outermost-first, reporting guest `esp` at each entry. |
| `esp-hits.sh` | Guest `esp` at every hit of that call site, to tell "bad from the first call" from "corrupted later". |
| `esp-guard.sh` | Catch the exact instruction that moves guest `esp` out of the stack region. |
| `capmaps.sh` | Snapshot the address space before the guest gets far enough to die. |
| `flaky.sh` | How far the window path gets, repeatedly — flips reached is the measure. |

## GPU / pushbuffer

| Script | What it does |
|---|---|
| `gpucheck.sh` | 60 s liveness + screenshot check; the definition of done in `docs/gpu-device-loss-plan.md`. |
| `gpurun.sh <case> [K=V]` | GPU bisect runner for `docs/gpu-device-loss-plan.md`. GPU path is deprioritized. |
| `texaudit.sh` | Compare the GPU path's decoded textures against the CPU rasteriser's dump of the same guest address. |
| `walkcmp.sh` | Boot to title under each pushbuffer walk mode and compare how far each gets. |
| `meth.sh` | Do the kick marker (`5:0310`) and semaphore release (`0:1D70`) reach the method dispatcher on the new-game path? |
| `uvsample.py` | Sample UVs out of a dumped texture. |

## Reference / external

| Script | What it does |
|---|---|
| `xmon.sh 'cmd' ...` | Send QEMU monitor commands to xemu over TCP — for comparing against the reference emulator. |

## Environment these assume

`DAH_GPU_SDL3=1` **without** `DAH_GPU_DRAW=1` (CPU rasterizer — see AGENTS.md
"Which rasterizer, and why it matters"), and `RECOMP_VBLANK=immediate`. Never `paced`
unless Paul asks.

## Superseded, deliberately not kept

`newgame2..4.sh`, `ng5..7.sh` were `newgame.sh` with one env knob changed
(`RECOMP_FENCE_EMU`, `RECOMP_PB_WALK=segment`, `RECOMP_NV2A_TRACE`,
`RECOMP_FENCE_LATCH=progress|stuck`). Those experiments failed and are written up in
`docs/newgame-plan.md`; the knobs are documented there. `rf_imm.sh` was `run_farm.sh`
with `immediate`, which is now the default.
