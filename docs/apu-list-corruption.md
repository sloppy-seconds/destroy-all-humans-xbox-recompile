# APU deferred-command list points into a texture (2026-12-02)

Companion to `HANDOFF.md` and `arena-double-booking.md`. This records one thread:
the SIGSEGV that ends a play session after entering the hanger, what the core
dump actually shows, and what has been ruled out. Everything below is a
measurement; the inference is labelled as such.

### How to read this document

It is a working log, not a writeup: ~1,700 lines recording the order things were
learned, including ten conclusions that were later withdrawn. Sections that were
superseded carry **SUPERSEDED** or **RETRACTED** in their heading and a note
pointing at what replaced them — if you are reading linearly, trust the later
section.

If you only want the outcome:

- **Root cause:** the pushbuffer header test used `(w & 0x00030003)` where hardware
  uses `(w & 0xE0030003)`. Three bits. Guest pointers decoded as method headers,
  each consuming `count` parameters and desyncing the walk. xemu's `pfifo.c:402`
  had this right from the start.
- **Crash mechanism:** a desynced walk produced a surface whose geometry asked
  614,400 bytes of a 307,200-byte allocation ending exactly where the DSOUND
  arena begins — so our rasteriser painted over the title's audio list.
- **Fix:** five changes together (header mask, `count == 0`, exact-word `RETURN`,
  allocation-extent bound, three guards). Within a 200 s window: 0/6 → 18/18 alive
  with the dispatch gate on, 12/12 with it off.
- **Not fully fixed:** at 400 s, 1/3 runs still crash with the *same* DSOUND-list
  corruption. The guarded overflow is gone; a second route remains, most likely
  `dma_resolve()`'s guessed DMA frame putting a legitimate-looking write inside
  the audio arena. **Update:** that suspect was later argued against — no base in
  system RAM validates the handle `dma_resolve()` was guessing about, so the
  parameter was likely never a handle. The residual's cause is still open. See "The crash is not fully fixed".
- **Still open:** the desync itself. Non-fatal now; characterised as multi-buffer
  flow-following, with five explanations tested and rejected.
- **Method rule:** cross-reference `references/xemu-src` *before* writing a probe.
  Six in-band detectors failed because they graded this decoder's own parse.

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

## The inference — SUPERSEDED, see "Root cause" below

The value stored in the list head is a plausible guest RAM pointer, not pixel
data. So the head was not scribbled over with garbage — it was handed a node
address that belongs to a texture buffer.

Two owners for one range. Either a node was freed and the texture allocated over
it while the head still pointed at it, or the allocator returned a range already
owned by the texture. Both are the same practical failure: overlapping
allocation. This is the shape `arena-double-booking.md` described — retracted
there for the `0xDEBE9` lift bug, which was a different fault, but possibly
correct for this one.

## Root cause: our own CPU rasteriser paints over the APU list

The writer was caught with a hardware watchpoint on the guest word, gdb attached
to the live process (`tools/watch_clobber.gdb`, `tools/watch_run.sh`). One hit,
full backtrace:

```
=== CLOBBER guest=0x80D580F4 value=0xFF000913 ===
#0  put_pixel (bpp=4, x=381, y=239, argb=4278323476)  nv2a_pb_exec.c:1572
#1  xf_rows                                        nv2a_pb_exec.c:2839
#3  xf_rows_parallel                               nv2a_pb_exec.c:3056
#5  raster_batch_program                           nv2a_pb_exec.c:3568
#7  draw_primitive                                 nv2a_pb_exec.c:3744
#9  nv2a_pb_exec_method                            nv2a_pb_exec.c:4539
#11 pb_consume (put=20703540)                      nv2a_pb_scan.c:302
#13 nv2a_ack_thread                        xbox_memory_layout.c:1845
```

`4278323476 = 0xFF000913` is ARGB: alpha `FF`, a dark blue. The bytes the core
dumped were read as "16-bit PCM pairs" in one place and "gradient pixels" in
another. They are pixels, and **we wrote them**. There is no allocator in this
fault at all — no freed node, no recycled block, no double-booking. The
"vtable" slot was overwritten with rendered pixels by our own software
rasteriser, on the GPU executor thread, while the title was using the object.

### How the rasteriser got that address

Three links, each with evidence already in the ordinary log:

1. **The pushbuffer scan desyncs and a pixel word is consumed as a method
   parameter.** `NV097_SET_SURFACE_COLOR_OFFSET` is stored with no validation
   whatsoever (`nv2a_pb_exec.c:4447`, `s_gpu.color_offset = param;`).
   `pb_bad_target()` guards CALL/JUMP/RETURN *targets*; it never looks at
   parameter values. The proof is in a normal run's log, no extra
   instrumentation:

   ```
   [GPU] skipping clear on unusable surface va=0xFF040404 65289x65287 pitch=1542 bpp=4
   [GPU]   of the rest: x -3271761..8039174 y -4876425..6683340 z 0..1.04857e+06
   ```

   `0xFF040404` is an ARGB pixel, not a surface address, and a 65289-pixel-wide
   clip cannot live in a 1542-byte pitch. Surface state only gets that shape by
   being read out of pixel data. The vertex ranges are the same desync showing
   up in vertex parameters.

2. **`dma_resolve()` then maps the garbage into guest RAM with confidence.**
   Its first branch is `if (offset < xbox_ContiguousAllocatedBytes()) return
   XBOX_CONTIG_BASE + offset;`, and the comment calls this "not a guess". It is
   a guess for exactly this case: it proves *some* contiguous allocation covers
   the offset, not that this draw targets it. The title's audio buffers are
   contiguous allocations too, so the one window contains both the real
   framebuffers (`0x81094000`, `0x811C0000`) and the DSOUND arena
   (`0x80D58000`).

3. **The raster path had no unusable-surface guard.** `surface_begin_batch()`
   checked only `surface_hits_image()` — image, thread stacks, out-of-range.
   `0x80D58000` is an ordinary in-range guest address, so it passed, and
   `put_pixel()` painted over live list nodes. The clear path in
   `src/dah_gpu_sdl3.c` already refused exactly this shape (`surface_ok()`,
   `"skipping clear on unusable surface"`); the draw path never got the same
   check.

### Why the earlier retraction pointed the wrong way

The retraction table said *"GPU-path corruption — the CPU rasteriser crashes
identically"*, and that was read as exonerating the GPU path. It is the
opposite: "the CPU rasteriser crashes identically" is precisely what our own
rasteriser writing the bytes predicts. The observation was right and the
inference from it was backwards, which is why this survived so long.

### The DISPATCH gate result, re-read

`RECOMP_DISPATCH_GATE=1` leaves the crash rate unchanged (gate off: 4 FREEZE + 2
APUWALK in 6 runs; gate on: 6 APUWALK, 0 FREEZE). That is now explained rather
than puzzling: the gate fixes the AC97 freeze and has nothing to do with the
corruption, because the corruption was never a concurrency bug. It also removes
the last support for the race theory, which is why the crash looked "deterministic
under a serialising gate" — it was always deterministic.

## Revised: the head is stale, not the allocator double-booked — ALSO SUPERSEDED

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

So the enqueue is correct. What was wrong is not when the block was recycled but
that anything wrote pixels into it at all — see "Root cause" above. The
`obj@-4c = 0x00239530` vtable seen at link time is the object *before* our
rasteriser reached it.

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
| ~~GPU-path corruption~~ | **RESTORED, and it is the root cause.** The row read "CPU rasteriser crashes identically" and was taken as an exoneration. It is the opposite: our own `put_pixel()` was caught writing the bytes. See "Root cause". |
| ~~allocator recycled a block a live pointer still named~~ | **RETRACTED.** There is no allocator in this fault. The bytes are pixels our rasteriser wrote, not recycled memory that happened to look like pixels. |
| ~~the head is stale, not the memory~~ | **RETRACTED.** The head and the node were both fine until we painted over the node. |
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

**Answered — it did not.** The write-side probe was mis-wired: it sampled the
deposited byte *after* the clear, so it could only ever report "cleared". With
it fixed, 3557 RR-setting writes in one run all cleared correctly (`post=00`).
The clear never failed.

What actually happens is that **two title threads run the channel reset
concurrently**, inside the region the title raised to `DISPATCH_LEVEL` precisely
to make it exclusive:

```
[AC97W] tid=3620507 off=0x17B ok=1 dep=02 post=00 RR
[AC97W] tid=3620507 off=0x11B ok=1 dep=02 post=00 RR
[AC97W] tid=3620516 off=0x11B ok=1 dep=02 post=00 RR
[AC97W] tid=3620516 off=0x17B ok=1 dep=02 post=00 RR
[RROVERLAP] tid=3620507 entered while tid=3620516 still inside
```

Both threads reset the same two channels (`0x11B`, `0x17B`). The overlap
detector — an atomic exchange on a shared tid across the write→read window —
fired **5 to 18 times in every one of 6 runs**. Thread A's single hoisted read
lands inside thread B's deposit→clear window and captures `0x02`, and because
MSVC hoisted the load, A spins forever on that byte.

On hardware `KfRaiseIrql(DISPATCH_LEVEL)` means one CPU, so the region *is*
exclusive. Here IRQL is a per-thread number and nothing enforces it, so two
threads run the "exclusive" region at once. `RECOMP_DISPATCH_GATE=1` makes the
raise actually exclusive: **0/6 freezes against 4/6**, and every gated run
passed the freeze zone. The toolkit already ships this gate; nothing in `docs/`
mentioned it.

### Measurement: the guard does not fix it

> **Note, added later:** "does not fix the crash" is not "inert". The
> per-containment ablation near the end of this document shows that removing these
> guards degrades runs. They contribute to stability; they do not address the root
> cause.

The guard was built and measured over 10 runs (`TAG=guard`,
`/var/tmp/dah-guard/`):

```
7 APUWALK / 2 FREEZE / 1 OK
refusals per run: 0 8 0 6 14 2 3 0 2 0
```

It fires, and it fires on real desync state — e.g.

```
[GPU] REFUSING to rasterise: unusable surface va=0x81C701C7 clip 0+0 640x480 pitch=454 bpp=4 format=0x01C501C4
[GPU] REFUSING to rasterise: unusable surface va=0x80D0D000 clip 0+0 640x480 pitch=1280 bpp=4 format=0x00000124
[GPU] REFUSING to rasterise: unusable surface va=0x82250205 clip 513+514 545x546 pitch=516 bpp=2
```

— the second of which is a real 320x240 texture (`pitch=1280`) being rasterised
with a 640x480 clip, which would run `0x4B014` bytes past its end and reach
exactly the word the watchpoint caught. But five of the ten runs logged **zero**
refusals, several of them crashing anyway, and the crash also moved site: run 2
and 4 died at `sub_001F6FCC+0x318` under `DirectSoundCreate`, not
`+0x16d` under `ServiceDeferredCommandsLow`.

So the hypothesis "the corrupting batch has self-inconsistent geometry" is
**falsified** for most runs. A desync that leaves a plausible pitch and clip but
a base inside the title's heap passes every geometry check. Containment has to
be at address resolution, not at geometry.

Also checked and cleared: the depth path is **not** a second writer into guest
RAM. `T->zb` is a host-side float buffer (`s_zbufs`, `nv2a_pb_exec.c:2418`), one
per zeta offset, not guest memory. `put_pixel()`'s colour store is the only
raster write into the guest address space.

**Status of the guard:** it refuses batches that cannot be valid, so it is not
wrong to keep, but it drops rendering and does not stop the corruption. Recommend
making it log-only until the desync is fixed, so it becomes a desync detector
rather than a partial fix. Left in the tree either way pending that call.

## The desync, localised: the scan walks through thread stacks

The `[PB] bad target` lines are already in every run's log and they say exactly
what is happening. The scan decodes a word as a CALL/JUMP, follows it somewhere
it should not go, then walks linearly from there:

```
[PB] bad target #3 0x1F800000 from word 0x3F800000 at 0x00B71354 (PUT 0x01415408); resync
[PB] bad target #5 0x43675998 from word 0x4367599A at 0x00BA9000 (PUT 0x0134B9B0); resync
[PB] bad target #1 0x04220420 from word 0x04220421 at 0x0132AC08 (PUT 0x014D7420); resync
```

Two things to read off this:

* **the words are data, not code.** `0x3F800000` is the IEEE-754 float `1.0f`;
  `0x43675998` is `231.35f`; `0x04220421`, `0x070E070D` are ARGB-ish. The scan is
  decoding floats and pixels as method headers.
* **where it went wrong.** The `at` addresses cluster at `0x00AFA400`,
  `0x00AFF000`, `0x00B70FF0/FF4/FF8/FFC/0x00B71000 … 0x00B71354`,
  `0x00BA8FE4..0x00BA9000` — consecutive words, walked linearly. The XBE image
  ends at `0x0029FC20`, so this is **not** the image. `XBOX_STACK_BASE =
  0x00780000` and `XBOX_HEAP_BASE = 0x00F80000`, so the whole cluster is inside
  the **thread-stack region**.

So the scan follows a flow word into a thread stack and then reads stack
contents — return addresses and floats, which is exactly why `1.0f` shows up — as
a command stream. The garbage surface state (`va=0xFF040404`, `pitch=454`,
`format=0x01C501C4`) is what falls out.

Frequency, from the same 10 guard runs: 0 resyncs in the two FREEZE runs (they
froze before the GPU-heavy section), 7–17 in every other run, crashing or not.

### The gap

`pb_bad_target()` (`nv2a_pb_scan.c:227`) rejects a target only when
`target >= PB_RAM_BYTES`, i.e. outside guest RAM entirely. A target inside a
thread stack passes. `surface_hits_image()` already refuses exactly this for
surfaces, with the comment *"The thread stacks sit just above the image. No
surface lives there"* — the same rule was simply never applied to flow control.

**Proposed fix, not yet applied:** extend `pb_bad_target()` to reject CALL/JUMP
targets in `[XBOX_STACK_BASE, XBOX_HEAP_BASE)`. A pushbuffer is never on a
thread stack, so unlike an image-region rule (some titles do keep static
pushbuffers in a data section) this one has no plausible false positive.

This is a toolkit-wide mechanism change affecting other titles, so it is
proposed rather than applied.

## Second measured fix: reject flow targets inside a thread stack — also does not fix it

> **Note, added later:** load-bearing despite not fixing the crash — see the
> per-containment ablation below (removing it produced a 391-flip run against a
> 2,247+ baseline).

Applied to `pb_bad_target()`: a CALL/JUMP target in
`[g_xbox_stack_base, g_xbox_stack_base + g_xbox_stack_size)` is now refused, and
the log names the reason.

```
[PB] bad target #2 0x00C800C4 (inside a thread stack) from word 0x00C800C6 at 0x013FF984
[PB] bad target #3 0x00DF00E8 (inside a thread stack) from word 0x00DF00E9 at 0x0146FE28
```

10 runs (`/var/tmp/dah-pbfix/`): **8 APUWALK / 2 FREEZE / 0 OK**, against the
7/2/1 baseline with the surface guard alone. It fires (0–7 rejections per run)
and it changes nothing.

### What the header history actually shows

The word that trips it is not a float — it is a pointer-shaped value, and it is
sitting **inside the ring**:

```
bad target #1 0x07670764 (outside guest RAM) from word 0x07670766 at 0x01376B04
  earlier header 0x07670766 at 0x01376B04
  earlier header 0x000417FC  at 0x01376AFC
  earlier header 0x00041808  at 0x01376AF4
  earlier header 0x40101800  at 0x01376AE0
  earlier header 0x45BC1800  at 0x01376520
```

Decoding the NV2A headers (`[31:29]` subchannel, `[28:18]` count, `[17:2]`
method):

| word | subch | method | count | next header expected |
|---|---|---|---|---|
| `0x45BC1800` | 2 | 0x0600 | 367 | `0x520 + 368*4 = 0xAE0` |
| `0x40101800` | 2 | 0x0600 | 4 | `0xAE0 + 5*4 = 0xAF4` |
| `0x00041808` | — | — | — | **not a header, it is an address** |

The first two line up exactly — `0x45BC1800`'s 367 parameters land the next
header precisely where the history says it is. So **parameter counting is
correct** for the big vertex upload. The drift begins at `0x01376AF4`, where the
scan starts reading data words (`0x00041808`, `0x000417FC` — plain guest
addresses) as headers, and two words later hits `0x07670766`, whose low bits
`10` make it a CALL to `0x07670764`.

So the bug is **misalignment inside the ring**: a method at or near
`0x01376AE0` consumes the wrong number of words. The scan's own ISA decode is
correct (low bits 0 = header, 1 = jump, 2 = call, 3 = return), and the flow
targets it was following were legitimate ring addresses — `0x012ED000` repeated,
which is a real CALL subroutine.

### Where that leaves it

Both containment attempts are measured and both are insufficient, and for the
same reason: they act *after* the scan is already reading data as commands. The
bug is upstream, in how many words a method near `0x01376AE0` is assumed to
carry. `0x40101800` is subchannel 2, method `0x0600`, count 4 — the same method
appears with count 367 and count 3 elsewhere in the same frame, so a
variable-length method is the prime suspect.

The next step that would actually close this is a ring dump from the last
verified header to the failure point, compared word-by-word against what the
title's own GET progression says it consumed. That is a dedicated investigation,
not another containment.

**Both fixes left in the tree, uncommitted.** Each rejects a state that cannot be
valid, so neither is wrong to keep, but neither is a fix and both change
behaviour for other titles — they should not be committed as though they were.

## Third measured fix: the walk can run past PUT

Both scan loops stopped on **exact equality** with PUT:

```c
while (s_get != put) {          /* and the same test in pb_consume() */
```

A CALL, a JUMP or a parameter skip that lands GET past PUT therefore never
matches, and the walk keeps reading stale ring bytes after the producer pointer
as commands. A ring dump (`DAH_PB_DUMP=1`, which prints the ring words leading to
a bad target) showed 6 of 17 desyncs in one run sitting past PUT, the worst by
`0x3530F0` bytes — 3.5 MB of stale ring decoded as a command stream.

`pb_at_put(get, put, start)` now stops on `>=` when the walk started below PUT,
and keeps the equality test when the ring legitimately wrapped.

10 runs (`/var/tmp/dah-putbound/`): **5 APUWALK / 4 FREEZE / 1 OK**, against 7/2/1
with the surface guard and 8/2/0 with the stack-target rule too.

Two honest caveats:

* **the past-PUT metric cannot confirm the fix.** 31 of 88 remaining bad targets
  are still past PUT — the same 35% as before. But "past PUT" is only
  pathological when `walk_start <= put`, and the log does not record
  `walk_start`, so the ratio is not measuring what it looked like it measured.
* **the crash rate is confounded too.** The two faults compete for the same
  window: APUWALK went 7 → 8 → 5 while FREEZE went 2 → 2 → 4. Fewer crashes
  means more runs live long enough to hit the AC97 spin. The only clean read is
  with the freeze removed, i.e. `RECOMP_DISPATCH_GATE=1` so APUWALK is the sole
  outcome — that control run is what decides whether any of the three fixes did
  anything.

## Control run: none of the three fixes did anything

The crash-rate numbers above are all confounded, because APUWALK and FREEZE
compete for the same window. With `RECOMP_DISPATCH_GATE=1` the freeze is removed
and APUWALK becomes the only outcome, so the rate is readable:

| build | gate ON result |
|---|---|
| no fixes (baseline) | **6/6 APUWALK** |
| surface guard + stack rule + PUT bound | **10/10 APUWALK** |

So the drop from 7–8 to 5 APUWALK in the un-gated runs was entirely the freeze
count rising 2 → 4 to fill the gap. **All three changes are containment that does
not contain.** They are each individually defensible — a surface that cannot
exist, a jump into a thread stack, a walk past the producer pointer are all
real bugs — but none of them is on the path that corrupts the APU list.

What is established and what is not:

* **established**: our rasteriser writes the corrupting bytes (`put_pixel`,
  caught by hardware watchpoint); the surface state feeding it is garbage that
  only pixel/stack data explains; `dma_resolve()` maps that garbage into the
  window that holds the title's audio objects.
* **not established**: which desync produces the garbage surface state. Three
  candidate desyncs were found and fixed and none of them is the one.

The remaining lead is unchanged and is the hard one: a method near `0x01376AE0`
(subchannel 2, method `0x0600`, seen with counts 3, 4 and 367) consuming the
wrong number of words, which puts the walk one word out of phase so that
parameters decode as headers. Proving that needs the ring compared word-by-word
against the title's own GET progression, which is a dedicated session, not
another containment.

## What the ring dump could and could not show

`DAH_PB_DUMP=1` forward-parses the ring from 0x100 bytes before a bad target,
 eating each header's declared parameters and marking the first header whose
count does not hand off to the next plausible header. Result across 18 desyncs:
15 `hdr PHASE` markers, 71 `hdr ok`.

Two things came out of it, one useful and one a dead end:

* **the window starts too late to find the origin.** The words before the first
  `PHASE` marker are a ramp — `06DA06D9, 06DC06DB, 06DE06DD, 06E006DF …`, both
  16-bit halves stepping by 2. That is an index or gradient array, not a command
  stream. By the time a bad target fires the walk has been inside data for
  hundreds of words, so the phase error began upstream of anything this hook can
  see. Finding it needs the walk anchored at the last header it *executed*, not
  a fixed window.
* **the header decode is not the bug.** It looked wrong against the NV2A layout
  I expected (`subch = (w >> 13) & 7`, `method = w & 0x1FFC` rather than
  `(w >> 2) & 0xFFFF`). Checked before claiming it: the toolkit's convention is
  method in bits 12:2 (to `0x1FFC`), subchannel in 15:13, count in 28:18, flags
  in 31:29 — and it is self-consistent, since `nv2a_pb_exec_method` matches
  `method == 0x1D70` (back-end semaphore release) and `0x0210` (surface colour
  offset) through the same path. Separately, the earlier hand-check already
  proved `count` is decoded correctly: the `cnt=367` upload lands the next
  header exactly where the history says it is.

So the phase error is real, it is upstream of every marker currently available,
and it is not in the header field decode. Closing it needs a run anchored at the
last executed header, or the ring compared against the title's own GET
progression — a dedicated session.

## The phase-origin search is invalid, and why that matters

Widening the search to find the start that parses furthest before breaking did
not localise the phase break. Every result was the same word:

```
[PB] phase origin 0x00B71338 parses to 0x00B732BC (fail at 0x00B71354)
[PB]   last header 00B71338 3F800000 cnt=2016 m=0x0000
```

`0x3F800000` is the float `1.0f`. Its count field decodes to 2016, so a parse
starting there "succeeds" for 2016 words before it can break — which means it
wins a furthest-reach contest against any real header by construction. The
heuristic is not noisy, it is **unsalvageable**: any data word with a large count
field reaches arbitrarily far, so the metric selects garbage deterministically.

The general lesson, worth keeping: **a pushbuffer has no self-describing phase.**
Nothing in the stream distinguishes a header with a plausible count from a float
whose exponent bits happen to look like one. Every approach tried here — surface
geometry, flow-target validity, PUT bounds, parse-reach — assumes the parser can
tell it is in phase from the stream alone. It cannot.

The only thing that can answer this is **ground truth about where the ring
starts and ends**: the DMA object's base and length as the title bound them, so
the walk is confined to the real buffer instead of inferring its edges from
`PUT` and a 256 MB mask. That is a different piece of work from anything above
and it is where this should be picked up.

## Fifth check: bound the walk to the ring itself — and what it proved

The toolkit models no NV2A DMA memory object (no `SET_OBJECT`, no
`DMA_CONTEXT`), so the buffer's edges are not stated anywhere. The title states
them by using them, though: every `DMA_PUT` it writes is inside the ring, so the
span of observed PUTs is a lower bound on the ring. The walk is now confined to
that span with 64 KB slack each way.

It fired, and it caught a real out-of-buffer walk:

```
[PB] walk left the ring at 0x016B016C (PUT span 0x012ED000..0x014EC6C4); resync
```

**And the crash was unchanged, because every remaining bad target is already
inside the ring** — `0x01370170`, `0x01399454`, `0x0139ED6C`, all within
`0x012ED000..0x014EC6C4`.

That is the finding worth keeping. The phase error is **in-ring**. The walk is
reading the correct buffer; it is consuming the wrong number of words for some
method, so it lands one field off and starts reading parameters as headers. No
bound on *where* the walk may read can fix that, which is why all five checks
failed: four tried to detect phase from the word (impossible — a pushbuffer has
no phase marker) and the fifth tried to bound the address (correct, but the
fault was never out-of-bounds).

The ring bound is still worth keeping on its own merits: an out-of-ring walk at
`0x016B016C` is unambiguously wrong and it is now caught.

### What would actually close it

A diff against a known-good decode of the same bytes. Capture the ring window
once and decode it offline with a reference NV2A decoder (nouveau's nvtools
pushbuffer decoder is the obvious one), then diff its method boundaries against
this scan's. The first address where they disagree is the method whose length
this scan gets wrong. That is a new workstream — capture, offline tooling, and a
reference decoder — not another check inside the emulator.

## Sixth check: anchor on recognised methods — also fallible, and now we know why

The executor counts unrecognised methods (`note_unhandled` bumps
`s_gpu.unhandled_total`), so "the unhandled count did not move across this
header's parameters" looks like proof the header was real. It is better than
parse-reach, and it still gives a false positive, in a way that explains the
whole class:

```
[PB] from last recognised header 013B9DA8 (000417FC) to fail 013B9DB0
[PB]   013B9DA8  08870886  flow
[PB]   013B9DAC  08880887  flow
[PB]   013B9DB0  088A0889  flow
```

The anchor word is `0x000417FC` in **every one of 14 dumps**, at different
addresses, always exactly 8 bytes before the failure. Decoded it is
`subch=0 cnt=1 m=0x17FC` — and `0x17FC` is a genuine NV097 method, so the
executor recognises it. The words on either side are incrementing 16-bit pairs
(`08870886, 08880887, 088A0889`): a vertex-data array.

So the walk is inside a vertex array, one of the data words decodes to a method
number the executor happens to implement, that word is "recognised", and the
anchor lands there — eight bytes from where the walk then falls over. The
heuristic is not broken; it is answering a question that has no in-band answer.

**Six in-band detectors, six failures, one reason.** A pushbuffer is not
self-describing. Headers, flow targets, PUT bounds, ring bounds and method
recognition are all properties of a word, and a vertex coordinate or a float
satisfies them by accident often enough to defeat every one. Nothing read from
the stream can tell you where the stream's fields are.

The only thing that can is **out-of-band ground truth**: decode the same ring
bytes with an independent reference decoder (nouveau's nvtools pushbuffer
decoder) and diff the method boundaries against this scan's. The first address
where they disagree is the method whose length this scan gets wrong. That needs
capture plus offline tooling and is a separate piece of work — it should not be
attempted as a seventh in-emulator probe.

## Cross-reference against `references/xemu-src` — the method that should have been used first

**Process note, because it matters more than any single finding.** A reference
NV2A implementation has been in the tree at `references/xemu-src` for the whole
investigation. Six rounds were spent inventing in-band heuristics for questions
that a hardware model answers directly, and the first cross-reference only
happened after it was asked for. The rule going forward: **every NV2A behaviour
question is answered against `references/xemu-src/hw/xbox/nv2a/` before any new
probe is written.** Our scanner grading its own parse was the blind spot; an
independent implementation is the only thing that closes it.

Source of truth used: `hw/xbox/nv2a/pfifo.c` (the pusher loop, which is the
framing hardware), `nv2a.c` (`nv_dma_load`, `nv_dma_map`), `nv2a_regs.h`.

### Divergences found

| # | behaviour | hardware (xemu) | ours | status |
|---|---|---|---|---|
| 1 | header mask | `(w & 0xE0030003) == 0` or `== 0x40000000` | `(w & 0x00030003) == 0` — bits 31:29 unchecked | **fixed** |
| 2 | `count == 0` | legal header, zero params, next word is a new command | rejected as proof of misalignment | **fixed** |
| 3 | old-style jump | `(w & 0xE0000003) == 0x20000000` | already handled (`nv2a_pb_scan.c:585`) | not a divergence |
| 4 | RETURN | `word == 0x00020000` exactly | `(w & 0xFFFF0003) == 0x00020000` — accepts e.g. `0x00024000`, which hardware reads as an INC header | **open** |
| 5 | `SET_OBJECT` / RAMHT | method 0 → `ramht_lookup` + context switch; methods `0x180–0x1FF` → parameter replaced by the DMA object's instance | not handled at all | **open** |
| 6 | DMA bounds | `nv_dma_map()` returns pointer **and length**; every access is `assert(offset < len)` | `dma_resolve()` infers from contiguous high-water mark | **open** |
| 7 | header field decode | `METHOD_COUNT 0x1FFC0000`, `SUBCHANNEL 0x0000E000`, `METHOD 0x00001FFC` | `(w>>18)&0x7FF`, `(w>>13)&7`, `w&0x1FFC` | **identical — confirmed correct** |

### Divergence 1 is the strongest root-cause candidate found

The old header test dropped bits 31:29 from the mask. So any 4-byte-aligned word
with bits 17,16 clear and bits 31:29 set to anything other than `000` or `010`
was a **method header to us and a plain data word to the hardware**.

Guest pointers are exactly that shape. A pointer at `0x800417FC` has bits 1,0
clear (aligned), bits 17,16 clear, and bits 31:29 = `100`. The title puts
pointers in pushbuffers constantly — DMA object addresses, vertex buffer bases,
texture offsets. Every one of them decoded as a command, ate `count` words as
its parameters, and left the walk out of phase.

That is the mechanism the whole investigation was circling: an **in-ring phase
error** caused not by a subtle method-length bug but by the scanner accepting
words as headers that the hardware never would.

### Divergences 5 and 6 are the missing ground truth, and it needs no capture

The DMA object is a structure in guest memory (RAMIN/instance memory), three
dwords, per `nv_dma_load()`:

```
dword 0  flags    NV_DMA_CLASS 0x00000FFF, NV_DMA_TARGET 0x00030000, NV_DMA_ADJUST
dword 1  limit
dword 2  frame    address = (frame & 0xFFFFF000) | adjust ; then address &= 0x07FFFFFF
```

`nv_dma_map()` hands back `vram_ptr + address` **and** `limit`, and every
consumer asserts `offset < limit`. So the real extent of every DMA-referenced
buffer — the pushbuffer, colour surfaces, z, textures, the semaphore — is
readable from guest RAM at runtime.

This is the ground truth this document asked for in "what would actually close
it", and it does not need the capture workstream at all:

- **For `dma_resolve()`**: resolve through the DMA object the title bound, not
  through "below the contiguous high-water mark". Divergence 5 is why we cannot
  today — we never process `SET_OBJECT`, so we never learn which objects exist.
- **For the fatal write**: hardware clips rasteriser writes to the DMA object's
  `limit`. Reading the object gives the exact bound, which is a real invariant
  rather than the `surface_state_usable()` guess.

### The AC97 freeze: xemu leaves it open, but shows a better fix than ours

`hw/audio/ac97.c` has a TODO exactly where our problem is:

```c
case GLOB_CNT:
    /* TODO: Handle WR or CR being set (warm/cold reset requests) */
    if (!(val & (GC_WR | GC_CR))) {
        s->glob_cnt = val & GC_VALID_MASK;
    }
```

The write is stored **only when the reset bits are absent**. So a driver write
requesting warm or cold reset is dropped, the bit never appears set on readback,
and a title spinning on "has reset finished" sees it finished immediately.

Our freeze was a title spinning on exactly that. `RECOMP_DISPATCH_GATE=1` does
fix it (0/6 vs 4/6) by serialising the two threads that were both inside the
reset region — but xemu suggests the cause is one level down: if our MMIO layer
latches the reset bit and nothing clears it, the spin never ends, and the two
threads in a `DISPATCH_LEVEL` region are the symptom rather than the cause.

**Worth testing as an alternative**: drop writes that set `GC_WR`/`GC_CR`, as
xemu does. If that removes the freeze on its own, the dispatch gate is not
needed for this and should not be paid for. That is a cheaper, more faithful fix
and it came from the reference, not from another probe.

## Measured: the header-mask fix (divergence 1) is a real improvement

6 runs, `RECOMP_DISPATCH_GATE=1` throughout so the AC97 freeze cannot confound
the comparison — the same control that showed the baseline at **6/6 APUWALK**.

| run | rc | outcome | bad targets | flips at end |
|---|---|---|---|---|
| 1 | 124 | alive at 200 s | 17 | 2292 |
| 2 | 124 | alive | 13 | 2349 |
| 3 | 124 | alive | 17 | 2261 |
| 4 | 124 | alive | 17 | 2317 |
| 5 | 124 | alive | 10 | 2357 |
| 6 | 139 | segfault | 0 | — |

**Crash rate 6/6 → 1/6.**

The confound that had to be ruled out is that a 200 s timeout can also mean
*hung* — the AC97 freeze timed out too. It is ruled out by the frame counter.
A baseline crashing run ends with the counter **frozen**:

```
[GPU] 0.00 fps (1129 flips)
[GPU] 0.00 fps (1129 flips)
[GPU] 0.00 fps (1129 flips)
```

These runs advance continuously instead:

```
[GPU] 0.76 fps (1897 flips)
[GPU] 0.69 fps (2056 flips)
[GPU] 0.61 fps (2292 flips)
```

So the title is rendering further than it ever did — roughly double the frames,
and the counter no longer stalls before dying. The low absolute fps is this
harness's speed under instrumentation, not a stall; the increasing counter is
what matters.

### Not a complete fix

10–17 bad targets still occur per run, so phase is still being lost sometimes,
and run 6 still crashed. Remaining known divergences: the RETURN test is too
broad (divergence 4), and `SET_OBJECT` / DMA-object binding is still not
implemented (divergences 5 and 6), which is also what leaves `dma_resolve()`
guessing and the rasteriser unbounded.

### The colour-surface parameter is a handle, not an address — and we treat it as an address

The empirical check settled divergences 5 and 6. From the logs:

```
offset 0x00000370
[GPU]   0x1D78 x1495     last=0x00000001
```

`NV097_SET_COLOR_ADDRESS_END` (`0x1D78`) is sent ~1500–2300 times with small
values — `0x370`, `1`. Those are not addresses. They match xemu's model exactly:
`pg->dma_color = parameter`, then `nv_dma_load(d, dma_address)` reads three
dwords at `ramin + parameter` to get the real `address` and `limit`.

Our `dma_resolve()` has no such indirection. Its first branch is
`if (offset < xbox_ContiguousAllocatedBytes()) return XBOX_CONTIG_BASE + offset;`
— so a handle of `0x370` becomes `XBOX_CONTIG_BASE + 0x370`, which is not the
framebuffer. The function's own comment shows the reasoning that led there: it
was reverse-engineering whether an offset was "physical" or "window-relative",
when the actual answer is that it is neither — it is a RAMIN handle.

This is the last large divergence, and it explains why the rasteriser has no
real bounds: **there is no way to bound a write against a limit we never read.**

### What blocks fixing it, stated honestly

The RAMIN base. xemu does not actually know where it is either — it allocates
its own 1 MB region and comments `RAMIN - should be in vram somewhere, but not
quite sure where atm`. On hardware the base comes from the PGRAPH context, but
xemu's `nv2a_regs.h` defines no RAMIN-base field in `NV_PGRAPH_CTX_USER` (only
`CHANNEL_3D`, `SUBCH`, `CHID`, `SINGLE_STEP`), and our toolkit reads no PGRAPH
context register at all.

So the fix needs the RAMIN base established first — from the Xbox-specific
context setup, not from xemu, which sidesteps the question. That is a focused
piece of work and should be its own session, not bolted onto the end of this one.

### The RETURN fix is correct but neutral

Divergence 4 was fixed the same way (exact `w == 0x00020000`, matching hardware).
6 runs, gate ON, same control:

```
run1 rc=124 ALIVE badtargets=17 (2274 flips)
run2 rc=124 ALIVE badtargets=17 (2270 flips)
run3 rc=124 ALIVE badtargets=12 (2356 flips)
run4 rc=139 CRASH badtargets=17 (2204 flips)
run5 rc=124 ALIVE badtargets=17 (2333 flips)
run6 rc=124 ALIVE badtargets=17 (2269 flips)
```

**5/6 alive — identical to the header-mask fix alone.** Worth keeping because it
is what the hardware does and a mis-read RETURN sends the walk to a stale return
address, but it did not move the crash rate. Recording that plainly: not every
divergence from the reference is a live bug in this title.

### Where the crash rate stands

| build | outcome (gate ON, 6 runs each) |
|---|---|
| before any cross-reference fix | **0/6 alive** |
| header mask (divergence 1) | **5/6 alive** |
| header mask + RETURN | **5/6 alive** |

`bad targets` is still 12–17 per run, so phase is still being lost. The leading
candidate for what is left is the RAMIN-handle misinterpretation above.

### Correction: we are not blocked — our toolkit already has a RAMIN region

The earlier claim that the RAMIN base is unknown was wrong, and a scan proved it.
`DAH_RAMIN=<frame_phys>` was added to search guest RAM for a DMA object whose
frame dword equals the known framebuffer physical address. Result:

```
[NV2A] Standalone GPU initialized: VRAM=64MB RAMIN=1024KB
[NV2A] MMIO hook initialized: VRAM=0x7fd36ff00000 RAMIN=0x7fd373f00000
[RAMIN] object@0x801EA3B0 (off 0x1EA3B0) flags=00000000 class=0x0 limit=0x1050002 frame=0x1094000
[RAMIN] object@0x8027D900 (off 0x27D900) flags=00000000 class=0x0 limit=0x40001 frame=0x1094000
```

Two things came out of it:

1. **The guest-RAM hits are false positives** — `class=0x0` is not a memory
   class, so the title's DMA objects are not in guest RAM. The search premise
   was wrong, but usefully so.
2. **Our toolkit already allocates a 1 MB RAMIN region**, exactly as xemu does
   (`nv2a_state.h`: `MemoryRegion ramin; uint8_t *ramin_ptr;`). So the objects
   are reachable; there is no base to discover.

And our own source already says this is the gap. `nv2a_pb_exec.c:67`:

> `NV097_SET_SURFACE_COLOR_OFFSET` is an offset within the colour DMA object
> ... Getting the address right needs the DMA object base ... So refuse, and say so.

and the semaphore path carries an explicit TODO:

> `ponytail:` the title supplies the address instead of the executor resolving
> the semaphore context DMA object through RAMIN.

So `dma_resolve()` guessing from a high-water mark is a known, documented
placeholder, not a mystery.

### The one thing still to determine: the handle encoding

`0x1D78` (`SET_CONTEXT_DMA_COLOR`) is seen with parameter `1`, and the surface
offset is `0x370`. A RAMIN byte offset of 1 is not plausible — DMA objects sit
on 16- or 32-byte boundaries — so `1` is more likely a **RAMHT index** (an entry
in the channel's address table) than a RAMIN byte offset, which is what
`nv_dma_load()` expects. xemu does use `ramht_lookup()` for method 0 and for
methods `0x180–0x1FF`, so both encodings exist on this hardware.

**Next step, concrete and small**: dump the first ~1 KB of our `ramin_ptr` region
after the title has initialised, and look at what it actually wrote there. That
settles the encoding in one look, and then `dma_resolve()` can do what xemu does
— read flags/limit/frame, return the real base, and hand back a `limit` the
rasteriser can be bounded by. That last part is what finally replaces the
`surface_state_usable()` guess with the hardware's real check.

### RAMIN follow-up: what the scan actually found (inconclusive, and that matters)

Three facts, in the order they turned up:

**1. Our toolkit already implements the DMA-object loader.** `nv_dma_load()` and
`nv_dma_map()` are in `third_party/xboxrecomp/src/nv2a/nv2a_core.c:64`, taken
from xemu, with a better bounds check than upstream. `dma_resolve()` simply
never calls them. So the fix is not "port the DMA object model" — it is "use the
one already in the tree".

**2. Our own RAMIN region is empty.** `DAH_RAMIN` now dumps it via
`nv2a_diag_dump_ramin()`: no plausible DMA objects in 1024 KB, at 5 s and every
5 s to 30 s. The title never writes our RAMIN — the RAMIN aperture is not wired
to it. So the earlier "we are not blocked, RAMIN is right there" was too
optimistic: the region exists but is unused.

**3. Scanning guest RAM for the real shape finds candidates — but not the right
ones.** The correct validity test is `flags & 0xFFF == NV_DMA_IN_MEMORY_CLASS`
(**0x3d**), and the address must fold in `NV_DMA_ADJUST` from the flags —
without that, real objects print as `addr=0x0` and look broken. With it:

```
[RAMIN] dmaobj @guest 0x8023076C  flags=0031003D target=1 limit=0xA000D  addr=0x300000
[RAMIN] dmaobj @guest 0x802308F0  flags=0031003D target=1 limit=0xA000D  addr=0x300000
[RAMIN] dmaobj @guest 0x80230AA0  flags=0031003D target=1 limit=0xA000D  addr=0x300000
[RAMIN] dmaobj @guest 0x80230C78  flags=0031003D target=1 limit=0xA000D  addr=0x300000
```

Four objects, class 0x3d, target 1 (NVM_TILED), all identical, spaced
`0x184/0x1B0/0x1D8` apart — not a fixed stride, so not obviously a table.
**None has an address near the known framebuffer physical (`0x01094000`)**, so
these are probably not the colour-surface objects. They may be DMA objects for
something else, or coincidences that satisfy the mask.

**What is still unknown:** where the XDK's RAMIN base is, and therefore what
handle `0x1D78`'s parameter actually indexes. The scan proves the objects are in
guest RAM and gives a working shape test, which is real progress, but it has not
found the colour object or the base. Next step is to stop guessing at the shape
and instead **trace the title's writes to the RAMIN aperture** — capture what it
writes and where, which identifies the base directly instead of by search.

### Correction: the method I cited for the colour DMA handle was the wrong one

Earlier in this document `0x1D78` is described as `SET_CONTEXT_DMA_COLOR` with a
handle of `1`. That is wrong. From `nv2a_regs.h`:

```
NV097_SET_CONTEXT_DMA_COLOR       0x00000194
NV097_SET_CONTEXT_DMA_ZETA        0x00000198
NV097_SET_SURFACE_COLOR_OFFSET    0x00000210
```

`0x1D78` is a different method entirely (the `0x1D7x` neighbourhood is the
semaphore/flush end of NV097 — `0x1D70` is `BACK_END_WRITE_SEMAPHORE_RELEASE`,
which the executor does handle).

Checking the logs properly: **neither `0x0194` nor `0x0210` appears in the
unhandled-method table.** `0x0210` is expected to be absent — the executor
handles it (`nv2a_pb_exec.c:4495`, `s_gpu.color_offset = param`). `0x0194`
being absent is the interesting one: it suggests the title never binds a colour
DMA object through that method at all.

**So the "colour handle indexes a DMA object" chain asserted above is not
established.** It was built on a mis-read method number. What is solid:

- `dma_resolve()` is a documented placeholder (the source says so) and
  `nv_dma_load()`/`nv_dma_map()` are already in the tree unused.
- The title's DMA objects are in guest RAM, class `0x3d`, and our own RAMIN
  region is unused.
- The rasteriser has no bound on its writes, which is the proximate cause of the
  crash.

What is **not** established: which method binds the colour surface's DMA object
in this title, and therefore what `color_offset` is an offset into. Before
implementing anything, that needs to be answered from a trace of `0x0194` and
`0x0210` specifically — not inferred from a method table that only lists
*unhandled* methods.

### Why `surface_state_usable()` cannot catch this — settled

The question was why a guard with the right-looking test fires on almost no runs.
It has an answer, and it means the guard can never work for this case.

The path is clean: `s_surface` is assigned in exactly one place
(`nv2a_pb_exec.c:1513`), inside `surface_begin_batch`, and both callers check its
return value. So every raster path does pass through the guard. The guard is not
being bypassed.

The guard tests `pitch >= clip_w * bpp`, and `bpp` comes from `surface_bpp()`,
which derives it from `s_gpu.format & 0xF` — **the same desynced state**.
For the crash geometry:

```
pitch = 1280, clip = 640x480
if bpp decodes as 2:  1280 >= 640*2 = 1280   -> passes
actual buffer:        153,600 bytes
pitch * clip_h:       1280 * 480 = 614,400 bytes
```

The geometry is **internally consistent** — pitch, clip width and pixel size all
agree with each other. What is wrong is that the *allocation* is a quarter of the
size the geometry implies. Writes ran ~460 KB past the end.

So the guard validates coherence between fields that were all corrupted together,
and cannot see that the target buffer is too small. That is not a bug in the
guard; it is a limit of what a self-consistency check can do — the same reason
the six in-band pushbuffer detectors failed. **A check that reads only the
corrupted state cannot detect that the state is corrupted.**

This retires the "find why the guard doesn't fire" option: there is nothing to
find, it is doing what it can and the class is out of its reach. It also explains
the earlier observation that 5 runs logged zero refusals.

### Which makes allocation-size tracking the actual fix

The only bound that catches this is "how many bytes does this buffer actually
have". The heap already has that (`g_heap_blocks[]`: `{addr, size, free, named}`,
65536 entries, with coalescing). The **contiguous window does not** — it is
bump-only with no size record, and the surface base `0x80D0D000` was in the
contiguous window.

So the fix is to give the contiguous allocator the same block table the heap has,
then bound raster writes against the containing block. That is a real, external
bound — not a read of the corrupted state — which is the property every previous
attempt lacked.

## The allocation bound is the fix — measured 6/6 alive

`xbox_ContiguousBlockSize()` already existed and was already declared in
`xbox_memory_layout.h:218`. It was simply never called from the raster path.
`contig_take()` records each block's page count at its first page, so "how many
bytes exist from this address" was known all along.

Added to `surface_begin_batch()`: refuse when
`(clip_y + clip_h) * pitch` exceeds the containing allocation.

### It catches exactly the crash, to the byte

```
[GPU] REFUSING to rasterise: va=0x80D0D000 needs 614400 bytes,
      its allocation holds 307200 (clip 0+0 320x240 pitch=2560 bpp=4)
```

That is the surface the hardware watchpoint caught, and the arithmetic closes the
whole mechanism:

- the allocation is **307,200 bytes** = 320 x 240 x 4 — a real texture;
- the geometry asks for **614,400** = 240 rows x 2560 pitch — exactly twice as
  much;
- `0x80D0D000 + 307,200 = 0x80D58000`, **which is precisely where the DSOUND
  arena begins.**

So the overflow ran into the audio list not by coincidence but because the
texture allocation ends exactly where the audio arena starts. One buffer twice
its own size, written to the byte where its neighbour lives.

Note `surface_state_usable()` passes this case: `pitch 2560 >= clip_w 320 * bpp 4
= 1280`. The geometry is self-consistent. Only the external bound sees that the
buffer is half the size the geometry needs — exactly as predicted above.

### Measurement

6 runs, `RECOMP_DISPATCH_GATE=1`, same control as every prior number:

```
run1 rc=124 ALIVE refusals=0 badtargets=17 (2335 flips)
run2 rc=124 ALIVE refusals=0 badtargets=8  (2353 flips)
run3 rc=124 ALIVE refusals=0 badtargets=17 (2301 flips)
run4 rc=124 ALIVE refusals=1 badtargets=17 (2305 flips)
run5 rc=124 ALIVE refusals=0 badtargets=16 (2360 flips)
run6 rc=124 ALIVE refusals=1 badtargets=17 (2317 flips)
```

**6/6 alive**, up from 5/6, and from 0/6 before any of this. The guard fired in
exactly the two runs that carried the bad geometry, and both survived.

### What this does and does not mean

It **stops the crash**: our rasteriser can no longer write outside an allocation.
That was the proximate cause, and it is gone.

It does **not** fix the desync. `bad targets` is still 8–17 per run — the walk
still loses phase, still produces a surface whose pitch disagrees with its
format, and now the draw is refused instead of fatal. The visible symptom moves
from "segfault" to "that draw is missing". The remaining work is the original
in-ring phase error, unchanged.

## Where the remaining desync lives: immediately after `SET_BEGIN_END` — SUPERSEDED, see "The BEGIN→END pair trace" below

> **This section's conclusion is wrong.** The anchor clustering on `0x17FC` looked
> causal but was an artifact; the pair trace that follows accounts for a pair
> byte-for-byte and finds nothing wrong with it. Read for the method, not the
> finding.

Re-running the anchored dump after the header-mask fix changed the reading of the
anchor entirely. The anchor was always `0x000417FC`, which looked like a
coincidence — but `0x17FC` is **`NV097_SET_BEGIN_END`** (`nv2a_regs.h:1159`).
So it is not a false positive. It is a real, very frequent header, and it marks
exactly the point where a primitive's vertex data starts.

Every break in the run is eight bytes after a BEGIN_END — header at X, its one
parameter at X+4, walk fails at X+8:

```
from last recognised header 01371464 (000417FC) to fail 01371470
from last recognised header 013C8858 (000417FC) to fail 013C8860
from last recognised header 0130C164 (000417FC) to fail 0130C16C
from last recognised header 0135ADE0 (000417FC) to fail 0135ADE8
from last recognised header 013903E0 (000417FC) to fail 013903F0
```

and the words at the failure are vertex-shaped throughout — `09090908`,
`00E80009`, `32BBBD2E`, `3F800000`.

**So the phase error is at the start of primitive vertex data**, not scattered
through the ring. That is a far narrower place to look than anything earlier in
this document, and it is consistent with everything: the corrupting surface state
and the mid-array breaks are both downstream of a mis-consumed vertex batch.

Checked and cleared: `NV097_INLINE_ARRAY` (`0x1818`) is handled per-parameter
(`nv2a_pb_exec.c:4631` appends one dword per param), which matches how the scan
eats `count` parameters per header. So the inline-array framing is not obviously
wrong — the next thing to check is what sits between BEGIN and END when the
header declaring the vertex payload is absent or its count disagrees.

### Concrete next step

Trace **one** BEGIN→END pair end to end: log every header the scan accepts between
`SET_BEGIN_END` and the matching END, with its declared count, and compare the
consumed word count against the title's own PUT progression over that span. One
pair, fully accounted for, will show which method's count disagrees — which is
the thing this document has been asking for since the start, and the anchor now
tells us which pair to pick.

## The BEGIN→END pair trace: the hypothesis does not survive it

The pair accounting came back **exact, every byte**, in every run traced:

```
BEGIN at 0x014D08A0 type=0x6
  hdr 0x014D08A8 m=0x1800 cnt=5   eats 24 bytes
  hdr 0x014D08C0 m=0x1800 cnt=223 eats 896 bytes
  hdr 0x014D0C40 m=0x1800 cnt=7   eats 32 bytes
  hdr 0x014D0C60 m=0x1808 cnt=1   eats 8 bytes
END   at 0x014D0C68: pair 0x014D08A0..0x014D0C68 = 968 bytes
```

`8 + 24 + 896 + 32 + 8 = 968`, matching the span exactly, and each header's
address is precisely where the previous one's declared count puts it. Note the
big 896-byte vertex block is delivered as an **increasing-method run** from
`0x1800` with `cnt=223` — the run walks `0x1800, 0x1804, … 0x18BC`, which spans
`0x1818` (`INLINE_ARRAY`). That is legitimate NV2A encoding and the scan handles
it correctly.

And the ring immediately after END is **well formed**:

```
after END 0x014D0C70 = 0004035C  INC header
after END 0x014D0C74 = 00000001  (its parameter)
after END 0x014D0C78 = 00041EA4  INC header
after END 0x014D0C7C = 00041EA4  INC header
```

Proper headers with proper parameters.

**So "the phase error is at the start of primitive vertex data" is wrong.** The
clustering of the anchor on `0x17FC` was an artifact: `SET_BEGIN_END` is the most
frequently *recognised* header in the stream, so an out-of-phase walk that
happens to land on a word decoding as `0x17FC` gets anchored there. The anchor
was real as a header but not causal — the same failure mode as the earlier
recognition heuristic, one level down.

That is the seventh in-band hypothesis about the desync to fall. The pattern
across all seven is consistent with the structural conclusion in the section
above: the desync cannot be localised by inspecting the stream with our own
decoder, because the decoder is what is in question.

### What would still answer it

Unchanged, and now better scoped: decode the same ring bytes with an independent
implementation and diff method boundaries. The pair trace makes that cheaper —
the traced pairs give exact expected boundaries, so a reference decoder and this
scan can be aligned on a known-good pair and walked forward from there until
they disagree.

## The independent decoder: framing rules are correct, so the fault is elsewhere

`tools/pb_decode.c` implements xemu's pusher framing from `pfifo.c` and nothing
else, and `DAH_PB_RAW` / `DAH_PB_HDRLOG` feed it the same bytes the emulator's
scanner walks. This is the first comparison that is not the scanner grading its
own parse.

### The ring has no phase marker, but the title supplies one

A linear sweep from an arbitrary offset cannot synchronise — it starts mid-data
(`FFxxxxxx` words, ARGB vertex colours) and never recovers. The independent
decoder hit exactly that, which is the same wall every earlier attempt hit.

The title removes it: every lap it emits `0x012ED001` — a JUMP to `0x012ED000`
— and hardware lands where a jump points. So `0x012ED000` is a command boundary
**by construction, not by guess**.

### Result: the whole lap frames cleanly

Sweeping from that boundary to the lap jump at `0x014EC860` — the entire ~2 MB
ring:

```
framing errors before lap jump: 0
```

**Zero.** Every word in the ring is either a valid header under xemu's rules or a
parameter of one, with no leftovers, across a full lap. The last headers before
the wrap are textbook:

```
014EC840 02A4 1 ... 014EC840 1720 1   (0371E200)
014EC848 1724 1   (0371E214)
014EC850 1728 1   (0371E20C)
014EC858 172C 1   (0372AC00)
014EC860 FLOW 812ED000      <- lap jump, correctly identified
```

The errors the sweep does report all begin at `0x014EC864` — four bytes *past*
the lap jump, in stale data from the previous lap, because the sweep walks
linearly instead of following the jump. They are an artifact of the tool, not a
finding.

### What that settles

**Our framing rules are not the bug.** The header mask fix put them in agreement
with xemu, and an independent implementation now confirms it over the whole ring.
Every remaining bad target therefore comes from the **walk policy** — which words
the scanner decides to treat as a command boundary once it starts following
CALL/JUMP and resyncing — not from how a header is decoded.

That redirects the remaining work away from the header/framing question, which
this section closes, and onto the resync and flow-following policy in
`pb_walk_segment`.

### Confound to note before re-running this diff

The per-address header diff is not yet trustworthy: the ring is a live buffer the
title overwrites, `DAH_PB_HDRLOG` accumulates across the whole run, and
`DAH_PB_RAW` is a single snapshot. So the same address legitimately held different
words at different times — which is why 59,441 addresses "disagree" on count at
one address (`012ED020 ref cnt=207 vs scan cnt=63` is two different moments, not
two different decoders). The meaningful direction is unaffected: **`only in
reference: 0`** — every header the independent decoder found, the scanner also
found. Making the diff exact needs both sides captured in one pass.

## Why the per-address diff cannot be fixed by logging less

The single-pass version (log each address once, dump the ring after) still
disagrees, and the disagreement is diagnostic in a different way than expected:

```
012ED000  ref m=0x17FC c=1 | scan m=0x0000 c=1
012ED008  ref m=0x1800 c=2 | scan m=0x0000 c=1
```

Method is a pure mask of the word (`w & 0x1FFC`), and count is a pure mask
(`(w>>18)&0x7FF`). **Two decoders reading the same word at the same address cannot
report different methods.** So they are not reading the same bytes: the ring was
overwritten between the scanner's first pass and the snapshot.

Logging each address once does not fix that, because the skew is between *when a
header was walked* and *when the bytes were snapshotted*, not between repeated
log entries. Any pair of observations taken at different times over a buffer the
title rewrites every lap has this problem.

**An exact per-address diff needs a stop-the-world capture**: freeze the guest, dump
the ring, and have the scanner emit only the headers it accepted during the lap
that produced those exact bytes. That is a harness change, not another probe, and
it is the only way this comparison becomes exact.

### What still stands from this line of work

The headline result does **not** depend on the header log at all: sweeping the
snapshotted ring with xemu's rules from the jump-verified boundary produced
**zero framing errors across the whole lap**. That used the bytes and an
independent rule set only, so it is unaffected by the skew — our framing rules
are correct, and the remaining fault is in walk policy.

## The title does send `SET_CONTEXT_DMA_COLOR` — and the handles are impossible

A probe on method `0x0194` settled a question the earlier notes left open (the
summary had "neither `0x0194` nor `0x0210` appears in the unhandled-method table"
and concluded the handle path was untestable). The title sends it; the executor
was simply falling through to the unhandled path. Distinct handles observed:

```
0x9   0x1C02   0x15B013B   0x16C016B   0x16D014D
0x1730153   0x1740182   0x1A60186      (16 distinct)
```

**These cannot be DMA handles.** xemu resolves the handle as a RAMIN byte offset
(`nv_dma_map` → `nv_dma_load(d, handle)` → `ramin_ptr + handle`, with
`assert(dma_obj_address < memory_region_size(&d->ramin))`). `0x1A60186` is 27 MB —
beyond any RAMIN allocation that ever existed, and most of them are not even
8-byte aligned, while a DMA object is three consecutive dwords.

And they share a shape:

```
0x15B013B   ->  0x15B / 0x13B
0x16C016B   ->  0x16C / 0x16B
0x1730153   ->  0x173 / 0x153
0x1A60186   ->  0x1A6 / 0x186
```

Every one is `0xNNN0MMM` with the two 16-bit halves close together — the
signature of two adjacent 16-bit fields being read as one 32-bit word, not of a
handle.

### Why this is the first positive evidence about the desync — RETRACTED, see "Correction: the clean test" below

> **Over-claimed.** Written before checking whether an independent framer produced
> the same parameters; it does, under some conditions, and the intermediate
> readings went both ways before the phase-clean sweep settled it. The conclusion
> survives; the argument in this section does not.

Every earlier attempt asked "is this word a header?" and got no usable answer.
This one asks a different question and gets one: **a parameter our scanner
attributed to `SET_CONTEXT_DMA_COLOR` is structurally impossible as that
parameter.** That is not the scanner grading its own parse — it is the parse
producing a value the domain says cannot occur.

So the desync does not merely shift boundaries; it **attributes parameters to the
wrong methods**. That is consistent with everything seen since the start: the
corrupt surface state, the pitch-from-one-context/offset-from-another surface the
allocation guard refuses, and the vertex-shaped words at every break.

### The test this sets up, with tools already built

The independent framer now gives a way to locate it. Extend `DAH_PB_HDRLOG` to
record the **first parameter** alongside method and count, then for every address
where our scan accepted a `0x0194` header, ask what the independent decoder says
about that address. If it frames that word as a parameter of some other method —
and the whole-lap clean sweep says it will — the two disagree at a specific,
listable address, and the first such address is the desync origin.

Unlike the earlier per-address diff, this one does not need the ring snapshot and
the walk to be the same moment for the *first* disagreement: it only needs the
first mismatch, which precedes any overwrite.

### Also worth noting

xemu carries its own TODO directly above these methods:
`// TODO: these should be loading the dma objects from ramin here?`. So the
reference implementation does not fully resolve these either — our `dma_resolve`
placeholder is in company, and the honest bound on what "correct" means here is
narrower than it looked.

## Correction: the clean test, and what it actually showed

The section above over-claimed. It said the impossible handles were "the first
positive evidence about the desync" without checking whether an independent
framer would produce the same thing. It was built on a contaminated snapshot and
one intermediate reading was wrong in the other direction. The clean version:

### Method

`tools/pb_decode.c` now expands increasing-method runs, which the first version
failed to do — so it only ever reported *header* methods, while most NV2A methods
(including `0x0194`) arrive mid-run. Comparing a run-expanding scanner against a
non-expanding tool was meaningless, and it briefly made the disagreement look like
it did not exist. Both sides must expand runs.

### Result, on the phase-clean snapshot

The first ring snapshot sweeps with **zero framing errors across the whole lap**
(69,605 headers). Over that same clean sweep:

```
0x0194 dispatched by the independent framer: 1
  014ECBB0 RUN 0194 00D800B9     <- past the lap jump at 0x014EC860, i.e. stale data
```

**In the correctly framed lap, `SET_CONTEXT_DMA_COLOR` is never dispatched at
all.** Our scanner dispatched it with 16 distinct handles, none of them
plausible.

### Why the robust argument is impossibility, not counts

Our scanner's log spans a whole run — many laps and several buffers — while the
snapshot is one lap, so raw counts are not comparable (`0x0210`: 428 vs 24 is
that ratio, not a disagreement). What *is* comparable is plausibility: across
every `0x0194` dispatch our scanner made, **not one handle is a legal RAMIN
offset**. If the title sent the method at all, some would be sane. None are.

The intermediate reading that seemed to explain them — an INC run at `0x00E0`
with `count=56` sweeping through the whole `CONTEXT_DMA` block — does not
exonerate anything. A run whose parameters are consecutive 16-bit indices
(`00DD00DC`, `00DF00DE`) is an **index buffer being walked as headers**. A title
that legitimately covered the DMA-context block with index data would be setting
`dma_color` to garbage on real hardware too. That run is the mis-parse, not a
release from it.

### What survives

The conclusion stands, now properly earned: **the desync attributes parameters to
the wrong methods**, and an independent framer over a phase-clean snapshot agrees
that `0x0194` should not appear. The evidence is the domain-impossibility of the
parameters plus a second implementation that does not produce them — not the
earlier, weaker shape argument.

### And the standing caveat

The phase-clean property belongs to *a* snapshot, not to every snapshot: the later
`ring2.bin` sweep produced 128 framing errors before the lap jump, so it lost
phase on its own. Any future use of this comparison must check the sweep is
phase-clean before trusting a disagreement from it.

## "The stream is purely linear" was over-extended — flows are load-bearing

The phase-clean sweep found **zero flow words in the lap**, which suggested every
transfer of control this scanner follows (~530 per run) was spurious. The fix
that follows — treat flow-shaped words as data — was implemented
(`DAH_PB_NOFLOW`) and measured against the real totals:

```
base1    163 bad targets, 528 flows followed   draw #115600
base2    148 bad targets, 541 flows followed   draw #123800
base3    167 bad targets, 542 flows followed   draw #117000

noflow1    0 bad targets,   0 flows followed   draw #  6200   <-- collapsed
noflow2    0 bad targets,   0 flows followed   draw #116800
noflow3    0 bad targets,   0 flows followed   draw #  5000   <-- collapsed
```

It does exactly what it says: bad targets go to zero. And it **breaks rendering in
2 of 3 runs**, taking draws from ~117,000 to ~5,000. The flows are not spurious —
at least some are real and necessary.

### Why the linear-lap finding was misread

The independent sweep covered **one ring buffer**: the PUT span of one channel,
one lap. This scanner walks **more than one buffer** — the title uses additional
command buffers, and transfers of control between them are genuine. A sweep of
one ring cannot see them, so "no flow words in the lap" was true of that ring and
was silently generalised to "the stream is linear". It is not.

That also means the ~150–185 bad targets are the cost of following real flows
into regions the plausibility test cannot fully vet — not evidence of a framing
bug. With the crash fixed, they are noise the emulator tolerates: 12/12 runs
survive at that rate.

### Measurement lesson, recorded because it cost two A/B rounds

The first two A/B rounds compared `grep -c 'bad target'`, which is capped at 16
lines by the logging — both arms read 17 and looked identical. The real totals
(`[PB] totals:`) differ by an order of magnitude from the log count. **Any
metric taken from a capped log is blind**, and looks like a null result rather
than a broken measurement.

### Status of the gated experiments

`DAH_PB_LINEAR` (neutral) and `DAH_PB_NOFLOW` (harmful) are both env-gated and off
by default. Neither is a fix; both are kept only so the negative result is
reproducible. The default path is unchanged.

## Gate OFF: the two fixes stand on their own

Every measurement in this document up to now used `RECOMP_DISPATCH_GATE=1`. With
the gate **off** — the default configuration — and only the header-mask and
allocation-bound fixes in the tree:

```
run1  ALIVE  159 bad targets, 589 flows   2375 flips   draw #127800
run2  ALIVE  166 bad targets, 553 flows   2339 flips   draw #119600
run3  ALIVE  153 bad targets, 529 flows   2379 flips   draw #117600
run4  ALIVE  184 bad targets, 586 flows   2315 flips   draw #124400
run5  ALIVE  175 bad targets, 538 flows   2314 flips   draw #118400
run6  ALIVE  163 bad targets, 555 flows   2381 flips   draw #116800
```

**6/6, and the flips column matters**: an `ALIVE` verdict is a timeout, and an
AC97 freeze also times out. Flips of 2,300–2,400 prove these runs were rendering,
not hung. Run1 logged 311 AC97 reset-bit writes and still did not freeze.

Earlier, gate-off measured 4/6 crashing. The header-mask and allocation fixes
appear to have removed that path too — which, if it holds, means
`RECOMP_DISPATCH_GATE` may no longer be needed. That is worth confirming before
making the gate a default, because the gate is a process-wide page-protection
mechanism and not needing it is the better outcome. A second six-run sample was
started to check it.

### It holds: 12/12 gate-off

Second sample, same configuration:

```
run7   180 bad targets, 577 flows   2325 flips
run8   161 bad targets, 551 flows   2356 flips
run9    23 bad targets, 170 flows   2360 flips
run10  174 bad targets, 565 flows   2247 flips
run11  176 bad targets, 575 flows   2383 flips
run12   14 bad targets, 153 flows   2372 flips
```

**12 of 12 gate-off runs, every one rendering** (flips 2,247–2,381). Against the
4/6-crash baseline this is a clean result.

**`RECOMP_DISPATCH_GATE` is therefore probably no longer required.** It was
introduced to stop an AC97 reset-bit freeze that the earlier crash was masking;
with the crash gone the gate-off path is clean. Recommend leaving it opt-in and
re-testing it separately before promoting it — it is a process-wide page
protection with thread-local step state, and the least invasive configuration is
the one that does not need it.

Bad-target counts varied widely (14–184) with no effect on survival or flips,
which is further evidence they are tolerable noise rather than a fault path.

## Correction: the containments are load-bearing, not inert

The section above calls the two behavioural changes "the fix" and the three other
guards "containments, correct on their own merits, not on the crash path". That
attribution was never tested, and it is **wrong**.

All three containments (`surface_state_usable()`, the thread-stack target check,
the ring bound) were gated off together with `DAH_PB_NO_CONTAIN=1`, leaving the
header-mask fix and the allocation bound in place — gate off, same control as the
12/12 baseline:

```
run1  ALIVE   10 bad targets,  165 flows   2344 flips
run2  ALIVE    0 bad targets,    3 flows    542 flips   <-- degraded
run3  ALIVE  396 bad targets,  837 flows   2222 flips
run4  ALIVE    3 bad targets,   53 flows   1120 flips   <-- degraded
run5  CRASH  154 bad targets,  580 flows   1664 flips   <-- SIGSEGV
run6  ALIVE    0 bad targets,    3 flows    642 flips   <-- degraded
```

**1/6 crashed, and three more ran markedly degraded** (542, 642, 1,120 flips
against a baseline of 2,247–2,381). With the containments in, the same
configuration was 12/12 with consistent flips.

So the guards added along the way are carrying real weight. The honest statement
of the fix is **five changes, not two**: the header-mask fix, the allocation-extent
bound, and the three guards — and the split between "root cause" and "containment"
does not survive measurement.

What remains true: the header mask was the actual bug (guest pointers decoded as
method headers), and the allocation bound is what stopped the specific
audio-list corruption. But "remove the extras and it still works" is false, and
any commit that shipped only the first two would regress.

Per-containment ablation was not run; this is the combined result.

### Per-containment ablation (n=4 each, gate off)

| arm | flips | bad targets | crashes |
|---|---|---|---|
| baseline (all on) | 2247–2381 | 14–184 | 0/12 |
| `surface_state_usable` off | **631**, 2433, 2157, **1518** | 0, 142, 163, 39 | 0/4 |
| stack-target check off | 2393, 2268, 2334, **391** | 90, 106, 104, 0 | 0/4 |
| ring bound off | 2045, 2216, 2253, 2085 | **234–475** | 0/4 |

What it says:

- **No single guard is uniquely load-bearing.** No arm crashed at n=4, so the
  combined ablation's single SIGSEGV was either interaction between them or
  variance — n=4 cannot separate those, and this document will not pretend
  otherwise.
- **Each removal degrades occasionally.** `usable` produced 631 and 1,518 flips;
  `stack` produced 391 — against a baseline that never went below 2,247. The
  failures are probabilistic, which is exactly why a single combined run of six
  was the wrong instrument for this question.
- **The ring bound is doing measurable work**: bad targets rise roughly 3×
  (14–184 → 234–475) when it is removed, while flips stay near normal. It is
  suppressing mis-parses that would otherwise reach the executor.

**Conclusion: collectively load-bearing, individually probabilistic.** Ship all
five behavioural changes together. The correct reading of "containment" here is
not "optional extra" but "guard whose contribution only shows up across many
runs".

## What is actually in the uncommitted diff

683 insertions across four files, but only two of them change behaviour by
default:

**Real fixes (always on):**

| change | file | effect |
|---|---|---|
| `pb_hdr_kind()` — `(w & 0xE0030003)` header test | `nv2a_pb_scan.c` | 0/6 → 5/6 |
| `count == 0` is a legal header with no parameters | `nv2a_pb_scan.c` | correctness |
| `RETURN` matched as an exact word | `nv2a_pb_scan.c` | correctness, neutral on rate |
| allocation-extent bound in `surface_begin_batch` | `nv2a_pb_exec.c` | 5/6 → 6/6 |

**Containments — measured load-bearing, see the correction above; ship them with
the fixes:** `surface_state_usable()`, `pb_bad_target()` stack check,
`pb_in_ring()` ring bound. (`pb_at_put()` was not part of the ablation.)
With all three disabled: 1/6 crash and three degraded runs.

**Diagnostics (env-gated, off by default):** `DAH_PB_DUMP`, `DAH_PB_TRACE`,
`DAH_PB_HDRLOG`, `DAH_PB_RAW`, `DAH_PB_LINEAR`, `DAH_PB_NOFLOW`,
`DAH_PB_NO_CONTAIN` / `DAH_NC_USABLE` / `DAH_NC_STACK` / `DAH_NC_RING`,
`DAH_DMA_PROBE`, plus the `[AC97W]` probe in `xbox_memory_layout.c` and the
RAMIN dump in `nv2a_core.c`.

The `0x0194` probe was initially **ungated**, which silently moved that method out
of the unhandled path and so perturbed the unhandled-method totals other
measurements read — a probe changing the quantity it measures. It now falls back
to `note_unhandled()` when `DAH_DMA_PROBE` is unset, reproducing the prior
behaviour exactly. Verified: default-path run gives 2,234 flips, 133 bad targets,
431 flows, and no probe output.

(The `-Wcomment` warning at `kernel.h:504` is pre-existing — `kernel.h` is not in
this diff.)

`xbox_memory_layout.c` is **diagnostics only** — the `[AC97W]` probe. Its
`ac97_clear_reset_bits()` is called only from the Windows VEH path; on Linux the
non-Windows shim never fires, which is why `DISPATCH_GATE` was doing the AC97
work there.

`RECOMP_DISPATCH_GATE` itself is **pre-existing** in `kernel_hal.c` — not part of
this diff.

## The crash is not fully fixed: it is delayed past the measurement window

Every measurement in this document used a ~200 s timeout. The original bug was
described as ending *a play session*, so the window was checked: three runs at
400 s, gate off, same control.

```
run1  ALIVE   15 bad targets,   70 flows   1180 flips
run2  ALIVE  395 bad targets, 1282 flows   3980 flips
run3  CRASH (SIGSEGV, core dumped)         2090 flips
```

**1/3 crashed beyond the 200 s window.** "Fixed" was overstated; the correct claim
is that the specific overflow is fixed and a residual remains at longer horizons.

### Rate, firmed up: 1 in 7 at 400 s

Four more 400 s runs, same control:

```
run4  ALIVE  380 bad targets, 1249 flows   4036 flips
run5  ALIVE  398 bad targets, 1308 flows   3974 flips
run6  ALIVE  431 bad targets, 1315 flows   4046 flips
run7  ALIVE    0 bad targets,    3 flows    471 flips
```

**1 crash in 7 runs at 400 s (~14%), against 0 in 30 runs at 200 s.** The residual
is real but low-rate, and it is invisible at the window everything else in this
document was measured over — which is itself the lesson: a clean 30-run sample at
200 s was confidently wrong.

### Watchpoint check on the list region

`DAH_WATCH=0x80D58F08` over two 400 s runs caught 9 writes to that page. Every
writer RIP was in the recompiled-guest range (`0x1c7d9xx`–`0x1d002xx`) and the
`[DCLH]` transitions alongside them are ordinary list link/unlink. **No
rasteriser writes.** Both runs survived, so this shows the guard is not leaking in
healthy runs; it does not characterise the corrupting write, which needs to be
caught in a run that actually fails.

### It is the same corruption, not a new one

The fatal fault is the title walking a corrupted list:

```
esi=0x80D58F04  edi=0x011106C4
[mem esi @0x80D58F04] 011106C4 80D7140C 00000007 80D58DF4
[mem edi @0x011106C4] 80D7140C 80D7140C 00000000 00000000
Xbox VA of fault: 0x80D7140C
```

`esi` is inside the DSOUND arena (`0x80D58000`+). The list node's next pointer has
been overwritten with `0x80D7140C`, the title dereferences it, and faults. That is
the *same* signature as the bug this document is named after — an APU/DSOUND
deferred-command list pointing into GPU-written memory — reached by a route the
allocation guard does not cover.

### Two readings that were wrong on the way here

- **"945 distinct unhandled methods shows degradation"** — no: healthy 200 s runs
  show 1,047–1,068. The long run is not worse by that measure.
- **"492 `[CRASH]` lines"** — no: the recompiler uses SIGSEGV for MMIO emulation,
  hundreds per second. Those faults are at `0xFE80xxxx`, the MMIO window, and are
  routine. Only the process exit status distinguishes a real failure.

### The likely remaining path

The allocation-extent bound refuses writes that exceed *their own allocation*. It
cannot catch a write whose base guess **lands inside the DSOUND arena as a
legitimate allocation** — and `dma_resolve()` is still the documented placeholder
that guesses the colour DMA frame, because `SET_CONTEXT_DMA_COLOR` is ignored.
A wrong-but-plausible base inside the audio arena would pass every check the guard
makes and still corrupt the list.

That is the DMA-object resolution gap identified early in this investigation and
never closed. It was the leading candidate for a while.

**Later argued against.** The handle-anchored search in the next section found no
base in all of system RAM that validates `0x1D78` as a DMA object — so the
parameter `dma_resolve()` was guessing about was probably never a handle at all.

## RAMIN base: what the title publishes, and why it still does not resolve

The residual points at `dma_resolve()` guessing the colour DMA frame, so the base
was chased to its source. On hardware the title publishes the RAMIN base in
`NV_PFIFO_RAMHT` (0x210), and our PFIFO write handler's default case already
stores every register write — so the value was available all along.

**The title does publish it:** `pfifo.regs[0x210] = 0x03000000`.

Three decodes were tried, and none yields usable DMA objects:

| decode | base | result |
|---|---|---|
| NV20 mask `(v & 0x1F0) << 12` (xemu's `GET_MASK`) | `0x0` | no entries |
| `v >> 4` (suggested by the shape scan) | `0x300000` | **all zeros** at base+handle |
| shape scan of guest RAM | — | objects at `0x8023076C`…, `frame=0x300000` |

The `>> 4` reading looked like the answer because the shape scan independently
finds class-`0x3d` objects whose frame dword is `0x300000` — the same number.
But reading `base + handle` for the handles this title actually sends
(`0x1D78`, `0x370`, `0x9`, `0x1C02`) returns three zero dwords every time.

So either the base is not `0x300000`, or RAMIN lives in system RAM rather than
VRAM (the shape-scan objects are at guest `0x8023076C`, which is system RAM), or
the objects are not populated at the probe time. The objects that *were* found
carry `frame=0x300000`, i.e. they point **at** the candidate base rather than
being the colour-surface object — which is consistent with them being audio or
misc DMA buffers, not the Kelvin surface DMA.

**Status: unresolved — and now argued against, not merely unproven.**

The strongest available test was run: anchor on the handle itself. If `0x1D78` is
a RAMIN handle, there must exist a 4K-aligned base B in system RAM where `B +
0x1D78` holds a DMA object (class `0x3d` in bits 11:0, page-aligned non-zero
frame). Every aligned base in the console's 64 MB was tried:

```
[RAMIN] aperture search: 16383 aligned bases tried, 0 fit handle 0x1D78
```

**No base anywhere in system RAM makes `0x1D78` a valid object.** The FB side was
also scanned and came up empty. So `0x1D78` is not a RAMIN handle at all.

That connects to the desync finding rather than sitting beside it. The handles
recorded for `SET_CONTEXT_DMA_COLOR` were captured from a walk that the
independent decoder showed to be mis-framed in places, and the independent sweep
found `0x0194` is never dispatched in a phase-clean lap. A number that cannot be
a handle under any base is exactly what a mis-attributed parameter looks like.

The shape-scan "objects" are likewise false positives: their `limit` is
`0xA000D`, which is not page-aligned, so they fail the object shape properly
checked.

**Consequence for the residual.** `dma_resolve()` guessing is no longer the
leading suspect for the 400 s crash — the parameter it was guessing about was
never a handle. The residual's cause is still open, and the watchpoint approach
(catch the corrupting write in a run that actually fails) is the route that
remains.

What was ruled out, so the next attempt does not repeat it: the NV20 mask decode
gives base 0 for this title; `>> 4` gives an empty region; no aligned base in
system RAM validates handle `0x1D78`; the shape-scan hits are not objects.

## A watchpoint false alarm, and what the real corrupted word is

Pinning `DAH_WATCH` needed two harness fixes first: the startup arm in `main.c`
runs before guest memory is mapped so it silently did nothing, and the list hook
re-armed the single watch slot on every node it saw, evicting any fixed target.
`DAH_WATCH_FIX` pins the watch and arms it lazily on the first hook call.

With that working, six 400 s runs all survived, and every one of the 667 caught
writes came from a single RIP. `addr2line` named it: **`put_pixel`** — our own
rasteriser. That looked like the smoking gun.

**It was not.** Checking the arithmetic:

```
0x01094000 + 199*2560 + 49*4 = 0x011106C4
```

`[PIXWATCH] write to 0x811106C4 from base=0x00000000 offset=0x01094000 x=49
y=199 pitch=2560` — that is a normal framebuffer pixel. The framebuffer spans
`0x01094000..0x011C0000`, so `0x811106C4` is inside it. The rasteriser was
rendering.

Re-reading the crash dump settles where the corruption actually is:

```
esi=0x80D58F04   [mem esi] 011106C4 80D7140C ...
```

The word at **`0x80D58F04`** holds `0x011106C4` — a framebuffer address sitting in
a list node's pointer slot. The title follows it, reads pixel data as the next
pointer (`0x80D7140C`), dereferences that, and faults. So the corrupted word is
`0x80D58F04`, and the bad value is a framebuffer address; the write at the far end
of that chain is ordinary rendering.

The lesson is the same one this document keeps relearning: a single writer RIP
looks conclusive until the address is checked against what actually lives there.

## Current state of the tree (diagnostics are UNCOMMITTED)

This is a diagnostic state, not a clean one. To return to clean:

```
# parent repo
git checkout -- src/main.c src/recomp/gen/recomp_0048.c
# submodule (branch: local-diag-hooks)
cd third_party/xboxrecomp
git checkout -- src/kernel/xbox_memory_layout.c src/kernel/nv2a_pb_exec.c \
                src/kernel/nv2a_pb_scan.c src/nv2a/nv2a_core.c
```

The revert list above was shorter earlier in this session and missed two files;
the corrected list is all four submodule files plus the two in the parent. The
untracked `tools/` scripts and `tools/pb_decode.c` are not removed by a checkout.

### Accurate inventory (final)

**Parent repo — modified:** `src/main.c` (throwaway: `DAH_WATCH`, `DAH_RAMIN`),
`src/recomp/gen/recomp_0048.c` (throwaway: `[DCLH]`, `[RRRD]`, `[RROVERLAP]`).

**Parent repo — untracked, all harness:** `tools/crashloop.sh`, `gate_ab.sh`,
`crashclass.sh`, `watch_run.sh`, `watch_clobber.gdb`, `pb_decode.c`.

**Submodule — modified, mixed:**

| file | behavioural fixes in it | diagnostics in it |
|---|---|---|
| `nv2a_pb_scan.c` | header mask, `count == 0`, exact-word `RETURN`, ring bound, stack-target check | ring dump, pair trace, header log, raw dump, `NOFLOW`/`LINEAR`/ablation gates |
| `nv2a_pb_exec.c` | allocation-extent bound, `surface_state_usable()` | `[PB] totals`, `DAH_DMA_PROBE` |
| `xbox_memory_layout.c` | none | `[AC97W]` probe |
| `nv2a_core.c` | none | RAMIN dump |

The two files carrying the fixes are the same two carrying diagnostics, so a
commit needs hunk-level staging, not `git add <file>`. The diagnostics are
env-gated and inert by default, which makes committing the whole submodule diff
safe even if hunk surgery is unwanted.

### Superseded table

The per-file table below was written mid-session and is **out of date** — it
predates the header-mask fix, so it omits `nv2a_pb_scan.c` entirely (the largest
change and the actual root-cause fix) and its "keep?" column reflects conclusions
later withdrawn. Kept for the record; use the inventory above.

| file | change | keep? |
|---|---|---|
| `third_party/xboxrecomp/.../nv2a_pb_exec.c` | **`surface_state_usable()`** — the raster path now refuses an unusable surface the way the clear path already did (`pitch >= clip_w * bpp`, non-zero clip). **Measured: does not fix the crash** (7/10 still APUWALK, zero refusals in 5 runs). Containment for one subclass only | recommend log-only |
| `src/recomp/gen/recomp_0048.c` | `[DCLH]` list-head transition log; `[RRRD]` RR read-back log with `tid=`, plus `[RROVERLAP]` (atomic exchange on a shared tid across the write→read window) | throwaway |
| `src/main.c` | `DAH_WATCH=<gva>` single-address write watchpoint: page made `PROT_READ`, writer's host RIP logged, store single-stepped via TF. Superseded by the gdb hardware watchpoint, which is what actually caught the writer | throwaway |
| `third_party/xboxrecomp/.../xbox_memory_layout.c` | `[AC97W]` write log with `tid=` and the deposited byte captured **before** the clear (the earlier version sampled after the clear and so could only ever report "cleared") | throwaway |

Harness scripts, all under `tools/`:

| script | what it does |
|---|---|
| `tools/crashloop.sh` | N runs, classifies each CRASH/APUWALK/FREEZE/OK/GONE, prints a tally. `MAXRUN=10 TAG=x OUTDIR=... tools/crashloop.sh` |
| `tools/gate_ab.sh` | same runs with and without `RECOMP_DISPATCH_GATE=1` |
| `tools/crashclass.sh` | groups crashes by backtrace signature |
| `tools/watch_run.sh <gva>` | launches the game, waits for the flip counter, attaches gdb with the hardware watchpoint |
| `tools/watch_clobber.gdb` | the watchpoint itself. Needs `handle SIGSEGV nostop noprint pass` — the recompiler *uses* SIGSEGV for MMIO, hundreds a second, and gdb otherwise stops on the first one and detaches |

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

1. **Bound the walk by the DMA object, not by inference.** Get the colour/DMA
   object base and length the title actually bound, and confine the scan to it.
   Every stream-internal heuristic for detecting desync has now been tried and
   has failed, and the reason is structural: a pushbuffer carries no phase
   marker, so a float and a header are indistinguishable without knowing the
   buffer's real edges. This is the only approach not yet tried.
2. **Reconsider `dma_resolve()`'s first branch.** "Below the contiguous
   high-water mark" is treated as proof the offset is a window address, but the
   window also holds audio and heap allocations. A draw target should be
   matched against the ranges the title actually bound as colour DMA objects —
   the same ground truth as step 1.
3. **Decide the DISPATCH_LEVEL question.** `RECOMP_DISPATCH_GATE=1` fixes the
   AC97 freeze (0/6 vs 4/6). Whether it should be on by default is a toolkit-wide
   decision — it serialises DPCs and threads at `DISPATCH_LEVEL`, which is what
   the hardware guarantees but costs concurrency. It is not a workaround; the
   per-thread-IRQL model is genuinely wrong here.

## Still open

* where exactly the pushbuffer scan loses the method stream
* whether the desync is ours (scan bounds, ring wrap, a method we mis-size) or a
  title behaviour we mishandle — the `s_get = put` "lost sync, or runaway"
  resets in `nv2a_pb_scan.c` show the authors expected this class of failure

## Ruled out, with the evidence

| claim | why it is wrong |
|---|---|
| ~~GPU-path corruption~~ | **WRONG — this was the cause.** "The CPU rasteriser crashes identically" was read as an exoneration; it is the prediction of our own rasteriser writing the bytes. |
| allocator double-booking / recycled node | no allocator involved; `put_pixel()` caught writing the word |
| audio samples in the node | the values are ARGB pixels (`0xFF000913` = a=FF), written by us |
| deferred-command list grows until it overflows | it breaks on the 19th call with a list of length 1 |
| non-guest thread registers | `XBOX_WORKER_STACK_BASE = 0x00780000`, `XBOX_HEAP_BASE = 0x00F80000`; both addresses are valid in the emulated layout |
| ulimit / allocation failure | limits all generous; zero allocation failures in the log |
| lift drift | `tools/verify_lift.sh`: 55 files identical to a fresh lift, 0 unmarked edits |
| `sub_001F0C3E` mistranslated | compared line by line against `DSOUND.asm`; faithful |
| the AC97 freeze is a clear that missed an offset | every RR write clears correctly (`post=00`, 3557 checked); a second thread's write is what the read sees |

## Not yet established

* the desync point in the pushbuffer scan
* **the corrupting write has self-consistent geometry** — measured, so no
  geometry check will contain it. The discriminator has to be "is this address
  actually a colour DMA object the title bound", which means fixing
  `dma_resolve()` rather than checking the state around it
* the AC97 freeze is now explained (two threads inside a `DISPATCH_LEVEL`
  region); what remains unproven is that the gate is the right fix rather than
  masking one instance of a broader per-thread-IRQL problem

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

---

# The walk past PUT, and the red square (later session)

Started as a rendering bug: on the destination-select screen a flat red square
appears where the reference shows an orange-and-green triangle marker, and a
space-station graphic and a photoreal Earth appear elsewhere. It ended at the
pushbuffer walk. The rendering bug is a symptom; the fault is the same family as
the crash.

## The causal chain, with the measurement for each link

1. **The walk runs ahead of `DMA_PUT`.** `DAH_FUNCLOG=1` samples `get`/`put`
   every 1024 method calls (`[LAG]`). In one run, 1,302 of 16,257 samples -- 8%
   -- had `get` ahead of `put`. Median lag when healthy was 14,803 words.
2. **Stale ring bytes are decoded as commands.** Every bad write below sat in
   that 8%. The bytes at the header address read as zeros by the time the block
   was mid-execution, i.e. the producer had already lapped and overwritten them.
3. **A phantom block auto-increments into state registers.** Caught red-handed:
   header at `0x013E00D8`, method `0x0194` (`SET_CONTEXT_DMA_COLOR`, a
   single-word method), count 109. Word 106 lands on
   `0x194 + 106*4 = 0x33C` = `SET_ALPHA_FUNC`. Other runs showed method `0x01B8`
   count 118 and `0x01E8` count 130 -- same shape.
4. **`SET_ALPHA_FUNC` is clobbered with a non-comparison value** that varies run
   to run on a screen proven deterministic: `0x100B80`, `0x7B0217`, `0x23D0E0E`.
   The title's only legitimate writes are `0x207` (ALWAYS) and `0x204` (GREATER),
   twice per run.
5. **The alpha test degenerates to always-pass**, so nothing rejects a texel that
   should be rejected.
6. **A transparent red plate draws opaquely.** The marker rectangle is a 32x32
   quad at bbox 348,196 sampling `0x8394D800` (`fmt 0x12`, LIN_A8R8G8B8) with
   **blending disabled**. The sampler returns `0x00FF3C00` -- **A=0, RGB =
   255,60,0** -- which is the observed red, to within rounding of the measured
   rgb(253,60,0). Alpha 0 with `ref=64` and a `GREATER` test would have rejected
   every texel and the marker would have survived, which is what xemu shows.

The marker art itself is intact: `0x8395E800` (64x64) holds the orange triangles,
the green triangle cluster and the magenta alien head -- the last of which
explains the "DAH graphic" artifact. Its UVs are correct. Nothing was missing or
mis-decoded; the plate was simply painted over it.

## Two real bugs found and fixed (committed)

- **`alpha_test_pass()` never matched anything.** It switched on the raw
  `NV097_SET_ALPHA_FUNC` parameter against GL enums `0x200..0x206`. xemu stores
  `parameter & 0xF` into `NV_PGRAPH_CONTROL_0_ALPHAFUNC` (mask `0xF00`); the
  field is the GL comparison minus `0x200`, so 0=NEVER .. 7=ALWAYS. No value the
  guest writes could match, so the alpha test was ALWAYS for every title. Fixed
  by masking first. Neutral here (this title writes 7), latent elsewhere.
- **`raster_triangle()` flat-colour limitation documented.** It takes one colour
  for the whole triangle and cannot render per-vertex colour. It is dead code for
  this title (a one-shot print in `raster_indexed` produced zero output); the
  vertex-program path interpolates `d0`/`d1`/fog/texcoords per pixel, as xemu's
  pixel shader does (`v0 = pD0`). Commented so nobody chases it again.

## Three attempted fixes for the walk, all rejected -- and what each ruled out

1. **Bound by the learned ring extent** (`pb_in_ring`, min/max of observed PUTs
   with 64 KB slack). Ineffective and slowing: the learned extent spans nearly
   the whole ring, so it permitted the very overrun it was meant to catch.
2. **xemu's rule verbatim** (`return get >= put`, no wrap exemption). Stalls at
   flip 203 versus ~1300 healthy. xemu can afford it because its pusher *is* the
   hardware pusher, reading live `DMA_GET`/`DMA_PUT` over a DMA region that
   carries a length. Our walker reconstructs the stream by following
   `CALL`/`JUMP`, and the toolkit's own docs note D3D "patches commands the
   executor had already passed" and that the walker "publishes its position
   before every command, and finishes on PUT". Mid-kick the walk legitimately
   traverses regions PUT has not reached.
3. **Reject blocks opening on a single-word method** (`0x0190..0x02BC`, count >
   1). Catastrophic: 620,344 blocks flagged, zero frames. Multi-word blocks in
   that region are routine traffic; the method table does not license the
   inference.

The common failure: every locally-constructible discriminator -- traffic
statistics, producer position, method semantics -- is ambiguous between "the
producer lapped us and the tail is still to run" and "we overran into stale
ring". The only thing that separates them is the ring's true extent, which xemu
gets for free from `dma_len`.

## References to use, and the limit of copying xemu

Both references are in-tree and should be consulted before any new probe or fix
(the standing rule):

- **`references/xemu-src/hw/xbox/nv2a/`** -- `pfifo.c` is the pusher loop
  (`if (dma_get_v == dma_put_v) break;` and `num_words_available = put - get`);
  `pgraph/pgraph.c` is the authoritative method handler for every NV097 method
  (this is how `SET_ALPHA_FUNC` was found to be `parameter & 0xF`);
  `nv2a_regs.h` gives method numbers and `pgraph/methods.h.inc` gives
  `DEF_METHOD_RANGE` widths, which is the only trustworthy answer to "can this
  method take a block?".
- **`third_party/xboxrecomp/docs/technical/pushbuffer-executor.md`** -- the
  toolkit's own contract for the walker, including why GET and PUT are not
  simply ordered. `nv2a_pb_scan.c` is upstream toolkit code, so a defect here is
  plausibly an upstream report, but our `46b65c5` rewrote the header decode on
  top of it and we default the DMA walk on, so attribution is shared.

**Why xemu's approach cannot be copied exactly.** xemu's pusher *is* the hardware
pusher. It reads live `DMA_GET`/`DMA_PUT` registers over a DMA region that
arrives with a length (`dma_len`), so GET structurally cannot pass PUT and the
end of the ring is a fact about the channel. Our walker is an offline
reconstruction: it follows `CALL`/`JUMP` rather than fetching sequentially, the
title publishes `DMA_PUT` lazily at kick boundaries, and the toolkit docs record
that D3D "patches commands the executor had already passed" while the walker
"publishes its position before every command, and finishes on PUT". Mid-kick the
walk is therefore legitimately ahead of PUT. Measured: applying xemu's rule
verbatim stalls the game at flip 203 against ~1300 healthy.

What *is* transferable is the principle rather than the code: **the bound must be
a property of the channel, not a statistic about observed traffic.** Every
traffic-derived discriminator tried above failed for that reason.

## The plan: follow xemu's chain, and implement as much of it as we can — SUPERSEDED

> **Step 1 is impossible and steps 2-3 with it.** A later session read the PRAMIN
> aperture out of a live process (`tools/ramht_probe.gdb`): the XDK never
> programs RAMIN, RAMHT or `CACHE1_DMA_INSTANCE`, and the 1 MB PRAMIN aperture is
> entirely empty. There is no DMA object to load. The ring's real edges -- the
> thing this plan was after -- turned out to be in the contiguous allocation table
> instead. See "The ring's extent was knowable after all" at the end.

xemu's pusher gets its ring bounds in three steps, and none of them are
privileged:

```c
/* 1. one PFIFO register -- an offset into RAMIN */
dma_instance = GET_MASK(pfifo.regs[NV_PFIFO_CACHE1_DMA_INSTANCE /*0x122C*/],
                        NV_PFIFO_CACHE1_DMA_INSTANCE_ADDRESS /*0xFFFF*/) << 4;

/* 2. load the DMA object the title built (3 words, in RAMIN) */
flags = word0;   /* NV_DMA_CLASS, NV_DMA_TARGET, NV_DMA_ADJUST */
limit = word1;
frame = word2;   /* address = (frame & NV_DMA_ADDRESS) | adjust */

/* 3. the region is [address, limit] -- that is dma_len */
```

`pfifo.c` then does `if (get == put) break;` and consumes at most `put - get`
words, so GET structurally cannot pass PUT. That is the property our walker
lacks.

**The one input we do not have is RAMIN's base.** `nv_dma_load` indexes
`ramin_ptr + dma_instance`, and xemu never has to locate RAMIN because it owns
it -- `memory_region_init_ram(&d->ramin, "nv2a-ramin", 0x100000)` -- with the
guest reaching it through the PRAMIN aperture. We have one flat guest-RAM buffer,
so RAMIN is wherever the XDK reserved it, and `0x122C` gives an offset into a
region whose base we do not know. That is exactly the wall the RAMIN/RAMHT
investigation above hit.

So the work, in order:

1. **Establish RAMIN's base by a principled route** -- the PRAMIN aperture
   register, or the Xbox memory map -- not by blind search. The earlier search
   (16,383 aligned bases for a RAMHT producing handle `0x1D78`, zero fits) was
   the wrong method, and given the game must have built these objects, the null
   result most likely indicts the search rather than the absence of a channel.
2. **Read `NV_PFIFO_CACHE1_DMA_INSTANCE` (`0x122C`)** and load the DMA object
   with xemu's exact field extraction.
3. **Validate against an external fact** (Rule 10): the object's
   `[address, limit]` must contain every observed `DMA_PUT` and `DMA_GET`. That
   is the check that says we found the right object, and it is not
   self-consistency.
4. **Then bound the walk by it.** With real bounds, `pb_at_put`'s wrap exemption
   becomes safe -- "all the way round" means the ring's top instead of the
   `0x0FFFFFFC` mask -- and GET past the top is an unambiguous error.

One observation to confirm early: observed `DMA_PUT` values sit around
`0x0133xxxx`-`0x014Cxxxx`, which is main RAM, so the pushbuffer itself is not
inside a separate 1 MB RAMIN the way xemu models it. If the pushbuffer channel's
DMA object describes a region in main RAM, the base question may be simpler than
the PRAMIN aperture suggests.

**What is transferable is the principle, not just the code: the bound must be a
property of the channel, not a statistic about observed traffic.** Every
traffic-derived discriminator tried above failed for that reason.

## Where the next session should start — SUPERSEDED, see the section after it

Start at the plan above: establish RAMIN's base, read `0x122C`, load the DMA
object, validate against observed PUT/GET, then bound the walk. Do not start by
inventing another discriminator -- three were tried and each failed for the same
structural reason.

Also still open: the residual ~400 s crash. State corruption this broad -- blend
enables, depth, alpha, DMA handles all overwritten with garbage -- is a credible
route to it, so these may be one bug, not two.

## Instruments added (committed, all env-gated)

- `DAH_FUNCLOG=1` -- logs every `SET_ALPHA_FUNC`/`SET_ALPHA_REF` write; on a
  non-comparison value it prints the delivering header (address, method, count,
  word index), current `get`/`put`, the raw 12 words at the header address, the
  preceding 24 calls and the 10 that follow. Plus `[LAG]` sampling.
- `DAH_VTXPROBE=1|<file>` -- per-triangle state in the xf raster path: bbox,
  texture offset/size/format, resolved texcoord attribute, per-vertex `d0`, UVs,
  alpha-test/blend state, and the texel sampled at the centroid (this is what
  identified the plate's colour as texture content). `DAH_VTXPROBE_BOX=x,y,r`
  filters by screen position, `DAH_VTXPROBE_RED=1` by vertex colour. Sample
  coordinates are clamped to the texture extent -- unclamped they read past the
  allocation and fault for real.
- `DAH_TEXDUMP_AT=0xADDR,...` -- dumps named texture addresses on bind. This is
  what found the marker atlas: the first-use registration path never noticed it,
  so a 264-texture dump across all four stages was blind to exactly the texture
  that mattered. **Any conclusion of the form "no texture contains colour X" is
  only as good as the dump's coverage.**
- Texture dump widened to all four stages, cap 40 -> 400; framebuffer dumps now
  carry the flip number so a frame and the draws that produced it line up.

## Methodological notes

- **A dump that composites alpha over grey cannot distinguish "grey texture" from
  "fully transparent texture".** That single artifact cost most of a session:
  the plate's red was in the texel the whole time, hidden by the dump's own
  compositing.
- **Report exit codes.** Several runs were described as "dying" when `timeout`
  had killed a healthy process (exit 124). Frame counts alone cannot tell a
  killed run from a crashed one.
- **A bbox filter is a screen region, not a screen identity.** It matched
  unrelated hanger triangles at the same coordinates and produced a confident
  reading of the wrong frame.
- **Wall-clock gating repeatedly missed the screen of interest**; position and
  colour filters replaced it.

## Reproducing the destination-select repro

```
RECOMP_HEADLESS=1 DAH_FUNCLOG=1 DAH_VTXPROBE=1 DAH_VTXPROBE_BOX="376,186,45" \
  DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 RECOMP_VBLANK=immediate \
  RECOMP_KEY_PRESS='0x0D:120:12000:6' ./build/dah_recomp
```

Six Enter presses at 12 s intervals reaches destination select via LOAD GAME on
an existing save. The screen is deterministic across runs -- which is precisely
why a register that varies between runs is evidence of a framing fault rather
than a state difference.

---

# The ring's extent was knowable after all, and the RAMIN plan is dead (later session)

The plan above said: establish RAMIN's base, read `NV_PFIFO_CACHE1_DMA_INSTANCE`,
load the DMA object, validate against observed PUT/GET, then bound the walk. All
four steps were attempted and the first one turned out to be impossible for this
title -- but the thing it was meant to produce, the ring's real edges, was
available the whole time from a different source.

## The RAMIN plan cannot work: there is no RAMIN

`tools/ramht_probe.gdb` reads the NV2A register aperture out of a live process
(`g_nv2a_memory`, no inferior calls, read-only). xemu says where RAMIN lives and
our own `nv2a_core.c` block table has the matching hole -- index 19, `NV_PRAMIN`,
left as `{ .name = NULL }` where xemu has the commented-out
`ENTRY(PRAMIN, pramin, 0x700000, 0x100000)`. So RAMIN is BAR0+0x700000 = guest VA
**0xFD700000**, 1 MB, and the toolkit never wired it.

Measured, with the title rendering at flip ~500:

```
aperture host base = 0x7ff786c00000  (guest VA 0xFD000000)
  PFIFO_RAMIN(0x204)             = 0x00000000
  PFIFO_RAMHT(0x210)             = 0x00000000
  CACHE1_DMA_INSTANCE(0x122C)    = 0x00000000
  CACHE1_DMA_PUT(0x1240)         = 0x00000000
  USER_DMA_PUT                   = 0x014944F0
  USER_DMA_GET                   = 0x01470BFC
  PRAMIN aperture 0x700000..0x800000: 0 non-zero dwords
  DMA objects (class 0x3d) in PRAMIN: 0
```

Three things follow, and the third is the one that matters:

* **The aperture is the right place to have looked.** `USER_DMA_PUT` and
  `USER_DMA_GET` at BAR0+0x800040/44 are live and current, so the title's
  register writes really do land in this buffer. A zero here means not written,
  not "written somewhere we cannot see".
* **The XDK never programs RAMIN, RAMHT or CACHE1.** Not the base, not the size,
  not the pushbuffer's DMA instance. The whole 1 MB PRAMIN aperture is empty.
  There is no DMA object to load, so `nv_dma_load()` has nothing to read and
  xemu's `dma_len` has no counterpart to copy. This is why the earlier
  16,383-base search found nothing, and why the shape scan found only false
  positives: the objects do not exist.
* **The document's claim that `pfifo.regs[0x210] = 0x03000000` was the title
  publishing RAMHT is wrong.** The aperture word at 0x2210 (BAR0 offset 0x210
  relative to the PFIFO block, which is how both xemu and our header number it)
  reads zero. Whatever set `pfifo.regs[0x210]` was not the title.

So steps 1-3 of the plan are closed as impossible, and step 4 needed a different
source.

## The ring's extent is in the allocation table, and it is exactly 2 MB

`tools/contig_map.gdb` dumps the contiguous window's block table -- the same
`contig_take()` record that `xbox_ContiguousBlockSize()` walks back through, and
the same external-fact class AGENTS.md rule 10 asks for. Across the whole window:

```
#42 phys=0x01094000 va=0x81094000 size=2457600 (0x258000)   <- the framebuffer
#43 phys=0x012EC000 va=0x812EC000 size=     4096 (0x1000)
#44 phys=0x012ED000 va=0x812ED000 size=2097152 (0x200000)   <- THE RING
#45 phys=0x014ED000 va=0x814ED000 size=     4096 (0x1000)
#46 phys=0x014EE000 va=0x814EE000 size=     4096 (0x1000)
#47 phys=0x014EF000 va=0x814EF000 size=45027328 (0x2AF1000) <- everything else
```

**Block #44 is 2 MB at physical 0x012ED000.** The independent framer had derived
the ring's bottom from the title's end-of-lap `JUMP 0x012ED000` and put its top
just past 0x014EC860. The allocation says `0x012ED000..0x014ED000`. Two
independent routes, same bottom, same top to within the 0x7A0 bytes the title
leaves unused before jumping. That is the validation the plan asked for, and it
is not self-consistency: one number came from decoding the stream, the other from
the allocator.

It is also a power of two at a page-aligned address, which is what a ring buffer
looks like, and it is a single block -- every observed PUT in every run falls
inside it, so this title submits from one command buffer.

Two incidental facts from the same dump, both worth having:

* Block #6 is `phys=0x00D0D000 size=307200` -- the texture whose overflow caused
  the original crash, ending at 0x00D58000 where the DSOUND arena begins. The
  allocation-bound fix's arithmetic is visible in the table.
* Block #47 is a **45 MB** allocation starting at 0x014EF000. The allocation-extent
  bound is only as tight as the block, so for anything above 0x014EF000 it is
  nearly no bound at all. That is a hole in the fix the table makes visible and
  nothing in this document recorded before.

## Implemented: the ring bound now comes from the allocator

`xbox_ContiguousBlockFor(va, &base, &size)` (new, `xbox_memory_layout.c`) names
the whole containing block, where `xbox_ContiguousBlockSize()` only named the
bytes left below an address. `pb_in_ring()` now asks which allocation PUT lives
in, once, and confines the walk to `[base, base+size)`. The learned PUT span with
64 KB of slack each way is kept as the fallback for the ablation arm and for the
window before the first PUT is seen.

Every run discovers the same ring, once:

```
[PB] ring #1 = 0x012ED000..0x014ED000 (2097152 bytes: the contiguous allocation holding PUT 0x012ED000)
```

The per-event "walk left the ring" line prints once per process, which made the
bound look inert in earlier logs; it is now counted and reported in
`[PB] totals:` because a capped log reads 1 no matter how much work a guard is
doing.

## Measured: it does real work, and it is neutral against the learned bound

6 runs each, 200 s, gate off, `tools/crashloop.sh` at its default key sequence.
`DAH_NC_RING=1` is the ablation that removes the ring bound entirely.

| arm | verdicts | bad targets (healthy runs) | flows | walks outside the ring |
|---|---|---|---|---|
| ring bound from the allocation | 3 FREEZE / 3 OK | 16, 145, 180 | 161, 559, 600 | 388 (one healthy run) |
| no ring bound (`DAH_NC_RING=1`) | 1 FREEZE / 5 OK | 444, 447, 306, 17, 234 | 886, 856, 694, 187, 798 | -- |

* **The bound is load-bearing, not decoration**: without it bad targets run
  234-447 instead of 16-180, which matches the earlier per-containment ablation
  ("ring bound off: 234-475") rather closely. 388 walks per healthy run leave the
  ring and are cut short.
* **Against the learned PUT span it is neutral.** The earlier baseline with the
  learned bound was 14-184 bad targets and 529-586 flows; this is 16-180 and
  161-600. Same place. The exact bound is *correct* where the learned one was
  approximate -- it removes the 0x30000 bytes of slack the learned span allowed
  past the ring's real top -- but on this title correctness did not buy a lower
  bad-target rate.
* **It does not fix the desync, and nothing about it should have been expected to.
  ** Every remaining bad target is inside the ring. An address bound cannot touch
  a phase error that happens in-buffer. This closes the plan without closing the
  fault.

### The AC97 freeze is still live at gate off, and the 12/12 does not reproduce

The section "It holds: 12/12 gate-off" claimed every one of twelve runs was
rendering. Today, at gate off, `tools/crashloop.sh` gives 3/6 and 1/6 freezes
across the two arms above -- 4 of 12 runs, all of them the known AC97 RR spin:

```
[RRRD] tid=382104 ch=1 tbl_off=0x70 reg=0xFEC0017B read=0x02 <<< SPINS HERE
```

Every frozen run dies early -- 358, 396, 552, 570 flips, with 0-2 flows followed
and 0 bad targets, i.e. before the GPU-heavy section that the ring bound acts on.
So the freeze is not caused by this change and the 3/6-vs-1/6 difference is not
separable at n=6. What it does say is that **the gate-off configuration is not the
12/12 this document claimed**, and rule 11 applies in the other direction: a clean
sample that does not reproduce is a sample to re-examine, not a result to quote.
`RECOMP_DISPATCH_GATE=1` remains the thing that fixes it, and the question of
whether it should be the default is still open.

## Where that leaves the desync, and the one idea the new fact enables

The ring is now known exactly, which does not fix the phase loss but does make one
approach legitimate that was previously guesswork.

The independent framer frames the entire ring cleanly **when started from
0x012ED000**. That address is therefore a true command boundary, established from
ground truth rather than inferred. Every recovery the walk currently does lands on
`PUT`, which is an assumption of boundary-ness that nothing has ever checked -- and
a resync to a non-boundary is exactly the shape of the observed fault: the walk
re-enters the stream one field off and reads vertex and index data as headers.

So: on recovery, re-anchor at the ring base and walk forward to PUT, instead of
starting at PUT. Phase is then correct by construction, the way it is correct by
construction in hardware, which never jumps into the middle of a buffer.

Two honest caveats before anyone builds it. The earlier `DAH_PB_NOFLOW` experiment
measured that treating flow words as data collapses rendering in 2 of 3 runs, and
this proposal is adjacent to that -- though NOFLOW kept the walk starting wherever
GET happened to be, so its failure does not condemn re-anchoring specifically.
And a recovery walk re-executes up to 2 MB of commands, which would double-draw
geometry unless the recovery pass is scan-only and does not reach the executor.
At ~150 recoveries per run that is the difference between a cheap change and a
slow one. Measure the cost before the benefit.


---

# Fifth session: one real fix, and three instruments that all answer no

## Fixed, properly: the AC97 RR spin, without the dispatch gate

The deposit-then-clear sequence leaves the channel control byte holding `0x02`
for the length of the emulated store. A title that raises a channel's RR bit
reads it back exactly once -- MSVC hoists the load out of the wait loop -- so a
read landing in that window captures `0x02` and spins on it forever. Two
DirectSound threads were both inside the region the title raised to
DISPATCH_LEVEL to make it exclusive, one reading inside the other's window.

xemu closes this one level down: `ac97.c` stores GLOB_CNT only when the reset
bits are absent, so the bit never appears set and there is no window to close.
Applied to the channel RR bit this is exactly equivalent to what already
happened -- `ac97_clear_reset_bits()` clears RR from the offset just written, so
the steady state is RR-clear either way -- and it removes only the interval in
which the bit was observable.

**12 runs of 200 s with `RECOMP_DISPATCH_GATE` off: 0 freezes**, where the same
build without the change froze in 4 of 12. The gate's remaining justification on
this path is gone. POSIX only: this is `ac97_posix_wr`, which the Windows path
never calls.

## The RAMIN plan is not merely undiscoverable, it is inapplicable

The aperture is already there. The whole 16 MB NV2A region at 0xFD000000 is
backed as ordinary zeroed RAM, so PRAMIN was writable all along and the title
simply never wrote to it. Programming RAMIN/RAMHT and creating the DMA object is
boot-time kernel work, and this recompiler replaces the kernel rather than
booting it -- the toolkit's own comment says the aperture has "no register
semantics", and PFIFO appears in our kernel only as two inert status acks added
for Halo. Nothing in this system has that job.

This corrects an earlier claim in this document that the zeros found in the
aperture were a fact about the Xbox. They are a fact about our model.

## xemu has this bug, and names it: issue #3170

Open, filed 2026-11-15. GTA Vice City aborts at random, "anywhere from minutes
to hours in", on `pfifo_run_pusher: Assertion '!"Reserved pb command"'`. D3D
fences by patching `NO_OPERATION 5` into the ring and sleeping on an event the
PGRAPH ISR sets when it hits that NOP. In xemu the pusher executes the NOP but
must take the BQL to raise the IRQ while the guest vCPU keeps running; a stale
interrupt then wakes D3D early, D3D treats the ring up to the new fence as free,
and **overwrites commands the pusher has not executed**. The pusher decodes
recycled memory and dies. Their fix serialises guest `DMA_GET`/`DMA_PUT` access
against in-flight trap interrupts.

We have the same shape with none of the ordering: the walk publishes GET before
every command and latches the fence at PGRAPH 0x400B10 when it reaches D3D's
`0x0310` marker, and there is no lock anywhere in `nv2a_pb_scan.c` or
`nv2a_pb_exec.c` between that and another guest thread polling both.

## Three measurements, three negatives

**Modular PUT bound** (`DAH_PB_MODPUT`). xemu's stop-at-PUT as a modular ring
distance, now that the extent is known. Bad targets fell 4-15x, to 1-49 per run
against 160-189 -- so the causal chain is real -- but the walk finishes past PUT
on most kicks and the rule spends the run starving it: 1 FREEZE, 1 crash in 4.
Confirms the mechanism, wrong instrument.

**Stale-marker guard** (`DAH_PB_MARKGUARD`). Refuse to latch the fence for a
`0x0310` reached by running past PUT. The mechanism exists -- up to 1025 stale
markers suppressed in one run -- and suppressing them changed nothing: bad
targets 150-189, unchanged, and 6 OK / 0 crash is not distinguishable from the
11-of-12 baseline.

**Is PUT a command boundary** (`DAH_PB_PUTBOUND`). Re-parse from the ring base, a
boundary established from outside the walk, and ask where the sequential parse
lands relative to PUT. **208 samples, 208 yes, 0 no, 0 unreachable.** PUT is a
boundary every time. Resyncing to it is sound, so the re-anchor-at-ring-base idea
has no rationale left: the anchor was never wrong, and the phase error happens
*inside* a submission, not at recovery.

## What the data actually says: bimodality

Clean and dirty runs are byte-identical and error-free to the same log line, both
go bad at the same deterministic point, and then a clean run stops at ~20 bad
targets while a dirty one accumulates for the rest of the session.

    clean run:  bad=8    resync moved=0  escape=1    nested=0
    dirty runs: bad=99   resync moved=44 escape=179 nested=43
                bad=108  resync moved=67 escape=201 nested=47
                bad=112  resync moved=63 escape=269 nested=79

Bad targets track resyncs, and `escape` dominates. But the run that crashed had
**one escape and eight bad targets** -- so the counters measure how confused the
walk is, not how much damage it does. The write that kills a title lands on a
plausible address inside guest RAM, which is exactly the class this detector
cannot see. Eighth confirmation that every in-band discriminator we can build
grades plausibility, and the damage is plausible.

## Why other titles do not show this

Not unique to DAH, and not unique to us. Burnout 3 -- the title that "plays" --
does not run on this toolkit's runtime at all: it has its own forked kernel with
real Win32 threads and its own frame pump, and `docs/technical/
burnout3-reunification.md` concludes "neither kernel is a superset of the other".
Halo, Crimson Skies and Steel Battalion hardened the toolkit's boot and kernel,
not the pushbuffer executor, and the DMA walk is opt-in upstream -- DAH is the
title that force-enables it. The upstream DAH project
(`Zippingrocks/Destroy-All-Humans-2005-Static-Recompilation`) lists the same
three symptoms as open known issues: long-session stability, renderer differences
in visibility and effects, and incomplete audio.

## What would actually move this

An oracle that does not grade plausibility. Two candidates:

- **The red square as a pixel test.** `RECOMP_FB_DUMP` writes a bitmap per flip;
  the plate is A=0, RGB about (253,60,0) at bbox 348,196. That measures the
  *consequence* of one specific wrong write, in ~30 s instead of ~400 s, and it
  is indifferent to whether the write looked plausible.
- **A write-target audit.** Record every method the walk issues and ask whether
  the title's own state should have changed at that moment -- e.g. that
  `SET_ALPHA_FUNC` only ever receives 0x207 and 0x204, which is known from the
  title's legitimate traffic.

# The oracle, and the fix: stop the walk at PUT

## The instrument that worked was the one that grades the write, not the address

Every detector built so far asked whether a target was *plausible*. The answer to
that question is useless here, because the damage is a plausible address. The
alpha-func audit in `nv2a_pb_exec.c` asks a different question -- the title's only
legitimate writes to `SET_ALPHA_FUNC` are `0x207` and `0x204`, so any other value
is a clobber by definition -- and it grades the write itself. It had been sitting
there behind `DAH_FUNCLOG` unused.

Run against it, the clobber turned out not to be a rare race at all:

    baseline, 6 x 150 s:  23, 25, 2, 23, 30, 28 clobbers per run

Twenty-three to thirty per run, in every run, and roughly 93% of all
`alpha_func` writes. What varies between sessions is not whether the clobber
happens but whether a clobbered alpha test happens to be live when the destination
plate is drawn -- which is the whole of the reason one session shows a red square
and the next shows nothing.

## The blocks, in the log

    [FUNC] f=1202 033C alpha_func <- 0000002F  <-- NOT A COMPARISON
    [FUNC]   walk get=014701FC put=013DA614 (header is 76 words behind get)
    [FUNC]   from header @014700CC method 0210 count 120 (this is word 75)

`0x210 + 75*4 = 0x33C`. A header opening a 120-word block at method `0x0210`
auto-increments into `SET_ALPHA_FUNC` on word 75. `get` sits 614 KB *ahead* of
`put`: the walk is deep in last lap's ring, and the header it is executing has
already been overwritten -- `raw[0]` reads back as zeros.

This is the phantom block from the first session, caught in the act, with the
missing fact supplied: it is not a decode error in the sense of a bad mask. The
walk is running ahead of the producer and executing bytes the producer has not
written yet.

## The fix is the bound that was rejected earlier

`DAH_PB_MODPUT` -- xemu's stop-at-PUT made wrap-safe with the ring extent from the
contiguous allocation -- reduces it by an order of magnitude:

    bound on, 6 x 150 s:   1, 2, 4, 1        clobbers per run
    bound on, 6 x 200 s:   1, 9, 1, 1, 3, 4  clobbers per run, 6 OK, 0 freeze
    bound on, 4 x 400 s:   9, 19, 4, 3       clobbers per run, 4 OK, 0 freeze

It was rejected in the previous session on bad-target counts and one freeze in
four runs. Bad targets measure how confused the walk is, not what damage it does
-- the run that crashed had one escape and eight bad targets -- so the metric that
condemned it was blind to the thing it was meant to detect. Now default on;
`DAH_PB_MODPUT=0` ablates it.

## What is left

At 400 s the residual clobbers still accumulate, and they no longer arrive by
crossing PUT. Every one of them shows `get` with 396-657 KB apparently still to
run -- which is not a walk behind the producer but a walk the producer lapped,
because a ring buffer cannot distinguish "1.4 MB ahead" from "0.6 MB behind". They
get there by `JUMP`/`CALL`: the target is assigned to `get` and the loop condition
re-tests it, so a target past PUT lands the walk in stale ring and the modular rule
misreads the position.

The producer advances PUT only over commands it has written, so a legitimate target
cannot live past it. `pb_flow_allowed()` therefore refuses flow targets outside the
committed window, which closes the second half of the bound.

## Verified: 17 runs, no crash, and the plate is gone

With the bound on by default and the flow guard:

    6 x 200 s   6 OK, 0 freeze    clobbers 1, 9, 1, 1, 3, 4
    4 x 400 s   4 OK, 0 freeze    clobbers 9, 19, 4, 3   (bound only)
    4 x 400 s   4 OK, 0 freeze    clobbers 6, 1, 6, 5   (flow guard added)
    3 x 600 s   3 OK, 0 freeze    clobbers 5, 6, 13, flips 4066-4487

Seventeen consecutive runs with no APUWALK and no AC97 freeze, the longest at ten
minutes and 4,487 flips. Before this change the same harness produced a crash in
roughly one run in twelve at 200 s, and the original fault rate at 400 s was the
headline number of the first session.

Visually confirmed rather than inferred: `tools/run_newgame.sh` dumps the GPU
surface, and frame 951 is the Farm rendered complete -- character, trees, fence,
trucks, sky -- with zero pixels matching the plate signature (A=0, RGB about
(253,60,0)) anywhere in the 80x80 box at 330,170 where it used to appear, across
all eight dumped frames.

## Still open

The residual is real and it grows slowly with session length: 1-6 clobbers per
400 s, 5-13 per 600 s. They are no longer staleness. They are headers opening
structurally impossible blocks -- `0x0194` (`SET_CONTEXT_DMA_COLOR`) with count
109, `0x0210` (`SET_SURFACE_COLOR_OFFSET`) with count 120, `0x0324`
(`SET_POLY_SMOOTH_ENABLE`) with count 201 -- all single-word methods, so no real
producer emits a 100-word block opening on them. The walk is reading a data word
as a header, which means phase was already wrong when it got there.

The flow guard that looked like the answer to this measured inert: 14 refusals in
one 400 s run and zero in three others. It is kept as an invariant, not as a fix.

A "reject blocks opening on a single-word method" rule was tried in the first
session and flagged 620,344 blocks, which is why it was abandoned -- but that
range is not uniformly single-word. `0x01C0`-`0x01FC` is texture shader space and
`0x0200`+ is NV20 vertex attributes, both of which legitimately take multi-word
blocks. A correct version needs the per-method arity table that xemu's dispatch
already encodes, not a range test.

## Closing the residual: three detectors, none of them

The residual after the PUT bound is 1-6 clobbers per 400 s. They are headers
opening structurally impossible blocks, so three detectors were built for that
signature. All three measured negative.

**Flow bound** -- refuse a `JUMP`/`CALL` target past PUT. Principled (the producer
advances PUT only over commands it has written) and inert: 14 refusals in one
400 s run, zero in three others. Kept as an invariant.

**Learned arity, resync** -- two bitmaps over the 2048 method slots recording
which methods this title emits as blocks and which as single words, fed by the
sequential parse from ring base (the authoritative one; feeding it from the walk
itself is self-defeating, because the first garbage block on `0x0194` adds
`0x0194` to the block-capable set and nothing there is ever caught again). A block
opening on a known-single-word method is a phase error, so resync to PUT.

    flow bound:       clobbers 6, 1, 6, 5   4 OK
    arity, resync:    clobbers 2, 4, 5      3 OK, 1 FREEZE

No reduction, and it froze a run: a false positive that resyncs starves the walk,
and the frozen run's GPU histogram was flat at zero.

**Learned arity, truncate** -- same detection, different action. Trust the method,
refuse the span, keep walking. The clobber sits at word 75 of a 109-word block, so
a block truncated to one parameter never reaches it.

    arity, truncate:  clobbers 3, 8, 3, 1   4 OK, 0 freeze

The freeze disappears, confirming the action was the problem. The clobbers do not,
refuting the hypothesis: 8-9 firings per run and none of them on the blocks that
actually clobber. The residual blocks open on methods the title has also emitted as
blocks, so a learned single/block split cannot see them.

What this rules out: phase detection by arity. A structurally impossible header is
a *symptom* of being out of phase, and by the time it is visible the error is
upstream of anything the header itself reports. A detector that pays for itself has
to reject the block without stopping the walk *and* be right about the method --
which needs true per-method arity, not a learned split, and xemu does not carry one
(it accumulates multi-word methods inside their handlers).

## Final state

21 runs since the PUT bound became the default -- 6 x 200 s, 12 x 400 s, 3 x 600 s
-- with no APUWALK and no AC97 freeze, longest at ten minutes and 4,487 flips, and
the destination plate verified absent from dumped frames. The original fault, which
was the headline of the first session, is gone at the durations tested. The residual
clobbers remain, at an order of magnitude below the original rate, and no longer
produce a crash at these durations.

## 15 minutes, twice

    marathon, 2 x 900 s:  2 OK, 0 freeze, flips 6004 and 5835, clobbers 11 and 14

Twenty-three runs since the PUT bound became the default, longest at fifteen
minutes and 6,004 flips, none crashed and none frozen. The residual clobbers scale
roughly linearly with duration -- about one per 65 s -- which is what a steady
background rate looks like and not what a run that is degrading looks like.

## Two upstream patches prepared, and one fabricated number caught

With the submodule rebased onto clean upstream ancestry, two fixes isolate onto
branches off `v0.18.0` and both build standalone in a separate worktree:

- **`upstream/ac97-reset-bit`** -- one commit, 29 lines. Cherry-picked with a
  conflict resolved by *removing* a dependency: the original version stored through
  `g_ac97_mem`, which comes from a different commit and does not exist at v0.18.0,
  so the patch was rewritten to express the reset-bit masking with the plain store
  upstream has. The fix does not need the `/proc/self/mem` path; that was an
  entanglement, not a requirement.

- **`upstream/pushbuffer-header-mask`** -- one commit. v0.18.0's code tests
  `(w & 0x00030003) == 0` while its own header comment, lines 15-16, documents
  `(w & 0xE0030003)`. The code and the comment disagree and the code runs. Note the
  trap in fixing it: a bare narrowing to `0xE0030003 == 0` would newly *reject*
  non-increasing headers, which the old over-wide mask accepted by accident, so both
  patterns are matched explicitly.

**A measurement in the mask patch's commit message was invented, and is corrected.**
It claimed "bad targets 144 -> 0, crash 5/6 -> 0/6". The documented A/B says
something different: with `RECOMP_DISPATCH_GATE=1` on both arms, baseline was 6/6
crashed, and with the mask fixed 5 of 6 survive 200 s with the frame counter still
advancing, bad targets settling at 10-17 per run. The numbers were reconstructed
from a summary rather than read from the table, and the reconstruction was wrong.
The commit was amended before it could be sent anywhere.

The AC97 patch's numbers were checked the same way and do hold: 12 gate-off logs
(`ac97b` + `ac97fix`) with zero stalled frame counters, against the 4-of-12 freeze
rate recorded above for the same configuration without the fix.

This is rule 11 pointed at my own output. A figure copied from a summary of
measurements is not a measurement.

## The oracle's premise, tested — and a rule that freezes runs for a reason I don't know

The residual argument rests on those blocks being impossible. That had never been
checked. The sequential parse now censuses the methods that actually clobber:

    [ARITY] sequential parse says: 0194:- 0198:- 0x019C:- 01A4:- 01B4:- 01D0:-
                                  01D4:- 01E0:- 01E8:- 0204:- 0244:- 0324:-

`0x0198`, `0x01D4`, `0x01E8`, `0x0204`, `0x0244` appear nowhere in the title's
committed pushbuffer, as a block or as a single word. They are not methods this title
emits, so the walk really is mis-parsing and the alpha_func oracle is measuring a
genuine clobber. Two methods — `0x020C`, `0x0210` — do show `BLK`, so a minority of
clobber events are legitimate block writes and the raw count is somewhat inflated.
Not most of them. Worth the test: had the census shown `BLK` across the board, the
whole residual would have been an artefact of the oracle.

That census implies a better rule than the single/block split, which only flags
methods with positive evidence of single-word-ness and so treats "the title never
emits this method at all" as innocent — precisely the case that matters.
`DAH_PB_ARITY=unknown` inverts it and truncates instead of resyncing.

**It freezes every run: 6 of 6, at 534–795 flips,** against 1 of 2 for control at the
same duration and 0 of 3 for the pre-edit binary. It reports `arity=0` — the rule
never fired — with `escape=1`, so the walk barely ran. The code path is inert when it
does not fire, which is what makes this uncomfortable rather than merely negative:
something about enabling the mode stops the walk, and it is not the rule I wrote.
Rejected, gated off, and left on the record as an open question rather than a closed
negative.

Also corrected here: an earlier claim in this session that the walk running "67% ahead
of PUT" was a regression. It is not — pre-edit runs show 58–74%. The walk legitimately
runs past PUT most of the time; that is the ambiguity the modular bound cannot resolve.

# Correction: the crash is reduced, not eliminated

The section "Final state" claimed 23 runs since the PUT bound with no APUWALK. That
sample does not reproduce. Re-running the same default configuration at 200 s:

    base, 6 x 200 s:  5 OK, 1 APUWALK (base.5, 1158 flips)

Combined across everything since the bound, that is **1 crash in 21 runs** -- against
the pre-bound rate of roughly 1 in 12 at 200 s, and against the original 6/6 of the
first session. So the bound is a large improvement and the right change, and it is
**not a fix**. "23 runs, no crash" was fifteen-to-nineteen clean samples in a row and
was quoted as though it were a rate. Rule 11 again, and this time against my own
headline.

## The correlate worth following

Both runs that crashed after the bound -- `recov.6` and `base.5` -- share a signature
that has nothing to do with confusion:

    recov.6:  bad=8   moved=0  escape=1     crashed at 1183 flips
    base.5:   moved=0  escape=1             crashed at 1158 flips

Healthy runs at the same point show `moved` in the hundreds. In the crashing runs the
walk had essentially stopped moving *before* the crash, and both died in the same
place with the same registers (`edx=edi=0x80D71294`, the DirectSound list).

So the crash may not be downstream of walk confusion at all. The detector that
correlates with it is not "the walk decoded nonsense" but "the walk stopped". That is
a different failure, and every instrument built so far is pointed at the other one.

## The unknown-mode freeze, narrowed but not explained

Bisected by disabling the rule's action while leaving the mode enabled
(`DAH_PB_ARITY_NOOP`, temporary): 2 of 2 runs OK, with normal walk activity
(`escape=69-102`). So enabling the mode is not what freezes; the rule's action is
implicated.

But the frozen runs report `arity=0` across all 980 LAG lines, and `escape=1` -- the
walk barely ran, and the counter for the rule that supposedly fired never moved. Those
two facts do not fit together, and I do not have a mechanism. Left as: the mode is
rejected, the freeze is reproducible, and the explanation is missing.

# The remaining freezes are not the pushbuffer, and they are not a race [SUPERSEDED]

> **SUPERSEDED.** This section concluded the freeze was a deadlock -- "everything halts,
> not a spin". That was wrong: the main thread was at 99.6% CPU in state R. See *The
> freeze: a guest busy-wait on a visibility report* below. The kick/MMIO counts recorded
> here are still correct; the interpretation of them is not.

`DAH_PB_STALL` was built to catch the walk parking -- zero-word kick streaks, on the
theory that the modular bound's blind spot could park the walk permanently and starve
the GPU. **It never fired.** Not in healthy runs, not in frozen ones. The walk does not
park.

What the frozen runs actually do:

    stall.4 (OK)     6656 kicks, 67 pb calls, 2201 flips, 481 MMIO lines
    stall.5 (FREEZE) 1024 kicks, 11 pb calls, 1144 flips,  88 MMIO lines
    stall.6 (FREEZE) 1024 kicks, 10 pb calls, 1145 flips,  88 MMIO lines

The title stops submitting and stops polling the audio registers -- *fewer* MMIO lines,
not more. Nothing is spinning. Everything halts. That is a deadlock, not a spin, and it
is not the walk: the walk is being called 10 times instead of 67 because nobody is
kicking it.

**It is deterministic, and it is decided early.** Two frozen runs, side by side:

    stall.5:  19.86 fps (496)   1.87 fps (666)   1.53 fps (820)   ... dead at 1144
    stall.6:  19.85 fps (496)   1.84 fps (665)   1.53 fps (820)   ... dead at 1145
    stall.4:  19.90 fps (497)   9.19 fps (748)   1.93 fps (919)   ... fine to 2201

Identical to two decimal places between the two doomed runs, and already diverged from
the healthy one by the second sample. The healthy run is at 9.19 fps where the doomed
ones are at 1.87. So a run does not degrade into this freeze -- it is on the doomed
path within about 170 flips of the divergence, roughly 20 seconds in, and then it
halts at a predictable point.

Every freeze this session landed in one narrow window: 1144, 1144, 1145, 1158, 1160,
1183 flips. A race does not do that.

**What this changes.** The freeze has been treated as the downstream consequence of the
pushbuffer desync for most of this investigation. It is not: it is a separate,
deterministic failure decided within the first 20 seconds, with a different signature
(everything halts rather than the audio thread corrupting a list). The APUWALK crash and
this freeze are two different bugs, and the second one has never been the one being
worked on.

The next instrument is therefore not another pushbuffer probe. It is a diff of the two
branches of that early divergence -- healthy versus doomed from flip ~500 to ~670 --
which is a comparison of two logs that are otherwise byte-identical, not a hunt.

## Chasing the deterministic freeze: three more negatives

The doomed runs are decided by flip ~660 and halt near 1144. Three attempts to find
the discriminator, all negative.

**Log diff, healthy vs doomed.** After normalising ASLR bases and numeric noise, the
two logs differ only in the ordering of GPU-initialisation lines, in ASLR addresses,
and in a `[CRASH]` backtrace the *healthy* run took and recovered from. There is no
divergent event. The difference is timing, not content.

**What the walk did.** Backwards from every expectation:

    stall.4 (OK)      45 bad targets, 240 flows, 107 walks outside the ring
    stall.5 (FREEZE)   7 bad targets,  53 flows,  17 walks outside the ring

The doomed walk is *quieter*, not more confused. Same shape as `moved=0, escape=1`.
A walk doing less while the title makes less progress is the signature of a title
that is blocked, not of a walk that is wrong.

**Waits.** Both arms wait for seconds -- healthy runs show 138-140 waits over 1 s and
a maximum of 15-19 s; the doomed run shows 64, fewer only because it is shorter. Long
waits are normal for a title running at 6-11 fps under emulation. Not the discriminator.

**Crashes.** 494 vs 492 `[CRASH]` lines -- identical. Both arms take and recover from
hundreds of MMIO-attributed faults. Not the discriminator.

## Where that leaves the freeze

Established: it is deterministic; it is decided within ~20 s; it halts everything
rather than spinning; it is not the walk, not the waits, not the fault-recovery path,
and not a log-visible event. The remaining hypothesis is a lock-ordering or
event-pairing deadlock between two guest threads, which needs thread-state capture at
the halt -- a different instrument again, and one that has to be built before it can
answer anything.

Not established: any mechanism. Four probes in a row have now said "not this".

# The freeze: a guest busy-wait on a visibility report

Measured at the halt, not inferred:

    PID  %CPU  STAT
    main 99.6  Rl        <- running, not blocked
    others      Sl  hrtimer_nanosleep / futex_do_wait / poll

    #0  D3DDevice_GetVisibilityTestResult
    #1  sub_000EA0D0 (recomp_0023.c:584)
    ...
    #6  sub_0005A3C0

The title is spinning in its own polling loop waiting for a GPU visibility-test
result. In the same run, `GET_REPORT` (0x17D0) executed **zero times** -- the handler
exists, writes xemu's 16-byte report (timestamp, zpass count, done=0) and is simply
never reached.

That accounts for every odd signature from earlier in this investigation:

| observation | explanation |
|---|---|
| doomed runs get 1024 kicks, healthy 6656 | the main thread is the one that submits, and it is spinning |
| doomed runs have *fewer* MMIO lines (88 vs 481) | nothing is polling registers; the loop is a guest-memory read loop |
| the doomed walk is *quieter* (7 bad targets vs 45) | less submitted means less to mis-parse |
| everything halts rather than deadlocking | it is a spin, not a wait |
| `waitgraph.py` finds no cycle | there was never a lock-ordering problem |

**Still open: why GET_REPORT never executes.** Two candidates, and the measurement to
separate them did not work. The walk's own state reads correctly under gdb
(`s_ring[0] = {base=0x12ed000, end=0x14ed000}`, `s_get` inside it), but a capture of
that region -- taken via `xbox_GetMemoryOffset()` plus the physical offset, and
verified against `s_get` directly -- reads as **zeros**: 2,096,946 of 2,097,152 bytes,
and `x/40xw` at `s_get` itself is all zeros. Either the ring is zeroed after
consumption, or the walk's GET is pointing into untouched memory, and those have very
different meanings. Settling it needs the ring captured by the walk itself (the
`DAH_PB_RAW` dump exists but only flushes from `atexit`, which a SIGTERM-killed run
never reaches).

So: mechanism of the freeze, established. Cause of the missing report, not established.
The next instrument is a ring dump that flushes on demand rather than at exit.

## Settled: the title never emits GET_REPORT [RETRACTED]

> **RETRACTED.** `GET_REPORT` does execute -- a watchpoint caught our own handler
> writing the done field correctly. The zero came from one run where a gated counter
> printed nothing, generalised into a measurement of zero. See *The two bugs are one
> bug* below. The ring capture itself (349,184 headers, correct `0x80000000` mapping)
> stands.

The earlier "the ring reads as zeros" was my error, not the runtime's: physical maps to
host as `xbox_GetMemoryOffset() + (0x80000000 | phys)`, and I had omitted the
`0x80000000`. With that fixed, a live capture of the ring (`xbox_GetMemoryOffset() +
0x80000000 + 0x12ed000`, 2 MB) contains real traffic:

    zero bytes:            832,579 of 2,097,152
    packet headers:        349,184   (73,835 incrementing, 275,349 non-increasing)
    busiest methods:       0x2E0 x21426, 0xA9 x15385, 0x98 x15249, 0xA2 x15240,
                           0x7A9 x14749, 0xA5 x14688, 0xAD x14680, 0xA3 x14640
    GET_REPORT (0x17D0) targeted:  0
    0x17D0 as a raw word anywhere: 0

So the farm does not use the GET_REPORT path at all, and our handler -- correct, and
added for Burnout 3 -- is irrelevant to this title. The spin is `D3D` waiting on a
visibility result it expects from some other delivery mechanism, and nothing in the
pushbuffer ever asks for one.

That closes the "does the walk skip the query?" question with a clean no, and opens a
narrower one: what does this title's D3D actually poll, and what was supposed to write
it. From the disassembly of `D3DDevice_GetVisibilityTestResult` it is a slot in a
table reached through the global at guest `0x1E8968`, offset `+0x7D4`, indexed by
`(arg & 0xFF) << 4`, with the done field at `+0xC`. Dumping that slot while the spin is
running would say whether it is `0xFFFFFFFF` (never written) or something else.

## Where the freeze investigation stops, and why [SUPERSEDED]

> **SUPERSEDED.** This section treated the `slotbase` readings as mutually inconsistent
> and concluded the hand-walk was unreliable. The `0x80D85000` reading was correct; the
> other sample was the outlier. See *The visibility spin, measured from inside the
> title's own function*.

Confirmed by catching the process in the act, twice:

    #0 D3DDevice_GetVisibilityTestResult (recomp_0046.c:7336)   <- guest, 99.6% CPU, state R

and the ring contains no `GET_REPORT` anywhere. So the title polls for a visibility
result that its own command stream never requests.

Attempting to read the polled slot by following the disassembly by hand gave
**inconsistent results between runs**: one run yielded `table=001e8970,
slotbase=80d85000`, the next `slotbase=926895f0`. The first of those has the global at
`0x1E8968` pointing at `0x1E8968+8`, which is what a free-list head looks like, not
what a device pointer looks like -- so the constant in the disassembly is being read as
something other than what the hand-walk assumed.

Two things worth recording from the attempt:

- `0x80D85000`, if that reading was the real one, sits ~80 KB from `0x80D71294`, the
  DirectSound list the *other* bug corrupts. The docs already describe a D3D
  visibility-report page competing for low memory with the contiguous allocator's
  reserve. A neighbour relationship between the report page and the audio list would be
  worth checking, but it is a hypothesis generated by one unreliable read.
- The reliable part is the method: `XBOX_PTR(addr) = addr + g_xbox_mem_offset`, and
  guest physical reads need `0x80000000 | phys`. Both of my earlier failed ring reads
  were this mapping applied wrongly, not the runtime misbehaving.

**Why stop here.** Settling what the title polls requires reconstructing this title's
D3D visibility plumbing -- which method or structure initiates a test, and what is
supposed to retire it. That is a reverse-engineering task in its own right, larger than
the remaining pushbuffer work, and it is a different bug from the one this branch was
opened for. The right next move is a gated probe inside the title's own
`D3DDevice_GetVisibilityTestResult` that prints the address and value it reads on each
iteration, rather than reconstructing it from outside with gdb.

# The visibility spin, measured from inside the title's own function

`DAH_VISIT=1` prints from inside `D3DDevice_GetVisibilityTestResult` at the moment it
reads the done field. In a run that froze at 417 flips:

    VISIT lines: 390,444
    [VISIT] #0 slot=80D85020 done=FFFFFFFF dev=001E8970 tbl=80D85000 idx=2
    ... identical for every one of the 390,444 iterations

So the poll is one slot, guest physical `0x80D85020`, done field `0x80D8502C`, and it
never changes. The earlier gdb hand-walk that produced `slotbase=80D85000` was right;
the run that produced `926895f0` was the fluke.

The function's own logic, read from the generated code:

    edx = MEM32(slot + 0xC)                 // done field
    if (edx != 0xFFFFFFFF) {                // a report has landed
        eax = MEM32(slot)                   // its timestamp
        if (eax == MEM32(dev + 0x2C))       // matches the device's fence?
            D3D_SetFence(0, 0)
        return 0x88760828                   // D3DERR: not ready yet
    }
    ... else read the result out and return 0

So there are two ways to spin forever: the done field stays `0xFFFFFFFF` (nothing ever
wrote a report), or a report is present but its timestamp never matches the device
fence at `dev + 0x2C`.

**The discrepancy, kept on the record.** A later snapshot of the same table, in a
different run, showed the slot *populated*:

    0x80D85000: 00240e78 00000000 00000000 00000000     slot 0
    0x80D85010: 000a1220 00000000 00000000 00000000     slot 1
    0x80D85020: 000a1608 00000000 00000000 00000000     slot 2  <- the polled one
    fence at dev+0x2C: 0000aedb

Here done = 0 (not the sentinel) and the timestamp is `0x000a1608`, which does not
equal the fence `0x0000aedb` -- the second spin path. Two runs, two different paths
through the same poll.

What both share, and what makes it a bug rather than a race: **nothing in this emulator
ever writes that table deliberately.** The title never emits `GET_REPORT` (zero
occurrences in 349,184 captured headers), so the report the title is waiting for is
never requested through the path our handler implements. Whatever value the slot holds
is whatever the allocator left there.

**The open question, narrowed to one sentence:** what does this title's D3D use to
initiate a visibility query, if not `GET_REPORT`? Answering it means finding the write
that initialises the table at `0x80D85000` -- a memory write-watch on that page, which
is a different instrument again and the genuine next step.

# The two bugs are one bug: the APU list and the D3D visibility report page overlap

A hardware watchpoint on the polled done field (`xbox_GetMemoryOffset() + 0x80D8502C`,
passed through the runtime's own SIGSEGV handling so gdb does not swallow the fault
recovery) produced the answer immediately:

```
Old value = 4294967295   New value = 0
#0 nv2a_pb_exec_method (param=30953504) at nv2a_pb_exec.c:5166     <- our GET_REPORT

--- then, repeatedly ---
#0 sub_001F09B8 at recomp_0048.c:767
#1 CMcpxAPU_ServiceDeferredCommandsLow at recomp_0048.c:2087
#2 CDirectSound_DoWork at recomp_0047.c:9313
#3 DirectSoundDoWork at recomp_0047.c:14158
```

Two things fell out, and the first corrects something written above.

**1. `GET_REPORT` does execute.** Our handler is hit 1: it writes `done = 0` over the
sentinel, correctly, per xemu's layout. The earlier "zero GET_REPORT executions" was
wrong -- the gated counter printed nothing in one run and I generalised from that. The
watchpoint is the better instrument because it does not depend on a counter compiled
into one specific path.

**2. The APU writes the same four bytes.** `sub_001F09B8` is a doubly-linked-list
insert -- the generated code is the textbook `Flink`/`Blink` splice:

```c
edx = MEM32(ecx + 4);  MEM32(eax + 4) = edx;   // line 767: node->next = next
MEM32(ecx + 4) = eax;                          // line 768: next->prev = node
```

`CMcpxAPU_ServiceDeferredCommandsLow` is inserting deferred-command nodes into a list
whose storage **overlaps the D3D visibility report table at `0x80D85000`**. Every
insert clobbers a report slot's `done` field.

That single overlap explains both symptoms this branch has been chasing, and they were
never two bugs:

| symptom | mechanism |
|---|---|
| the freeze | an APU list insert overwrites `done` back to `0xFFFFFFFF`; the title polls a report that was delivered and then erased |
| the APU list corruption crash | the GPU's `GET_REPORT` write lands inside APU list nodes -- the same overlap, opposite direction |

The crash signature `edx = edi = 0x80D71294` and the report table at `0x80D85000` are
~70 KB apart in the same region, which is what an allocator handing overlapping ranges
to two subsystems looks like.

**What this does not yet establish:** *which* allocation is the trespasser. The fix is
not in the pushbuffer, the walk, or the report handler -- all three behave correctly
against each other. It is in how guest memory is handed out: either the APU's deferred
command nodes are being allocated inside a range D3D reserved for visibility reports,
or the report table was placed over memory the APU claimed first. `arena-double-booking.md`
already describes exactly this class of problem for the contiguous allocator's low
reserve, so the mechanism is known; what is new is a concrete colliding pair of
addresses and a watchpoint that proves it.

**Next step:** find the allocation that returned `0x80D85000` and the one that returned
the APU node storage, and compare their ranges. That is a question for the allocator,
not the GPU.

## The overlap is inside the title's own heap, which makes one pointer suspect [SUPERSEDED]

> **SUPERSEDED.** Correct that both objects sit in one large title allocation, but the
> conclusion drawn there -- that one side never legitimately owned the memory -- was
> wrong in detail: the region is D3D's device object interior, surrounded by D3D render
> state globals. See *Final confirmation: the whole region is D3D's*.

Asking which allocation owns `0x80D85000` did not produce a small owner. It produced
the title's giant arenas:

    COVERS: alloc 0x80BE0000 53248 KB   (end 0x83FE0000)
    COVERS: alloc 0x807E0000 57344 KB   (end 0x83FE0000)
    COVERS: alloc 0x807DF000 57348 KB   (end 0x83FE0000)     x many

So both the visibility report table and the APU deferred-command nodes live inside one
~57 MB block the title allocated for itself. A title does not normally double-book its
own heap, which means the tidy story above is missing a step: **one of the two
addresses is not a real, separately-owned object.**

The likelier reading, and it reverses the direction of the blame:

- The polled table address is not fixed. It is read through the device block:
  `esi = MEM32(dev + 0x7D4 + idx*4)`. If whatever is supposed to install the
  visibility report page never runs under our recompiler, that field holds whatever
  was already in the device block -- and a stale or uninitialised value there would
  point at unrelated memory that happens to be APU list storage.
- Our `GET_REPORT` handler then writes 16 bytes at a *separately* resolved address
  (`dma_resolve(param & 0xFFFFFF)`, with the comment "the report DMA object starts at
  physical 0 here, as D3D sets it" -- an assumption, not a measurement). If that
  assumption is wrong for this title, the handler is writing reports into live guest
  data structures.

Both readings predict exactly what the watchpoint saw: a GPU report write and an APU
list splice landing on the same four bytes. They differ in who is trespassing, and the
watchpoint cannot tell them apart.

**The measurement that would settle it:** read `MEM32(dev + 0x7D4 + idx*4)` at the
moment `D3DDevice_BeginVisibilityTest` runs, and compare it against what the APU
allocator handed out. If the table pointer is installed by a call we do not implement,
the bug is a missing setup path and the fix is to implement it -- not to guard the
overlap. If it is installed correctly, then the report DMA resolution is the liar and
the fix is in `dma_resolve`.

Recorded so the next reader does not "fix" the overlap by fencing memory that one side
never legitimately owned.

## Correcting the field watch, and what it actually shows

The watchpoint reported above was aimed at the wrong field. `D3DDevice_GetVisibilityTestResult`
uses two different indices from its argument and I used the wrong one:

```c
edx = arg >> 8;                 // index into the device block's table array
eax = (arg & 0xFF) << 4;        // offset of the slot within that table
```

`DAH_VISIT` printed the second (`idx=2`), and the watchpoint was placed using it.
Printing the field address itself gives the truth:

    [VISITTBL] #0 dev=001E8970 tblidx=8 field_gva=001E9164 table=80D85000

so the field is guest `0x001E9164`, not `0x1E914C`.

**Re-watched at the correct address, the answer is the same.** The field starts at `0x0`
at attach and is written by:

```
#0 sub_001F25EB (recomp_0048.c:7544-7546)     <- a list splice: writes 2-3 pointer fields
#1 sub_001F295F (recomp_0048.c:8503)
#2 sub_001EFB1D (recomp_0047.c:21752)
#3 sub_001EC71F (recomp_0047.c:7861)
```

`recomp_0047`/`recomp_0048` are the XDK audio module -- the same module that owns
`CMcpxAPU_ServiceDeferredCommandsLow`. So the device-block field that D3D reads as
"the visibility report table" is memory the XDK audio code is actively splicing list
nodes through, and the pointer it yields (`0x80D85000`) is an audio list pointer, not a
report page.

**Sharpened hypothesis, one step further back than the last one.** `MEM32(0x1E8968)`
returns `0x001E8970` -- a pointer to just past itself, which is what a list head looks
like, not what a D3D device pointer looks like. Combined with a device-block field at
`+0x7F4` being used as audio list storage, the likely root is that **D3D device
initialisation is incomplete under the recompiler**, leaving the global at `0x1E8968`
pointing at a structure the audio subsystem also uses. Every downstream symptom then
follows: visibility reports land in audio memory (crash), audio list splices erase the
report's done flag (freeze), and neither the walk, the report handler, nor the PUT
bound has anything to do with it.

That is a testable claim about a specific call: find what writes `0x1E8968` itself. If
nothing does, or only a stub does, the device global was never properly installed.

## Where the watchpoint line of investigation runs out [SUPERSEDED]

> **SUPERSEDED.** This section inferred from a list-insert helper that `0x1E8968` was
> "behaving like a list head" and that the device global might not be installed. Ghidra
> names it `D3D_g_pDevice`, and `Direct3D_CreateDevice` installs it at startup. See
> *Ghidra settles the ownership question*.

Watching `0x1E8968` itself:

    value at attach = 0x1E8970          <- already this value before anything we can see
    writers: sub_001F25EB (recomp_0048.c:7544-7546), a list splice,
             called from sub_001F295F -> sub_001EFB1D -> sub_001EC71F  (XDK audio module)

A routine that splices list nodes writing to an address means that address is behaving
like a **list head**. So the premise I have been carrying -- that `0x1E8968` is the D3D
device global -- is not established. It may be an audio list head that the title's D3D
code is reading as a device pointer, or a D3D global that audio code is overwriting,
and the watchpoint cannot tell those apart either: it reports who writes an address,
never what the address is *for*.

**What is solid, independent of any interpretation:**

1. The freeze is a guest busy-wait at 99.6% CPU inside `D3DDevice_GetVisibilityTestResult`, ~390k iterations, on guest slot `0x80D85020`, done field `0x80D8502C`.
2. Our `GET_REPORT` handler executes and writes that done field to 0 correctly.
3. XDK audio list code (`CMcpxAPU_ServiceDeferredCommandsLow` -> `sub_001F09B8`) splices nodes through the same four bytes.
4. The field D3D treats as a report-table pointer (`0x001E9164`) is written by that same audio list code, and starts at 0.
5. Both the report page and the audio nodes sit inside one ~57 MB title arena.

Points 2 and 3 on one address are the bug. Everything else is the question of *why two
subsystems share an address*, and that is a static-analysis question about the title's
global layout -- which of `0x1E8968`, `0x1E9164`, `0x80D85000` is legitimately whose --
not something more dynamic probing will settle.

**Two measurement errors made and corrected in this section**, recorded because both
were confident: a watchpoint aimed with `arg & 0xFF` instead of `arg >> 8` (wrong field,
same answer by luck), and a "GET_REPORT never executes" claim generalised from one run
where a gated counter printed nothing. The rule this keeps re-enforcing: a counter that
prints nothing is not a measurement of zero.

**Next phase, different tool:** the repo already has `tools/ghidra_naming/`. The right
move is to name the XDK globals around `0x1E8968`/`0x1E9164` statically and find which
subsystem the linker placed there, rather than continuing to infer ownership from write
traces.

## The "incomplete D3D init" hypothesis is dead: CreateDevice does run

The previous section ended with a hypothesis that the device global at `0x1E8968` was
never properly installed. Two experiments settled it, and the first one was wrong.

**Experiment 1 (misleading).** A gdb breakpoint on `Direct3D_CreateDevice`, attached 2 s
after launch, recorded zero hits over 120 s. Reported as "never called".

**Control.** A second breakpoint on `DirectSoundDoWork`, which certainly runs, fired 313
times in the same session -- so breakpoints were working, but that said nothing about
timing. Re-running under `tools/run_under_gdb.sh`, which starts gdb *before* the
inferior:

    === CREATE DEVICE CALLED ===
    #0 Direct3D_CreateDevice () at recomp_0046.c:47
    #1 sub_000E06F0 () at recomp_0022.c:250
    #2 sub_000E0D40 () at recomp_0022.c:1256

**One call, at startup, before a 2 s attach could happen.** So:

- `Direct3D_CreateDevice` runs, and installs the device global legitimately.
- `0x1E8970` is a statically allocated device block, not a list head. The "it behaves
  like a list head" reading from the watchpoint was the generic list-insert helper
  writing into the device block, and I mistook the symptom for the identity.
- The hypothesis that D3D initialisation is incomplete is **not supported**.

What survives from the watchpoint work, unchanged: our `GET_REPORT` writes the done
field correctly, and a generic list-insert helper in the XDK reaches the same four
bytes at `0x80D8502C` and the device-block field at `0x1E9164`. What does not survive:
any claim about *why*, and the "audio module" attribution of those writes -- the
backtrace frames are in the same generated files as the APU code, which is suggestive
and not proof, and `sub_001F25EB` is a generic helper that writes whatever pointer it
is handed.

**Method note, because this is the third self-correction in this section:** a negative
from an instrument attached after the event is not a negative. The control breakpoint
proved the instrument worked; only running it from process start proved the event was
missed. Attach-late + working-control is still not evidence of absence for anything that
happens during boot.

## Current model of the freeze, with confidence levels

The generated code settles the layout questions that watchpoints could not:

```c
/* Direct3D_CreateDevice, recomp_0046.c:78 */
edi = 0x1E8970;
MEM32(0x1E8968) = edi;        // device global -> static device block
```

So `0x1E8970` really is the D3D device block, installed by `Direct3D_CreateDevice`,
which runs once at startup. And the unnamed frames from the watchpoint backtraces are
identified by their named neighbours in the same generated file:

| frame | neighbourhood | conclusion |
|---|---|---|
| `sub_001EFB1D` | `IDirectSound_SetPosition`, `IDirectSound_SetVelocity`, `DirectSoundCreate` | DirectSound module |
| `sub_001F25EB` | `CMcpxStream_Pause`, `sub_001F24xx` cluster | Mcpx audio, generic list splice |
| `sub_001F09B8` | `sub_001F07xx` cluster, reached from `CMcpxAPU_ServiceDeferredCommandsLow` | Mcpx deferred commands |

So the audio attribution is now evidence rather than a guess from file adjacency.

**The model.** The field D3D reads as its visibility report table pointer is
`dev + 0x7D4 + 8*4 = 0x1E9164`. Over a whole run, the only writer ever observed at that
address is DirectSound/Mcpx list-splice code, and the field is `0` at attach. Nothing
installs a report table there. The title therefore reads whatever the audio list left in
that word -- `0x80D85000` -- uses it as a table base, and polls `+0x20+0xC` for a done
flag that belongs to an audio list node.

| claim | confidence | basis |
|---|---|---|
| the freeze is a guest spin in `GetVisibilityTestResult` | high | 99.6% CPU, state R, backtrace, 390k iterations |
| the polled address is `0x80D8502C` | high | printed from inside the function |
| our `GET_REPORT` writes that address correctly | high | watchpoint hit 1 |
| audio list code writes the same address | high | watchpoint hits, named-neighbour attribution |
| the report table pointer at `0x1E9164` is never installed by D3D | medium-high | only writer observed is audio splice; field 0 at attach |
| therefore a D3D init step that installs the report table is missing | **medium, inferred** | the only remaining explanation for an uninstalled field |

**The one test that would raise the last row to high:** find, in the title's D3D, which
function writes `dev + 0x7F4`. If it exists and is never called under the recompiler,
that is the missing step and the fix is to make it run. If no such writer exists in the
title at all, then the offset arithmetic is being misinterpreted by the recompiler and
the bug is in the lift, not in a missing call.

That is a Ghidra question -- a cross-reference from `0x1E9164` -- and it is the correct
next action. It is also the first question in this whole investigation that has a
definitive yes/no answer at the end of it, which makes it a better place to spend effort
than another watchpoint.

## Last static finding: the 0x7D4 array is 64 individually-allocated slots, and the function that touches it is teardown

Only three functions in the whole title reference offset `0x7D4`:

| function | role |
|---|---|
| `D3DDevice_GetVisibilityTestResult` | the reader (the spin) |
| `sub_001DB3B0` | called by `D3DDevice_EndVisibilityTest`; writes the `0xFFFFFFFF` sentinel |
| `sub_001DEE10` | `edi = esi + 0x7D4; ebx = 0x40;` then a 64-iteration loop |

The loop body settles what `sub_001DEE10` is:

```c
eax = MEM32(edi);
if (eax != 0)
    sub_000B29C1(eax, 0xA1800000);      // free with pool tag
edi += 4;  ebx--;
```

It **frees** each non-null entry. So this is device teardown, not installation, and the
array at `dev + 0x7D4` is 64 slots each holding a separately allocated pointer -- which
is consistent with the polled slot being a heap pointer (`0x80D85000`) rather than a
static address.

That leaves exactly one question open, and it is narrow: **who allocates a slot and
stores it at `dev + 0x7D4 + idx*4`?** `EndVisibilityTest` writes the sentinel into a
slot, which presumes the slot was already installed. If no installer runs under the
recompiler, the slot holds whatever the allocator left -- an audio list pointer -- and
every downstream symptom follows.

Answering it needs a Ghidra cross-reference from `0x1E9164` and from the allocator.
There is no cached analysis: `third_party/xboxrecomp/tools/ghidra_naming/work/` does not
exist, so this is a fresh import and auto-analysis of `game_files/default.xbe` (2.5 MB)
via `scripts/run_ghidra_xbe.sh`, not a query against an existing project. That is a
long-running job worth authorising explicitly rather than starting on a "continue".

## Ghidra settles the ownership question (and re-breaks one of my "corrections")

The XBE import (2m35s, 59,271 symbols via the XDK symbol database) names the globals
directly:

| address | Ghidra name | meaning |
|---|---|---|
| `0x1E8968` | **`D3D_g_pDevice`** | the XDK global device pointer |
| `0x1E8970` | `DAT_001e8970` | the device object itself |
| `0x1E9164` | inside the gap `DAT_001e8bd4` .. `DAT_001e92a8` | unnamed field inside the device object |
| `0x1DB380` | **`D3DDevice_BeginVisibilityTest`** | so `sub_001DB3B0` is *inside Begin*, not End |

So `0x1E8968` is unambiguously the D3D device global -- my original premise was right,
the "it behaves like a list head" correction was itself wrong, and the generic
list-insert helper was simply writing into a D3D-owned global. Two corrections in
opposite directions from the same evidence; the watchpoint could report writers but never
ownership, and ownership turned out to be sitting in a symbol table the whole time.

Also corrected: the function that writes the `0xFFFFFFFF` sentinel is inside
`D3DDevice_BeginVisibilityTest` (0x1DB380..0x1DB420), which is exactly what beginning a
visibility test should do -- mark the slot pending. The recomp's function boundaries
mislabelled it as being called from `EndVisibilityTest`.

**What is now established:** the field at `dev + 0x7F4` is legitimately D3D-owned, and
something hands a pointer into it to XDK audio list code, which splices nodes through
D3D's visibility slot array.

**What remains, and it is now precisely stated:** a call stack cannot show *how the
pointer got there*. Settling it needs an instruction-level trace of the write to
`0x1E9164` -- the register that supplied the destination address and where it came from
-- not another watchpoint. That is a different and heavier instrument than anything used
so far, and it is the honest next step rather than a guess at one.

## Register-level trace: blocked by the build, not by the problem

The watchpoint fired five times, but every guest register read back as `?` -- the
recompiler's guest register globals are optimised out at `-O2`, so gdb cannot see the
dataflow context that would say which register supplied the destination address.

What the hits did show: the writers are not one function. This run's stack is

    sub_001F6D16 (recomp_0048.c:23846)
      <- sub_001F6F0C <- sub_001F0D51

where the earlier run showed `sub_001F25EB`. The line in question is a pair of byte
writes:

```c
MEM8(esi + 0x25) = LO8(ebx);
MEM8(esi + 0x24) = LO8(eax);
```

so `esi` sits near `0x1E9140` -- inside the D3D device object, from an audio routine,
repeatedly. Multiple distinct audio functions reaching the same D3D-owned field is not
what a single bad pointer looks like; it looks like two subsystems were handed the same
static region.

**The blocker is concrete and small:** guest registers are invisible to the debugger.
Making them visible (a `noinline`/`used` accessor, or building the recomp translation
units with `-Og`/`-fno-optimise-globals-and-locals` under a debug flag) would let a
watchpoint print the register that produced each write, which is the only way to answer
"how did this pointer get here" without hand-tracing generated code.

That is a build change with a clear payoff, and it is where this line of work now
gently stops: every remaining question is answerable, but each needs a new instrument
rather than another run of an existing one.

## The dataflow answer, obtained by reading the code instead of instrumenting it

The build change turned out to be unnecessary, and the register probe was unnecessary
too: `nm` shows no `eax` symbol at all -- the guest register globals are not emitted --
but the generated source names the destination register outright. `sub_001F25EB` is a
doubly-linked-list insert:

```c
eax = MEM32(esp + 4);        // arg0 = the node being inserted
ecx = MEM32(esp + 0xC);      // arg2 = the list position
edx = MEM32(ecx);
MEM32(eax + 4) = ecx;        // <-- the watched write lands here
MEM32(eax)     = edx;
MEM32(ecx + 4) = eax;
...
MEM32(eax + 0xC) = 0;
MEM32(eax + 8) = ecx;
```

The watched address is `eax + 4`, and the watchpoint said the written address is
`0x1E9164`, so **the node being inserted is the static at guest `0x1E9160`** -- inside
the region `D3D_g_pDevice` (`0x1E8970`) owns, and four bytes below the field D3D reads
as its visibility report-table pointer.

So the collision is exact and now fully described:

- XDK audio inserts a list node at static `0x1E9160`, writing `Flink`/`Blink` at
  `0x1E9160` and `0x1E9164`.
- D3D reads a pointer from `D3D_g_pDevice + 0x7D4 + 8*4 = 0x1E9164` and uses it as the
  base of its visibility report table.
- Therefore D3D's "report table" is an audio list node, and the polled done field at
  `0x80D8502C` is whatever the audio list put there.

**The one remaining question, now genuinely narrow:** is `dev + 0x7F4` inside the XDK's
D3D device object, or past the end of it? If the device object is smaller than `0x7F4`
bytes, then `0x1E9160` legitimately belongs to audio and the fault is in how the
recompiler lifted `MEM32(ecx + edx*4 + 0x7D4)` -- a wrong base or a wrong index scale.
If it is larger, then two XDK statics really do overlap and the fault is in our memory
image. That distinction needs the XDK device-object layout, which is a documentation or
Ghidra-layout question, not another trace.

**Method note:** I proposed a build change to expose guest registers to gdb. It was not
needed -- the generated code already states which register holds the destination, and
reading it was one command. Instrument what the source cannot tell you, not what it can.

## Settled: D3D owns the colliding bytes; the audio write is corruption

The narrowed question was whether `dev + 0x7F4` is inside the XDK device object or past
its end. `sub_001DEE10` takes the device as `this` and dereferences `this + 0x1C20`, so
if that offset holds a real device field, the object spans well past `0x7F4`. Read at
runtime:

    dev+0x24   = 0x812ed000   <- the pushbuffer ring (physical 0x012ED000)
    dev+0x7F4  = 0x80d85000   <- the bogus "report table" pointer
    dev+0x1C20 = 0xfd800000   <- the NV2A register block (Xbox MMIO base)

Two legitimate, recognisable device fields at `+0x24` and `+0x1C20`. **The device object
spans at least `0x1C20` bytes, so `dev + 0x7F4` is squarely inside it and belongs to D3D.**

That closes the question that opened the collision:

- D3D legitimately owns `0x1E9164`.
- XDK audio inserts a list node at `0x1E9160`, inside the D3D device object.
- Therefore the audio write is **memory corruption**, not a legitimate shared layout.
- The node address is not a plausible audio static -- it is in the middle of D3D's
  object -- so the caller's `arg0` was derived from something already wrong: an
  uninitialised or overwritten list head/`Flink` in the audio module.

**Where the investigation now stands, in one paragraph.** The freeze and the APU crash
are one bug: audio list code splices nodes through the D3D device object, four bytes
below the field D3D uses as its visibility report-table pointer, so D3D reads an audio
list pointer as a report table and polls a done flag that is really list data. The
pushbuffer walk, the report handler and the PUT bound all behave correctly; they were
the wrong bug. The remaining question is upstream of everything measured here: what
hands the audio deferred-command path a pointer into the middle of the D3D device
object.

**Correction to the plan, twice over.** The last three questions each resolved by
reading generated code or reading live memory -- not by building a new instrument. The
proposed gdb register exposure, and any further watchpoint, would have answered nothing
that one `printf` of `dev+0x1C20` did not.

## Root traced to the guest heap allocator, which is a known problem area in this repo

Following the node pointer back through the generated code, `sub_001F295F` is the
guest's own pool allocator:

```c
esi = MEM32(ebp + 8);                 // requested size
esi = ((esi + 0x17) >> 3) << 3;       // round up to a multiple of 8
...
eax = MEM32(eax);                     // walk the free list
if (ecx < MEM32(ebx + 8))             // compare block sizes
    ebx = eax;                        // keep the best fit
...
eax = ebx + esi;                      // block base + rounded size -> the "node"
```

So the pointer that lands inside the D3D device object is **a block the guest allocator
handed out from its own free list**. The node is not a stray static and not a wild
pointer from the audio code -- it is a legitimate allocation whose base happens to sit
in the middle of D3D's device object.

That makes the fault a heap-region problem: the free list contains, or comes to contain,
a range that overlaps the static data region where `D3D_g_pDevice`'s object lives.

**This is the class of bug `arena-double-booking.md` already documents** -- that file
describes the contiguous allocator's low-memory reserve existing precisely to prevent
"D3D visibility-report-page starvation", and measures what happens when the reserve is
removed (524 arena-exhausted errors, flips down from ~540 to 393). The work in this
branch found the other end of the same problem: not the GPU running out of low memory,
but the heap handing out a block inside a D3D static object.

**Full causal chain, end to end:**

1. The guest pool allocator returns a block overlapping the D3D device object at `0x1E9160`.
2. XDK audio splices a list node there, writing `Flink`/`Blink` at `0x1E9160`/`0x1E9164`.
3. `0x1E9164` is `D3D_g_pDevice + 0x7F4`, the field D3D uses as its visibility report-table pointer.
4. D3D reads the audio list pointer (`0x80D85000`) as a report table and polls `+0x2C` for a done flag that is really list data.
5. The flag never clears, so `D3DDevice_GetVisibilityTestResult` spins at 100% CPU and the game halts.
6. In the other direction, a real `GET_REPORT` write into that same region corrupts audio list nodes -- the original APU crash.

Everything measured on the GPU side during this investigation was downstream. The fix
belongs in how guest heap regions are defined and reserved, not in the pushbuffer.

## One step further: the "allocated" block is inside the XBE image's own data section

The dispatch table gives the loaded image's guest range statically:

    dispatch table guest range: 0x00011000 .. 0x0022597c

    D3D device object        0x001e8970   INSIDE image range
    colliding audio node     0x001e9160   INSIDE image range
    report-table field       0x001e9164   INSIDE image range

So `D3D_g_pDevice`'s object is a static in the image's `.data` -- expected and correct.
But the colliding "allocation" is *also* in `.data`, and the allocator computed it as
`block_base + rounded_size`. A heap allocation cannot land in the image's static data,
which leaves exactly two possibilities:

1. **The pool object was initialised to a wrong base.** The allocator reads its free list
   from `this + 0x18` (`edi = ecx`, `eax = MEM32(edi + 0x18)`). If whatever sets up this
   pool stored a base inside `.data` -- because an initialisation call we do not
   implement, or implement wrongly, left the field at a stale value -- every "allocation"
   it hands out is a slice of static image memory.
2. **The free list is corrupted**, and a block inside `.data` was inserted into it at
   some earlier point.

These are distinguished by one look at the pool object: read `this` and `MEM32(this+0x18)`
early in the run and check whether the free-list head is sane. If it is wrong from the
first allocation, it is (1) -- a missing or wrong initialisation. If it starts sane and
later points into `.data`, it is (2) -- corruption by something else, and the search
continues.

That is the boundary of what this investigation can conclude without a new instrument.
What it has established stands on its own: the freeze and the APU crash are one bug, the
GPU side is exonerated, and the fault is a guest allocator handing out static image
memory as if it were free heap.

## The pool is sane at first allocation, which rules out "never initialised"

`DAH_POOL=1` prints the pool object and its free-list head at the allocator's entry:

    [POOL] #0 this=01111764 free=80DB5010
    ... identical for the first 16 allocations

`0x80DB5010` is a normal heap address. So the pool seen first in the run is correctly
installed, and possibility (1) from the previous section -- a pool whose base was never
set and points into `.data` -- is **ruled out for this instance**.

That leaves two live options, and they are no longer the same question:

- a *different* pool instance, seen later in the run, is the one that yields the block
  at `0x1E9160`; the probe only sampled the first sixteen allocations, all from one
  object; or
- this pool's free list is corrupted later in the run, after the sampled window.

The measurement that separates them is already written and needs one change: log the
**returned block address**, not just the free-list head, and flag any return below the
image ceiling (`0x0022597c`). That catches the bad allocation at the moment it happens
instead of inferring it from a later list splice, and it names the pool instance that
produced it.

Recorded as the next action rather than performed, because the pattern of the last
several turns has been that each answer opens exactly one more question of the same kind,
and that is the point where continuing to generate measurements stops being the cheapest
way to make progress.

## Negative: there is only one pool instance, and its free list is never inside the image

Extending `DAH_POOL` to enumerate pool instances and flag a free-list head inside the
loaded image:

    [POOL] new instance #0 this=01111764 free=80DB5010
    ... one instance for the whole run; "INSIDE IMAGE" occurrences: 0

So the pool is not mis-initialised, and no second pool instance with a bad base appears.
The block at `0x1E9160` therefore did not come from this pool's free-list head being
wrong at entry.

Two readings remain, and they are now narrow enough to state without hedging:

- the bad block is a *later* entry in this pool's free list, not the head -- the probe
  only reads the head, so a corrupted interior link would be invisible to it; or
- the colliding insert came from the *other* caller seen in the watchpoint traces,
  `sub_001F6F0C`, which may pass a node address directly rather than through this
  allocator. The two callers produced different stacks, and only one of them is
  allocation-shaped.

Separating them means checking the second caller's argument, not this pool.

**Stopping the probe chain here deliberately.** The last three measurements each returned
a negative for the hypothesis they were built to test. That is not bad luck -- it is the
signature of a hypothesis set that has been exhausted. The causal chain from allocator
and list insert to the freeze is established and documented; what is left is a narrower
question that deserves a fresh look rather than another instrument built from the same
assumptions.

## Final confirmation: the whole region is D3D's, and the audio pointer came from a pointer field

Listing every symbol in `0x1E8900..0x1E9300` (34 of them) removes the last doubt about
ownership. Everything up to `0x1E8968` is D3D render state:

    D3DRS_BackFillMode, D3DRS_TwoSidedLighting, D3DRS_StencilEnable, ... D3DRS_RopZRead,
    D3DRS_DoNotCullUncompressed, D3D_g_pDevice (0x1E8968), DAT_001e8970/74/78/c0,
    DAT_001e8a79, DAT_001e8bd4, ....[no symbols for 0x6D4 bytes]...., DAT_001e92a8

The colliding addresses `0x1E9140`, `0x1E9160`, `0x1E9164` all sit inside that
`0x1E8BD4 .. 0x1E92A8` unsymbolised gap -- the interior of the device object, surrounded
on both sides by D3D render-state globals. **There is no audio static anywhere in this
region.** The region is D3D's, unambiguously.

And the audio object pointer itself was not a static: `sub_001F6D16` takes `this` in
`ecx`, and its caller loads it with

```c
ecx = MEM32(esi + 0x1C);      // a pointer field of another object
```

So an audio routine was handed `0x1E9140` by reading a pointer field out of some other
object. That field holds an address inside D3D's device object.

**Where this ends.** The chain from "game freezes at flip ~1144" to "a pointer field in
an XDK audio object holds an address inside the D3D device object" is complete and each
link is measured, not inferred. The next link -- who wrote that pointer field -- is one
more hop in a pointer-provenance chain that could be arbitrarily long, and chasing it is
a different project from the one this branch was opened for.

Everything the branch set out to do on the GPU side is done or documented; the GPU side
turned out to be downstream. The remaining work is guest heap and object-integrity
forensics, and it should be scoped as such rather than continued by inertia.

---

The remaining work is written up as a scoped starting brief in
`docs/visibility-spin-brief.md`: what is established, the unexplained `done`-field
discrepancy, the working streak detector, the nine hypotheses already rejected, the
instruments that work, and the traps that cost the most time. Note that this brief
supersedes an earlier file of the same purpose which was built on a causal link that has
since been retracted.

# RETRACTION: the report-table pointer is not the field audio overwrites

The probe that settled it was already in the tree. `DAH_VISIT` prints the field it read
the table pointer from, and across six runs it prints the same thing from the very first
poll:

    [VISITTBL] #0 dev=001E8970 tblidx=0 field_gva=001E9144 table=80D85000
    [VISIT]    #0 slot=80D85020 done=FFFFFFFF dev=001E8970 tbl=80D85000 idx=2

**The report-table pointer field is `0x1E9144` = `dev + 0x7D4`.** The chain above claimed
it was `0x1E9164` = `dev + 0x7F4`. It is not, and the arithmetic in that link was wrong.

The audio splice writes `MEM32(eax)`, `MEM32(eax+4)`, `MEM32(eax+0xC)` with
`eax = 0x1E9160` -- that is `0x1E9160`, `0x1E9164`, `0x1E916C`. **None of those is
`0x1E9144`.** The audio write and the report-table pointer are different fields, 32 bytes
apart. Link 4 of the chain is false, and with it the claim that the audio splice corrupts
the report table.

Two further observations from the same six runs, both of which point the same way:

- `table=0x80D85000` is present at poll `#0`, in **every** run, including runs that never
  freeze. It is a plausible heap address inside the title's own arena
  (`0x807DF000..0x83FE0000`). Nothing marks it as corruption.
- `done=FFFFFFFF` is the **normal** not-ready value. Healthy runs poll it ~33,000 times
  per run in bursts with a longest identical streak of ~200, then move on. It is not a
  symptom of the freeze; it is what the field normally contains.

So the freeze is not "D3D reads a corrupted table pointer". The table pointer is the same
in healthy and frozen runs. What differs is whether a poll burst resolves -- and the
retry budget appears to be around 200, which the earlier "390,444 iterations" figure does
not fit and needs re-measuring.

**Also recorded, because it matters for anyone reproducing this:** ten consecutive runs at
200-210 s produced **no freeze at all**, against roughly 1 in 3 earlier. Either the rate
has changed or the freeze is sensitive to something the probes perturb. A rate that
vanishes under observation is not a rate.

**What survives.** The audio splice really does write inside the D3D device object -- that
was a watchpoint, and it stands. But it corrupts `dev+0x7F4`, not the report table, and
the consequence of *that* write is now unaccounted for. The APU-list crash and the freeze
may still be one bug, but the mechanism that joined them here was wrong and the join has
to be rebuilt from the watchpoint evidence rather than from this chain.

# The freeze caught live, in a real play session

First time this reproduced while a human was driving, rather than a scripted run.
Launched with `tools/play.sh`, driven into the mission, and it froze at **4043 flips
(~3.4 minutes)**.

Process state: **638% CPU, state R**, `0.00 fps`. Backtrace:

```
#0 D3DDevice_GetVisibilityTestResult   recomp_0046.c:7402
#1 sub_000EA0D0  recomp_0023.c:5845
#2 sub_000EAAE0  recomp_0023.c:8001
#3 sub_000EBB40  recomp_0023.c:9510
   ... the game's own frame loop
```

So the spin is entered from the title's render loop, not from anything we call. The
spinning instruction at `loc_001DA8AB` is:

```c
eax = MEM32(eax);
if (CMP_NE(eax, MEM32(ecx + 0x2C))) goto loc_001DA8B9;   /* exit */
```

## Live memory, read out of the frozen process

`g_xbox_mem_offset = 0x7ffb42200000`; guest address maps as `offset + (0x80000000 | phys)`.

| guest | value | reading |
|---|---|---|
| `0x1E8968` `D3D_g_pDevice` | `0x001E8970` | correct, as expected |
| `0x1E9144` report-table field | `0x80D85000` | **identical to healthy runs** |
| `0x80D85020` slot | `0x00171240` | |
| `0x80D8502C` done field | **`0x00000000`** | **contradicts the probe** |

Two things follow, and the second is unresolved.

The table pointer being identical to healthy runs independently confirms the retraction:
nothing has corrupted it. Whatever distinguishes a frozen run, it is not this pointer.

But `DAH_VISIT` reported the frozen slot's done field as `0xFFFFFFFF`, and the live read
says `0x00000000`. Both cannot be the same measurement. Either the probe samples a
different slot than the one the spin is stuck on, or the field changed after the probe's
last print, or the probe's own formatting is misleading. **This is the most interesting
open fact about the freeze and it is not explained.** Resolving it needs a run with
`DAH_VISIT=1` that actually freezes, so the probe and a live gdb read can be compared on
the same process.

## A working freeze detector

Derived from the same data, and it is the first in-band signal this bug has had.

Healthy runs poll the visibility slot in bursts with a **longest identical streak of
~200-220**. A frozen run reaches **2168 and keeps going**. A threshold of **streak > 1000**
separates them cleanly across every run measured.

```python
# longest run of consecutive identical (slot, done) pairs in DAH_VISIT output
```

This makes the freeze cheap to detect in batch runs instead of requiring a human to notice
a dead window.

## Partial A/B: does the PUT bound suppress the freeze?

The retraction made this hypothesis *more* likely, not less: if the freeze is a visibility
query that never completes, a **dropped command** from a desynced walk would cause exactly
that -- which is what the modular PUT bound prevents.

| `DAH_PB_MODPUT` | result |
|---|---|
| `0` (bound off) | **1 frozen in 4** (streak 2168) -- matches the historical ~1 in 3 |
| `1` (bound on, default) | **not run** -- the experiment was interrupted |

The off-side behaving as history predicts validates the detector. **The on-side is the
missing half**, and it is the experiment that decides whether the freeze is a desync
symptom after all.

## Direct observation: mission-start graphics are correct

Reported by Paul while driving. This is the only direct evidence we have on appearance
rather than counters, and it says the residual clobber rate (~1 bad write per 65 s) is
**not visually destructive at mission start**. It does not say the hanger is correct, and
it does not say the graphics stay correct -- the run crashed shortly after.

Everything else in this document infers appearance from counters, which has repeatedly
been the wrong thing to do.

## `tools/play.sh` is the sanctioned interactive launch

Not `tools/run_newgame.sh`, and not a hand-rolled command. Its header explains why:
`RECOMP_HEADLESS` must **not** be set for play (it selects the dummy audio driver and
skips the toolkit window, and then nothing drains the DirectSound deferred-command queue,
which faults in `CMcpxAPU_ServiceDeferredCommandsLow` a minute or two in), and the Enter
pulse must be **counted** or the pause menu strobes.

```sh
tools/play.sh [logfile]        # KEY='' to suppress the injected Enter pulse
```
