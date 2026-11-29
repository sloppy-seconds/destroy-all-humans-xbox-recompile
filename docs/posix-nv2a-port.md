# POSIX NV2A port — scope

## Why this exists

The guest's own XDK D3D code initialises the GPU by writing NV2A MMIO registers.
In our build those writes land in **plain RAM**:

    xbox_memory_layout.c:114  /* NV2A GPU register aperture ... Backed as plain RAM so */

Nothing interprets them, so nothing ever acknowledges them. Every GPU-shaped hang
traced so far is downstream of that:

- `D3D_BlockOnTime` waiting on a write-back that never advances
- `CDevice_KickOff` setting bit `0x10000` at `nv2a_base+0x100410` and waiting for
  the GPU to clear it
- `Direct3D_CreateDevice` returning `0xFFF9FE30` and leaving `D3D_g_pDevice == NULL`

The toolkit already contains a portable NV2A model extracted from xemu
(`src/nv2a/`: PMC, PBUS, PTIMER, PFB, PCRTC, PRAMDAC, PFIFO, PGRAPH). It is not
compiled into our binary, and its POSIX entry points are stubs:

    nv2a_mmio_hook.c:471  #else /* !_WIN32 -- SIGSEGV-based MMIO trapping deferred to main.c port */

That comment is the TODO this document scopes. The reference project does not have
this problem because it targets Windows natively, where the VEH-based trap works.

## What already exists and is reusable

| Piece | State |
|---|---|
| `nv2a_core.c` register handlers | portable, no `_WIN32` guards |
| `nv2a_pgraph_d3d11.c` | portable despite the name — no D3D11 includes, no `_WIN32` |
| `nv2a_pb_replay.c`, `nv2a_pb_test.c` | portable, no `_WIN32` |
| `decode_and_handle()` x86-64 access decoder | exists, but inside the `_WIN32` block |
| `xbox_nv2a` CMake target | links only `platform` (+ `kernel32` on Windows) — no GL/Vulkan |
| POSIX `nv2a_hook_*` | stubs returning false / doing nothing |

So the GPU logic is written. What is missing is the Linux plumbing.

## The one real design problem: how to trap MMIO on Linux

The Windows design relies on the guest VA space being identity-mapped, so a write
to `0xFD000000` faults and VEH catches it. We do not identity-map. Generated code
uses `MEM32(a) == *(a + g_xbox_mem_offset)`, so the aperture is a contiguous
sub-region of one arena at host address `0xFD000000 + g_xbox_mem_offset`.

That is enough. `mprotect()` works on any sub-range of the arena, so:

1. `mprotect(host_aperture, len, PROT_NONE)` after `MemoryLayoutInit`.
2. Every guest register access faults with `si_addr` inside that range.
3. `fault_xbox_va = si_addr - g_xbox_mem_offset`.
4. Hand to `nv2a_hook_handle_mmio(ctx, si_addr, fault_xbox_va, is_write)`.
5. **The handler already advances RIP past the faulting instruction** (that is how
   the Windows path works), so the page never needs to become writable and there is
   no single-stepping, no re-arming, and no read/write ambiguity to solve outside
   the existing decoder.

Rejected alternatives:

- **Lifter-level interception** (emit `nv2a_write32()` instead of a store when the
  address is in the aperture). Cleanest and fastest, but a change to `tools/recomp`
  that affects every title and every already-generated file. Wrong size of change
  for a first working version.
- **Polling thread** watching key registers. This is what the Route A fence hack
  crudely does. It cannot answer a read-modify-write handshake like the
  `+0x100410` doorbell, which is exactly the check that fails.
- **userfaultfd**. Heavier, and still needs the same instruction decode.

## Work items

### 1. POSIX `CONTEXT` adapter
`platform/xbox_winnt.h` leaves `CONTEXT` opaque on Linux ("we leave it opaque here
since Linux callers don't use it"). `decode_and_handle` needs `Rip` and the GPRs.
Add a small adapter that builds a `CONTEXT` view over `ucontext_t`
(`REG_RIP`, `REG_RSP`, `REG_RAX` … from `<sys/ucontext.h>`), sufficient for the
decoder's reads and the RIP advance.

### 2. Un-guard the decoder
Move `decode_and_handle()` (and the instruction decoder it uses) out of the
`_WIN32` block so both platforms share one copy. Verify no Windows-specific types
leak in beyond `PCONTEXT`, which item 1 now satisfies.

### 3. Implement the POSIX trap
In the `!_WIN32` branch of `nv2a_mmio_hook.c`:

- `nv2a_hook_init(offset)`: init register model, then `mprotect` the aperture
  `PROT_NONE`; keep the PVIDEO page behaviour the Windows path has.
- A `SIGSEGV` handler (`SA_SIGINFO`) that:
  - returns `SIGSYS`-style fallthrough if `si_addr` is outside the aperture,
  - otherwise converts, calls `nv2a_hook_handle_mmio`, and returns,
  - preserves the existing crash handler: our `main.c` handler must still see
    genuine faults. Install ours **after** nv2a's, or chain explicitly.
- `nv2a_hook_handle_vram`: on Linux the tiled/contiguous apertures are already
  backed, so this is expected to be a no-op returning true. Confirm rather than
  assume.

### 4. Build wiring
Add `xbox_nv2a` to the link line in `CMakeLists.txt`. It needs only `platform`.
Expect the first compile to surface the real portability issues; budget for it.

### 5. Initialise it
Call `nv2a_hook_init(g_xbox_mem_offset)` from `main.c` after memory layout init and
before the guest entry point.

### 6. Retire the Route A fence hack
`dah_fence_emu_start()` in `src/recomp_manual.c` exists because nothing advanced
the write-back. With PFIFO modelled it should become unnecessary. Flip its default
to off (it already honours `RECOMP_FENCE_EMU=0`) once `CreateDevice` returns 0, and
delete it once that has held.

## Verification, in order

1. `xbox_nv2a` compiles and links on Linux.
2. Aperture is `PROT_NONE` and a deliberate guest register read faults into the
   handler — prove it with a log line before any game logic depends on it.
3. `Direct3D_CreateDevice` returns `0` and `D3D_g_pDevice != 0`. This is the
   single metric that says the port works; everything else is noise until it does.
4. Doorbell at `nv2a_base+0x100410` bit `0x10000` clears.
5. Boot reaches the black-screen/menu stage with `RECOMP_FENCE_EMU=0`.
6. Only then: pixels. `DISPLAY=:0`/`:1` are reachable from SSH (X sockets `X0`,
   `X1`, `X1001` exist), and `src/video/` (`fb_present_sdl.c`, `gpu_present.c`,
   `video_pump.c`) is unbuilt today and is a separate milestone.

## STATUS — title screen reached

The game renders its title screen (saucer, Earth, logo, `PRESS START`) in full 3D
with textures. Default configuration in `src/main.c`:

```c
RECOMP_PB_EXEC=1        RECOMP_HEAP_RECLAIM=1
RECOMP_AC97_READY=1     RECOMP_PB_WALK=dma
```

Each is an escape-hatch-on setting for a specific bug; `DECOMP_LOG.md` Steps 10–14
have the history. The four that mattered most:

- **AC'97 write trap was never armed on x86-64 Linux** — `g_ac97_hsize` stayed 0
  because the `mprotect` branch was gated on `__aarch64__`, so every trapped
  write fell outside the range check. Without it `DirectSoundCreate` returns
  `DSERR_NODRIVER` and the title spins in `DownloadEffectsImage`.
- **AC'97 stores now go through `/proc/self/mem`** — the trap no longer makes the
  page writable, so no store can land unseen and leave a channel's RR bit raised.
  The titles that raise it read it back exactly once.
- **`veh_chain` no longer kills the process after a chained handler returns** — a
  handler that returns has handled the fault.
- **`RECOMP_PB_WALK=dma`** — the kick marker (method `0x0310`, subchannel 5) now
  latches PGRAPH `0x400B10`, so D3D's fence wait ends. It was arriving 1018 times
  and falling through unmodelled.

Profile at this point is rasterizer work spread across `sample_tex`, `xf_rows`,
`nv2a_rc_eval`, `rc_tent` — no guest spin dominates. Rate is ~1.5 fps.

**Next:** input, so `PRESS START` does something.

---

## STATUS — POSIX trap landed, device creation fixed

Items 1–5 are done and committed. Submodule `fix/posix-xinput-symbol-collision`:

- `a8999a3` POSIX VEH over sigaction (also un-inerts the AC97 and watchpoint traps)
- `6f514f0` NV2A POSIX register trap

Project: `be2a8d8` links `xbox_nv2a` and calls `nv2a_hook_init`.

Measured effect, with `RECOMP_FENCE_EMU=0` so the Route A hack is not propping
anything up:

| | before | after |
|---|---|---|
| `Direct3D_CreateDevice` | `0xFFF9FE30` (fail) | proceeds |
| `D3D_g_pDevice` | `0` | `0x1e8970` |
| device NV2A base | `0` | `0xFD000000` |
| boot log | static at 548 lines | growing |
| GPU register traffic | none reached a model | PFB, PVIDEO, PRAMDAC, PCRTC, PMC/PBUS |

So the hypothesis was right: the CreateDevice failure was unemulated MMIO, and
the fence hack had been papering over it.

### Current blocker

`Direct3D_CreateDevice` still returns an error, but it now fails **later**, and
the reason has changed. The wait that used to stop it is gone.

What the guest does now (gdb backtrace, stable across samples):

```
D3DDevice_SetRenderState_CullMode -> D3DDevice_MakeSpace -> D3D_MakeRequestedSpace_8
    -> CDevice_KickOff            ; spins on [dev+0x1C28 + 0x100410] bit 0x10000
```

That spin is a *consequence*, not the cause: `D3D_g_pDevice` is `NULL` by then,
so `[[0x1E8968]+0x1C28]` reads garbage and the doorbell test can never settle.
The publisher thread logs the real sequence:

```
[NV2A] D3D_g_pDevice = 0x001E8970
[NV2A] back-end write semaphore -> 0x8080C000 (device+0x30)
[NV2A] D3D_g_pDevice = 0x00000000      <- CreateDevice failed and cleaned up
```

`Direct3D_CreateDevice` (0x001D8070) is thin: it sets `D3D_g_pDevice = 0x1E8970`,
calls `sub_001DE940`, and on a negative return calls `sub_001DEE10`, zeroes the
0x928-byte device and puts `D3D_g_pDevice` back to 0. So the question is now
*which step of `sub_001DE940` returns the error*.

### Where to look next

**The contiguous refusals are a red herring.** Four `MmAllocateContiguousMemory`
calls fail just before the teardown (32 MB, then 16 MB + 4 twice, then a
nonsense 0xFFD00000 derived from a failure), and the 64 MB window is already
~50 MB committed. Tempting. But the failing call returns `E_FAIL`, not
`E_OUTOFMEMORY`, and it happens *after* those refusals were already absorbed.
Probing the three `jl` exits of `sub_001DE940` settled it:

```
sub_001DF080                        -> ok
CDevice_InitializeFrameBuffers      -> ok      (0x001DE3A0)
sub_001DDD39                        -> 0x80004005  E_FAIL
```

**`sub_001DDD39` is a display-mode lookup, and it is being asked for 0x0.**

It walks a table of 12-byte records in the title's `.data` (`{flags, key,
target}`, stride 12, first record key dword at `0x001E6A7C`), looking for a
record whose `key` low byte is the requested type and whose `target` matches a
requested width and height. `target` is `(height << 16) | width`:

```
key=00600104 target=01E00280   ->  640 x 480
key=00600104 target=01E002D0   ->  720 x 480
key=01400104 target=00F00280   ->  640 x 240
key=01450104 target=021C0780   -> 1920 x 540
key=00650104 target=04380780   -> 1920 x 1080
```

21 records have type `4`; the run ends at `0x001E6B6C` (`key=00600103`, type
`3`). The secondary check is

```
0x001DDEBA   movzx edx, word [rec+4]   ; width
0x001DDEBE   cmp   edx, [ebp+8]        ; requested width
0x001DDEC7   movzx edx, word [rec+6]   ; height
0x001DDECB   cmp   edx, [ebp+0xc]      ; requested height
```

and the probed arguments were `want_lo = 0`, `want_hi = 0` against records whose
widths are `0x0280/0x02D0/0x0780` and heights `0x01E0/0x00F0/0x0438`. Nothing
can match. The caller at `0x001DED18` builds those from a heap struct:

```
this = 0x001EA598   struct = 0x0027D8B8
[struct+0x00] = 00000000  [struct+0x04] = 00000000   <- width, height: both 0
[struct+0x08] = 0000001E  [struct+0x0c] = 00000001
```

So the blocker is no longer the GPU model at all: **the display mode reaching
`Direct3D_CreateDevice` has width 0 and height 0.**

**The chain, end to end.** The game builds its own present parameters:

```
sub_000E06F0 (only caller: 0x000E0D4B)
  0x000E0742   lea edi, [esi + 0x298]        ; present params
  0x000E0847   mov ecx, [esi + 0x228]        ; <- Width
  0x000E0853   mov edx, [esi + 0x22c]        ; <- Height
  0x000E0859   mov [edi], ecx
  0x000E0874   mov [esi + 0x29c], edx
  0x000E08B6   call Direct3D_CreateDevice
```

Probed at the call, the engine object is real but its video fields are not set:

```
engine object = 0x0027D620   (vtable 0x00234118, so it is constructed)
[eng+0x228] = 0   Width
[eng+0x22c] = 0   Height
[eng+0x200..0x240] = all zero except +0x204 = FFFFFFFF
present params +0x08 = 30, +0x24 = 42, +0x2c = 50   (so the struct is partly
                                                       filled — only the mode is
                                                       missing)
```

And `AvSetDisplayMode` (kernel ordinal 3) is **never called** — 0 occurrences in
200 kernel calls, and the bridge logs it when it fires. Only 19 distinct
ordinals run before device creation, none of them video setup.

So: a constructed engine object with an unset resolution, and no video-mode call
at all. The game's video setup step is being skipped, and D3D faithfully
forwarding 0x0 is the *symptom*.

Next step, in order:

1. `sub_000E0D40` is the function that calls the D3D init wrapper. Before it, it
   calls `sub_0006B6F0`, `sub_000E8600`, `sub_000E8230`, `sub_0006B710`. Two of
   those (`0x000E8600`, `0x000E8230`) are the likely video/display setup — check
   whether they run and what they skip.
2. Find the writer of `[engine+0x228]`. Static grep on `+ 0x228` is useless — 19
   sites, most on unrelated objects that happen to share the offset. Needs a
   runtime write watch; gdb attach hangs, so either fix that or add a one-shot
   probe in candidate functions.
3. xemu naming for `0x001DDD39` / the table at `0x001E6A7C` would still confirm
   the display-mode reading without more probing.

Method note, since it cost time: the probes that answered this were `fprintf`s
added to the generated code at branch targets in `src/recomp/gen/recomp_0046.c`.
Generated code is **not** tracked by git, so revert by hand, not with
`git checkout`. A handful of build/run cycles; gdb attaching to this process
hangs and is not worth fighting.

### Solved since the last status: the back-end write semaphore

`DMA_PUT` reaching RAM (previous section) made the pushbuffer scanner work:
the init segment (physical `0x80D000..0x80D280`) decodes cleanly -- 160 words,
123 distinct (subchannel, method) pairs, **0 unrecognised**, so the walk stayed
in step with the stream.

What was still missing: `D3D_BlockOnTime` (0x001DF560) spins on a word only the
GPU writes:

```
edx = [dev+0x30]; esi = [dev+0x2C]; eax = esi - want
do { ecx = [edx]; } while (eax < esi - ecx);      // until [edx] >= want
```

Measured: the word at `0x8080C000` sat at 3 and the title wanted 5. The title
had already said what it should be -- the segment ends with
`sub0 m=0x1D70 param=0x00000005`, `NV097_BACK_END_WRITE_SEMAPHORE_RELEASE`,
preceded by `NV097_SET_SEMAPHORE_OFFSET (0x1D6C) = 0`. The toolkit's executor
implements that method but `nv2a_pb_set_semaphore_target()` -- the hook
`nv2a_backend.h` provides for exactly this -- had never been called, so the
release went nowhere.

Fix, in the project (the device layout is title-specific):

- `dah_nv2a_sem_start()` publishes `*(D3D_g_pDevice + 0x30)` as the semaphore
  target; the executor then writes the title's own release, in pushbuffer
  order.
- `main.c` defaults `RECOMP_PB_EXEC` on (the toolkit tests presence, so `=0`
  is unset rather than set).
- The Route A mirror (`dah_fence_emu_start`) is now opt-in via
  `RECOMP_FENCE_EMU=1`. Mirroring the submitted counter is what the toolkit's
  own comment at `nv2a_pb_exec_method` warns about: it makes the semaphore and
  the kick marker's fence bits disagree.

Verified: `0x8080C000` now reads 5, `D3D_BlockOnTime` no longer hangs, and
`Direct3D_CreateDevice` gets past the wait that used to be the end of the road
and on to the failure described above. Poking 5 into the word by hand produced
the same advance, which is what confirmed the two ends of the handshake matched.

Useful knobs: `RECOMP_NV2A_TRACE=1` logs trapped register writes with previous
value; `RECOMP_PB_SCAN=1` decodes the init segment; `RECOMP_FENCE_EMU=1` is the
only way back to the superseded fence hack. Run it with no environment at all —
`RECOMP_PB_EXEC` and the NV2A trap are on by default now.

### Housekeeping still owed

- Route A fence hack (`dah_fence_emu_start` in `src/recomp_manual.c`) should be
  deleted once a full boot holds without it.
- `RECOMP_ABI_CHECK` is still on in `CMakeLists.txt`; costs 3 compares per call.
- `analysis/seeds_all.json`, `seeds_d3d.json`, `seeds_tailjmp.json` are obsolete
  workarounds, still on disk.
- DECOMP_LOG.md still carries the disproved DMA-channel theory.


## Deferred — after the fence

Two things that are known-good leads rather than open questions, parked so they do
not get mistaken for blockers.

- **Port the SDL3 GPU backend (`sdlgpu`).** `references/sdl3-xboxrecomp` is
  `scottbessler/xboxrecomp` at v0.11.0 and carries roughly 5,180 lines we do not
  have: `src/kernel/sdlgpu/`, `src/d3d/d3d8_sdl_gpu.c`,
  `src/kernel/nv2a_gpu_sdl3.inc.c`. It translates NV2A to SDL3's GPU API, keeps
  render targets on the GPU instead of downloading them to guest RAM every flip,
  and compiles and caches vertex programs. Our own tree only has `gpu_present.c`,
  which presents; rasterisation is software, and the profile says so —
  `sample_tex`, `xf_rows`, `nv2a_rc_eval`, `rc_tent` are the whole 2.29 fps. This
  is the only known route to playable speed, and nothing else in either fork is.

  The cost is the gap: that fork is seven minor versions behind our v0.18.0, and
  it diverges inside `nv2a`, the pushbuffer executor and D3D8 — the exact layer
  this project also modifies. So the first move is to ask upstream whether
  `sdlgpu` is landing in `sp00nznet` rather than hand-porting it across seven
  versions. If it is not, do it on a submodule branch and measure against the
  main menu, which renders today, not against new-game.

- **ARM / macOS client.** The same fork carries the Apple Silicon work, but the
  interesting part is already ours: `src/platform/mmio_decode_a64.h` is 251 lines
  against their 250, so the aarch64 fault decoding is not the gap. What is, is
  everything around it — we link SDL2 (`libSDL2-2.0.so.0`), and their renderer is
  SDL3, which is also the only thing that would give Metal. Worth a spike of its
  own once there is a renderer worth running: `win32_compat` on Darwin, the guest
  memory span reservation under a different mmap culture, and the toolchain for
  the lift.


## Risks

- **Decoder portability.** `decode_and_handle` may lean on Windows `CONTEXT` field
  layout more than expected. Item 1 is the mitigation; item 2 will show the truth.
- **Fault cost.** Every register access is a signal. Init does thousands — fine.
  A tight guest poll loop becomes expensive; measurable, and lifter-level
  interception remains the fallback if it matters.
- **Handler conflicts.** We already install a `SIGSEGV` crash handler in `main.c`,
  and gdb attaches during debugging. Ordering and chaining must be explicit or
  debugging gets confusing.
- **pgraph may need a renderer.** `pgraph_d3d11` is portable to *compile*, but its
  `flush` path may assume a host renderer exists. For boot logic we need register
  and PFIFO correctness, not rasterisation — keep those milestones separate and do
  not let them merge.
- **Submodule policy.** Items 1–3 are upstream-shaped changes to the toolkit and
  belong on the existing `fix/posix-xinput-symbol-collision` branch (or a sibling
  branch), not in the project. Items 5–6 are project code.
