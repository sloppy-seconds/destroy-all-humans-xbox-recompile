# APU deferred-command list points into a texture (2026-12-02)

Companion to `HANDOFF.md` and `arena-double-booking.md`. This records one thread:
the SIGSEGV that ends a play session after entering the hanger, what the core
dump actually shows, and what has been ruled out. Everything below is a
measurement; the inference is labelled as such.

## The crash

Fatal `SIGSEGV`, re-raised by our own fault handler (so it appears in the log as
a handled `[CRASH]` followed by process death, `raw=139`).

```
sub_001F0C3E+0x1b9          ; call [eax+0x18]   <-- fault
  sub_001F13B6
  sub_001F1452
  kernel_run_dpc
  kernel_timer_loop_ns      ; the DPC/timer thread, not the main thread
```

`sub_001F0C3E` walks three doubly-linked lists at `CMcpxAPU + 0x488/+0x490/+0x498`.
For each node it computes the containing object at `node - 0x4c`, loads a vtable
from it, and calls `[vtable + 0x18]`. The fault is always that last load: the
"vtable" is not one.

Original code, for reference (`DSOUND.asm`):

```
mov  ebx, [esi+0x488]      ; list head
mov  edi, [ebx]            ; first node
L:lea  ecx, [edi-0x4c]
   mov  eax, [ecx]         ; "vtable"
   call [eax+0x18]         ; <-- faults when eax is not a vtable
   mov  eax, [edi]         ; next
```

## What the core shows

Object address moves between runs (heap layout shifts ~4 KB), so take it from
the core, not from a log. In the captured core the head was `0x0111169C`, so
`obj = 0x01111214`.

```
list 0  head=0x0111169C  first=0x80D71348  len=1  next=0xFF5D6263   <-- broken
list 1  head=0x011116A4  first=0x011116A4  len=0                    <-- intact
list 2  head=0x011116AC  first=0x011116AC  len=0                    <-- intact
```

Lists 1 and 2 are correctly self-linked and empty, and the object around them is
sane. The object was **not** overwritten wholesale. Only list 0's head is wrong.

The node it points at, and its neighbourhood:

```
node-0x4c:  FF7C8582 FF79827F FF767F7B FF727C78 FF6F7975 FF6E7773
node+0:     FF5D6263 FF5D6263 FF5B6061 FF575C5C FF525758 FF4E5353
past node:  FF3A3E3F FF373B3B FF333737 FF2E3232 FF292E2D ...
```

Every value is `0xFFrrggbb` and R, G, B step down together: a smooth grey-blue
**gradient**, i.e. texture pixels. Scanning outward from the node, the gradient
continues backwards at least 320 bytes without a break, and ends forward at
`0x80D7140C`. The node address is in the middle of a large pixel buffer.

## The inference — SUPERSEDED, see "Revised" below

The value stored in the list head is a plausible guest RAM pointer, not pixel
data. So the head was not scribbled over with garbage — it was handed a node
address that belongs to a texture buffer.

Two owners for one range. Either a node was freed and the texture allocated over
it while the head still pointed at it, or the allocator returned a range already
owned by the texture. Both are the same practical failure: overlapping
allocation. This is the shape `arena-double-booking.md` described — retracted
there for the `0xDEBE9` lift bug, which was a different fault, but possibly
correct for this one.

## Revised: the head is stale, not the allocator double-booked

A transition log on the three list heads (log only changes, at the walk entry)
shows the head being set to `0x80D71348` — the same address that read as pixels
in the core — and **at that moment the node was valid**:

```
[DCLH] call=98 list=0 0x80D710C8 -> 0x80D71348  node[0]=80D710C8  obj@-4c=00239530
```

`obj@-4c = 0x00239530` is a vtable inside the XBE image and `node[0]` links back
to the previous node. Across a longer run the head alternates between two nodes,
both valid, and stays valid through call 60 while the process later dies
elsewhere.

So the enqueue is correct. The block was recycled **after** being linked, while
the head still pointed at it. Node blocks come from a small reusable pool
(`0x80D58xxx` and `0x80D71xxx` alternate), so finding unrelated data at a former
node address is expected once the block is freed — it is not evidence of an
overlapping allocation.

### A second crash, same shape

A later run died in game code, not the APU walk:

```
sub_000D0040          ; ecx = 0xAD75AD75, fault at 0xAD75AD79
[mem esi] 00420042 00420042 00420042 00420042
```

`0xAD75AD75` and `0x00420042` are not toolkit fill patterns (grep finds them
nowhere in the tree); they read as 16-bit PCM pairs. So a live pointer held
audio samples.

The common shape across both crashes: **a live reference points into recycled
memory** — once recycled to graphics, once to audio.

## Retracted theories, and what killed them

Recorded so this is not re-derived.

| theory | what disproved it |
|---|---|
| GPU-path corruption | CPU rasteriser crashes identically |
| ~~AC97 RR livelock is a sampling artifact~~ | **RESTORED — it is real.** See "Confirmed livelock" below. The 300-sample probe capped at 300 and never reached the failing pass. |
| list grows until overflow | breaks at call 19 with a one-node list |
| invalid guest thread registers | `XBOX_WORKER_STACK_BASE 0x00780000`, `XBOX_HEAP_BASE 0x00F80000` — both addresses valid in the emulated layout |
| ulimit / allocation failure | limits generous; zero allocation failures logged |
| lift drift or mistranslation | `verify_lift.sh` clean; `sub_001F0C3E` matches `DSOUND.asm` line by line |
| node is a gradient texture, therefore overlap | the ARGB-looking region extends ~410 KB and 51/64 sampled dwords across `0x80D00000..0x80D40000` have top byte `0xFF` — the test had almost no discriminating power |
| node block double-booked | head was observed valid at write time; block recycled afterwards |
| APU reports consumption too eagerly, so the title frees live buffers | contradicted: a block referenced by the APU list came back as **graphics**, not audio; and no eager consumption was ever observed |

## Confirmed livelock — the AC97 RR spin is real

A run was caught frozen with the flip counter not advancing and the same frame
across samples, main thread at `loc_001F6F42` (the RR wait loop in
`sub_001F6F0C`). A read-side probe on the single `mov cl, [reg]` that feeds the
loop, uncapped and printing only failures, caught it:

```
[RRRD] ch=1 tbl_off=0x70 reg=0xFEC0017B read=0x02 <<< SPINS HERE
```

Points worth having:

* the register is `0xFEC0017B` — **inside** the trap page, and the same register
  that read `0x00` correctly on every preceding pass in the same run
* the channel table at `0x0020A158` holds per-channel offsets, not bases:
  `0x10, 0x70, 0x2000, 0x40`, and the register is `offset - 0x13FFEF5`. Note
  `0x2000` maps to `0xFEC0210B`, **outside** the `0x1000`-byte trap window —
  a channel using that offset would never be trapped at all
* MSVC hoisted the load, so the title reads the register **exactly once** after
  raising RR and spins on that captured byte. Anything that leaves RR set for
  that one read is an infinite loop; clearing it later is invisible to the title
* the POSIX trap path is synchronous (`mmio_emulate_x86_64`, then
  `ac97_clear_reset_bits`, inside the fault handler), and `ac97_clear_reset_bits`
  clears both the written offset and a sweep of `0x10B..0x180 step 0x10`, which
  includes `0x17B`. So the clear *should* have covered this write.

**Not yet answered:** why that one write left RR set. The write-side probe
(`[AC97RR]`, pre/post clear, RR-setting writes only) has been re-added for
exactly this correlation and has not yet been run against a frozen capture.

## Current state of the tree (diagnostics are UNCOMMITTED)

This is a diagnostic state, not a clean one. To return to clean:

```
git checkout -- src/main.c src/recomp/gen/recomp_0048.c
cd third_party/xboxrecomp && git checkout -- src/kernel/xbox_memory_layout.c
```

What is in the tree right now, all marked `DIAGNOSTIC / THROWAWAY`:

| file | probe |
|---|---|
| `src/recomp/gen/recomp_0048.c` | `[DCLH]` list-head transition log at the walk entry; `[RRRD]` RR read-back log (prints failures uncapped, first 20 for context) |
| `src/main.c` | `DAH_WATCH=<gva>` single-address write watchpoint: page made `PROT_READ`, writer's host RIP logged, store single-stepped via TF, `SIGTRAP` re-arms. Wired to arm on each freshly linked node. x86 only |
| `third_party/xboxrecomp/.../xbox_memory_layout.c` | `[AC97RR]` write log: every write that raises RR, before and after the clear, `STILL SET` if the clear failed |

`tools/verify_lift.sh` will report the `gen/` edits as marked hand edits — that
is expected while the probes are in.

## How to reproduce the intermittent failures

Both failures are intermittent and neither needs input, but which one you get is
not predictable. `/var/tmp/spinloop.sh <n>` runs the game up to n times, treats
a flip counter that does not advance for 20 s as a freeze, and exits with the log
when `[RRRD] ... SPINS HERE` appears. It caught the spin on run 1.

```
/var/tmp/spinloop.sh 8        # logs to /var/tmp/spinloop.N.log
```

Core dumps: `ulimit -c unlimited`, then `coredumpctl dump <pid> -o /var/tmp/dah.core`.
Guest memory is at `g_xbox_mem_offset + guest_va`. `gdb` on the live process is
fine for reading a stack or a byte; `gdb` from launch is not — the recompiler
dies in early init under it.

## Suggested next step, in order

1. Build with the `[AC97RR]` probe now in the tree and run `spinloop.sh` until a
   freeze. If the failing write prints `STILL SET`, the clear is missing that
   offset. If it prints nothing at all, the write never faulted — check whether
   the channel used an offset outside the trap window (the `0x2000` entry).
2. Only then decide about widening the trap window to cover `0xFEC02000`; that
   changes a mechanism other titles use, so it should not be done unilaterally.
3. The recycled-memory crashes are a separate thread and are still open: who
   recycles a block that a live reference still points at. The write watchpoint
   in `src/main.c` exists to answer that and has not yet produced a hit.

## Still open

Who recycles the block, and whether the title does it legitimately with our
emulation having desynchronised something upstream, or illegitimately because
something we feed it is wrong. The only step that names the recycler is a write
trap on a known-live node address logging the writer's RIP.

## Ruled out, with the evidence

| claim | why it is wrong |
|---|---|
| GPU-path corruption | the CPU rasteriser crashes identically; renderer never involved |
| deferred-command list grows until it overflows | it breaks on the 19th call with a list of length 1 |
| non-guest thread registers | `XBOX_WORKER_STACK_BASE = 0x00780000`, `XBOX_HEAP_BASE = 0x00F80000`; both addresses are valid in the emulated layout |
| ulimit / allocation failure | limits all generous; zero allocation failures in the log |
| lift drift | `tools/verify_lift.sh`: 55 files identical to a fresh lift, 0 unmarked edits |
| `sub_001F0C3E` mistranslated | compared line by line against `DSOUND.asm`; faithful |
| audio samples in the node | the values are `0xFFrrggbb` gradient pixels, not PCM pairs |

## Not yet established

* which allocator handed out the range, and whether two owners can be named
* whether the node was freed first (use-after-free) or never exclusively owned
* the separate freeze (0 fps, no fatal fault) — never confirmed to be a real
  hang rather than a sample of a hot function

## Reproducing

```
env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
  SDL_VIDEODRIVER=wayland SDL_ASSERT=ignore \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 \
  RECOMP_VBLANK=immediate ./build/dah_recomp
```

Play into the hanger; fatal within seconds to a couple of minutes. With
`ulimit -c unlimited` systemd keeps a core; `coredumpctl dump <pid> -o core`
then read guest memory at `g_xbox_mem_offset + guest_va`.

Scripts used: `/var/tmp/inspect_list.gdb`, `inspect2.gdb`, `inspect3.gdb`,
`inspect4.gdb`, `inspect5.gdb`, `inspect6.gdb`, `inspect7.gdb` (walk the three
lists, dump the node and its neighbourhood, bound the ARGB region, compare
against the active render target).

Note the object address moves between runs (heap shifts ~4 KB): take it from the
core's `rcx` at the faulting frame, not from a log.
