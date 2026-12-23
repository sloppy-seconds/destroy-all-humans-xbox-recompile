# The player's physics step: Havok's character proxy, and the cast under it

Issue 042. Everything that decides the player's velocity is ported (`docs/HANDOFF.md`);
this is what turns that velocity into a position. Measured 2026-12-17 on
`farm_jetpack_steer` with gdb and the dev build's indirect-call record
(`analysis/icall_sites.dump`).

## What it is

The physics is **Havok 2.x** (`havok_sdk\include\hkdynamics2` paths and `hkRigidBody`,
`hkPhantom`, `hkPairwiseCollisionFilter` strings in the XBE). The player moves by a
character proxy, not by rigid-body integration:

| VA | what it does (from the code; Havok's names are not in the binary) |
|---|---|
| `0x0012B2F0` | the game's per-frame body update: if the proxy is live (`[body+0xB1]`, `[body+8]`) pass `{dt, 1/dt}` to the proxy `[body+0x80]`; otherwise an idle path through `[body+0x18]` vt+0x20/+0x18 |
| `0x0018BAA0` | proxy integrate: cast the shape along velocity × dt (`[proxy+0x30]` vt+0x28 = `0x183DA0`), gather contacts, solve (`0x1A9580`), move, up to 10 passes; then set the position (`0x183590`) |
| `0x0018C390`, `0x0018AD60`, `0x0018A230` | the proxy's own virtuals +0x14/+0x18/+0x1C (manifold update, surface velocity, per-contact constraint) |
| `0x001A9580` / `0x001A9140` | the solver: 7 routines, 4.6 KB, no indirect calls |
| `0x0012BBB0` | the one listener on the player's proxy (`[proxy+0x94]`), the game's |
| `0x00183590` | set position: writes `[[o18+0x24]+0xB0]` (the live position `0x128B80` reads), then the broadphase |
| `0x00183DA0` | the linear cast against the world: agents `0x185910`/`0x163E20`, collectors `0x15CC50`/`0x15ED10`, the shapes under them |

State the proxy keeps (player, farm): velocity at `+0x10`, a displacement at `+0x20`,
up at `+0x40` (0,0,1), radius-like `0.25` at `+0x58`, contact count `+0x68`. The
owner's vt+0x20 (`0x52070`) writes the velocity through `0x12BB30 -> 0x18A4E0`, which
the gdb watch on `+0x10` caught.

## Size (direct calls from the lifted C, indirect from the site record)

| layer | routines | bytes | indirect sites the record never saw |
|---|---|---|---|
| all under `0x12B2F0` | 276 | 67 121 | 65 |
| proxy layer (not under the cast or set-position) | 55 | 17 009 | |
| the cast `0x183DA0` | 218 | 49 737 | 40 |
| set position `0x183590` | 155 | 19 432 | 20 |
| cast and set position together | 221 | 50 112 | |

For scale: all the movement and jetpack work so far is about 30 routines. The proxy
layer alone is twice that.

The site record is from 2026-12-07; a route that ends by finishing does not reach
`atexit`, so it is not rewritten by route runs. An unseen site is a hole in this
count, not proof the site is dead.

## Phases

Each phase is readable C verified by `DAH_READABLE=trace`, then TS checked against the
same recordings, as the movement routines were.

**A. The proxy layer, with the cast replayed (55 routines, 17 KB).** Trace verifies it
with the cast and set-position answered from the recording, so it needs nothing below
it. Order leaf-first: the solver (`0x1A9140`, `0x1A9580`, no indirect calls), the small
vector helpers, `0x18A1A0`..`0x18B960`, the three proxy virtuals, `0x12BBB0`,
`0x18BAA0`, `0x12B2F0`. After A, the page can run the ported proxy on **recorded cast
results** (rule 13: replaying the game's own answers), so the stick steers only along a
recorded path. That is a checkpoint, not a playable page.

**B. Where the level's collision shapes come from.** The cast reads shapes the game
built at level load. Before porting the cast, find the producer: which disc file and
which loader build the farm's Havok shapes (overlaps issue 010/011). Rule 13 forbids
porting the cast onto shapes the page invented.

**C. The cast (`0x183DA0`, 218 routines, 50 KB).** Leaf-first again: shape queries,
agents, collectors. Run the site census first with a route that exits through
`atexit` so the 40 unseen sites are either seen or shown dead on that route.

**D. Set position and the broadphase (`0x183590`).** Needed so the next frame's cast
sees the proxy where it now is; much of it is shared with C.

After D the page can move Crypto by the game's own step, live.

## Open questions

- Havok is licensed middleware compiled into the title. Porting its routines is the same
  act as porting the game's, but the user should decide whether it goes in the repo
  like the rest (compare `old-prototype-builds`: legal TBD, kept out of the repo).
- Whether other bodies the player touches (vehicles, crates, humans) need their own
  rigid-body step for the farm route to match, or only enter as static shapes.

## Order: the farm from the disc (2026-12-17)

The phases above are no longer the order. The world the cast reads is built by the
level load from the disc, and a RAM snapshot would skip that producer, so the work
starts at the load:

1. the level-load entry and its inputs; 2. the boot setup the load relies on; 3. what
the load builds, the collision world first (phase B above); 4. the decision: lifted
code compiled to wasm, or hand-ported; 5. the proxy step and cast (phases A, C, D);
6. Havok's world step for other bodies; 7. the farm's actors (spawning, AI, Lua);
8. the front end, plugged in above the load's entry.

Cut at the load's entry: the front end only hands the farm a level, a save slot and
the save's profile, which can be supplied as the game reads them until it is ported.
Tracked as the `farm` epic, issue 043 and children 044-050 (`issues/`, gitignored).

## wasm: the feasibility test (issue 047, 2026-12-17)

`tools/wasm_link_test.sh` compiles every file of `src/recomp/gen` with emcc (7.0.5,
`-O1 -msimd128 -msse2 -ffp-contract=off`) and links them with a stub runtime
(`tools/wasm/rt_linktest.c`).

- **All 53 files compile unchanged, 0 errors**, in about 15 s on 8 cores.
- **The whole game links into one module: 25 MB of wasm**, no undefined symbols.
- **What the code needs from outside is 82 symbols**, none of them a game function:
  the register, FPU, XMM and MMX globals; libc maths, `calloc`, `getenv`, `stderr`;
  emscripten's setjmp support; `xbox_Cpuid`, port I/O and the timestamp counter;
  the ICALL diagnostics; `recomp_lookup_manual` (the readable-C overrides) and
  `recomp_lookup_kernel` (the kernel: files, threads, events, memory).
- **Guest memory folds to two 64 MB stores, not one.** *Corrected 2026-12-17: this
  line first said every RAM view folds to `addr & 0x03FFFFFF`; that is wrong.* The
  base view at 0 and its 28 mirrors (to `0x74000000`) are one RAM. The contiguous
  window at `0x80000000` (`MmAllocateContiguousMemory`'s pool) has **its own storage**
  in this runtime -- aliasing it onto RAM would drop pinned physical pools onto the
  loaded image (the comment at the tiled aperture in `xbox_memory_layout.c`) -- and
  the tiled aperture at `0xF0000000` is a second view of *it*. Checked in the live
  process, all threads stopped, by writing a marker through one view and reading the
  other: mirror 7 -> base yes, tiled -> contiguous yes, contiguous -> base **no**.
  Havok's objects live in the contiguous store (the proxy step's object was at
  `0x83087D40`). The NV2A, MCPX and flash apertures are zeroed memory with no
  register semantics. `tools/wasm/xbox_ptr_fold.h` is the mapping; an address the
  native layout leaves unmapped stops the run.

What this means for the epic: hand-porting is not the size of the step alone. The
farm's `world.Load` reaches 3,380 routines / 545 KB (`docs/level-load.md`), so the
load that 042 needs is out of reach by hand. Compiled, the game's own code is already
there; **the work moves to the runtime**: a wasm port of the kernel layer the load
uses (file reads served from the player's disc files, the block stream thread, events,
the allocator), GPU and audio left out. That is toolkit work, not per-routine work,
and its truthfulness is checkable the way the native build's is.

Not measured yet: whether the stream thread can run as a wasm thread or must be
driven cooperatively, and the module's speed.

**Decided (the user, 2026-12-17): compile.** The lifted code goes to the web compiled
unchanged; hand-porting stops being the route for the farm. The rule exception is in
AGENTS.md rule 13 and `docs/routines/README.md`: compiled `gen/` needs no readable C,
hand-written TS still does. Why: the farm's load alone is out of reach by hand, and
compiled code runs the game's own producers, so nothing has to be supplied in their
place.

### The test, second half: one routine, three builds, the live game

`tools/wasm_build.sh` builds `gen/` with the two-store mapping three times, each linked
with `tools/wasm/harness.c` (runs one routine on a captured state, writes the state it
leaves): **wasm** (emcc), **native** (clang, the host CPU's `rcpss`/`rsqrtss`) and
**native-exact** (clang, the exact forms wasm has; `tools/wasm/exact_rcp.py`). The
capture is gdb on the live game (`farm_jetpack_steer`): at the routine's entry, both
stores and every register global are saved, then only that thread runs to the return
(`scheduler-locking`) and they are saved again. `tools/wasm/cmp_state.py` compares.

Routine: `0x12B2F0`, the character proxy's step, calls 1,500 and 4,000 of the run
(62 and 128 indirect calls inside, through Havok's cast and solver):

| comparison | RAM (128 MB) | registers |
|---|---|---|
| live game's return vs native harness | identical | identical |
| native-exact vs wasm | identical | identical |
| native vs wasm | 5-6 runs, 14-35 bytes, 1-4 ulp | identical |

So the mapping and the stub runtime reproduce the live step exactly, and wasm
compiles the game's code exactly -- except `rsqrtss`/`rcpss`. Those are estimates
whose bits are the CPU's: the toolkit uses the host instruction on x86 and the exact
`1/sqrtf` elsewhere (`recomp_types.h`, `recomp_rsqrtss`), and Havok refines the
estimate with one Newton step (`0x167CD0`: `0.5*r*(3 - x*r*r)`), so the estimate's
bits reach results. Found by bisection: a hash of registers and the guest stack at
every call, native against wasm, first difference inside `0x167CD0`.

**Open, and owed to the console, not to wasm** (issue 051): the native build on this
machine (AMD Zen 4) is *also* not the Xbox here -- its Pentium III is Intel, and the
vendors' estimates differ. The right bits for every build are the console's; we have
no verified source for them yet. Until then wasm keeps the toolkit's exact form and
every comparison states which `rsqrt` each side used.

Observation window: three calls of one routine in two runs: calls 1,500 and 4,000 of
one run, and call 2,500 of a second run made with the committed `tools/wasm_capture.sh`
(both comparisons exact there too).
Not yet measured: the module's speed, the stream thread as a wasm thread.

### The runtime: first measurements for issue 052 (2026-12-17)

Compiled with emcc (`-pthread`, the native build's defines and include paths, one file
at a time, nothing changed):

- **The toolkit kernel compiles**: 27 of its 28 files, 0 errors. The one that fails is
  `xbox_memory_layout.c` (16 errors, all `mmap`/`mprotect`/`mincore` and the AC97 trap
  page): the host windows, which wasm cannot have and has to replace anyway.
- **Most of the rest compiles**: NV2A core and pushbuffer executor, APU, DirectSound,
  WMA, video pump, USB/OHCI, `host_time`, `win32_compat`. What fails is host front ends
  the Linux build does not use (SDL2, D3D11, Win32 input), `execinfo.h` in `src/main.c`
  (backtraces) and glslang in `dah_gpu_draw.c` (the GPU path, out of scope).
- **The kernel reaches guest memory by flat arithmetic**, not through `XBOX_PTR`:
  `XBOX_TO_NATIVE(va)` is `va + g_xbox_mem_offset` (about 260 uses in
  `kernel_bridge.c`), there are host-to-guest conversions (`ptr - g_xbox_mem_offset`,
  `kernel_rtl.c`), and bulk `memset`/reads over guest ranges. So the two-store fold
  that is right for `gen/` cannot be pushed into the kernel without editing it site by
  site.
- **What the kernel puts where** (a native run's startup lines): thunks at `0x225A20`,
  the guest stack at `0x780000` (8 MB, `ESP 0xF7FFF0`), the heap `0xF80000`-`0x4000000`,
  `MmAllocateContiguousMemory` served from the window at `0x80000000`.

**The flat layout works in emscripten** (2026-12-17, a test program in node, emcc
7.0.5): with `-sGLOBAL_BASE=68157440` (65 MB) and `-sMAXIMUM_MEMORY=4gb` the module's
data sits at `0x4100330`, guest RAM is usable at wasm address 0 to `0x04000000`, `sbrk`
claims the window at exactly `0x80000000`, and `malloc` continues above `0x84000000`.
So: guest VA = wasm address (`g_xbox_mem_offset = 0`) for RAM and the contiguous window,
and the kernel's flat arithmetic works unchanged; only the mirrors, the tiled aperture
and the device apertures go through the fold in `XBOX_PTR`. Still to check: that the
kernel never does flat arithmetic on a mirror, tiled or aperture address; the cost of
committing 2 GB of address space in a browser; memory growth together with pthreads.

**NV2A, what is known.** The pushbuffer is serviced by a polling thread, not by
traps: `nv2a_ack_thread` (`xbox_memory_layout.c`) runs the executor, advances
`DMA_GET` after the scan, keeps the idle bits and ticks the fences, DSP and counters --
portable as a pthread. Register *writes* (PVIDEO, PCRTC, PGRAPH) are modelled through a
page trap and an instruction decoder (`nv2a/nv2a_mmio_hook.c`, x86-64; arm64 has its own
decoder, `platform/mmio_decode_a64.h`); AC'97 has a write trap too. wasm has no page
protection. Options, none tried: the lifted stores are all `MEMn(addr) = v`, so a
wasm-only store macro for aperture addresses would see every write in order; or find
which register writes the farm load actually needs (the hook's statistics on a native
run) before building anything.

### The runtime: the game boots in wasm (052, 2026-12-18)

`tools/wasm_boot_build.sh` builds the whole native runtime (kernel, NV2A and APU models,
DirectSound, the game's lifted `gen/`, our `src/`) with emcc into one module;
`tools/wasm_boot_run.sh <outdir> [secs] [route]` runs it headless in node with the
variables `tools/verify_readable.sh` gives the native build, a scratch copy of the saves
and the disc folder (`DAH_GAME_DISC`). `NATIVE=1` runs `build/dah_recomp` the same way.

**Memory.** One 4 GB module (`INITIAL_MEMORY = MAXIMUM_MEMORY = 4294901760`: exactly
4 GB overflows the JS length to 0), `GLOBAL_BASE = 0x84000000`. Guest VA is the wasm
address: RAM at 0, the contiguous window at `0x80000000`, the NV2A/MCPX/flash apertures
at their own VAs; the module lives above `0x84000000`. The 28 RAM mirrors (`& 0x3FFFFFF`)
and the tiled aperture (`- 0x70000000`) are folded by address in `xbox_wasm.h`, which
`kernel_bridge.c`'s pointer macros also use; anything else faults by name. Because RAM is
at address 0, the base pointer is NULL by construction: `xbox_MemoryLayoutReady()`
replaces the tests that meant "mapped yet" (one of them, in the APU's DSP doorbell poll,
had stopped the boot at DirectSound with no message).

**Device traps become calls.** `tools/wasm/memops.py` rewrites every `MEMn` access in a
copy of `gen/` into `LD_MEMn`/`ST_MEMn` (149,081 loads, 73,960 stores);
`tools/wasm/xbox_wasm_memops.h` sends an address at or above `0xFD000000` to
`xbox_wasm_mmio_read/write(va, value, size)`, which applies what the native page trap
applies, page for page: NV2A writes to the model except the PFIFO `DMA_PUT/GET` page and
pages `xbox_Nv2aRegCommitWrite` opened; the APU's trapped range read and written through
`mcpx_apu_mmio_*` (8-byte accesses split, the VP page's reads plain); the AC'97
bus-master page as `ac97_posix_wr` applies it. Everything below `0xFD000000` is a plain
access. Host front ends are stubbed in `tools/wasm/boot_stubs.c`, each against the native
headless run's behaviour: audio is SDL's dummy driver (one buffer per period on the
clock), no window, pad 0 from the route.

**Threads** are wasm pthreads (`-pthread -sPROXY_TO_PTHREAD`, pool of 64); the guest's
threads, the NV2A ack thread and the APU frame thread run as they do natively. Measured
2026-12-18: 71 host threads, ~1 GB RSS, 130% CPU.

**First run.** On `tools/routes/farm_from_title.txt` the module boots, creates the D3D
device, starts the APU, plays the front end and opens `d:\blocks\sites\farm\farm.dir`,
`resident.pkg`, `stream.pkg`, `discard.pkg` (run4: 360 s window, route finished at loop
2988; no `Warning:` line, no fault).

**The hand-over at the switch equals native** (2026-12-18). `RECOMP_DUMP_ON_OPEN=farm.dir=<prefix>`
(kernel, both builds) writes guest RAM and the contiguous window at the first open of
`farm.dir`; `tools/wasm/cmp_dumps.py <a> <b>` reads 044's hand-over from two dumps and
diffs `.data`. On `farm_from_title.txt` (wasm 420 s window, native 330 s; both opened
`farm.dir` after route step 21):

| | native vs native (control) | native vs wasm |
|---|---|---|
| progress store (57 keys, 6 F32, 0 S32, 1 Str: crc, flag, value) | identical | identical |
| pending block: warm group `t1_entry_xbox`, path `blocks\sites\farm` (+0x50C, +0x750) | identical | identical |
| `.data` words differing (of 69,349) | 35 | 33 |

The `.data` differences are the same kinds in both columns: timers, frame and
allocation counters, list links, heap pointers. Of the 12 addresses that differ only
against wasm:
- four are the time-zone name the kernel answers `ExQueryNonVolatileSetting` with,
  from the host's `tzname`: glibc says `AEST`, emscripten's libc names zones by offset
  (`UTC+10`, cut to 4). The bias (`tm_gmtoff`) is the same. A host difference in a
  display string, not game state;
- one is a heap pointer `0x1000` lower. The first worker thread (`0x0B3F79`) makes a
  288-byte allocation when it starts; in wasm it starts before the main thread's 1 MB
  `NtAllocateVirtualMemory`, in both native runs after. This is a race between two of
  the game's threads that the host scheduler decides in either build, and every later
  heap block moves by one page;
- the rest are counters and pointers of the kinds above.

**The farm renders in wasm** (2026-12-18). With `RECOMP_FB_DUMP=<prefix>
RECOMP_FB_DUMP_FLIPS=<file>` (the toolkit's flip dump, on while `<file>` exists) armed
20 s after the route finishes, both builds show the same farm: the same camera, terrain,
trees, fence, cows and truck, the mission beam, the saucer and probe arm, and Crypto
idling (wasm flip 4060, 480 s window; native flip 4486, 420 s). What differs is timing:
cloud scroll, and an ambient bird on Crypto in the native frame. The flips differ
because each build paces against its own wall clock.

**The step is exact on the wasm-built world** (issue 042, 2026-12-18).
`DAH_CAPTURE=<va>:<call>:<dir>` (`src/dah_capture.c`, in both builds) writes the
harness's two stores and registers at a routine's entry and its return, in process, no
gdb; unlike `tools/wasm/capture.py` it does not hold the other threads. Call 300 of
`0x12B2F0` in the wasm game on `farm_from_title.txt`, after the farm's blocks opened
(600 s run), run through the 047 harnesses:

| comparison | RAM | registers |
|---|---|---|
| wasm harness vs native-exact harness | identical | identical |
| native (host `rsqrtss`) vs native-exact | 9 bytes (issue 051), plus dead stack | identical |
| the wasm game's own return vs the harness, on the 1,767 bytes the step writes | identical | identical |

The live return differs from the harness elsewhere by 1,195,876 bytes, all in
`0x81094000-0x811C0000`: the 640x480 front buffer (the game's 2,400 KB framebuffer
allocation) that the rasteriser thread was drawing during the call. 128 indirect calls
inside the step, as on the native captures.

### The game in the browser (issue 054, 2026-12-18)

**Feasible, measured.** A probe of the same layout (4 GB shared memory, `GLOBAL_BASE
0x84000000`, the module in a Worker, a pthread) runs in Firefox 162 when the page is
cross-origin isolated: data at `0x84000320`, RAM at 0, the window at `0x80000000`, the
aperture at `0xFD000000`, a thread's writes visible. Chrome is not on this machine:
unchecked.

**Speed is the rasteriser.** In node, the wasm game on the farm ran 63 flips per 10 s
with the CPU rasteriser drawing, and 301 with `DAH_WASM_NODRAW=1` (a back end that takes
every batch and draws nothing; `tools/wasm/boot_stubs.c`): the game's full 30 fps, 80%
of the time waiting on the vblank. Not faithful where the game reads occlusion counts
back (`GET_REPORT` reads 0), so it is the page's mode, not a reference.

**The build.** `WEB=1 tools/wasm_boot_build.sh` links the same objects for a Worker
(`build/wasm-web`); `tools/wasm/web_pre.js` mounts the disc as lazy files read by byte
range from the dev server (`/disc-list`, `/disc/`), copies the saves (`DAH_SAVES`, a
scratch copy) into memory, and hands the page the shared memory and the pad block.
`web/render/game.html?route=<name>&env=K=V&report=1` runs it; `vite.config.ts` puts the
isolation headers on every response and serves `/wasm/`, `/routes/`, `/saves/`, `/log`.

**First run (Firefox 162 headless, `farm_from_title`):** boot to the farm in 86 s from
page load; on the farm 301 flips per 10 s (waiting 96%). Crypto's position read by the
page through the player object (`[[0x25FCEC]+0x38]`, focused body `+0x30`, position
`[body+0x28]+0x2C`): `974.289 546.506 9.963`, as in the node capture.

**Against native, loop by loop.** `DAH_POSLOG=1` (`src/dah_route.c`) prints Crypto's
position at each new frame-counter loop in every build; `tools/wasm/cmp_pos.py`
compares two logs. On `farm_jetpack` (browser 1500 s window, native 900 s):
- the same jump and the same three jetpack flights at the same loops: peaks 11.721
  (loop 2602), 23.735 (3130), 23.735 (4048), 23.735 (4966) in both. Loops 2500-5057,
  2558 frames, every coordinate within 0.0001 (the log's last decimal; a resting-z
  offset of that size dates from the extra jump below);
- native has one more jump, at loop 2394: the route's last menu press, which reached
  the level in native and not in the browser. Not yet traced; the likely reason is
  that the browser's load is slower (lazy files over HTTP) and the level takes input
  only once something wall-clock-bound is done, so a press timed in frames lands on
  different sides of it. Both runs sit on the ground from loop 2500 on, equal.
