# tools/

Repro and diagnostic drivers. **Scripts live here, not in `/var/tmp`** — `/var/tmp` is for
output (logs, frame dumps, cores) only. See AGENTS.md rule #7.

Most of these were recovered from `/var/tmp` on 2026-12-01, where they had accumulated
untracked and unfindable.

## Canonical drivers

| Script | What it does |
|---|---|
| `run_newgame.sh [out] [secs]` | PRESS START then select **NEW GAME**. Entry point for first-mission work. Analysis: `docs/newgame-plan.md`. Set `EXTRA_ENV="K=V ..."` to add env for one run (e.g. the top-down placement experiment in `docs/arena-double-booking.md` §4c). |
| `run_farm.sh [out] [secs]` | LOAD GAME path to the Turnipseed Farm level load, scripted keys. Pass `EXTRA_ENV="RECOMP_VBLANK=immediate"`. Analysis: `docs/level-load-stall.md`. |

These two use **different key sequences**. The farm script will not start a new game.

## GPU renderer: pictures and frame rate (headless)

| Script | What it does |
|---|---|
| `gpu_shots.sh <out> [secs...]` | Farm path on the GPU renderer, headless; the game saves `shot<secs>.png` itself. `GPU_DRAW=0` CPU rasteriser, `EXTRA_KEYS` extra input (jetpack: `z@160000-160150,z@160350-164000`), `EXTRA_ENV`, `WINDOW=1`. |
| `bench_farm.sh <out> [T0] [T1]` | Farm frame rate, flips between T0 and T1, headless (`WINDOW=1` for the old windowed number, which the compositor throttles). |

GPU diagnostics worth knowing (in `src/dah_gpu_draw.c`): `DAH_GPU_BATCH_AT=<secs>` logs
every batch of one frame (state, combiner, stages, screen bbox, first vertex);
`DAH_GPU_HIDE_TEX=<va>` drops batches using that texture; `DAH_GPU_STAT=1` adds
texture skips by format.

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

## gdb scripts (`tools/gdb/`)

Hardware watchpoints work under gdb, but only with the right setup, and three separate
trips made them look impossible. Before writing a new one:

- `set disable-randomization off` **before `run`**. With gdb's default, the toolkit's pinned
  `MAP_FIXED` guest-window allocations fail with `error 8` and nothing is watchable.
- This gdb has **no `watch -a`** (it parses `-a` as an expression) and **no `find /wx`**.
  Use `watch *$p if *$p == VALUE` and `find /w`.
- Guest addresses are `addr + g_xbox_mem_offset`, and that is only assigned at
  `src/main.c:707`. Arm with `break main.c:707`, `run`, `next` -- arming earlier watches a
  bogus host address and silently catches unrelated writes.
- gdb's `find` over 64 MB times out through ptrace. Scan guest RAM in C instead
  (`dah_find_ptrs_to` in `src/recomp_manual.c` covers 84 MB in milliseconds), and scan
  `0x00000000..0x0FFFFFFF` too -- the physical mirror at `0x80000000` misses the image,
  the low heap and the stack.

Invocation (CPU rasterizer, headless so gdb owns the process):

```sh
timeout 500 env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore DAH_GPU_SDL3=1 \
  RECOMP_HEADLESS=1 RECOMP_VBLANK=immediate RECOMP_KEY_PRESS="0x0D:2:14" \
  gdb -batch -x tools/gdb/order.gdb --args ./build/dah_recomp
```

| script | what it answers |
|---|---|
| `watch.gdb` | who writes the arena cursor at `consumer+0x14`, and with what frame inputs |
| `watch_ctor.gdb` | whether anything ever writes the object's supposed class pointer |
| `watch_all.gdb` | every write to the object, with a hit counter |
| `watch_stack.gdb` | who stores the object pointer into the guest-stack slot `0xF7FCBC` |
| `arena.gdb` | who writes the arena at `0x8207C800` |
| `order.gdb` | ordering: is the block recycled before the pointer is taken, or after |

`order.gdb` is the one that overturned a wrong conclusion -- two watchpoints in a single run
is the only cheap way to establish which of two memory events came first.
