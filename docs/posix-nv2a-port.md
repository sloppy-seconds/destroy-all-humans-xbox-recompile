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

Guest waits in `sub_001DEFC0` (called from `sub_001DE940`, inside
`Direct3D_CreateDevice`) while the model reports:

    [NV2A] DMA_PUT = 0x00000000  DMA_GET = 0x00000000

The title's pushbuffer pointer never reaches the model's PFIFO channel, so
nothing is consumed and the wait never completes.

### Where to look next

`DMA_PUT` is **not** an MMIO aperture register. It lives in the PFIFO channel
USER page in guest RAM — see `src/kernel/xbox_memory_layout.c:478` ("Software
writes DMA_PUT and spins until the GPU..."). Two things to reconcile:

1. The watchdog previously printed `NV2A USER PUT=0080D280 GET=0080D280`, so the
   channel USER page in guest memory *does* hold a real PUT. Something is
   reading a different location, or reading before the title writes it.
2. `src/kernel/nv2a_pb_exec.c` and `nv2a_pb_scan.c` already implement a
   pushbuffer scanner that reads `DMA_PUT` from the channel and consumes up to
   it. That is very likely the intended mechanism and it is not enabled here.
   **Read these two files before modelling anything new** — the answer is
   probably already in the toolkit, which is how the last two dead ends got
   solved.

Useful knobs: `RECOMP_NV2A_TRACE=1` logs trapped register writes with previous
value; `RECOMP_FENCE_EMU=0` disables the now-superseded fence hack.

### Housekeeping still owed

- Route A fence hack (`dah_fence_emu_start` in `src/recomp_manual.c`) should be
  deleted once a full boot holds without it.
- `RECOMP_ABI_CHECK` is still on in `CMakeLists.txt`; costs 3 compares per call.
- `analysis/seeds_all.json`, `seeds_d3d.json`, `seeds_tailjmp.json` are obsolete
  workarounds, still on disk.
- DECOMP_LOG.md still carries the disproved DMA-channel theory.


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
