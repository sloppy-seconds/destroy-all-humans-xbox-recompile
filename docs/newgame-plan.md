# New Game → First Mission: autonomous plan

> ## Current state (read this before the body below)
>
> **The body of this file is a chronological audit trail, and eleven of its
> conclusions were later retracted -- including two `## CONFIRMED` headings.**
> Read it newest-first, or trust only this block.
>
> **Solid, measured, still standing:**
> 1. The crash is a `memset` (`sub_000D51D0`) to guest `0xFF666742`, an unmapped
>    address. Established by `addr2line` on the crash RIP -- not by the crash
>    report's own attribution, which was wrong.
> 2. The resource loop (`sub_000F09A0`) reads a table pointer at `record+8` and a
>    bound at `record+0xC`. For the bad record the bound is 32 and the table base
>    is `record-60`, so index 17 aliases `record+8`: the loop's own store
>    overwrites the field it then re-reads, and follows a corrupted base.
> 3. All ten writes to that slot are on **one thread**. There is no race.
> 4. The relocation pass (`sub_0019EAE0`) covers only the loaded image region
>    (`0x81242000..0x81C18E90`) and **completes 100%**. The bad record at
>    `0x8207C800` is a heap block, outside that span, and is never relocated.
>    Healthy records (e.g. `0x8176E000`) are inside the span -- that is why their
>    `+8` looks like a table pointer.
>
> **Root cause, established by elimination:** the record array's memory is **double-booked**.
> The title's bump allocator handed out `0x8207C800` as a 176 KiB block (next block starts at
> `0x820A8800`), and the title's own heap allocator then handed out **35 blocks inside that same
> range** (`0x8207C820 .. 0x8207CFB0`). The first of them, `0x8207C820`, *is* the second record
> the loop choked on -- it had been reallocated out from under the record array. So `record+8`
> was never given a table because the record was overwritten by unrelated heap allocations.
>
> **The heap-boundary audit closed as a negative.** The recompiler's heap (`0x00F80000-0x04000000`)
> and the contiguous mirror (`0x80000000`) do overlap in principle -- `0x8207C800` mirrors
> `0x0207C800`, which is inside recompiler heap space. But recompiler allocations top out at
> `0x012FCFF0`, so **the cursor never reaches the range**. The overlap is real but latent; the
> double-booking is between two of the *title's* allocators, not ours.
>
> **Two separate work items, not one bug:** supplying a plausible table pointer removes the crash
> but does **not** get into the mission (`DAH_FIXTBL=1`, measured -- the loop simply advances to
> the next overwritten record). The farm stall survives the crash being fixed.
>
> **Reproducibility:** probe bodies are committed in `src/recomp_manual.c`; the 45 call sites live
> in gitignored generated files and are listed in `tools/probe-sites.md`. The submodule gitlink
> points at branch `local-diag-hooks` (AC97 fix + a "DO NOT MERGE" diagnostics commit); open any
> upstream PR from `ac97-rr-deposit-time` @ `04a5ef7` instead.
>
> **Method rule, earned eleven times over:** conclusions from watching an address
> unconditionally, and from reading lifted C, held. Conclusions from naming a
> function a backtrace or crash report pointed at died every single time.

State file for unattended work. **If you are resuming this session, read this
file first, then `git log --oneline -8`, then start at the first phase not
marked done.** Update the Status section as you go; it is the only reliable
handoff.

Goal: get past NEW GAME into the first mission. Not "make it fast", not
"make it correct everywhere" — get a level on screen.

## Ground rules for working alone

These exist so an unattended run cannot do damage or quietly wander off.

1. **Never stop and wait.** Paul is away. If something needs a decision, write
   it under `## Needs Paul` with enough context to answer in one line, pick the
   conservative option, and keep going. Do not use `contact_supervisor`.
2. **Nothing outside the working directory** gets created, edited, moved or
   deleted. Scratch goes in `/var/tmp` only. Never `/tmp` (it is RAM here).
3. **Kill any run that has not produced output in 90 s.** A hung run is a
   result, not a thing to nurse. Record what hung and move on.
4. **Two failed attempts on a hypothesis = park it.** Write what was tried and
   why it failed in `DECOMP_LOG.md`, move to the next phase. Do not find a
   third way unless the first two were badly built.
5. **Commit only verified work**, one step per commit, and say in the message
   how it was verified. Never `git add -A` without checking for `game_files/`.
6. **Submodule edits stay on `posix-port-fixes`.** Generated code under
   `src/recomp/gen/` is untracked — probes there are hand-reverted, not
   `git checkout`'d.
7. **One `dah_recomp` at a time.** Kill before starting.
8. **Search the docs before instrumenting.**
   `grep -ril "<symptom>" third_party/xboxrecomp/docs/` or
   `ctx_search({queries:["..."], source:"xboxrecomp-docs"})`. This rule exists
   because the answer to the current bug is already in the docs.
9. **Do not start the SDL3 GPU port.** It is Phase F and it is a separate
   project. Performance is not the goal here.
10. **Stop cleanly.** Every session ends with the plan file and `DECOMP_LOG.md`
    updated and the tree buildable.

## Where it stands

Menu renders (NEW GAME / LOAD GAME), keyboard works, ~2.3 fps. Selecting NEW
GAME hangs in the D3D fence wait at `sub_001DF2D0`, which spins on PGRAPH
`0x400B10`.

Measured, not guessed:

- `DMA_PUT` advances 786 times, `DMA_GET` tracks it exactly — the walk keeps up.
- Only **3** semaphore releases and **3** `0x0310` latch updates arrive.
- At the hang `DMA_PUT` freezes at `0x00200854` with GET caught up: the title
  blocked, it did not stall upstream.
- `RECOMP_PB_WALK=segment` is worse, not better: 205 flips vs 823 on the same
  boot. Keep `dma`.

Unverified lead: the method histogram shows `0x0308 x1198` and no subchannel-5
methods at all. If this title ends a kick with a different method than the
hard-coded `0x0310`, the latch fires 3 times out of 786.

**Note on the framing:** getting past NEW GAME is probably *not* about save
games. The hang is a GPU fence wait, well before any file I/O. Saving is
downstream, and Phase D only matters once a level loads.

## Phase A — what does a kick end with?

Instrument `nv2a_pb_exec.c`'s dispatcher, temporarily:

- count methods by subchannel, and specifically count subchannel-5 methods;
- for each walked segment, record the last three methods decoded;
- dump the raw last 16 words of the segment that precedes the freeze.

**Exit:** a definite answer to "what method terminates a kickoff in this title,
and does `0x0310` appear at all".

If the answer is "a different method", that is a one-line toolkit fix (match it
too) and Phase B may become unnecessary. Revert the probe either way.

## Phase B — replace the fence wait

The documented fix, from `technical/d3d8ltcg-device-context.md`. Replace, do not
wrap — a `sub_X_gen` wrapper is bypassed by generated callers.

Mechanism: a manual override at the function address, same as the three XInput
overrides in `src/recomp_manual.c`.

Find the outer function first. `sub_001DF2D0` is the inner "how far behind"
wait; `D3D_BlockOnTime` is its caller and is the one to replace. Find it by
grepping the generated code for the caller of `sub_001DF2D0`.

The replacement must, in order:

1. do what the original does first — if the fence is the newest one
   (`== device + 0x2C`), kick off the pushbuffer containing its release;
2. wait on the executor semaphore, **bounded at 250 ms**;
3. return, with the correct `esp` adjustment (XDK functions are stdcall —
   check the `ret N` in the disassembly, and remember the lift's `esp += N` is
   `ret` operand + 4).

Start with the naive version the doc sanctions (`MEM32(dev + 0x30) = dev + 0x2C`,
"GPU always caught up") to prove the address and the calling convention, then
upgrade to the bounded semaphore wait. If the naive version gets us into the
level, that is a legitimate result and the honest version is a follow-up.

**Exit:** NEW GAME stops spinning indefinitely. Either it progresses, or it
fails with a different, nameable error — which is also progress and feeds
Phase C.

## Phase C — next blocker, one at a time

`lessons-learned.md`: *"One crash at a time. Boot the game, hit the first crash,
fix it, repeat."* Expect these, roughly in order of likelihood:

- more fence/semaphore waits in other library functions — same mechanism;
- **file I/O**: level streaming from `D:` (works — the menu already streams)
  then writes to `E:` for saves (Phase D);
- **memory pressure**: the contiguous arena refused 103 MB once. If a level
  allocation fails, that is the arena, not the level;
- **audio**: `DSOUND` stubs are empty. If a level waits on a sound callback,
  that is a real gap, not a cosmetic one;
- asset format decoding — DAH uses its own formats; the reference project has
  partial work here worth consulting before writing a decoder.

Log every blocker in `DECOMP_LOG.md` with the guest address and the evidence,
even the ones fixed the same day.

## Phase D — saves

Only if a level actually loads. Map the guest save path to `saves/` in the
project (create it, gitignore it). Verify by: start new game → reach a checkpoint
or pause menu → save → confirm a file appears → quit → LOAD GAME finds it.

The toolkit's XFILE layer is 107/107 on the POSIX path, so this is likely
mapping, not emulation.

## Phase E — first mission

Definition of done for this plan: **a rendered frame of the level**, captured
with `RECOMP_FB_DUMP`, showing terrain/geometry rather than a black screen or
the menu.

Capture every 5 s for 60 s and look at several, not one. A single frame can be
a fade.

Known gap that will bite here: **analog triggers**. SDL2 exposes the Xbox
triggers as buttons, not axes, so jetpack and PK may not work. That is a real
playability issue but it is not a blocker for reaching the level — note it and
move on.

## Phase F — deferred, do not start unattended

SDL3 GPU renderer port (`references/sdl3-xboxrecomp`, ~5180 lines). Performance
only. Needs its own plan, a branch, and a benchmark scene.

## Baseline correction — read this before trusting any flip count

The 932-flip "menu renders" figure that has been circulating in notes is
**stale**. Measured on the current build, same script, same keys:

| run | flips at stall |
| --- | --- |
| baseline, no latch switch | **358** |
| `RECOMP_FENCE_LATCH=progress` | 358 |
| `RECOMP_FENCE_LATCH=stuck` | 375 |
| baseline, no keys at all | 823 |

So the latch variants are neither a fix nor a regression, and the gap between
358 (with keys) and 823 (without) is simply that pressing Enter walks into the
hang sooner. **Re-measure the baseline in the same session as any experiment**;
comparing against a remembered number produced a false "made it worse" call
here.

## Needs Paul

(empty — add one-line questions here rather than blocking)

###### Menu reached, input verified correct, and the gate is inside the game

After the opaque register write the game boots through the legal splash and renders a fully
animated main menu. Establishing what that cost required re-measuring almost everything, because
three long-standing metrics turned out to be lying.

**Three metrics that were wrong.** Flip count is vblank-paced re-presents, not progress: a run
with 830 flips can be byte-identical for the whole duration. The honest measures are distinct
framebuffer contents and the game's own `XInputGetState` count, which is once per frame. Second,
"~5 fps" was an artifact of mashing the A button every 1.5 s; idle the game runs **1362 frames in
60 s (~23 fps)**. Third, a 40-sample probe cap made the fence semaphore look frozen at ~50 when
uncapped it tracks the game's awaited values up to 1661 -- the second time this session a capped
probe produced a wrong global claim, after the `awk` hex bug.

**What is now verified working.** Every content block opens and reads: `startup\E`, `audio\E`,
`shell\intro`, `shell\main`, including `.dir`, `resident.pkg`, `discard.pkg` and `stream.pkg`,
with full-length reads (`want=65592 got=65592`). The earlier note that the block loader "never
issues the read" was simply wrong. Input is correct end to end: `Z` yields `wButtons=0x1000`,
which is the Xbox A bit (0x1000 A, 0x2000 B, 0x4000 X, 0x8000 Y, 0x0010 Start), with
`dwPacketNumber` incrementing on every change and `ERROR_SUCCESS` returned. Navigation works --
the menu region is byte-identical with no input and changes with D-pad Down. With a clean
`RECOMP_SAVE_DIR` the menu greys out `LOAD GAME` correctly, so it is reading real save state.

**What is left.** A and Start are delivered and not acted on. No `sites\*` block is ever opened,
so the level load is never requested; 5.5 minutes of A presses changes nothing, so this is a
stuck gate, not a slow load. The heavy rendering while A is held is the menu's own scene (5.7 M
triangles, 1.16 billion pixels), not a load -- confirmed by dumping the draw surface directly
with `RECOMP_FB_VA=0x80204000`, which shows the same menu. Two documented leads remain: the BIK
movies open (`logo_thq.bik`, `logo_pan.bik`) while `kernel_bridge.c:3457` states no interrupt is
ever delivered, and the audio path showed voices stuck at `pos=1/31`. Either could park a
"ready" flag with exactly this shape.

**Also fixed here: the NV2A ack thread was burning a core.** Its loop ended in `Sleep(0)`, which
is `sched_yield`, pinning a core at 99.4% -- and the thread it was stealing from was the software
rasteriser the title is waiting on. `Sleep(1)` is invisible to a bit polled millions of times a
second and freed the core. `RECOMP_WAIT_CAP_MS` was added to bound infinite waits and did **not**
fix anything (834 vs 830 flips); it is committed with that negative result because it is the
cheapest way to ask whether a given wait is load-bearing.

**A wrong diagnosis worth recording.** The 28-byte `SaveMeta.xbx` stubs in
`~/.local/share/xboxrecomp/UDATA/` produced a real short read (`want=280 got=26`) and looked like
the cause. Pointing `RECOMP_SAVE_DIR` at an empty directory removed the short read and changed
nothing about the transition. The stubs were a real anomaly and not the blocker. Using an env var
to sidestep them also avoided touching files outside the working directory, which is the right
shape for this kind of test regardless of whether the theory holds.

###### Option 2 landed: the tile spin is gone and the main menu renders

The `/proc/self/mem` register write works. A new helper `xbox_Nv2aRegWriteOpaque()` stores a
register through `/proc/self/mem` so the page never becomes writable, and the two pushbuffer
executor sites that release the fence at `0x400B10` now use it, with the register model as
fallback rather than the primary path.

Verified in the stalled-state mapping check: the PGRAPH page at aperture offset `0x400000` is
**no longer a hole** — only the intentional PFIFO page at `0x800000` remains. The trap holds for
the whole run, which is what the four earlier register-level fixes needed and never had.

**The game now reaches and renders the main menu** — saucer, Earth, logo, and the highlighted
`NEW GAME / LOAD GAME` panel — where before it could not get past the legal splash. Flip count
is coincidentally similar (~366); what changed is where the time goes.

**The blocker moved, and it is one the toolkit already documents.** The watchdog now reports a
different picture entirely:

```
[WATCHDOG] no exit after 20s; guest esp=0x00F7FC8C
  regs: eax=C0000001 ecx=FFFFFFFF edx=001E8A2C ebx=00000010 esi=001EA73C edi=FE000128
  recent ICALL targets: FE000128 (repeated)
```

and the main thread's stack is `bridge_KeWaitForSingleObject` ← `kernel_thunk_dispatch` ←
**`D3D_BlockOnTime`**. That is the fence wait — the one `technical/d3d8ltcg-device-context.md`
says is meant to be **replaced, not wrapped**, and bounded at 250 ms. It is a different bug from
the tile poll, in a different layer, with a documented remedy, and it is now the front.

Worth naming the pattern, because it took most of a session to see: the tile poll was never going
to be fixed by any handler-side change while the page holding it was writable, and the page was
writable because a *different* register on it had to be written by a helper that opens pages.
Two unrelated-looking requirements, one 4 KB page, and every fix that respected the second
requirement silently defeated the first.

###### The watchdog named it in one run, and the table row it predicted does not work

Following the new rule, `RECOMP_WATCHDOG_SECS=20` produced in a single run what ~50 retractions
had not:

```
[WATCHDOG] no exit after 20s; guest esp=0x00F7F94C
  regs: eax=00204001 ecx=00000A00 edx=FD100240 ebx=00EA0000 esi=FD000000
  NV2A USER  PUT=001F69D8 GET=001F69D8
```

`edx` is the polled address, `eax` the value in play, and `PUT == GET` says the pushbuffer is
already fully consumed — so the executor is not behind, which was the assumption behind several
earlier wrong turns.

The lifted code at `loc_001E1F18`–`loc_001E1F4D` gives the exact exit condition: the driver
writes shadow copies to `PFB+0x100244`/`+0x100248` and `PGRAPH+0x400904`/`+0x400908`, kicks
through `sub_001E4B8C`, then does `cmp eax, MEM32(ecx)` with `eax = 0` and `ecx` pointing at
`0xFD400900`, which holds `0x00204001`. Not equal → `goto loc_001E1F10` → **which kicks again
before comparing.**

That last detail is why the table fix fails. An `NV2A_ACK[]` row was added for `0x400900` with
mask `0xFFFFFFFF` — the sanctioned mechanism, active and reported (`busy-bit ack: 7 register(s)
acknowledged`) — and the stall was unchanged at 367 flips. **An asynchronous clearer cannot win a
race against a writer that rewrites the value microseconds before it reads it.** The interrupt
rows above it work because those bits are written once and then polled; this one is rewritten
every iteration. The row was reverted rather than committed with a comment claiming it was the
fix.

So the write must not land at all. Trapping the page is not available: the PFIFO semaphore
`0x400B10` lives in the same page, and both `xbox_Nv2aRegWrite` and `xbox_Nv2aRegCommitWrite`
materialise that page by mapping it read-write — which is also why the init-time trap never
survived the first fence release. Two ways out:

1. **Executor writes `0x400B10` through the model only** (`nv2a_reg_model_write`), never touching
   the aperture, so the page can stay `PROT_READ`. Risk: the guest's fence wait reads `0x400B10`
   from the aperture, so a model-only write may leave that read stale.
2. **Executor writes `0x400B10` through `/proc/self/mem`** — the pattern already used for the
   AC97 store race earlier in this session. The page stays read-only, the model still gets the
   value, and the tile kick faults into the handler, which advances `Rip` without storing, so the
   polled word keeps its zero and the loop exits.

Option 2 is recommended: a proven mechanism in this codebase rather than a new assumption about
what the guest reads.

**Separately, a documentation bug of my own making:** every section heading written this session
was overwritten by the next insertion, because each edit replaced the previous heading line
instead of inserting above it. The bodies survived; the headings did not. All sixteen were
restored in this commit. The lesson is mechanical, not intellectual: to insert above a heading,
anchor on the heading and re-emit it, or anchor on the first line of the body below it.

###### Retracting the timing window: the sampling compared against the wrong page

The claim that the relaxation happens "between 16 s and 40 s" was built on half-second samples of
the PGRAPH page's protection. Those samples were wrong. The filter was:

```awk
if (lo == A + 4194304) print $2        # A is the string "0x7f..."
```

`lo` is converted with `strtonum`, but `A + 4194304` is arithmetic on a string that begins `0x`,
which awk converts with `strtod` — yielding **0**, not the aperture base. So the comparison was
`lo == 4194304`, matching an unrelated low-address file mapping in the binary itself, which is
indeed `r--p`. The samples were consistent and meaningless: they reported the protection of a
page that had nothing to do with NV2A.

Two independent results now point the other way. With breakpoints attached at 2 s on `mprotect`,
`__mprotect`, `mmap` and `mmap64`, all conditioned on the aperture range, **nothing fired in a
70-second window** — and the earlier direct `mmap` hit that named `xbox_Nv2aRegCommitWrite` came
from a run attached at 5 s. The straightforward reading is that the page is relaxed **within the
first two seconds**, during early boot, and every later sample was simply observing an already
relaxed page. That is consistent with the executor's first fence release happening early, and it
means the timing bracket in the previous section should not be trusted at all.

It also means the switch to `xbox_Nv2aRegWrite` may well have removed the relaxation source —
the run that still showed `rw-p` at 40 s used a filter with the same class of hex-conversion
bug in the offset arithmetic, so it needs to be re-measured before concluding anything.

Next step, with the arithmetic fixed: compare `strtonum("0x" hex)` on both sides, or use the
already-working `hi > a && lo < a + size` form that produced the correct hole listing. Re-measure
the PGRAPH page at 40 s in the current build. If it is `r--p`, the fix worked and the stall's
persistence is a separate question to re-approach from the backtrace; if it is `rw-p`, attach
before one second and catch the caller while it is still early.


###### Caught: the pushbuffer executor's fence write maps a writable page over the tile page

A conditional breakpoint on `mmap` inside the aperture fired, and the backtrace named the culprit
outright:

```
dst=0x7f69e1000000 len=0x1000 prot=3        <- PROT_READ|PROT_WRITE, MAP_FIXED over the aperture
  xbox_Nv2aRegCommitWrite (offset=4197136, ...)   <- 0x400B10
  nv2a_pb_exec_method (subch=5, method=784, ...)
  exec_word (subch=5, method=0x310, param=66047837)
  pb_consume → nv2a_pb_scan → nv2a_ack_thread
```

**The pushbuffer executor writes the semaphore/fence register `NV_PGRAPH_OFFSET` `0x400B10`
through `xbox_Nv2aRegCommitWrite`, and that function `mmap`s a writable page over the range to
materialise it.** `0x400B10` and the polled `0x400900` are in the same 4 KB page, so every fence
release replaces that page's mapping with a read-write anonymous one — which is exactly the
one-page `rw-p` hole, appearing 16–40 s in when the first release happens, and exactly why:

- trapping the page at init did not survive contact with the first fence release;
- the guest's tile writes stopped faulting and started landing unobserved;
- the write handler's value stopped mattering, because the handler was no longer in the path;
- and, per the hazard documented for this function, the same `mmap` **zeroes every other
  register on that page** — so the tile registers are not merely untrapped, they are wiped.

This is the fourth distinct mechanism proposed for this stall and the first one observed rather
than inferred, and it is a genuine toolkit bug rather than a missing emulation: a helper that
materialises a register page by mapping over it is fine for a page it owns and destructive for a
page shared with registers the title polls.

The fix is the one already established earlier in this session: **hot paths must use
`xbox_Nv2aRegWrite`, which commits once and then stores directly, instead of
`xbox_Nv2aRegCommitWrite`, which re-maps on every call.** The two call sites are
`nv2a_pb_exec.c:4218` and `:4329`, both writing `0x400B10`. The second is wrapped in a
`if (!CommitWrite(...))` fallback, so the replacement has to preserve that boolean contract or
be paired with the existing `nv2a_reg_model_write` fallback.

Next step: switch both sites to the non-mapping write, confirm the PGRAPH page stays `r--p`
through a stalled-state run, and only then re-test the new-game state — the trap holding is the
precondition for anything register-level mattering at all.


###### Timing brackets the relaxation, and it is not an `mprotect`

Three measurements, all clean:

- sampling the PGRAPH page's protection every half-second from 0.5 s to 5.5 s: **`r--p`
  throughout**;
- continuing that from 5 s to 16 s: **`r--p` throughout**;
- the earlier stalled-state sample at 40 s: **`rw-p`**.

So the relaxation happens somewhere between about 16 s and 40 s — not at startup, not during
initialisation. That also means the gdb run that attached at 18 s and waited 45 s was correctly
positioned in time, and **its conditional breakpoint on `mprotect` never fired** despite the page
ending up writable.

Those two facts together rule out `mprotect` as the mechanism. The remaining way to change a
mapping's protection without calling `mprotect` is **`mmap` with `MAP_FIXED` over the range**,
which replaces the mapping outright — and a stray fixed mapping of one page would produce
exactly the one-page hole observed, at exactly the offset where a component with its own idea of
where a buffer lives might place one.

Next step: same gdb recipe, breakpoint on `mmap` conditioned on `dst` falling inside the
aperture, attached early enough to cover the 16–40 s window. If that fires, the caller is the
bug and the fix is to stop that component mapping over NV2A registers. If neither `mprotect` nor
`mmap` fires, the protection change is coming from outside the process's own calls — a second
mapping aliasing the same guest range, which would need to be found by comparing the hole's
`/proc/self/maps` inode and offset against the aperture's.


###### The relaxer is not the NV2A fallback either — it lives outside the GPU hook

With the PGRAPH page trapped at init and genuinely faulting, the relax log at
`nv2a_mmio_hook.c:487` was re-added and run. **It printed nothing** — while `/proc/self/maps`
in the same configuration still showed the page `rw-p` at 40 s. The probe was reverted.

So the sequence is now pinned between two solid observations:

- the page really is read-only after `nv2a_hook_init` and really faults — two tile faults were
  observed with `prev=0`;
- the page is writable later in the same run;
- **the NV2A hook's own fallback is not what makes it writable**, in either configuration.

That means some other component calls `mprotect` on this page. The toolkit has several
facilities that manipulate page protection for their own purposes — the AC97 page, the
watchpoint pages, and the generic path in `xbox_memory_layout.c` — and one of them is
computing a host address that lands on the PGRAPH page when it should not, or is deliberately
relaxing a range that overlaps the aperture.

This is now a question with a definitive, cheap answer: attach with gdb partway through the run,
set a breakpoint on `mprotect`, and read the backtrace when the target address is the PGRAPH
page. gdb attach works on this process — established earlier in the session — and the relaxation
happens well after startup, so there is no race with process creation.

Next step: run to ~20 s, attach, `break mprotect`, `continue`, and condition the break on the
address falling inside the aperture. The caller named there is the bug, and the fix is to stop
that component touching NV2A register pages.


###### The two-mapping theory is dead, and the real reason trapping changed nothing

The comparison came back **identical**:

```
[NV2A] register aperture write-trapped: 0x7fbdd4e00000 (16 MB)
[HOST] XBOX_PTR(0xFD400900)=0x7fbdd5200900      <- base + 0x400900, exactly
```

So the guest and the handler address the same host memory. The dual-mapping hypothesis from the
previous section is dead, and with it the last excuse for the string of no-ops.

The next check produced the actual answer. **With the init-time trap in place, the PGRAPH page
is `rw-p` again at t=40 s:**

```
7fde99e00000-7fde99e01000 rw-p off=0x400000     <- PGRAPH, despite the init trap
7fde9a200000-7fde9a201000 rw-p off=0x800000     <- PFIFO (intentional)
```

**The init trap does not hold.** Something relaxes the page later in the run, and from that
moment the tile kick lands without faulting — which is why trapping at init changed nothing
observable, why the two faults that did arrive showed `prev=0`, and why zeroing inside the write
handler was irrelevant: after the relaxation the handler is no longer in the loop at all.

This is the first finding in several turns that explains the no-ops instead of adding another
one, and it is an observation rather than a theory.

Next step: re-add the relax log at `nv2a_mmio_hook.c:487` — unreachable when the page was
already writable, now reachable because the page genuinely faults at first — and see whether
the fallback is the relaxer. If it is, the fix is the guard noted earlier: the fallback must
never relax an NV2A register page, and must decode instead. If it is not the fallback, then
`/proc/self/maps` timing shows when the change happens and a breakpoint on `mprotect` will name
the caller outright.


###### The coordinate space is right, the poll is still binding, and that leaves one live hypothesis

Two checks, both negative for the theories still standing:

**Backtrace after trapping PGRAPH** — main thread unchanged: `sub_001E1E86` ←
`D3D_SetTileNoWait` ← `CDevice_InitializeFrameBuffers` ← `D3DDevice_Reset`. So the poll really
is the binding constraint; it was not a downstream symptom.

**Coordinate space** — `nv2a_hook_handle_mmio` computes
`mmio_offset = fault_xbox_va - NV2A_MMIO_BASE`, which for this fault is exactly `0x400900`, and
passes that to `decode_and_handle`. So the block-relative-address theory is dead: the address
reaching the write path *is* the aperture offset, and the zeroing check was written in the right
space after all.

Which leaves the facts irreconcilable in one specific way. The handler sees the write, the
offset it receives is correct, zeroing the value there does not change what the guest reads,
and the value is nonetheless present in memory when the guest reads it. The only way all four
can hold is if **the guest's store and the guest's load are not going through the same host
mapping as the handler.**

That is checkable and would explain everything else in this chain, including why trapping the
aperture page changed nothing observable: the guest accesses `0xFD400900` through the generic
Xbox memory window (`XBOX_PTR` / `g_xbox_mem_offset`), while the NV2A hook maps its own
aperture at `0xFD000000` (`g_nv2a_memory`). If those are two distinct host mappings covering the
same guest range, then the handler services faults on one while the lifted code reads and writes
the other — and every register-level fix made from either side is guaranteed inert, which is
precisely what four consecutive no-ops looked like.

Next step, and it is a comparison rather than a theory: print the host address the guest uses
for `0xFD400900` — `XBOX_PTR(0xFD400900)` — and compare it against the aperture base reported
at startup plus `0x400900`. Identical addresses kill the hypothesis; different addresses end
this line of investigation with the actual root cause in hand, and the fix becomes making the
two views agree.


###### The handler does see the tile write — twice, and then the poll runs forever

A log line inside the NV2A VEH, filtered to `va == 0xFD400900`, printed exactly twice in a
50 s run:

```
[NV2A] TILE FAULT va=0xFD400900 host=0x7f8ea1c00900 prev=0x00000000
[NV2A] TILE FAULT va=0xFD400900 host=0x7f8ea1c00900 prev=0x00000000
```

Three things follow, and together they end several of the hypotheses still standing:

- **the write does trap and does reach `nv2a_hook_handle_mmio`** — so the guest's view of
  `0xFD400000` *is* the aperture mapping, and the address arithmetic is fine;
- **`prev` is zero at fault time**, confirming the page is genuinely read-only now and the
  value is not already sitting there;
- **only two faults in 50 s.** The driver posts the tile kick twice and then polls forever.
  This is not a write storm and never was; the enormous traffic seen earlier belongs to other
  addresses.

So the value the poll observes is written by whatever `nv2a_hook_handle_mmio` does after
accepting the store — and yet zeroing the value inside `nv2a_mmio_write` did not change what
the guest reads. Those two facts can only both be true if **the accepted store does not go
through `nv2a_mmio_write`**, or goes through it with an address that is not the aperture offset
`0x400900` (for example block-relative, since `nv2a_mmio_write` dispatches through a block
table that subtracts each block's base). That second possibility would mean the earlier
zeroing checks were comparing against the wrong coordinate space entirely.

Next step, and it is the same one-line shape: log inside `nv2a_hook_handle_mmio` for this
offset, printing the address it passes onward and the value, plus which branch takes it. If
the address is block-relative — `0x900` rather than `0x400900` — then every register-addressed
fix attempted in this chain was written in the wrong space, and the correct comparison is
against the block-relative offset.


###### Third no-op: the write handler is not the writer either

With the PGRAPH page trapped, the zeroing fix in `nv2a_mmio_write` was re-applied — the
version that had been inert when the page was writable, retested now that writes fault. **Still
no effect:** 365 flips, same stall. Reverted.

Combined with the log evidence from the same run, the picture is now a set of negatives that
all point one way:

- no `[NV2A] unhandled write` lines — the fallback at line 487 is not reached;
- no relax lines — nothing is opening the page during the run;
- zeroing inside `nv2a_mmio_write` does not change what the guest reads.

**So the value the driver polls is not produced by the write handler, and not produced by the
fallback.** Whatever puts `0x00204001` into that address is a third path this investigation has
not identified, and the assumption that the register file `nv2a_mmio_write` updates is the same
memory the guest polls is now the assumption most likely to be false — the toolkit keeps its
model state in its own structures, and the aperture may be a separate mapping that only the
hardware-style store touches.

This is the point to stop theorising about paths and observe one directly. Next step: a single
log line inside the NV2A VEH, printed only for writes whose offset is `0x400900`, reporting the
value and whether the handler accepted it. If the handler never sees those writes, the store
bypasses the trap entirely — which would mean the guest's view of `0xFD400000` is not the
aperture mapping at all, and the address arithmetic that connects them is the thing to audit.
If it does see them, then the register file and the polled memory are distinct and the fix is to
make the handler store into the polled memory.

Either way the answer is one log line away, and guessing has now failed four times in a row
against this register.


With the PGRAPH page now write-trapped, the probe was re-run. **The compared pair is
unchanged:** `want=0x00000000`, `ptr=0xFD400900`, `got=0x00204001`, forever.

That is informative rather than merely frustrating. If the page is read-only and the write
still ends up in memory, the write is not being serviced by the decoder's handled cases — it
is going through the fallback at `nv2a_mmio_hook.c:487`, which relaxes the page and lets the
real instruction execute. The value then lands, and the poll is doomed exactly as before.

It also explains the earlier "the fallback never fires" result. That measurement was taken
while the PGRAPH page was already writable, so writes there never faulted and the fallback had
nothing to do. The fallback was not ruled out; it was unreachable at that moment. Another
instance of the standing lesson that an empty result is a fact about the conditions of the
query.

So the two candidate readings from the previous section collapse into the first one: trapping
without clearing is a different wrong. The concrete gap is now narrow and identifiable —
**there is a store instruction writing the tile kick that the decoder cannot classify**, and
the fallback is papering over it, as it did for the group-1 immediates earlier in the session.

Next step, and it is one log line: at `nv2a_mmio_hook.c:487`, print the faulting instruction
bytes alongside the page. That names the opcode, and the fix is to teach the decoder that
opcode — the same fix that worked once already — rather than letting the fallback keep
relaxing a register page it should never touch. As a guard, the fallback should refuse to
relax NV2A register pages at all and report instead.


###### The PGRAPH page can be trapped — and trapping it does not fix the stall either

Re-asserting read-only on the PGRAPH page at the end of `nv2a_hook_init` works: the log now
reports `[NV2A] PGRAPH page write-trapped`, and the protection does hold through the run.

**The stall is unchanged: 363 flips, then nothing.**

So the writable PGRAPH page was real — it is writable from init, it is now trapped, and that
was verifiable progress on the mechanism — but it was not what blocks the game. Two readings
of that, and they are not distinguishable from this measurement alone:

1. With the page trapped, tile writes no longer land in the backing store at all, so the poll
   may now be reading a different stale value than before. The toolkit comment spells out
   exactly this requirement: "a register READ returns whatever the backing store holds, not a
   value the model computed. A title that sets a bit and polls until the GPU clears it only
   completes if the write handler also lands the cleared value in that store." Trapping
   without clearing is a different wrong, not the right answer.
2. Or the poll on `0xFD400900` was never the binding constraint, and the four turns spent on
   it were aimed at a symptom — which would not be the first time this session a measured
   looking blocker turned out to be downstream.

The change is kept: a trapped PGRAPH page is correct on its own terms and matches how every
other NV2A register is handled, even though it did not move the game forward.

Next step is the measurement that distinguishes the two, and it is the same probe as before:
re-print the compared pair at the poll. If it now reads `want=0 got=0` and the game is still
stuck, the poll is satisfied and the blocker is elsewhere — go find it fresh rather than
continuing to push on this register. If it still reads `got=0x00204001`, then the write handler
must land the cleared value, which the toolkit comment explicitly identifies as the required
shape.


###### Fourth correction: the writable page is the PGRAPH page, and the toolkit's PFIFO page is the other one

The constants settle it:

```
src/nv2a/nv2a_mmio_hook.c:13    #define NV2A_MMIO_BASE      0xFD000000u
src/kernel/xbox_memory_layout.c:501  #define NV2A_USER_DMA_PUT  0x800040u
```

`DMA_PUT` at `0x800040` means the toolkit's PFIFO user map really is at aperture offset
`0x800000` — guest `0xFD800000`. So the `+0x800000` in `nv2a_hook_init` is correct, and the
previous section's guess that `0xFD400000` was the PFIFO user page is wrong.

**What `0xFD400000` actually is: the PGRAPH page.** `NV_PGRAPH` sits at offset `0x400000` in
the NV2A MMIO space, so `0xFD400900` and `0xFD400910` — tile begin and tile status — are
inside it, and the earlier reading of those addresses as PGRAPH registers was right after all.

Put the two facts together and the whole picture closes:

- the PGRAPH page is writable **from initialization**, not opened later;
- so writes to tile registers land directly in memory and **never trap**;
- reads see whatever the driver wrote, because nothing clears it;
- therefore every handler-side fix attempted in the last several turns was inert for a reason
  that has nothing to do with read-versus-write paths — the handler is simply never invoked for
  this page.

That is a coherent account of every measurement in this chain, and it makes the fix concrete:
**stop the PGRAPH page from being writable at init**, so tile-register writes trap and reach
the handler, which can then accept the request and store the idle value the driver polls for.
The toolkit already knows how to do exactly this for the rest of the aperture; the question is
only why PGRAPH is exempt and whether that exemption is deliberate or an oversight.

Next step: find what maps or protects the PGRAPH page writable during `nv2a_hook_init` —
search for `0x400000` and for any second `mmap` over the aperture — and check whether the
exemption has a comment justifying it, the way the PFIFO page does.


###### Decisive: both writable holes are present from initialization

Captured the aperture's non-read-only pages twice in one run — at t=3 s and again at t=40 s
in the stalled state. **Identical:**

```
aperture = 0x7f2efd800000
EARLY t=3s:     ...c00000-...c01000 rw-p  off=0x400000   (guest 0xFD400000)
                ...000000-...001000 rw-p  off=0x800000   (guest 0xFD800000)
STALLED t=40s:  same two pages, same offsets, same protection
```

**So nothing opens the hole later — it is there from setup.** The mapping-order hypothesis is
the surviving one, and the "break on `mprotect` and catch the caller" branch is unnecessary.

That also makes the toolkit's own PFIFO exception suspect, because the offsets do not line up.
`nv2a_hook_init` computes the exception page as `NV2A_MMIO_BASE + 0x800000`, and the comment
says that page is the PFIFO `DMA_PUT`/`GET` pair. But on Xbox the PFIFO user map is at
`0xFD400000` — which is aperture offset `0x400000`, the *other* hole, the one that contains
the polled `0xFD400900`. Either the `+0x800000` constant is wrong for this memory layout, or
the two holes are two different exceptions and the `0x400000` one is created somewhere not yet
found.

This matters directly: if `0xFD400000` is the PFIFO user page, then the register being polled
is not a PGRAPH tile register at all but a PFIFO user-map slot, and the poll is a pushbuffer
handshake — which would tie this blocker back to the same pushbuffer acknowledgement family as
the `DAH_RAM_ACK` fix that unblocked the boot stall.

Next step: read `nv2a_hook_init` end to end to find what leaves `0xFD400000` writable, and
check the toolkit's `NV2A_MMIO_BASE` / `NV2A_USER_BASE` constants against `0xFD400000`. Then
re-derive what the driver expects to read back from that slot, instead of guessing a register
identity from the address again.


###### Third attribution also dead: the fallback never fires

A log line was added at `nv2a_mmio_hook.c:487`, printing the page before it is relaxed, built
and run for 50 s in the stalled new-game state. **It printed nothing.** The only NV2A mapping
line present was the expected

```
[NV2A] register aperture write-trapped: 0x7f40b6e00000 (16 MB)
```

so the decoder fallback is not what makes the tile page writable. The probe was reverted.

That leaves the writable page at aperture offset `0x400000` with **no identified writer of its
protection**, and three candidate explanations eliminated:

- the PFIFO exception at line 569 — that page is at `0x800000`, not `0x400000`;
- the decoder fallback at line 487 — never executes;
- some other `mprotect` in the toolkit — the grep found only AC97 pages, watchpoint pages,
  and `xbox_memory_layout.c:955`, none of which is described as touching the NV2A tile page.

The obvious remaining possibility, and the one to check first because it requires no new
instrumentation: **the page may never have been read-only.** The aperture is mapped and then
mprotected read-only as one 16 MB range, but if something maps or re-maps a sub-range
writable during initialisation — or if the read-only mprotect is applied before that
sub-range is established — the hole would exist from the start rather than being opened later.

Next step, cheap and decisive: capture `/proc/self/maps` for the aperture **immediately after
startup** and compare with the stalled-state capture. If the `0x400000` hole is already there
before any guest code runs, it is a mapping-order issue in initialisation and the fix is to
re-assert read-only after setup. If it is absent early and appears later, set a breakpoint on
`mprotect` and catch the caller red-handed.


###### Correction: the writable page is deliberate, not a fallback accident

The code at `nv2a_mmio_hook.c:558-575` explains one of the two writable pages, and it is not
the one the poll lives on:

```c
void *pfifo_user = (void *)((uintptr_t)NV2A_MMIO_BASE + 0x800000u + g_mem_offset);
mprotect(pfifo_user, 0x1000, PROT_READ | PROT_WRITE);
```

with a comment that is unusually explicit about why — trapping the PFIFO `DMA_PUT`/`GET` pair
"leaves the value out of RAM, so the ack thread reads 0, never scans a pushbuffer, and the
title spins waiting for a GPU that was never told the work existed," and trapping it took a
boot log from `PUT=0x80D280` to `PUT=0`, "strictly worse."

**That page is at offset `0x800000`. The polled register `0xFD400900` is in the page at
offset `0x400000`.** So the deliberate exception does not cover the page in question, and the
previous section's conclusion — that the writable tile page is by design — is wrong again.

The remaining candidate is the one named first: `nv2a_mmio_hook.c:487`, the per-page fallback
that relaxes protection when the decoder cannot classify an instruction. That is consistent
with everything else: some write to the tile page could not be decoded, the fallback made the
page writable, and from then on the tile kick lands in RAM unseen by any handler.

The honest summary of the last three sections: the observation — the tile page is writable and
therefore unobservable — is solid and measured. The cause has been attributed twice and got
wrong twice, and the third attribution is the one the code actually supports but has not yet
been confirmed.

Next step, and it is a one-line confirmation rather than another fix: add a log line at
`nv2a_mmio_hook.c:487` printing the page being relaxed, then check whether the reported page
is the one at aperture offset `0x400000`. If it is, the fix is to teach the decoder that
instruction instead of relaxing the page — which this session already did once for group-1
immediates and can repeat.


The previous section attributed the `rw-p` page to the decoder fallback relaxing protection.
Grepping every `mprotect` in the toolkit shows that is wrong. The relevant one is explicit:

```
nv2a/nv2a_mmio_hook.c:547   mprotect(ap, 0x01000000, PROT_READ)          <- whole aperture
nv2a/nv2a_mmio_hook.c:569   mprotect(pfifo_user, 0x1000, PROT_READ | PROT_WRITE)
```

The toolkit maps the aperture read-only and then **intentionally** makes one page writable —
the PFIFO user page. That page is at aperture offset `0x400000`, i.e. guest `0xFD400000`,
which is exactly the page the `/proc/self/maps` check found writable, and the page that
contains the polled address `0xFD400900`.

So the observation was right and the cause was misassigned. This is not a lost trap; it is
the NV2A **PFIFO user map**, which on real hardware is directly accessible by design — the
driver reads and writes it without trapping, because that is how the Xbox pushbuffer
interface works. The second writable page at offset `0x800000` is presumably the same kind of
exception.

That changes what the fix has to be. Making the page read-only again would break the
pushbuffer interface the driver legitimately uses. Instead, whatever the driver writes into
this page as a request must be **interpreted and acknowledged in place** — the same shape as
`NV2A_ACK[]`, but on the PFIFO user page rather than a trapped register. The poll waiting for
zero is waiting for an acknowledgement that nothing currently writes back.

Next step: read the code around `nv2a_mmio_hook.c:569` to see what the toolkit already models
for the PFIFO user page, and determine which offset within it the driver polls and what should
write it. This is now a well-scoped question about one page with an intentional mapping,
rather than a missing trap.


###### Confirmed: the trap on the tile-register page has been removed

`/proc/self/maps` while the game was stalled, around the 16 MB aperture at
`0x7f47c1e00000`:

```
7f47c1e00000-7f47c2200000 r--p     <- aperture offset 0x000000-0x3fffff
7f47c2200000-7f47c2201000 rw-p     <- aperture offset 0x400000  ** the tile page **
7f47c2201000-7f47c2600000 r--p
7f47c2600000-7f47c2601000 rw-p     <- aperture offset 0x800000
7f47c2601000-7f47c2e00000 r--p
```

The aperture is read-only as designed, **except for two one-page holes**. The first sits at
aperture offset `0x400000`, which is guest address `0xFD400000` — and the polled register
`0xFD400900` lives inside that page.

**So the hypothesis is confirmed rather than guessed: the write trap on the tile-register
page is gone.** Something mprotected it writable earlier in the run — the decoder fallback is
the obvious candidate, and this session already documented that the fallback permanently
disables trapping for a page. From that moment on, every write to `0x400900` lands in memory
silently, the handler never sees it, and no handler-side change can influence what the driver
polls. That is exactly why both attempted fixes were no-ops, and it is the first explanation
in this chain that accounts for all the measurements at once.

The fix is therefore not about emulating a register at all: **it is to keep the register page
read-only.** Either the fallback must refuse to relax protection on the NV2A register page —
decoding the offending instruction instead, as it now can for group-1 immediates — or
protection must be restored after the instruction is emulated. Until that is true, the write
path is unobservable and every register-level fix is guaranteed to be inert.

Next step: find the code path that relaxed this page — instrument `mprotect` calls on the
aperture range, or grep the toolkit for `mprotect` on the NV2A region — and make the register
page exempt from the relax-the-fallback behaviour.


###### Second failed fix: zeroing in the write handler also changed nothing

Storing idle into the register file when `0x400900` is written — the write-side version of
the previous attempt, on the theory that guest reads see the backing store — was implemented,
built and measured. **Still no effect:** 363 flips, same stall. Reverted.

Two failed fixes now point at one conclusion, and it is about the write path rather than the
read path:

**the store that put `0x00204001` into aperture memory probably never went through
`nv2a_mmio_write` at all.** This session already established that the MMIO decoder's fallback
mprotects the faulting page read-write and lets the real instruction re-execute — which both
lands the value in memory directly *and* permanently disables the write trap for that page.
The group-1 immediate fix from earlier in the session made several read-modify-write forms go
through the handler, but any instruction the decoder still cannot classify falls through to
that fallback.

If that is what happens here, then: the first write to the page containing `0x400900`
disables trapping for the whole page, every later write — including the tile kick — lands in
memory unseen, and no handler-side change can observe or correct it. That would also explain
why the histogram showed enormous write traffic to offsets no guest code was found writing
to: those counts may be memory traffic the trap never actually mediated.

Next step, and it is a check rather than a fix: at the moment of the poll, read
`/proc/self/maps` for the aperture page containing `0xFD400900` and report its protection.
If it reads `rw-p` instead of `r--p`, the trap is gone, the write path is unobservable, and
the fix has to be restoring or maintaining read-only protection on the register page — not
emulating individual writes.


The `0x400900` idle read was implemented in `nv2a_mmio_read` exactly as planned, built, and
measured in the new-game state. **It changed nothing:** 365 flips, two threads still pinned
at ~100 ticks per 8 s, and the main thread's backtrace unchanged — `sub_001E1E86` ←
`D3D_SetTileNoWait` ← `D3DDevice_Reset`. The change was reverted.

The reason is structural and it unifies two otherwise puzzling results from this session:

**the register aperture is a memory mapping, and guest reads of it are ordinary loads.**
The page is `PROT_READ`, so writes trap and reach the handler — but reads succeed directly
against host memory and **never call `nv2a_mmio_read` at all**. Any value the handler
"returns" is invisible to a guest poll. The value the guest sees is whatever sits in the
aperture memory, which is the echoed kick the write path stored there.

That is why the earlier `0x400910` change also appeared to do nothing. It was not a wrong
answer; it was an answer on a path the guest never takes. Two measurements in this session
now have the same explanation instead of two separate ones.

The correct fix is therefore on the **write** side, which is the only side that traps: when a
write to a self-clearing register such as `0x400900` is serviced — the tile request accepted
— the aperture memory at that offset must be written back to zero, so a subsequent guest poll
reads idle. Same truth basis as before; different mechanism. The toolkit already writes into
aperture memory from the write path, so this is a store after acceptance, not new machinery.

Next step: in the write handler for `0x400900`, after accepting the tile request, store zero
back into the aperture at that offset, then re-measure in the new-game state.


###### The failing comparison, measured: it wants zero and reads back the kick

Probe at the first loop condition, printing the expected value, the polled pointer and the
value read:

```
[POLL] want=0x00000000 ptr=0xFD400900 got=0x00000000
[POLL] want=0x00000000 ptr=0xFD400910 got=0x00000000
[POLL] want=0x00000000 ptr=0xFD400900 got=0x00204001
[POLL] want=0x00000000 ptr=0xFD400900 got=0x00204001
[POLL] want=0x00000000 ptr=0xFD400900 got=0x00204001
```

**The comparison demands zero and the register answers `0x00204001` — the driver's own kick
value, echoed back by the generic register file and never cleared.** That is precisely the
bug the existing `0x400910` case documents, one register over: the title programs a tile
operation, then polls the register to see it return to idle, and the emulator hands back the
programming instead of the completion.

It also explains why the earlier "tile status reads idle" change did nothing: it covered
`0x400910`, and this poll is on `0x400900`.

The fix is therefore the same one-line shape already in `nv2a_core.c`, on the same honesty
basis already written down there — there is no tile engine to be busy, a tile request is
satisfied when accepted, so idle is the truthful read, not a shortcut. Unlike the speculative
version of this idea from several sections ago, it is now backed by the actual compared pair.

One loose end to keep honest: the aperture is mapped read-only, so **reads do not trap** —
which means the earlier histogram of `0xFD100240`/`244`/`248` was counting writes, yet no
guest store to `0x100240` was ever found. Either the trace includes reads after all, or those
writes come from a path not yet identified. That contradiction is unresolved and should be
checked rather than assumed away.

Next step: add `0x400900` to the idle-returning reads in `nv2a_core.c`, then re-test in the
new-game state — the state that matters, not a plain boot.


###### Which of the three is the blocker: `0x100240`, the one nothing writes

Searching the generated code for the three offsets finds exactly four sites, all inside
`sub_001E1E86` itself:

```
28617:  MEM32(eax + 0x100244) = edx;     <- driver writes its own shadow
28618:  MEM32(eax + 0x100248) = ecx;     <- driver writes its own shadow
28660:  eax = MEM32(ecx + 0x100248);     <- comparison 2
28668:  ecx = MEM32(eax + 0x100244);     <- comparison 3
```

That resolves the asymmetry in the histogram. `0x100244` and `0x100248` are written by the
driver as its own bookkeeping and read back by the comparisons — the driver is the producer
and consumer for those two, which is why they read zero and compared equal.

**`0x100240` has no writer anywhere in the image.** It is polled at the first loop condition —
the one that compares a dereferenced pointer value against `MEM32(ecx)` with `ecx` pointing
into this block — and since no guest code ever stores to it, it holds whatever the aperture
starts with, which the probe measured as zero. A poll on a word nothing can change is an
unbounded wait by construction.

So the missing producer is specifically the dword at aperture offset `0x100240`, and the
emulation is the only party that can write it: on hardware this is the GPU's progress marker
for the work the driver just submitted, and the pushbuffer executor is what actually consumes
that work. Advancing it when work is consumed is true for the same reason `0x400910` returning
idle is true and for the same reason `NV2A_ACK[]` and `DAH_RAM_ACK` are honest.

Next step: confirm the semantics before writing — determine what value the comparison expects
by printing the compared pair at the first loop condition once. If the expectation is "equals
the value the driver just submitted", the executor can publish exactly that on completion.
Then implement it in the executor, not as a constant.


Histogram of trapped aperture accesses in the stalled new-game state:

```
3135725  0xFD100244
3135725  0xFD100240
3135724  0xFD100248
     870  0xFD100410
     768  0xFD6813C9
      42  0xFD400754
      42  0xFD400750
      11  0xFD003220
```

Three addresses dominate by a factor of nearly four thousand, and they are **three
consecutive dwords**: `0xFD100240`, `0xFD100244`, `0xFD100248`. Each is touched about 3.13
million times in 45 seconds — roughly 70,000 polls per second, which matches the profile
showing 79% of time in fault servicing and the entry counter showing fewer than 200 entries.

This is the spin, and it is the same block the earlier TILE probe looked at — but that probe
sat at a site reached twice, while the real volume is a tight poll over this triple. The
values read there were all zero, and nothing ever writes them, so the loop condition can
never change.

Two things follow that the previous sections could not see:

1. **The poll target is a triple of dwords in the aperture, not a PGRAPH register.** The
   offsets sit at `0x100240`–`0x100248` from the aperture base, which is the region the
   driver uses for its own progress bookkeeping — the same fields the tile-writer comparisons
   referenced as `+0x100244` and `+0x100248`.
2. **The emulation never writes them.** That is the missing producer, at last, and it is
   squarely the emulation layer's job: whatever consumes pushbuffer work should advance these
   three dwords, exactly as `NV2A_ACK[]` and `DAH_RAM_ACK` advance other handshake words.

Next step: identify what the triple means — read the code that writes it on the producer
side, or at minimum determine which of the three the failing comparison actually tests — then
advance it from the pushbuffer executor when work is consumed. Unlike every prior candidate
in this chain, this one is supported by a count, not a backtrace or a transcription.


A counter at the entry of `sub_001E1E86` printed **nothing at all**, first at a threshold of
20,000 and then at 200, over a 55-second stalled run. So the function is entered **fewer than
200 times in its whole life** — while the profiler simultaneously attributes 13.7% of samples
to its body and 79% to fault servicing.

Those two facts only fit together one way:

- the thread is **not** re-entering the tile writer in a retry loop;
- a **single entry** runs for a very long time, issuing an enormous number of trapped MMIO
  writes.

That rules out the "`D3DDevice_Reset` called repeatedly, each call doing bounded work" reading
from the previous section, and it also means the earlier TILE probe — two hits at a
comparison site — was measuring a corner of a function whose real work happens elsewhere
inside the same entry.

The spin is therefore an inner loop within one long invocation, and it is dominated by MMIO
writes rather than by a register comparison. The next measurement has to be at the write
level, not the function level: count trapped writes by address for a few seconds and see
which offset dominates. The toolkit already has `RECOMP_NV2A_TRACE`, and the session has an
earlier observation that hot fault addresses cluster around a small set of offsets — that
should be re-measured in the new-game state and read as a histogram rather than a tail.

Probe reverted; generated code clean.


`RECOMP_SELF_PROFILE=200` in the new-game state, 568 samples:

```
57.22%  (outside any function)     <- trap/kernel time, not guest code
22.18%  veh_sighandler             <- the MMIO fault handler itself
13.73%  sub_001E1E86               <- the tile writer
 1.41%  nv2a_rc_eval
 ...remainder under 1% each
```

About **79% of samples are the cost of taking MMIO faults**, and only 13.7% is the guest
function the backtrace blamed. That reframes the spin for the third time, and this time the
number is hard:

- `sub_001E1E86` is executing, so the thread is not blocked on anything;
- but most of its time is spent in the signal path, meaning it issues a very large number of
  trapped writes rather than sitting in one tight loop;
- the earlier TILE probe showed the comparison site reached only twice, so the volume is not
  that comparison spinning.

The consistent reading is that `sub_001E1E86` is **entered repeatedly** — from
`D3D_SetTileNoWait`, from `D3DDevice_Reset`, which the session already knew is called more
than once — and each entry issues many trapped MMIO writes. Whether that is a bounded amount
of work done slowly or an unbounded retry is the one fact still not measured, and it decides
whether this is performance or correctness.

Next step, small and decisive: count entries to `sub_001E1E86` over two ten-second windows in
the stalled state. A count that plateaus means bounded work and a slow emulator; a count that
keeps climbing at a steady rate means an unbounded retry loop, and the retry condition is the
bug to fix.


Per-thread CPU sampled ten seconds apart in the stalled new-game state, joined by thread id
so the rows cannot be mismatched:

```
tid=1134825  delta_ticks_10s=1002      <- ~100% of one core
tid=1134827  delta_ticks_10s=1001      <- ~100% of another core
```

One hundred ticks per second is a fully saturated thread, and two of them are saturated
while the framebuffer is unchanged — the earlier frame-mean check showed every frame from 60
onward identical. So the previous section's open alternative is settled: **the game is not
progressing slowly, it is burning two cores going nowhere.** That is a correctness bug, not
the performance problem the SDL3 renderer would solve.

It also fits the fresh backtrace cleanly: the main thread's innermost guest frame is
`sub_001E1E86` with no wait call anywhere on the stack. A thread parked on an event would
show near-zero CPU. This one is spinning inside the tile writer.

The tile-comparison site measured zero-equal and was hit twice, so the spin is not the
comparison transcribed earlier — but that transcription was taken from a misidentified base,
so the loop that actually spins has still not been read correctly. The honest next step is to
stop reading the lifted listing by eye and let the sampler name the hot basic blocks:
`RECOMP_SELF_PROFILE` in the new-game state, which reports guest functions by host PC and
will show which loop inside `sub_001E1E86` is eating the samples.

Next step: run the self-profiler in the new-game state and read the top blocks inside
`sub_001E1E86`. That identifies the spin target from samples rather than from another
hand-transcription of the listing.


Probe at the comparison site, in the new-game state:

```
[TILE] dev=0xFD400900 sh248=0x00000000 reg908=0x00000000 sh244=0x00000000 reg904=0x00000000
[TILE] dev=0xFD400910 sh248=0x00000000 reg908=0x00000000 sh244=0x00000000 reg904=0x00000000
```

Three findings, the first of which corrects my own arithmetic:

1. **`ecx` is `0xFD400900` / `0xFD400910`, not the aperture base.** The tile offset is already
   folded into the register, so the earlier reading of "`dev + 0x400908`" was wrong — the
   real addresses are `0xFD801208` and friends. The loop condition was transcribed from a
   misidentified base.
2. **All four compared values are zero, so the comparisons pass.** `sh248 == reg908` and the
   masked xor is zero. There is no spin here.
3. **The site is reached only twice**, not repeatedly — consistent with a tile operation that
   completes rather than a loop that never exits.

So the tile-register read-back hypothesis is dead, and with it the two-option fix plan from
the previous section. That plan was written before the measurement; had it been implemented,
it would have "fixed" a comparison that was already passing.

What remains consistent with the evidence is the older measurement that this session already
has and repeatedly ignored: on the hot threads **kernel time exceeds user time**, and roughly
four fifths of sampled time is MMIO fault servicing. A thread whose innermost guest frame is
a heavy MMIO writer will look "stuck" in a backtrace while actually progressing slowly —
which matches the fresh backtrace showing `sub_001E1E86` with no wait call on the stack at
all.

Next step: measure whether the main thread is progressing rather than spinning — count
executed guest instructions or MMIO faults for that thread over two intervals. Progressing
slowly is a performance problem with a known answer (SDL3 GPU renderer, batching MMIO);
spinning is a correctness bug. This session has assumed the second without checking the
first.

Probe reverted; generated code clean.


The existing precedent sits at `nv2a_core.c:740`:

```c
if (addr == 0x400910)
    return 0;   /* tile request is satisfied when accepted, so idle is truthful */
```

The tempting change is to add `0x400908` and `0x400904` alongside it. **That would be a
guess, and this session has established that guessing is what produced every wrong turn.**
The loop does not compare those registers against a constant — it compares them against
`MEM32(dev + 0x100248)` and `MEM32(dev + 0x100244)`, which are *other offsets in the same
aperture*, not registers the emulator has a model for.

So returning a fixed value cannot satisfy the comparison in general: it would have to return
whatever the title happens to have put at those two offsets, which is title- and
state-dependent. Two honest options, in order of preference:

1. **Read the shadow back from guest memory.** `nv2a_mmio_read` receives only an aperture
   offset today, so this needs the aperture base or a guest-memory accessor threaded in — a
   small, explicit interface change rather than a magic constant. Returning the shadow value
   makes the comparison true for the same reason `0x400910` returning idle is true: the
   pushbuffer executor has already consumed the work.
2. **Mirror on write.** Record what the title writes to `0x100244`/`0x100248` and echo those
   exact values from `0x400904`/`0x400908`. Same truth basis, no new accessor, but it depends
   on the title writing the shadow before polling — which needs verifying rather than
   assuming.

Before either, one cheap measurement settles which: probe the two shadow offsets at the loop
site to see what values are actually being compared. That turns the fix from a guess into a
match against observed data, and it is the measurement this chain has been short of.


`sub_001E1E86` loops back to `loc_001E1F10` unless three conditions hold. Two of them poll
NV2A registers:

```c
/* 1 */  if (eax != MEM32(ecx))                       goto loc_001E1F10;

/* 2 */  if (MEM32(dev + 0x100248) != MEM32(dev + 0x400908))  goto loc_001E1F10;

/* 3 */  if (((MEM32(dev + 0x400904) ^ MEM32(dev + 0x100244))
              & 0xFFFFC000) != 0)                    goto loc_001E1F10;
```

where `dev` is the NV2A register base — `esi`/`ecx` at `0xFD000000`, so `+0x400908` and
`+0x400904` are PGRAPH registers in the pushbuffer block, and `+0x100244` / `+0x100248` are
the driver's own shadow copies of them.

**This is the actual blocker, and it is not an event and not a missing signal.** The loop
spins until the hardware's read-back matches what the driver believes it wrote. On real
Xbox the PGRAPH put/get and tile-status registers advance as the GPU consumes work; here
those reads return whatever the register file echoes, so the comparison never becomes true
and `D3D_SetTileNoWait` never returns.

It also explains why the earlier "tile status reads idle" change had no effect: it handled
`0x400910`, and this loop polls `0x400908` and `0x400904` — different registers, measured in
the wrong boot state on top of that.

Next step, concrete and squarely inside the emulation layer's responsibility: make reads of
`0x400908` and `0x400904` return the driver's expected values — that is, mirror the shadow
fields at `+0x100248` / `+0x100244`, or the pushbuffer executor's submitted counter, so the
read-back matches. That is the same honesty basis as `NV2A_ACK[]`: the emulation has
consumed the work, so reporting it consumed is true. Re-test in the **new-game** state, not
a plain boot.


New-game run with `DAH_RAM_ACK`, `RECOMP_VBLANK=paced`, `RECOMP_KEY_PRESS="0x0D:2:14"`,
gdb attached after the stall, main thread:

```
sub_001E1E86        <- innermost guest frame
D3D_SetTileNoWait
D3DDevice_Reset
sub_000E0510
sub_000E3BE0
sub_00192850
sub_001928A0
```

Two things this settles:

1. **The original attribution was right after all.** The main thread is inside
   `D3DDevice_Reset`, via `D3D_SetTileNoWait` into `sub_001E1E86` — the tile-register writer
   identified long ago as the function writing PGRAPH `0x400900` and `0x400910`. The
   intervening sections that chased `sub_000B42F1` callers were following a stale trace.
2. **The stall is a busy loop inside the tile writer, not a wait on an event.** No
   `NtWaitForSingleObjectEx` appears anywhere on this stack. Everything in this chain that
   assumed an event was involved was reasoning from the stale backtrace.

That returns the problem to the tile engine: `D3DDevice_Reset` calls `D3D_SetTileNoWait`,
which calls `sub_001E1E86`, and that function does not return. Earlier in the session,
making tile-status reads return idle was measured and did not help — but that was measured
on a plain boot, which this session has now shown is the wrong state.

Next step: re-test the tile-status-idle behaviour **in the new-game state**, since every
measurement that dismissed it was taken in a plain boot. If it does not help there either,
read `sub_001E1E86`'s loop condition directly rather than guessing which register it polls.


A probe at the `sub_000B24E4` wait site printed nothing, on a run that again reached the
healthy 823-flip baseline. That completes the tally:

```
0x000DA934   worker loop        live, healthy poll loop
0x000DD952   constructor path   never runs
0x001E3E53   D3D retry loop     never runs
0x000B28C1   sub_000B24E4       never runs
```

**In a plain boot, none of the four call sites into `sub_000B42F1` is the parked wait** —
three never execute and the fourth is a healthy loop. Which means the backtrace this whole
chain has been working from does not describe the current plain-boot run. It was captured
earlier in the session, before `DAH_RAM_ACK` changed how far the game gets, and the stall it
showed is not the stall that remains now.

That is the root error behind the last several dead ends: not a bad reading of the backtrace,
but an unverified assumption that it still applied. The measurement is cheap to redo and has
to be redone in the state that actually stalls — the new-game run with key presses, which is
where the game reaches the legal splash and stops.

Next step, and it resets the target rather than adding another inference: take a fresh
backtrace of the new-game run

```
DAH_RAM_ACK=0x80774810:3 RECOMP_HEADLESS=1 RECOMP_VBLANK=paced \
  RECOMP_KEY_PRESS="0x0D:2:14" ./build/dah_recomp
```

attach with gdb after the stall, `handle SIGSEGV nostop noprint pass`, and read the main
thread's frames. Whatever the parked wait is *now*, that is the thing to fix — and every
prior conclusion in this chain should be treated as provisional until it reproduces there.

Probe reverted; generated code clean.


`sub_000B24E4` at `loc_000B28B9`:

```c
loc_000B28AE:
    eax = MEM32(esi + 0x10);
    if (eax != 0) goto loc_000B28B9;
    eax = MEM32(esp + 8);          /* fallback when the field is null */

loc_000B28B9:
    PUSH32(esp, 0xFFFFFFFF);       /* INFINITE */
    PUSH32(esp, eax);
    sub_000B42F1();                /* -> sub_000B41DB -> the parked wait */
```

This is the path the original backtrace named, and it differs from every branch eliminated
along the way: the handle is an **object field at `esi + 0x10`**, with a stack argument as
fallback, and the timeout is genuinely INFINITE rather than the 1000 ms the dead D3D loop
used.

So the parked thread waits forever on whatever handle lives at `esi + 0x10` of the object
`esi` points at. That is the same shape as the worker that turned out to be healthy, which is
why the two were easy to confuse — but this one has no timeout and no retry, and it is the one
the backtrace showed.

Next step: identify the object. A probe at `loc_000B28AE` printing `esi` and `MEM32(esi +
0x10)` gives the object pointer and the handle in one shot; the object's first word will be
its vtable, which names the class the way `0x00233EE8` did earlier. From there the producer is
whoever holds the same object — and unlike the previous detour, this one starts from the
thread that is actually parked.


Probe at the wait site in `sub_001E3DC0` printed nothing, while the same run reached the
healthy title-screen baseline:

```
[GPU] 2.87 fps (823 flips)
```

823 flips is the known-good no-key baseline, so the run was normal — the probe simply never
fired. **`sub_001E3DC0`'s one-second retry loop does not execute at all in this run.** That
branch is dead here, exactly as the constructor path was dead, and the last two sections
analysed code that does not run.

Tallying what the four callers of `sub_000B42F1` turned out to be:

```
0x000DA934   worker loop        live, but a healthy poll loop
0x000DD952   constructor path   never runs
0x001E3E53   D3D retry loop     never runs
0x000B28C1   sub_000B24E4       never examined
```

One caller is unexamined, and it is the one that was in the original backtrace: the parked
thread's frame `sub_000B41DB` is reached from `sub_000B42F1`, and the only live caller left
is the site at `recomp_0016.c:24655`, inside `sub_000B24E4`. Every wrong turn in this chain
has been a case of examining a caller that looked plausible instead of the one the backtrace
actually named.

Next step: read `sub_000B24E4` around `recomp_0016.c:24655` — the live path, named by the
backtrace, not inferred from adjacency.

Probe reverted; generated code clean; run verified at baseline.


Scanning `sub_001DC5E0` for assignments to `edi` finds only:

```
12814:  edi = ebx;
12816:  edi = edi & 4;
12824:  edi = ebx;
12826:  edi = edi & 4;
```

So the value in `edi` at the call on line 12898 is **`ebx & 4` — a boolean flag, 0 or 4**. It
is not a handle. The previous section's claim that the caller "supplies the handle in `edi`"
is unsupported, and the chain it described is wrong at that link.

That also exposes an unmeasured assumption further up. The value `0x5a000020` was observed on
a `NtWaitForSingleObjectEx` log line; it was **never directly read out of `0x1EB14C`**. The
claim that the D3D retry loop waits on `0x5a000020` is an inference from two facts that have
not actually been joined — that the retry loop waits on `MEM32(0x1EB14C)`, and that some
thread somewhere waited on `0x5a000020`. If those are different handles, this whole branch is
aimed at the wrong event, which is the same mistake the worker-loop detour made.

What is solid, unchanged: `sub_001E3DC0` waits on `MEM32(0x1EB14C)` with a 1000 ms timeout and
has an explicit `STATUS_TIMEOUT` branch; `sub_001E4140` writes that global behind an
`NtClose`; the setter has one caller.

Next step, and it is the direct measurement that should have been taken before any of the
inference: **print `MEM32(0x1EB14C)` at the wait site in `sub_001E3DC0`.** One probe, one
number. If it is `0x5a000020` the two threads are the same story and the handle really is
untagged; if it is something else, the parked thread and this retry loop are unrelated and
the search goes back to the parked thread's own frames.


`sub_001E4140` is called from exactly one place:

```
recomp_0046.c:12898   return site 0x001DC6F9
  inside sub_001DC5E0   (recomp_0046.c:12657)
```

`0x001DC5E0` is in the same D3D8LTCG region as `sub_001E3DC0`, the function that runs the
one-second retry loop — so the installer and the waiter live in the same part of the D3D
runtime, which is what one would expect if the runtime creates the event it then waits on.

`edi` is not assigned anywhere in the forty lines before the call, so the handle is either
set earlier in `sub_001DC5E0` or is itself inherited from that function's caller. That is
the next thing to resolve, and it is a wider scan of one function rather than a new
investigation.

At this point the chain, all of it reached from the thread that is actually parked, is:

```
sub_001DC5E0   supplies the handle in edi
  -> sub_001E4140   closes the old handle, stores the new one at 0x1EB14C
sub_001E3DC0   waits on MEM32(0x1EB14C) with a 1 s timeout, retrying on STATUS_TIMEOUT
```

and the stored handle is `0x5a000020`, untagged, so the bridge never saw it created. The
fix the toolkit prescribes lands somewhere on this path — either intercepting creation so the
stored handle is a bridge token, or bridging the wait so the retry loop's condition is
satisfied by work the emulation actually performs.


Scanning `sub_001E4140` for assignments to `edi` finds exactly one, `edi = 0` on a branch at
line 34306, and `edi` is also *used* before that on the main path. Since `edi` is
callee-saved, the value stored into `0x1EB14C` at line 34359 is **a value the caller handed
in**, not something this function creates.

So `sub_001E4140` is a setter, not a creator: it closes whatever handle was there and
installs one supplied by its caller. Combined with the runtime observation that the installed
value is `0x5a000020` — untagged, unlike bridge handles — the conclusion is that the bridge
never saw this handle at all. It was produced upstream, in whatever code the D3D runtime uses
to make an event, and handed down as an already-formed Xbox handle.

Two other globals sit in the same neighbourhood and are read by the same function —
`0x1EB150` and the device-relative fields at `ebp + 0x8D4` and `ebp + 0x8D8` — which suggests
this is part of a per-device structure rather than a lone static.

Next step: find the callers of `sub_001E4140` and look at what they pass in `edi`. That is
the site that actually creates the event, and it is the site where the bridge would need to
intercept creation so the stored handle is a bridge token like every other working event.
This is the same conclusion the toolkit's note pointed at — bridge the D3D8 entry that owns
the wait — now with a specific function and a specific argument.


`0x1EB14C` is read in six places and written in two:

```
recomp_0046.c:34359   MEM32(0x1EB14C) = edi        inside sub_001E4140
recomp_0046.c:34744   MEM32(0x1EB14C) = 0xFFFFFFFF
```

Inside `sub_001E4140` the store is preceded by an indirect call through import slot
`0x225A64`, which the disassembly labels **`xbox_NtClose`**. So the pattern is: close the
previous handle, store the new one — a replace-or-recreate path.

The important part is what gets stored. The value observed at runtime on the wait path was
**`0x5a000020`**, and that is **not bridge-tagged** — bridge handles carry the `0x48xxxxxx`
form, as the worker's event `0x48000002` does. Under `bridge_resolve_handle`, an untagged
value is passed straight through as a host handle made from the literal integer.

So the event this D3D retry loop waits on was **not created by the bridge's handle
allocator**. It came from somewhere that publishes raw Xbox-style handles, and every wait on
it goes through the pass-through branch rather than the handle table. That is a concrete,
checkable difference from the event that works.

Next step: read `sub_001E4140` from its start to where `edi` is assigned and identify which
API produced the handle — `NtCreateEvent`, `NtOpenEvent`, a duplicated handle, or something
the title made itself. Whichever it is, that is the call whose return value the bridge is
not intercepting, and it is the last link between the retry loop and the missing signal.


```c
loc_001E3E42:
    edx = MEM32(0x1EB14C);                 /* the event handle */
    PUSH32(esp, 0x3E8);                    /* 1000 ms — not INFINITE */
    PUSH32(esp, edx);
    sub_000B42F1();                        /* wait */

loc_001E3E53:
    if (eax != 0x102) goto loc_001E3E6F;   /* 0x102 = STATUS_TIMEOUT */
    sub_001E46B0(0x1E769C);                /* timeout branch, with a message pointer */
```

Three things follow, and they change the shape of the problem again:

1. **This is a one-second timed wait**, so the thread is not parked forever here — it wakes
   every second and loops. That is consistent with the game sitting on the legal splash while
   still burning CPU, rather than being deadlocked.
2. **There is an explicit `STATUS_TIMEOUT` branch** that calls `sub_001E46B0` with a pointer
   at `0x1E769C`. A timeout path that reaches for a message is an error-report or assert
   path, so the D3D runtime is *expecting* this wait to time out and handling it — which
   means the wait itself is behaving as designed and the retry is the design.
3. **The handle comes from a global**, `MEM32(0x1EB14C)`, not from an object member. So the
   producer for this event is whatever owns that global — a much smaller search space than
   the object-based hunt that consumed the previous sections.

Next step, and it is narrow: find what writes `0x1EB14C` — the site that stores this event
handle is the site that owns signalling it. A single grep for `0x1EB14C` across the generated
code should show both the writer and any reader that signals. Secondarily, the message at
`0x1E769C` would name the failure the runtime reports on timeout, which is worth extracting
from the image if it is printable.


Static caller walk from the one guest frame on the genuinely parked thread:

```
sub_001E3DC0   recomp_0046.c:33670     D3D8LTCG region
  -> sub_000B42F1     recomp_0016.c:30859
      -> sub_000B41DB
          -> sub_000B40B4   NtWaitForSingleObjectEx on 0x5a000020, INFINITE
```

`sub_000B42F1` has four callers, and only one of them is in the D3D runtime:

```
recomp_0016.c:24655   return 0x000B28C1
recomp_0021.c:5887    return 0x000DA934     the worker loop, already shown healthy
recomp_0021.c:15168   return 0x000DD952     the dead constructor path
recomp_0046.c:33748   return 0x001E3E53     <-- D3D8LTCG
```

That is consistent with everything measured: the worker path is a working poll loop, the
constructor path never runs, and the only caller left is `sub_001E3DC0` at `0x001E3DC0` —
squarely in the D3D8 runtime region, which is what the toolkit's note about bridging "the
D3D8 entry point that owns the wait" has been pointing at all along.

Next step: read `sub_001E3DC0` to see what it is waiting on `0x5a000020` for. Because this
address is inside the D3D8 runtime rather than game code, the bridge the docs prescribe
belongs at or above this function — and unlike the previous fifteen sections, this one is
reached from the thread that is actually parked.


Probe at the wait wrapper's handle read:

```
[WAIT] obj=0x0025B1FC handle=0x48000002 to=0xFFFFFFFF   (x8+)
```

Three things settle the question that opened this chain:

1. **The worker waits on `0x48000002`** — the same token `SetEvent` is called with. So the
   signal and the wait are on the same object after all, and the handle-identity worry was
   chasing a difference that does not exist.
2. **The wrapper is entered eight or more times on that one handle.** A wait that blocked
   forever would be entered once. Repeated entry means the waits are **returning** — this is
   a poll loop, not a deadlock.
3. Therefore **this worker is not the blocker.** The `sub_000DD5B0` / `this + 8` / event
   `0x48000002` chain that occupied roughly fifteen sections is a healthy loop.

The actual parked thread, from the direct backtrace much earlier, is the one waiting on
`0x5a000020` — a different object, reached through `sub_000B41DB`, which was the only guest
frame on the waiting thread's stack. That is where the attention belongs, and the reason it
was missed is that the object dump and the wait-site probes were reachable from a *different*
thread's code path and looked like the same story.

Next step: go back to `sub_000B41DB` — the sole guest frame on the genuinely parked thread —
and find its caller statically. That is the wait that never returns; everything since has
been analysing a thread that is running fine.

Probe reverted; generated code clean.


```c
static HANDLE bridge_read_handle(uint32_t va)
{
    uint32_t token = BRIDGE_MEM32(va);
    if ((token & 0xFF000000u) == BRIDGE_HANDLE_TAG) {
        uint32_t i = token & BRIDGE_HANDLE_MASK;
        return (i > 0 && i < BRIDGE_HANDLE_MAX) ? s_handle_table[i] : NULL;
    }
    return (HANDLE)(uintptr_t)token;
}
```

This is the same body as `bridge_resolve_handle`, differing only in that it reads the token
from guest memory first. Tagged tokens go to `s_handle_table`; untagged values pass through.
**Both paths agree**, so the handle-identity hypothesis from the last section is wrong.

That forces a look at the assumption underneath it. The value `0x5a000020` came from the
kernel-watch log of `NtWaitForSingleObjectEx` — and that log recorded **twenty** INFINITE
waits. The worker's own wait site reads the token at `this + 8`, which the object dump
showed as `0x48000002`. Those are different values, which most likely means **the parked
wait I have been analysing and the handle I have been quoting are not the same wait.**

That would make the last several sections internally consistent but pointed at the wrong
wait: `SetEvent(0x48000002)` and a wait on `0x5a000020` are unrelated events, and the
"signal issued but waiter never woken" puzzle dissolves because they were never the same
object to begin with.

Next step, and it is the one measurement this chain has never taken: at the worker's wait
site, print the token actually read from `this + 8` and the handle passed to
`NtWaitForSingleObjectEx`, in the same probe, on the same thread. That either ties the
worker to `0x48000002` — in which case it should be waking and something subtler is wrong —
or shows it waiting on something else entirely, which would send the investigation to a
different object.


```c
static HANDLE bridge_resolve_handle(uint32_t token)
{
    if ((token & 0xFF000000u) == BRIDGE_HANDLE_TAG) {
        uint32_t i = token & BRIDGE_HANDLE_MASK;
        return (i > 0 && i < BRIDGE_HANDLE_MAX) ? s_handle_table[i] : NULL;
    }
    if (token >= 0xFFFFFFF0u)                 /* pseudo-handles, sign-extended */
        return (HANDLE)(intptr_t)(int32_t)token;
    return (HANDLE)(uintptr_t)token;          /* untagged: pass through */
}
```

So the `SetEvent` path turns `0x48000002` into `s_handle_table[2]`.

The wait path, from the direct measurement two sections back, was handed **`0x5a000020`** —
which carries no bridge tag at all. Under this function an untagged value is passed through
unchanged, so the wait would block on a host handle made from the literal integer
`0x5a000020`, while the signal sets `s_handle_table[2]`. **Two different objects.** That is
precisely the divergence the symptom requires, and it is now supported by two measurements
rather than inference.

The remaining question is which side is wrong, and it is answerable from the bridge: the
guest was handed `0x5a000020` by `NtCreateEvent`, so that is the value the title considers
the event's identity. If the object member at `+8` instead holds a bridge token, then
something stored the bridge's internal token where the guest expected its own handle — or
conversely the wait is being given a raw guest handle that the bridge never maps back.

Next: read `bridge_read_handle` at `kernel_bridge.c:4109` and `NtCreateEvent`'s return path
to see which representation the bridge publishes to guest memory, then check whether the
two are ever reconciled. Whichever side is inconsistent is the bug.


The kernel-watch log gives the thread census directly:

```
12  PsCreateSystemThreadEx calls total
 4  ctx1=0x0020E510
 1  ctx1=0x000DD5B0     <-- the parked worker
 1  ctx1=0x000B2747
```

**`sub_000DD5B0` is created exactly once.** So the repeated constructor does not spawn a
worker each time, and the previous section's "more workers than signals" framing is
refuted. One worker, one object, one gate.

That leaves the handle-identity possibility, and the evidence for it is already in hand —
two different numbers have been observed for what should be one event:

| observed at | value |
|---|---|
| object member `+8`, and the `SetEvent` argument | `0x48000002` |
| the argument to `NtWaitForSingleObjectEx` | `0x5a000020` |

The waiter's handle is not the raw token stored in the object; something resolves the token
`0x48000002` to `0x5a000020` on the wait path. `SetEvent` passes the token to
`bridge_resolve_handle`. **If those two resolution paths do not agree on which host object
the token names, the signal and the wait are on different events** — which would produce
exactly the observed behaviour: signal issued successfully, waiter never woken, nothing in
the log.

Next step, and it is a code comparison rather than a probe: read `bridge_resolve_handle`
(the `SetEvent` path) and `bridge_read_handle` (the wait path, `kernel_bridge.c:4109`) and
check whether a tagged token resolves to the same host handle through both. This is the
first hypothesis in this chain that is supported by two direct measurements rather than
inference.


Probe inside the thunk, printing the import slot and the handle argument:

```
[IAT] slot=0xFE0000C8 handle=0x48000001
[IAT] slot=0xFE0000C8 handle=0x48000002
[IAT] slot=0xFE0000C8 handle=0x48000003
[IAT] slot=0xFE0000C8 handle=0x48000003
```

Two conclusions:

1. **The import slot is patched** to `0xFE0000C8`, a bridge address in the Xbox kernel-import
   range. The safe indirect call has a valid target, so nothing is being dropped. Possibility
   2 from the last section is refuted.
2. **`SetEvent` is genuinely invoked on token `0x48000002`** — the exact handle the worker is
   parked on. The signal is issued, on the right object, through a working bridge.

What is now conspicuous is the **count**. The constructor ran six or more times, creating a
worker each time, but the observed `SetEvent` calls are one per token — 1, 2, 3 — not six.
If each construction spawns a worker that waits on the same gate, and the gate is signalled
once, then one worker proceeds and the rest block forever on an already-consumed auto-reset
event.

That matches the earlier thread inventory, which found more threads than the game's logic
seemed to account for, and it matches the parked thread being a worker that never got its
signal. It also reframes the bug once more: not a missing signal, but **more workers than
signals**.

Next: count worker creations against `SetEvent` calls per token. If creations exceed
signals, the repeated construction is the defect, and the question becomes why the
constructor runs repeatedly — a reset or re-init path running more than the title expects.

Probe reverted; generated code clean.


```c
NTSTATUS __stdcall xbox_NtSetEvent(HANDLE EventHandle, PLONG PreviousState)
{
    if (PreviousState)
        *PreviousState = 0;         /* null prev is handled */
    if (!SetEvent(EventHandle)) {
        xbox_log(ERROR, SYNC, "NtSetEvent: SetEvent failed for handle %p (error %u)", ...);
        return STATUS_INVALID_HANDLE;
    }
    return STATUS_SUCCESS;
}
```

The null-`prev` theory is dead: the pointer is guarded. And a failing `SetEvent` would be
logged — the log contains no such line.

That leaves two possibilities, and they are distinguishable:

1. **`SetEvent` succeeded**, in which case the waiter should have woken and something else is
   wrong — most likely the wait and the signal resolved to different host objects.
2. **`xbox_NtSetEvent` was never reached.** The guest thunk reaches it via
   `RECOMP_ICALL_SAFE_AT(MEM32(0x00225AE8), ...)`. A *safe* indirect call is precisely the
   construct that can decline rather than fault: if that import slot does not hold a valid
   bridge target, the call can be dropped without any log line at all. Silence would then
   mean "never dispatched", not "succeeded".

Given how many times log silence has already meant "not instrumented" this session,
possibility 2 deserves the first check. It is cheap and definite: **read what guest memory
`0x00225AE8` actually contains at runtime.** If it is not the bridge thunk address, the
import was never patched and every `NtSetEvent` in the title is being dropped on the floor —
which would explain a producer that signals repeatedly and a worker that never wakes.


The bridge is present, and its comment describes the identical failure mode in another title:

```c
/* Signals an event and optionally returns its previous state. Unbridged it
 * no-op'd, so a producer's "work ready" signal never landed -- Halo's map-copy
 * worker thread then slept forever in WaitForSingleObject on the decompress
 * context's go-event and only the first 14 KB of the map ever loaded. */
static void bridge_NtSetEvent(void)
{
    HANDLE   handle = bridge_resolve_handle(STACK_ARG(0));
    uint32_t prev   = STACK_ARG(1);
    g_eax = (uint32_t)xbox_NtSetEvent(handle, XBOX_TO_NATIVE(prev));
}
```

"a producer's work-ready signal never landed, so a worker slept forever on the go-event" is
word-for-word the situation here, and it is already bridged — so the generic no-op theory is
out.

One detail in the guest thunk is worth attention. Expanding `SetEvent_000B4143`:

```
entry:            [esp] = retaddr, [esp+4] = handle
PUSH32(esp, 0)                    ; second argument = 0
PUSH32(esp, handle)               ; first argument  = handle
```

so the call is `NtSetEvent(handle, NULL)` — the ordinal table agrees it takes two arguments,
and `prev` is a **null pointer** here, meaning "I don't want the previous state". That is
legal on Xbox, but it means `xbox_NtSetEvent` must tolerate a null `prev`. If it writes
through that pointer unconditionally, the call faults or bails before signalling — which
would produce a signal that is issued, silently never lands, and leaves nothing in the log.

Next step, one function: read `xbox_NtSetEvent` and check whether the `prev` write is guarded
by a null test. This is the last unexamined link between the producer and the waiter.


`SetEvent_000B4143` is a thunk that calls through guest memory `0x00225AE8`. The disassembly
labels that address:

```
{ "address": "0x00225AE8", "name": "xbox_NtSetEvent", "type": "kernel_import" }
```

So the lifter's name was right and the earlier suspicion of a mislabelled import is wrong:
the constructor does call `NtSetEvent`, six or more times, on the handle stored at
`this + 8` — the same handle the worker waits on.

That leaves one place for the signal to go missing, and it is in the bridge rather than the
game:

- the wait resolves the token to a host event and blocks on it;
- `NtSetEvent` resolves the same token and should set that host event;
- the kernel-watch log shows no `NtSetEvent` at all, which — for the third time — most
  likely means the watch does not instrument it, not that it was skipped.

So the decisive check is now a short one: **read the bridge's `NtSetEvent` and see whether it
can fail quietly.** A handle-table miss, a tagged-token mismatch, or a `SetEvent` return that
is ignored would all produce exactly what is observed — signal issued, waiter never woken,
nothing in the log. That is a small function and a definite answer either way.


The function I had been calling "the sync initialiser" is, in full:

```c
void sub_000DA910(void)
{
    eax = MEM32(ecx);                 /* the handle stored at the member */
    SetEvent_000B4143(eax);
}
```

It is a two-instruction wrapper around **`SetEvent`**. Nothing is initialised.

That refutes the conclusion I built the last three sections on. The claim was "the producer
never signals the gate", supported by zero `NtSetEvent` lines in the kernel-watch log. But
the constructor `sub_000DD540` calls `sub_000DA910(esi + 8)` on success — so it **does**
signal the gate, and the probe showed it doing so six or more times, on the same object the
worker is parked on, at the same offset, reading the same handle token `48000002`.

So the signal happens. The question is now completely different, and much more tractable:

1. **Ordering.** If the constructor signals before the worker reaches its wait, and the event
   is auto-reset, the signal can be consumed by nobody and the later wait blocks forever.
   Six signals before one wait is exactly the pattern that produces this.
2. **Handle identity through the bridge.** `SetEvent` receives the token read from guest
   memory. If the bridge resolves that token to a different host object than the wait does,
   the signal lands somewhere else. The kernel-watch log showing no `NtSetEvent` is
   consistent with `SetEvent_000B4143` routing through a path the watch does not instrument
   — which is the third time this session that log silence meant "not instrumented", not
   "did not happen".

Next step, decisive and small: check what `SetEvent_000B4143` resolves to and whether the
bridge logs it, and check whether the event is created auto-reset or manual-reset. Ordering
is then settled by comparing the constructor timestamp against the first wait.


A probe on the constructor's success path printed the object pointer and the caller's
return address:

```
[CTOR] this=0x0025B1F4 ret=0x000DC022
[CTOR] this=0x0025B1F4 ret=0x000DC8AA
[CTOR] this=0x0025B1F4 ret=0x000DC8AA
[CTOR] this=0x0025B1F4 ret=0x000DC8AA
[CTOR] this=0x0025B1F4 ret=0x000DC022
[CTOR] this=0x0025B1F4 ret=0x000DC8AA
```

Two things stand out, and the second is a candidate bug in its own right:

1. **`this` is always the same object**, `0x0025B1F4` — the one the parked worker waits on.
   So the three candidate producers have narrowed to two live sites, `0x000DC022` and
   `0x000DC8AA`, and the third site never runs.
2. **The object is constructed six or more times.** Since the constructor calls
   `sub_000DF010` — which creates a worker — and then re-initialises the gate at `+8`, each
   construction creates another worker and re-arms the same gate. That is a re-initialise
   over a live object, and it has a specific hazard: a worker already blocked on the
   previous event handle is left waiting on a handle the object no longer stores, while the
   new worker waits on the fresh one. A signal aimed at the current gate would then never
   wake whoever is parked on an older one.

That fits the observed symptom precisely: the gate is well-formed, nothing ever signals it,
and the wait is INFINITE. It also matches the earlier thread inventory, which found more
threads than the game's own logic would obviously account for.

Next step: count how many workers `sub_000DF010` actually created against how many are
parked, and check whether `sub_000DA910` reuses or replaces the event. If it replaces, the
repeated construction is the bug and the fix is to make construction idempotent — which
would be a title-behaviour question, not an emulation gap.

Probe reverted; generated code clean.


```c
esi = ecx;                       /* this */
eax = esi + 0x19EC;
sub_0019F210(esp + 8, eax);      /* prepare a parameter block */

/* seven values read back from the caller's frame and pushed as arguments */
ecx = esi;
if (sub_000DF010(...) != 0)      /* create the worker; returns success */
    sub_000DA910(esi + 8);       /* arm the sync member the worker waits on */
```

Three things follow:

1. **`sub_000DF010` is the real worker-creation call** — it takes seven arguments pulled
   from the caller's frame, which matches the shape of a thread-create with start address,
   argument, stack size and priority.
2. **The sync member at `+8` is initialised only on success**, and the object dump showed
   `+8 = 48000002`, a valid bridge token — so creation **did** succeed. The gate exists and
   is properly formed; it is simply never raised.
3. **`+8` is the creator-to-worker "go" gate.** The worker body `sub_000DD5B0` waits on it,
   and the constructor initialises it. So the party that must signal it is the code that
   called `sub_000DD540` — the three call sites, and nothing else.

That makes the remaining work mechanical rather than investigative: for each of the three
`sub_000DD540` call sites, look at what happens after the constructor returns and find the
path that signals `this + 8`. Whichever site constructed the live object is the one whose
signal path is missing — and a probe on the constructor would identify which site it is by
return address.


`sub_000DA910`, the sync initialiser, has six call sites. The one at `recomp_0021.c:14531`
sits inside `sub_000DD540` (defined at line 14479) — the function immediately preceding the
worker routine `sub_000DD5B0` at line 14569. Adjacent definition plus the same object shape
makes `sub_000DD540` the constructor for the object the parked thread waits on.

Unlike the dead `sub_000DD9E0` path, this one has real callers:

```
recomp_0020.c:3320     return site 0x000D30F9
recomp_0021.c:10588    return site 0x000DC02x
recomp_0021.c:12123    return site 0x000DC8Ax
```

So the live shape is:

```
sub_000DD540   constructor: initialises the sync member at this + 8
sub_000DD5B0   thread body (ctx1 from the kernel log): waits on this + 8, INFINITE
```

and the constructor is invoked from at least three places, one of them in a different
module. That is consistent with a shared worker type instantiated by several subsystems —
which also explains why six initialiser sites exist.

Next step, and it is now well-scoped: read `sub_000DD540` to see what it stores in the
object, then check the three call sites for **who is expected to signal `this + 8`**. The
producer is whoever holds the same object. Because the constructor takes the object from
its caller, the caller owns it — so the three call sites are the candidate producers, and
there are only three.


The previous section proposed that `sub_000DD9E0` was a thread-start thunk. It is not.
Grepping the generated code for `DD9E0` finds only its own definition and its own label —
**no caller, no immediate, no table entry anywhere**.

That has a second consequence, because `sub_000DD920` had exactly one caller and it was
`sub_000DD9E0`:

```
sub_000DD9E0   unreferenced
  -> sub_000DD920   therefore also never runs
```

So constructor B and the two-stage wait inside it are **dead code in this run**. The
`sub_000DD920` walkthrough from two sections ago was a careful, correct reading of a
function that never executes — which is exactly the kind of confident-but-irrelevant
analysis this session has had to retract repeatedly.

What is actually live, from direct evidence rather than inference, is the other branch:
the kernel log reported `ctx1 = 0x000DD5B0` for `PsCreateSystemThreadEx #2`, and
`sub_000DD5B0` calls the wait wrapper with `this + 8`. That is the thread that is parked,
and it waits on `+8` — not the `+0xC` that the dead path waits on.

Corrected next step: work from `sub_000DD5B0` alone, since it is the only worker body with
runtime evidence behind it. Specifically, find what initialises the object it waits on —
`sub_000DA910` is the initialiser, and its call sites tell us which constructor path is the
live one.


`sub_000DD920` has exactly one caller, and it is a thin thunk:

```c
void sub_000DD9E0(void)          /* recomp_0021.c:15277 */
{
    esi = ecx;
    sub_000DD920();              /* the worker entry */
    /* then tests MEM8(esp + 8) & 1 and branches */
}
```

A one-call wrapper that forwards `ecx` and inspects a byte afterwards is the shape of a
thread-start thunk rather than ordinary application code — which would make `sub_000DD9E0`
the entry point handed to the thread that ends up parked on the empty queue.

So the chain of ownership is now:

```
sub_000DD9E0   thread-start thunk
  -> sub_000DD920   worker entry: vtable, ready flag, init, WAIT for work
      -> sub_000DA920   wait wrapper (only two callers, both worker-side)
```

The remaining unknown is a single link: **who creates the thread running `sub_000DD9E0`,
and what does that creator do afterwards.** If the creator waits for the worker to produce
something before it enqueues anything, that is a two-party deadlock and the whole stall is
explained. One more `xrefs`-style lookup for `0x000DD9E0` answers it.

This is where the session ends — context exhausted mid-investigation, at a point where the
open question is one grep deep.


`sub_000DA920` — the wait wrapper — is called from only two places:

```
recomp_0021.c:14612   inside sub_000DD5B0   (worker routine)
recomp_0021.c:15160   inside sub_000DD920   (worker entry / constructor)
```

`sub_000DA910`, the initialiser, is likewise referenced only from `recomp_0021.c`. So this
queue is private to that module: one producer interface, one consumer, both in the same
handful of functions.

Combined with the earlier kernel-watch result — **zero `NtSetEvent` attempts in the entire
run** — the conclusion is narrow and firm: the producer never executed. It is not that the
producer ran and signalled the wrong object, nor that the signal was lost. Nothing ever
called set-event on the token at `this + 0xC`.

So the question is no longer about the queue at all. It is: **what was supposed to run the
producer, and why did it not?** The likely answer is that the producer is invoked by the
same init sequence that spawned the worker, and that sequence is itself stuck — which would
fit the earlier observation that the main thread is parked rather than progressing.

Concrete next step: find the caller of `sub_000DD920` — the code that creates this worker —
and see what it does after starting the thread. If it waits for a first result from the
worker before doing anything else, the two are deadlocked against each other, and that is
the bug.


```c
esi = ecx;                       /* this */
MEM32(esi) = 0x233EE8;           /* vtable */
MEM8(esi + 0x10) = 1;            /* ready flag */
sub_000DA910(esi + 8);           /* initialise the sync member at +8 */

loc_000DD93B:
sub_000DA920(esi + 0xC, INFINITE);   /* WAIT #1 on member +0xC */

loc_000DD947:
eax = MEM32(esi + 4);
sub_000B42F1(eax, INFINITE);         /* WAIT #2 on handle stored at +4 */

loc_000DD952:
sub_0019F200(esi + 0x19EC);
sub_000DD95D: ...
```

Cross-referenced with the object dump — `+4 = 48000004`, `+8 = 48000002`, `+C = 48000003` —
this is unambiguous:

1. The thread sets itself up, marks itself ready at `+0x10`, initialises a sync member, and
   then **blocks waiting for work** on member `+0xC`.
2. Only after that first wait returns does it reach the second wait on the handle at `+4`.

So the blocked state is **a worker idle at its "wait for work" gate**, and the producer that
would hand it work never does. That is a completely different situation from a worker that
did work and is stuck waiting for a completion: nothing was ever queued.

This also means the earlier framing was backwards. The fix is not to satisfy a completion —
it is to find who is supposed to *enqueue* onto `+0xC`, and why they never did. The ready
flag at `+0x10` is the natural handshake for that producer, and it is set to 1 here, so the
producer has a way to see the worker is ready.

Next: find who writes to `+0xC` or reads `+0x10` — the producer side of this queue. That is
a static search for the counterpart of `sub_000DA920`, i.e. the signal/publish wrapper
`sub_000DA9xx`, and its callers.


The vtable `0x00233EE8` is installed at two sites, both in the same region as the worker:

```
sub_000DD860   recomp_0021.c:15046   MEM32(esi) = 0x233EE8
sub_000DD920   recomp_0021.c:15148   MEM32(esi) = 0x233EE8
```

`sub_000DD920` is also one of the callers of `sub_000B42F1`, the function that reaches the
wait — so the same function that constructs the object also drives the wait.

Put together, the whole thing lives in a narrow band of addresses:

```
0x000DD5B0   worker routine (the thread ctx)
0x000DD860   constructor A
0x000DD920   constructor B, and a caller into the wait path
0x000DA920   the wait wrapper
0x000B40B4   the actual NtWaitForSingleObjectEx
```

That is a small module, not a sprawling subsystem — roughly five functions that own the
worker, the object, and the wait. Which makes the next step tractable rather than open
ended: **read `sub_000DD920` in full.** It constructs the object and then reaches the wait,
so whatever it does in between is exactly the step that is not completing.


`kernel_path.c:112` maps the drive:

```c
{ "T:\\", 1, "\\TitleData", "/TitleData", ... }
```

So `t:\$u\contentmeta.xbx` resolves to a host `TitleData/$u/contentmeta.xbx`, and
`game_files/` contains **no `TitleData` directory at all**. On a real console, TitleData is
created when a user saves content, so a fresh title with no saved content would fail this
open the same way. **That makes the failed open expected, not the blocker** — the game has
to tolerate it, and it does: the run continues for 360+ frames afterwards.

The more useful observation from the same listing:

```
game_files/
  blocks/          <-- the startup blocks the loader wants
  movies/
  default.xbe
  dah_analysis.json
```

**The blocks are present on disk.** So the content the worker is waiting for exists locally
and is reachable through the path layer — yet no `blocks\startup\*` open ever appears in the
log. The loader has the data available and still never asks for it.

That points back upstream of I/O entirely: something before the read is not happening. The
next question is what the loader does between starting and issuing its first open, which
means reading the code that owns the waiting object — the vtable at `0x00233EE8` is the
handle on that, since it names the class of the object the worker is parked on.


No code change was needed — `bridge_create_file_impl` already prints a `[PATH]`/`[FILE]`
line, the third time this session a facility I was about to add already existed. The log
contains five of them:

```
[PATH] \Device\Harddisk0\partition1\ -> partition image
[PATH] \Device\Harddisk0\partition0  -> partition image
[PATH] \Device\Harddisk0\Partition5  -> partition image
[PATH] \Device\Harddisk0\Partition5\ -> partition image
[FILE] t:\$u\contentmeta.xbx (disp 1) -> 0xC000003A FAILED
       (win32 err=3 ERROR_PATH_NOT_FOUND)
```

Two facts:

1. **Disc partition resolution works.** Four opens resolve to a partition image.
2. **One open fails**: `t:\$u\contentmeta.xbx` returns
   `STATUS_OBJECT_PATH_NOT_FOUND`. `t:` is not mapped to anything, and the path looks like
   a content-metadata file rather than a `blocks\startup` file.

Only five file opens happen in the whole run, and **none of them is a `blocks\startup\*`
file** — so the block loader never issued its read. It is blocked *before* file access,
not failing inside it. That makes the missing `contentmeta.xbx` a candidate cause rather
than a side effect: if the content system cannot read its metadata, a worker waiting on a
content completion would wait forever.

Next step: check whether `t:` is supposed to be mapped — the toolkit likely has a drive-map
or title-data directory concept — and whether `contentmeta.xbx` exists on the disc image or
needs to be supplied. That is a concrete, small question with a checkable answer.


The previous section's grep tested four names I guessed and concluded the toolkit had no
file API. It has one. `kernel_bridge.c` implements a Windows-style I/O layer:

```
bridge_IoCreateFile               bridge_IoAllocateIrp
bridge_IoCreateDirectory          bridge_IoBuildSynchronousFsdRequest
bridge_IoCreateSymbolicLink       bridge_IoBuildAsynchronousFsdRequest
bridge_IoCreateDevice             bridge_IoBuildDeviceIoControlRequest
bridge_IoDeleteDevice             bridge_IoCheckShareAccess
```

So Xbox file access is modelled through `IoCreateFile` and IRP-style requests, not through
`XOpenFile` — which is why grepping for the XAPI names found nothing.

The `RECOMP_KERNEL_WATCH_ALL` log shows **no `Io*` calls either**, and that is the point to
be careful about: the watch clearly instruments only a subset of the bridge, so silence
here says nothing about whether the loader issued a read. Two turns ago I wrote that
absence was ambiguous; it is ambiguous again, for the same reason.

Decisive next step, and it is a code read rather than a log grep: **make `bridge_IoCreateFile`
log the path it is asked for** — it is an existing function, so this is one line in an
existing handler, not new machinery. If the block loader reaches it, the path and the
return status name the blocker exactly. If it never reaches it, the blocker is upstream of
file access and the wait is being preceded by some other failed step.


Two measurements:

- the `RECOMP_KERNEL_WATCH_ALL` log contains **no** `XOpenFile`, `XReadFile`, `OpenFile`,
  `NtCreateFile`, `XCacheFile` or similar — not one call;
- grepping the toolkit for `xbox_XOpenFile`, `xbox_XReadFile`, `xbox_XCacheFile`,
  `xbox_CreateFile` returns **nothing**, and `kernel_bridge.c` has zero references to
  `XOpenFile` or `XReadFile`.

So the toolkit appears to implement no Xbox file API, and the title issues no file call
that the watch can see.

**Do not conclude from this yet.** Absence in the log is ambiguous in exactly the way that
has misled this session repeatedly: it can mean "never called", or "called through a path
the watch does not instrument", or "dispatched to a stub that is not logged". The title
screen, menu and legal splash all rendered, which means *some* asset path works — so
"the game cannot read files" is already known to be false in some sense.

Next step, cheap and decisive: **enumerate what file-related APIs the toolkit does
implement**, rather than testing for the four names I guessed. A single grep for the
export table or dispatch table in `kernel_bridge.c` will list them, and then the question
becomes which one the block loader uses and what it returns.


Searching the lifted strings for the path fragment turned up the real strings, which my
hand-decode of three dwords had truncated:

```
"blocks\\startup\\%c"
"blocks\\audio\\%c"
"BlockDirectory"
"GetActiveBlocks"
```

So the object the worker waits on belongs to a **content block loader**: the title opens
`blocks\startup\<c>` and `blocks\audio\<c>` from disc, and the worker is parked on a sync
member until that load completes. `GetActiveBlocks` and `BlockDirectory` confirm the
naming.

This is the first finding in this whole line of work that names a *subsystem* rather than a
symptom, and it points at disc file access — not GPU work, not an interrupt, not a missing
handshake word. It also explains why the game sits on the legal splash: startup content has
not loaded, so nothing after it can proceed.

Next step, and it is now a normal emulation question rather than a mystery: check whether
the bridge services disc reads for paths like `blocks\startup\...` at all — look for the
file APIs the title uses, `XOpenFile` / `XReadFile` / `CreateFile` equivalents, in the
kernel-watch log and in the toolkit. If those calls are absent from the log, the loader
never issued the read; if they are present and returning an error, that error is the
blocker.


Probe at the wait site, `this = 0x0025B1F4`:

```
+0x00  00233EE8            vtable / class pointer
+0x04  48000004            bridge handle token 4
+0x08  48000002            bridge handle token 2  <-- resolves to 0x5a000020
+0x0C  48000003            bridge handle token 3
+0x10  00000000
+0x14  00000000 / 00000001 changes between samples
+0x18  00000010
+0x1C  00000138            312
+0x20  0025B220            sub-object
+0x28  0025B220 / 0025B358
+0x2C  0025B358 / 0023402C
+0x30  00000003
+0x34  636F6C62            "bloc"
+0x38  735C736B            "ks\\s"
+0x3C  74726174            "tart"
```

Three things worth keeping:

1. **`this + 8` holds bridge token `0x48000002`**, which is exactly the handle that
   resolves to `0x5a000020`. The wait target is confirmed as an object member, and the
   object owns **three** bridge handles — so two other sync objects exist that this
   subsystem uses and that nothing has been seen signalling either.
2. **A path-like string is embedded in the object** — the bytes decode to
   `block\start...`, i.e. a filesystem path fragment. That is the first concrete evidence
   about what this subsystem does, and it points at file or asset access rather than GPU
   work.
3. **`+0x14` changes between samples** (0 then 1), so the object is live and something is
   updating it — it is not a stale or half-initialised structure.

The string is the lead to pull: search the disc or the lifted strings for
`block\start` — `tools/disasm/output/strings.json` in the vendored toolkit should contain
it, and whatever references it names the code that owns this queue.

Probe reverted; generated code is clean.


`recomp_0021.c:14608-14612`:

```c
loc_000DD5D8: ;
    PUSH32(esp, 0xFFFFFFFF);      /* INFINITE */
    ecx = edi + 8;                /* the object's sync member */
    RECOMP_ABI_CALL(0x000DA920u, sub_000DA920);
```

So the event is not a local — it is a **member at `this + 8`** of the worker's object,
which also has fields at `+0x19D8` and `+0x19EC`, so it is a large object, roughly 6.6 KB.
The timeout is pushed explicitly as `0xFFFFFFFF`, so this is an unbounded wait by design,
not a fallback after a timed wait failed.

That is the shape of a request queue: the worker posts work into its own object and blocks
on a member event until something else completes it and signals that member. Which means
the producer is whoever the game hands work to — and the honest next question is what
work, not how to unblock the wait.

Two concrete leads for the next session:

- the object is reachable as `edi` in `sub_000DD5B0`; dumping it would show the request
  state and probably name the subsystem by its field layout;
- `0x000DD5B0` is the worker ctx, so whatever created this object is the caller that
  passed it — tracing `PsCreateSystemThreadEx` ctx values against object creation should
  identify the owner.


Static caller walk:

```
sub_000DD5B0  (recomp_0021.c:14569)   <- the worker ctx
  -> sub_000DA920
  -> sub_000B42F1
  -> sub_000B41DB
  -> sub_000B40B4     waits INFINITE on event 0x5a000020
```

`0x000DD5B0` is **the same value the kernel log reported as `ctx1` for
`PsCreateSystemThreadEx #2`** — so the thread parked on this event is the worker the game
spawned, and its own routine reaches the wait.

That reconciles two things that looked contradictory earlier: the worker *is* the waiter
(the earlier "both creator and worker wait" reading was really one thread seen twice), and
the worker never signals the event because it is the one blocked on it. The signalling
party is a third component that never runs — consistent with the toolkit's note that
connected interrupts are never delivered.

So the entry point to bridge is whatever `sub_000DD5B0` is doing at this level — game code,
not a D3D8 export. That changes the shape of the fix from "override a D3D8 entry point" to
"satisfy the completion this worker is waiting for", which is closer to the `DAH_RAM_ACK`
pattern than to the device overrides.

Next: read `sub_000DD5B0` around the call at `recomp_0021.c:14612` to see what it expects
to have completed when the wait returns. That names the missing producer.


The previous section was built on a `uniq -c` over a `thread apply all bt`, which merges
every thread's frames into one unordered list. Reading the **waiting thread alone**, its
stack contains exactly one guest frame:

```
sub_000B41DB        <- the only guest frame on the waiting thread
```

Everything else on that stack is host frames. `sub_000E0510` and `sub_001E1E86` belong to
**other threads** — they were never on the waiter's stack.

So `D3DDevice_Reset` is not established as the owner of this wait, and the empty probe is
explained far more simply: that call site is not on the blocked path at all. This is the
twelfth wrong conclusion, and it has the same shape as the others — a statistic computed
over a merged sample, read as if it described one case.

What is still solid, unchanged by this: the waiter waits INFINITE on event `0x5a000020`,
created once and referenced by nothing else; the toolkit documents that connected
interrupts are never delivered and that code waiting on one hangs; and the prescribed fix
is to bridge whatever entry point owns the wait.

Next step, corrected: find what `sub_000B41DB`'s **caller** is — statically, via
`xrefs.json` for `0x000B41DB`, since the live stack no longer reaches past it. That names
the owner without another run.


The deferred probe at the return site of `D3DDevice_Reset` (`recomp_0021.c:22252`, guest
`0x001DAB20`, return label `0x000E0563`) printed **nothing**.

That is not a miss. A return-site probe cannot fire while the call is still on the stack,
and the backtrace shows `sub_000E0510` sitting under the waiting frames. So the thread is
blocked **inside** `D3DDevice_Reset` — it is called and never returns.

That names the bridge target the toolkit docs asked for: **`D3DDevice_Reset` at guest
`0x001DAB20`** is the D3D8 entry point that owns the INFINITE wait. Per the docs, the fix
is to bridge that entry point — satisfy the wait the way the fence work satisfied the
pushbuffer wait — rather than synthesise interrupts.

Probe reverted; generated code is clean again.

Next: override `0x001DAB20` in `recomp_manual.c` the way the existing device and XInput
overrides are done. Before writing it, read what the reset path actually needs to consider
"done" — the same honesty test applied to `DAH_RAM_ACK`: the override must complete work
the emulation genuinely performs, not merely unblock the thread.


A 30-frame backtrace on the waiting thread, function names only:

```
sub_000E0510  sub_000E3BE0  sub_00139250  sub_001925C0  sub_00192850
sub_001928A0  sub_00192A10  sub_00192B10  sub_00196760  sub_001E1E86
sub_000DD5B0  sub_000DC160  sub_000B42F1  sub_000B41DB  sub_000B40B4
```

Two names here were already known from earlier in this project:

- **`sub_000E0510`** — the function that calls `D3DDevice_Reset`, flagged several turns
  ago as worth probing and never probed.
- **`sub_001E1E86`** — the tile-register writer that writes NV2A `0x400900` /
  `0x400910`, which was the earlier stall site.

So the wait is inside the **device reset path**: reset → tile setup → wait on a GPU
completion event that no interrupt will ever signal. That is consistent with everything
measured, and it names the bridge target the toolkit docs ask for — the D3D8 entry point
owning this wait is the reset path reached through `sub_000E0510`.

Next step, and it is the one deferred several turns ago: **probe the `RECOMP_ABI_CALL`
site in `sub_000E0510`** (`recomp_0021.c:22252`) to see what `D3DDevice_Reset` returns and
whether the caller treats it as failure. If reset returns success while the completion it
promises never arrives, the override belongs on the reset entry point itself, in
`recomp_manual.c`, alongside the existing device overrides.


```
sub_000DA920  (recomp_0021.c:5858)   ┐
sub_000DD920  (recomp_0021.c:15128)  ┴─> sub_000B42F1 → sub_000B41DB → sub_000B40B4
                                                        (waits on 0x5a000020)
```

`sub_000DA920` and `sub_000DD920` are both 0x20-byte wrappers that tail into
`sub_000B42F1`, so they look like thunks rather than the D3D8 entry point itself. The
chain has not yet reached a recognisable D3D8 export, which is the thing the toolkit docs
say to bridge.

Two ways to finish the walk, cheapest first:

1. **`tools/disasm/output/xrefs.json`** in the vendored toolkit — resolve callers of
   `0x000DA920` and `0x000DD920` upward until a name appears in the D3D8 range. Static,
   no run needed.
2. **A deeper gdb backtrace** on the waiting thread. The earlier dump was filtered to
   eight frames and stopped at `#10`; asking for more frames may show the D3D8 caller
   directly, which is one command.

Option 2 is one command and may end this immediately.


`kernel_bridge.c:3457`:

> The D3D8 library linked into a title installs an ISR for the GPU's vblank /
> command-completion interrupt. There is no NV2A here and nothing ever raises that
> interrupt, so these exist to let initialisation complete rather than to deliver
> anything.
>
> `KeConnectInterrupt` reports success: reporting failure sends Halo's rasterizer down an
> error path during preinitialize, and the goal is to get past setup, not to pretend the
> hardware is broken.
>
> **ponytail: no interrupt is ever delivered. Code that *waits* on the ISR rather than
> polling will hang here, and the fix for that is to bridge the D3D8 entry point that
> owns the wait, not to synthesise NV2A interrupts.**

So the hypothesis was right and the maintainers already knew it: interrupts are connected
and never delivered, and a title that *waits* on one hangs — which is precisely the
INFINITE wait on `0x5a000020`.

Crucially, the doc rules out the obvious move. **Do not synthesise NV2A interrupts.** The
prescribed fix is to **bridge the D3D8 entry point that owns the wait** — the same pattern
as the fence work earlier in this project, where the answer was to replace the wait
rather than emulate the hardware that would satisfy it.

Next step: identify which D3D8 entry point the waiter is inside. The stack already showed
`sub_000B41DB` → `sub_000B40B4` waiting on the event; walking up from there into the D3D8
region should name the entry point, and that is the function to override in
`recomp_manual.c` the way `dah_XInputGetState` and the device overrides are done.


Every log line referencing the handle:

```
20  [KERNEL] NtWaitForSingleObjectEx: handle=0x5a000020 timeout=INFINITE
 1  [BRIDGE] NtCreateEvent: handle_ptr=0x00F7FD10 type=1 init=0 -> handle=0x5A000020
```

One create, twenty waits, **nothing else** — no duplicate, no close, and no setter. The
creator waits on it; no other party ever references it. The handle also lives on the
waiter's own stack (`handle_ptr=0x00F7FD10`), so the worker never receives it through its
context.

Put that next to the histogram, which showed **four `KeConnectInterrupt` calls**, and a
different explanation becomes the leading one: on real hardware an interrupt fires, the
connected handler runs, and its DPC signals the event. Here the handlers are *connected*
but nothing dispatches them — so the signalling DPC never runs, and a wait that would be
brief on hardware is INFINITE forever.

That fits the shape of every measurement so far: no missing API, no early exit, no
missing file — a **source of interrupts that never fires**. It also matches the earlier
observation that `PCRTC_INTR_EN_0` was never enabled, which I dismissed too quickly.

Next step: check whether the bridge ever dispatches a connected interrupt at all, and if
it does not, whether vblanks or a timer can be routed through the dispatch path so the
handlers the title registered actually run.


Reading the shim (`recomp_0016.c:29932-29952`) shows an ordinary XAPI worker wrapper:

```c
loc_000B3FDE:  XapiCallThreadNotifyRoutines(1);      /* THREAD_NOTIFY_REGISTER */
loc_000B3FE5:  eax = (*MEM32(ebp+8))(MEM32(ebp+0xC)); /* the game's routine */
loc_000B3FEB:  XapiCallThreadNotifyRoutines(0);      /* THREAD_NOTIFY_UNREGISTER */
```

So the two notify calls are **register and unregister around the indirect call to the
game routine** — not a gate, and nothing indicates a notify routine failed. The game
routine is invoked normally.

That also undercuts the "workers bail deliberately" reading. A worker that ends by
calling `PsTerminateSystemThread` is doing the **normal XDK thing** — that is how XDK
worker routines exit. Four `PsTerminateSystemThread` calls with `STATUS_SUCCESS` and no
`worker thread returned` is consistent with four workers that ran to completion.

Which returns the problem to the simplest reading of the evidence, which earlier
speculation skipped past: **the completion event was never the worker's job.** The
worker finishes successfully; some other party was supposed to signal `0x5a000020`. The
productive question is who calls `NtOpenEvent`/`NtCreateEvent` and holds the write end,
not why the worker "bails".

Concretely next: with `RECOMP_KERNEL_WATCH_ALL=1`, list every call that references the
event handle `0x5A000020` — create, duplicate, close, wait — to see whether anything ever
holds it other than the two waiters.


The previous section implied `XapiSetLastNTError` was in the worker shim. It is not.
Filtering to the shim's own line range:

```
29936  XapiCallThreadNotifyRoutines   /* guest 0x000B3FE5 */
29949  XapiCallThreadNotifyRoutines   /* guest 0x000B3FF5 */
```

`XapiSetLastNTError` sits at line 30101, guest `0x000B4074` — **a different function**,
outside the shim. So the error-recording call is not evidence about the worker bail, and
the guard-clause story from last commit is unsupported.

What is solid: the shim calls `XapiCallThreadNotifyRoutines` twice, at guest
`0x000B3FE5` and `0x000B3FF5` — plausibly once on thread start and once on thread exit.
Those are the two sites worth reading next, because a notify routine that finds nothing
registered is a normal reason for the XAPI shim to finish a worker without ever invoking
the game routine.

So the next step is narrower than last commit claimed: read `recomp_0016.c` around 29930
and 29945, see what gates the two notify calls and what happens if a notify routine
returns failure, and check whether the bridge registers any thread-notify routines at
all.


Calls made from the lifted region around the worker entry (`recomp_0016.c:29857-30174`):

```
2  XapiCallThreadNotifyRoutines
1  SEH_prolog
1  sub_000DD5B0                 /* the worker ctx passed to PsCreateSystemThreadEx */
1  UnhandledExceptionFilter_000B3F3D
1  XapiSetLastNTError
1  mainXapiStartup
```

This is not game logic — it is the **XAPI thread-startup shim** that wraps every
`PsCreateSystemThreadEx` worker: `mainXapiStartup`, thread-notify routines, SEH prolog,
then the real routine.

The notable line is **`XapiSetLastNTError`**: an NTSTATUS error is recorded on this path.
Combined with the earlier finding that every worker exits via `PsTerminateSystemThread`
with `STATUS_SUCCESS` and never reaches its `NtSetEvent`, the likely shape is a guard in
the shim or just after it: a notify routine or an early check fails, the shim records the
error, and the worker terminates before calling the game's routine — which is exactly why
the completion event is never signalled and why the waiter stays parked.

Next step: read the branch around `XapiSetLastNTError` in this shim and find which call's
return value it tests. If it is a thread-notify routine, the bridge needs to register or
satisfy that notification; if it is a feature or capability query, it needs a correct
answer. Either is smaller than the async-I/O theory this replaced.


The toolkit already logged the two paths separately — `bridge_thread_main` prints
`worker thread returned (eax=...)` when a routine falls off the end. Grepping the
`RECOMP_KERNEL_WATCH_ALL` log for it returns **zero** hits, against four
`PsTerminateSystemThread: status=0`.

So no worker returned. **All four called `PsTerminateSystemThread` explicitly**, which
means they took a deliberate early exit rather than running to completion, and the
missing `NtSetEvent` is on the path they skipped.

The question is now concrete and small: **what did they see that made them bail?** They
report `STATUS_SUCCESS`, so it is not a hard failure — more likely a guard clause, a
feature check, or a call that returned an empty or not-appropriate answer. The four
workers all run routine `0x000B3F79`, so there is one branch to find, not four.

Note this needed no instrumentation at all — the toolkit already distinguished the paths
and I had proposed adding it. Third time this session that inventorying saved writing
something.

Next: find the `PsTerminateSystemThread` call inside the lifted body of `0x000B3F79`
(`recomp_0016.c:29857` onward) and read the branch that reaches it.


`kernel_bridge.c` already distinguishes the two ways a worker can finish:

- `:759` — "The routine returned instead of calling `PsTerminateSystemThread`"
- `:533` — "`PsTerminateSystemThread` or by returning, `ExitStatus` is written and then…"
- `:450` — a flag set on bridge-spawned threads

The log line printed four times says only `PsTerminateSystemThread: status=0 (worker)`,
which does not say **which** path ran, and the two have different meanings:

- if the routine **returned**, it ran to the end of its body — so the `NtSetEvent` that
  should have fired is genuinely absent from the executed path, and something branched
  around it;
- if it called **`PsTerminateSystemThread` early**, it bailed deliberately, and the
  question is what error it saw.

Cheapest way to settle it: extend that existing log line to name the path — the toolkit
already knows which branch it is in, so this is a few words in an existing `fprintf`, not
new machinery. Then re-run with `RECOMP_KERNEL_WATCH_ALL=1`.

One more possibility worth holding: on real Xbox, waiting on a **thread handle** is
signalled when the thread exits. The waiter here waits on a handle from `NtCreateEvent`,
so that does not apply directly — but if a later trace shows a second wait on a thread
handle, the bridge would need to signal it on termination.


`RECOMP_KERNEL_WATCH_ALL=1` over 30 s, call histogram:

```
20 NtWaitForSingleObjectEx      20 NtWaitForMultipleObjectsEx
12 PsCreateSystemThreadEx        7 NtCreateEvent
 5 NtClose                       4 PsTerminateSystemThread
 4 KeConnectInterrupt            2 NtAllocateVirtualMemory
```

Two facts that change the picture:

1. **Workers do terminate now** — four `PsTerminateSystemThread: status=0x00000000
   (worker)`. The RAM ack let them get that far.
2. **Still 20 INFINITE waits on `0x5a000020`, and still zero `NtSetEvent`.**

So workers run, finish, and exit with success **without ever signalling the event the
waiter is parked on.** That points at an early exit rather than a missing facility: if
the worker returns via `PsTerminateSystemThread` instead of falling off the end of its
routine, any `NtSetEvent` on the normal completion path is skipped.

This is a much narrower question than "the bridge lacks async I/O": **why does the
worker take an early-exit path?** Likely an error return from something it calls — a
stub that returns not-implemented, causing the worker to bail with success-but-did-nothing.

Next step: find the `PsTerminateSystemThread` call sites in the lifted code and see which
one the worker reaches, and what branch leads there. Whatever that branch is skipping is
the real blocker.


The reference project's status table says it "boots through the original title screen
and menus" and has exercised Farm, Rockwell and Santa Modesta gameplay. So it gets past
the legal splash.

Grepping **their** vendored `third_party/xboxrecomp/src` for `XReadFile*`,
`GetOverlappedResult` and `XapiFromFileIoCompletion` finds nothing either — the same
absence as ours.

So a title that boots past this point, on the same toolkit family, does so **without
async file I/O**. Either the wait is not an async read completion after all, or the
reference sidesteps it somewhere other than the bridge — its project notes mention a
captured menu pushbuffer, which is a sidestep of exactly this kind.

That retracts the previous section's leading theory. Cheaper next steps, in order:

1. **Look at what the reference project patches in its own `src/`**, not its toolkit —
   that is where a sidestep would live.
2. **`RECOMP_KERNEL_WATCH_ALL=1`** on our run, to see every bridge call in the seconds
   before the stall. This names the wait's neighbours directly instead of guessing at
   them, and it has been right every time it has been used so far.


`sub_000B40B4` turned out to be a thin wait-on-handle wrapper — it reads the handle from
`ebp + 0x14` and waits on it — so the operation is started by its caller and this
function names nothing.

Searching the toolkit instead of spelunking further gave a sharper answer. Grepping
`src/` for `XReadFileAsync`, `XReadFile`, `XWriteFile`, `GetOverlappedResult` and
`XapiFromFileIoCompletion` finds **nothing** — the only hit was
`ExAcquireReadWriteLock`, a different symbol entirely. The docs have no section on
overlapped or async I/O either.

So if the legal-splash wait is an async read completion, the facility it needs does not
exist yet. That would make this the largest remaining piece of work rather than another
one-line handshake, and it is worth confirming before committing to it:

1. Confirm the wait is I/O completion, not a timer — trace which create/wait APIs fire in
   the seconds before the stall with `RECOMP_KERNEL_WATCH_ALL=1`, and look for
   `XOpenFile` / `XCacheFile` / read calls nearby.
2. If it is I/O, check what the reference project does — it boots past this point on
   Windows, so either it implements async reads or it sidesteps them.

Step 2 is cheaper and may already contain the answer.


A gdb attach put the waiting guest thread in:

```
#5 xbox_NtWaitForSingleObjectEx (Handle=0x5a000020, INFINITE)
#9 sub_000B41DB ()   recomp_0016.c:30587
#10 sub_000B42F1 ()  recomp_0016.c:30871
```

`0x000B41DB` and `0x000B42F1` are **inside the worker routine's own body** — the worker
entry is `0x000B3F79` at `recomp_0016.c:29857`, and these addresses are further along
the same function. The wait itself is in `sub_000B40B4`, called from `0x000B41DB`.

So the worker does not signal the event — **it waits on it too.** Creator and worker are
both parked on one event that nothing sets, which is why no `NtSetEvent` is ever
attempted. That is a three-party handshake with the third party missing, not a worker
that fails to report.

What is likely missing: an event like this is normally a **completion** object — async
file I/O, a timer, or an interrupt-driven DPC. The title is at a legal splash while
waiting, which fits an asset or movie load waiting on an async read that the bridge
never completes. `sub_000B40B4` is the immediate thing to read: whatever it starts just
before calling the wait names the operation whose completion is missing.


`RECOMP_KERNEL_WATCH=1` — the toolkit's own switch, again — answered this in one run:

```
[BRIDGE] NtCreateEvent: handle_ptr=0x00F7FD10 type=1 init=0 -> status=0 handle=0x5A000020
[KERNEL] NtWaitForSingleObjectEx: token=0x48000002 handle=0x5a000020 timeout=INFINITE
```

The previous section was wrong. The wait's **token is `0x48000002`, properly tagged**, so
`bridge_read_handle` took the tagged branch and resolved it to `0x5a000020`, which is a
real host event handle handed out by `NtCreateEvent`. Nothing is unresolvable and no
synthetic-handle path is involved. Reading the wait line without its `token=` field led
to the wrong conclusion a second time.

So the situation is ordinary and specific: **the title created an event and waits on it
forever, and nothing signals it.** The event is created just before
`PsCreateSystemThreadEx #2` with routine `0x000B3F79`, and the same routine is what both
worker threads run — so the expected signaller is that worker, on completion.

Which returns the question to where it started, now with the right object named: what
does `0x000B3F79` do, and where in it is `NtSetEvent` supposed to be reached? The RAM ack
moved the workers past their first stall, so the useful next step is to find the
`NtSetEvent` call sites in the lifted code and see which one guards this event — the
kernel watch already names every `NtSetEvent` the title attempts, so a run showing
whether *any* set is attempted will separate "never reached" from "reached and failing".


`kernel_bridge.c:4109` resolves handle tokens like this:

```c
static HANDLE bridge_read_handle(uint32_t va)
{
    uint32_t token = BRIDGE_MEM32(va);
    if ((token & 0xFF000000u) == BRIDGE_HANDLE_TAG) { ... }
    /* Untagged value: synthetic/dummy handle -- pass through unchanged. */
    return (HANDLE)(uintptr_t)token;
}
```

`0x5a000020` is untagged — the only tag the toolkit defines is `0x48000000` — so it is
passed straight through as a native `HANDLE`. Waiting on it means calling
`WaitForSingleObject` on a value that is not a real kernel object, which never becomes
signalled. That is a plausible mechanism for the INFINITE block, independent of what the
title intended.

Two things to establish next, in order:

1. **Where `0x5a000020` came from.** Nothing in the toolkit produces that value, so
   either a bridge API returned a raw handle it should have registered, or the title
   fabricated it. A trace on the create APIs — `NtCreateEvent`, `NtCreateMutant`,
   `NtCreateSemaphore`, `ExCreateEvent` and friends — printing the returned handle will
   show which call handed it out.
2. **What the wait should do with an unresolvable synthetic handle.** Blocking forever
   on a non-object is never right. Returning immediately, or returning
   `STATUS_INVALID_HANDLE`, is more honest than an unkillable wait — but that is a
   toolkit-wide behaviour change and should not be guessed at; it needs the answer to
   question 1 first.


Two things settled at once.

**`XInputGetState a0` is benign.** Every call passes the same `a0=0x2A000000`, and
`a1=0x00F7FCE0` is a stack local that matches the `ebp=0x00F7FCA4` seen at the post
site — so `a1` is the real state pointer, `a0` is a handle the override may ignore, and
the anomaly has no bearing on anything. Several turns of suspicion, closed by one
`sort -u`.

**The game is blocked on the same handle it was blocked on at the very start.** A gdb
attach shows a guest thread in:

```
bridge_NtWaitForSingleObjectEx
xbox_NtWaitForSingleObjectEx (Handle=0x5a000020, WaitMode=1, Alertable=0, INFINITE)
WaitForSingleObject (h=..., ms=4294967295)
```

The RAM ack removed the *spin* — the two threads busy-waiting on `0x80774810` are gone,
which is why the game now renders the title, menu and legal splash. What it did not
remove is the INFINITE wait that was always downstream of that spin. So the causal chain
was right after all: spin → worker never finishes → main waits INFINITE. Clearing the
mailbox let the workers get further, and they now stop here instead.

**This is the actual remaining blocker, and it is one question:** what object is
`0x5a000020`, and who is supposed to signal it? Bridge-created handles use the
`0x48000000` tag, so this one came from the title, not from the bridge — which means
some guest code created it and some other guest code is expected to signal it. Finding
the creator is a search for the handle value in guest memory, or a trace on the create
API that returned it.


After the `wButtons` fix, A and B both arrive: `buttons=0x1000` (A, 185 pad changes)
and `buttons=0x2000` (B, 490 changes). Start already worked. **The splash mean stays
pinned at `0.051761` in every case.** So it is not waiting on a face-button press.

`RECOMP_WATCHDOG_SECS=25` then reported:

```
[WATCHDOG] no exit after 25s; guest esp=0x00F7F94C
```

No spin target named — unlike the earlier stall, where the watchdog and a probe both
pointed at a busy loop on `0x80774810`. **The game is not busy-polling any more; it is
blocked.** That is a meaningfully different state and it retires the "another handshake
word" idea: a blocked wait wants a signal, not a cleared flag.

So the remaining hypotheses are:

1. **A timer or event the bridge does not service.** The splash likely waits on a
   timer object or an event that nothing sets. This is now the leading theory, since a
   blocked wait is exactly what that produces.
2. **The `XInputGetState` first argument anomaly**, `a0=0x2A000000`, still unexplained
   after several turns. It is not a slot index in 0..3. Cheap to settle: log the
   distinct `a0` values and check whether the title is passing a handle our override
   ignores.

Order: settle 2 first — it is one log line and has survived every other explanation.


`keyboard.c:121` states it outright — "wButtons bits in order and the analog ones the
`bAnalogButtons[]` slots" — and the dispatch agrees:

```c
switch (r->kind) {
case XBOX_KEY_BUTTON:
    for (bit = 0; bit < 8; bit++)
        if (r->target == 1u << bit) return INPUT_DPAD_UP + bit;
    break;
case XBOX_KEY_ANALOG:
    if (r->target < 8) return INPUT_A + r->target;   /* -> bAnalogButtons[] */
    break;
}
```

So A/B/X/Y/White/Black/L/R from the keyboard land only in the analog byte array. A title
that diffs `wButtons` — the standard XInput idiom, and the one this project's packet
counter exists to support — cannot see them. That is the whole reason Start works and
the face buttons appear dead.

**Proposed fix, not yet made:** when an analog face button is down, also set the matching
`wButtons` bit. The Xbox hardware already models this — `aButtons[]` and `wButtons`
overlap for exactly these buttons, which is why titles are allowed to read either.
Setting both is therefore faithful rather than a shim. The change belongs in the poll
routine that applies `INPUT_A..` to the state, and it gates essentially all gameplay in
this title.


With `RECOMP_INPUT_TRACE=1` and Enter, the pad state changes 205 times:

```
[INPUT] pad -> buttons=0x0010 packet=1 size=18   /* XINPUT_GAMEPAD_START */
[INPUT] pad -> buttons=0x0000 packet=2 size=18
```

With `RECOMP_KEY_PRESS=0x58` (B) there were **zero** `pad ->` lines — the digital mask
never moved at all. Same for A.

The likely reason is in the key table itself:

```c
{ "Enter", { XBOX_VK_RETURN }, XBOX_KEY_BUTTON, XBOX_GAMEPAD_START, 0, "START" },
{ "Z",     { 'Z' },            XBOX_KEY_ANALOG, XBOX_BUTTON_A,      0, "A" },
{ "X",     { 'X' },            XBOX_KEY_ANALOG, XBOX_BUTTON_B,      0, "B" },
```

Start is `XBOX_KEY_BUTTON`; every face button is `XBOX_KEY_ANALOG`. If the analog rows
feed button *pressure* rather than the `wButtons` digital bits, then a title diffing
`wButtons` — the normal XInput idiom, and the one the packet counter in
`dah_XInputGetState` exists to support — never sees A/B/X/Y at all.

That fits every observation: Start works everywhere, face buttons appear to do nothing,
and the splash is polled once per frame with nothing changing.

**Next step:** check how `xbox_InputKeyboardPoll` fills the state for `XBOX_KEY_ANALOG`
rows, and whether it sets the corresponding `wButtons` bit as well as the pressure byte.
If it only sets pressure, setting the bit too is a one-line fix in the toolkit and would
make A/B/X/Y usable — which gates essentially all real gameplay in this title.


`RECOMP_KEY_PRESS=0x58:2:6` (B every 6 s): 363 frames, mean pinned at `0.051761` from
frame 60 onward. Identical to Start and to A.

So Start, A and B all reach the game — `GetState` is polled once per frame and the same
injection path walked the menu earlier — and none of them dismiss the splash. That makes
"wrong button" unlikely and leaves two live hypotheses:

1. **A clock the splash is waiting on.** It may advance on a timer or a vblank count
   that is not reaching this state. `RECOMP_VBLANK=paced` is set, and
   `kernel_timer_thread` is running, so the interesting question is whether the title
   is using a timer object the bridge does not service.
2. **`XInputGetState` first argument is `0x2A000000`, not a slot index in 0..3.** If
   the title passes a device handle and our override ignores it, the state we fill may
   not be the state it reads — which would make every injection invisible here while the
   menu, which may read a different path, still responds.

Hypothesis 2 is the cheaper and stranger one, and the fact that the argument is not a
valid slot index is unexplained either way. Worth resolving before touching timers.


The previous section's hypothesis was wrong, and checking the *first* call rather than
the tail of the log shows it:

```
[INPUT] XGetDeviceChanges slots p2=0x00F7FD0C p3=0x00F7FD08 mask=1   <-- first call
[INPUT] XGetDeviceChanges slots p2=0x00F7FD0C p3=0x00F7FD08 mask=0
[INPUT] XGetDeviceChanges slots p2=0x00F7FD0C p3=0x00F7FD08 mask=0
```

`dah_XGetDeviceChanges` announces port 0 once and then settles to "nothing changed",
which is exactly what a real console does after enumeration — the code comment says so.
Reading only the last six log lines showed the settled zeros and led to a wrong
conclusion.

What survives from that measurement: **`GetState=363`, one poll per frame.** Input
reaches the game during the splash. So the splash is not input-starved and not
un-polled; it simply does not advance on Start or A.

Remaining hypotheses, in the order worth testing:

1. **A different button.** Only Start and A have been tried. B is the usual
   "skip/continue" on splash screens — `X` key, VK `0x58`.
2. **Timed on a clock we do not provide.** The splash may advance on a timer or a
   vblank count that is not reaching this state.
3. **`a0=0x2A000000` on `XInputGetState`.** The first argument is not a slot index in
   0..3. Worth one look: if the title is passing a handle our override ignores, the
   state it reads back may not be the one we filled.


`RECOMP_INPUT_TRACE=1` already existed in this project — inventorying the switches
before writing a probe paid for itself again. During the static legal-splash run:

```
[INPUT] XGetDeviceChanges slots p2=0x00F7FD0C p3=0x00F7FD08 mask=0
[INPUT] direct calls consulted the override table 65029261 times,
        GetState=363 Open=0 Close=0 Set=36...
```

Two facts:

1. **`GetState=363`** — exactly one poll per frame, matching the 363 flips. The game
   *is* reading the pad during the splash, so "the splash ignores input" is out.
2. **`mask=0`** from `XGetDeviceChanges` — the title is told no controller is present
   or changed. `Open=0` is consistent with that.

So the live hypothesis is that the splash requires a controller the title considers
*connected*, and our override reports an empty device mask. That would also explain
why injected keys change nothing here while the same key walked the menu earlier: the
menu path may consult `GetState` directly while this screen gates on the device mask.

Next step: make `XGetDeviceChanges` report slot 0 as connected — `p2`/`p3` are the
out-pointers for the before/after masks — and re-run. Same gate noted earlier at
`0x00221584`, now with a measured value attached.

#### Correction: face buttons DO exist, and A does not dismiss the splash either

The previous section was wrong. `keyboard.c` does map the face buttons — they use the
`XBOX_BUTTON_*` prefix, not `XBOX_GAMEPAD_*`, so a grep for `XBOX_GAMEPAD_A` missed
them:

```c
{ "Z", { 'Z' }, XBOX_KEY_ANALOG, XBOX_BUTTON_A, 0, "A" },
{ "X", { 'X' }, XBOX_KEY_ANALOG, XBOX_BUTTON_B, 0, "B" },
{ "C", { 'C' }, XBOX_KEY_ANALOG, XBOX_BUTTON_X, 0, "X" },
{ "V", { 'V' }, XBOX_KEY_ANALOG, XBOX_BUTTON_Y, 0, "Y" },
```

Re-tested with A injected every 6 s (`RECOMP_KEY_PRESS=0x5A:2:6`): 363 frames, and the
mean is **still pinned at 0.051761 from frame 60 onward** — the same static legal
splash. So neither Start nor A advances it.

That points away from "wrong button" and toward:

- the splash is **timed**, advancing on a clock or frame count rather than input;
- or input is not being delivered in this state at all — the earlier input chain was
  gated on `XGetDeviceChanges` at `0x00221584`, and a splash screen may not poll
  XInput the way the menu does.

Cheapest discriminator: inject a key that is known to work in the *menu* and confirm
it still works while the splash is up, which separates "splash ignores input by design" from "injection stopped working".

Fourth time this session an empty grep was treated as a fact about the code rather
than about the query. The pattern is consistent enough to be worth guarding against
explicitly: before concluding something is absent, search by a second, independent
attribute — the value it produces, the string beside it, or the file it lives in.


`third_party/xboxrecomp/src/input/keyboard.c` maps only these gamepad buttons:

```
XBOX_GAMEPAD_BACK  XBOX_GAMEPAD_DPAD_*  XBOX_GAMEPAD_LEFT  XBOX_GAMEPAD_RIGHT  XBOX_GAMEPAD_START
```

There is **no A, B, X or Y mapping anywhere in the file.** `Enter` is already mapped to
`XBOX_GAMEPAD_START` (line 97), which is exactly why it works for `PRESS START` and
menu navigation — and why it cannot dismiss the legal splash, which wants **A**.

So this is not a timing problem and not a game bug. It is a missing input binding in
the toolkit's injector. The fix is to add face-button entries to the key table — a
conventional mapping would be `Z`→X, `X`→A, `C`→B, `V`→Y — after which the splash and
most in-game prompts become reachable.

Worth noting the shape of the mistake this closes: every run so far has been pressing
the only button that exists and concluding the game was unresponsive.


A 90 s run with Enter every 6 s produced 363 frames, and **every frame from 60 onward
has identical mean 0.051761** — the legal splash, unchanged. The white tile in the
montage was a montage artifact, not a game state.

So the ack gets the game to the legal splash and holds there. `VK 0x0D` does not
advance past it, even though the same key walked title → menu in the pre-ack baseline.
Next thing to try is a different button: the toolkit maps keyboard to Xbox buttons, so
try `X` and `Z` — VK `0x58` and `0x5A`, the usual A and Start bindings — rather than
Enter.


Montage of frames 11 / 90 / 180 / 270 / 367 from the NEW GAME run: frames 11 and 367
are black, but **90–270 show the legal/copyright splash**, rendered correctly and
legibly:

> "© 2005 THQ Inc. All Rights Reserved. Developed by Pandemic Studios, LLC. Pandemic®,
> and the Pandemic logo® are trademarks... Havok.com™... Music by Garry Schyman.
> Plan 9 From Outer Space from the Wade Williams Collection... Bink Video. Copyright
> 1997-2004 by RAD Game Tools, Inc. THQ, Destroy All Humans and their respective
> logos are trademarks..."

This settles the honesty question that was left open. The game did not proceed on a
false assumption into a corrupt state — it navigated **title → legal splash → black**,
which is the real Destroy All Humans screen order. Text renders correctly, which means
fonts, textures and the render path are all working.

So the black at frame 367 is best read as the state *after* the legal splash — either
the fade into the main menu/level load, or a wait on asset streaming. It is not "the
GPU renders nothing".

Practical consequence: `DAH_RAM_ACK=0x80774810:3` is doing real, correct work and is a
candidate for defaulting on once the keypress timing is not needed to walk the screens.


With `DAH_RAM_ACK=0x80774810:3` and the two-Enter keypress that clears `PRESS START`
and selects NEW GAME, the run reaches **367 flips in 60 s** (~6 fps, healthy) with no
fatal, and the final framebuffer is **completely black**.

That is a different failure from the one this whole line of work was chasing. The
thread stall is gone — the game is running, flipping frames, and not crashing. It is
rendering nothing.

Two readings, and the current evidence does not separate them:

1. **A legitimate loading or fade state.** NEW GAME plausibly fades to black while
   assets stream, and the game is waiting on something that never arrives.
2. **The honesty gap in the ack itself.** Clearing the handshake word tells the D3D
   runtime its submission completed. If request state 3 stands for work the pushbuffer
   executor does not actually perform, the game proceeds on a false assumption and
   ends up with nothing in the render target. Black-with-healthy-flips is exactly what
   that looks like.

Discriminators for the next session, cheapest first:

- dump an early frame from the same run (`g00011`) to confirm the dump path shows the
  title screen, so black is a real state and not a dump artefact;
- dump a mid-run frame to see whether black is immediate on NEW GAME or arrives after
  a transition;
- run NEW GAME **without** `DAH_RAM_ACK` and compare: before the ack the game hung at
  0 flips, so if some other path now reaches the same black screen it favours reading
  1.


- [x] **Phase A — done, hypothesis dead.** Kickoff markers and semaphore
  releases arrive on the subchannels the dispatcher requires: 18 × `0x0310`
  subch 5, 17 × `0x1D70` subch 0, release values climbing 5, 7, 9, …, 0x13.
  The subchannel gating is not dropping anything. `0x0308` subch 0 is the noisy
  unrelated method (4000+), not the kickoff.
- [~] **Phase B — attempt 1 failed.** See below.
- [ ] Phase C
- [ ] Phase D
- [ ] Phase E

## Phase B attempt 1 — fence latch from progress (failed)

Added `RECOMP_FENCE_LATCH=progress`: on every ack tick, derive PGRAPH `0x400B10`
from the fence word (`latch = sem << 2`) so D3D's
`((sem << 2) ^ latch) & 0x7C` test agrees whatever the fence word holds. Also
added `xbox_Nv2aRegWrite()`, because `xbox_Nv2aRegCommitWrite()` `mmap`s
`MAP_ANONYMOUS` on *every* call — it zeroes every other register on the page,
so it is unusable in a hot path. That helper is worth keeping regardless.

Result: new-game reaches **358 flips** then stalls, versus 932 before. Not
better. Left in, default off, because the helper and the switch are useful and
the default path is unchanged (823 flips with the switch off, same as baseline).

Why it probably failed: the wait is not merely a stale latch. The title's fence
word climbs far past the 17 releases the executor ever writes, which means it is
waiting for a release that has not been submitted — the exact condition
`d3d8ltcg-device-context.md` describes as "waits for a release nothing has
submitted". Mirroring the fence word into the latch cannot fix that; the release
has to actually arrive, or the wait has to be bounded.

## Phase B attempt 2 — timeout-armed latch (also failed)

`RECOMP_FENCE_LATCH=stuck`: leave the latch alone while the fence word is
moving, and only force agreement after 50 ms of no movement. 375 flips against
a 358-flip baseline — noise. Toolkit commit `6671619`, default off.

**Two failures, so per the ground rules this line of attack is parked.** The
latch is not the blocker. What is left is the documented one: replace the wait
so it terminates, reproducing the function's non-spin tail.

## CORRECTED DIAGNOSIS — the new-game hang is not the D3D fence

Everything above this line about `sub_001DF2D0` being the blocker was inherited
from older notes and is **wrong for the current build**. Measured with a proper
profile (779 samples, `RECOMP_SELF_PROFILE=200`):

```
59.44%  (outside any function)     <- MMIO trap fast paths
19.77%  veh_sighandler             <- the fault handler itself
11.94%  sub_001E1E86               <- the guest loop generating them
 1.28%  nv2a_ack_busy_bits
```

`sub_001DF2D0` does not appear at all. ~79% of the process is servicing MMIO
faults, and the faulting addresses are:

| Xbox VA | count | what it is |
| --- | --- | --- |
| `0xFE802000`, `0xFE801000` | 13,762 | MCPX south-bridge registers |
| `0xFEC0011B`, `0xFEC0017B`, `0xFEC00115`, `0xFEC00174`, `0xFEC00175`, `0xFEC00170`, `0xFEC00114`, `0xFEC0017C` | ~25,000 | AC97 channel control/status bytes |

And it is a hang, not slowness: over 150 s the flip count stayed frozen at 367
while faults climbed to 135,584. The main thread is parked in a guest loop that
polls an AC97 channel status byte that never reaches the value it wants, and
every poll costs a signal because the AC97 page is permanently read-only so
writes can be trapped.

So there are two separate problems, and only one of them is the blocker:

1. **Blocker:** the AC97 channel-ready bit never satisfies the title's poll.
   Same family as Steps 13/14, different register set — those fixed the AC97
   *codec* reset at `0xFEC00130`; this is the *channel* status bytes.
2. **Not the blocker but very expensive:** every AC97 or MCPX read costs a
   signal. ~930 faults/second, ~79% of CPU. Fixing (1) without fixing this will
   still crawl.

Phase B (fence replacement) is **deprioritised**, not abandoned: the fence may
still matter once audio stops eating the machine, but it is not what stops
new game today.

## gdb attach works on the running process — and it overturns the audio theory

The standing note said gdb is unusable with `dah_recomp`. That is true only for
*starting* it under gdb, where the fixed-address window `mmap` fails with
ENOMEM. **Attaching to an already-running process is fine**, and it is far better
than fprintf probes:

```bash
RECOMP_HEADLESS=1 RECOMP_KEY_PRESS="0x0D:2:14" timeout 150 ./build/dah_recomp &
sleep 55
gdb -batch -p $(pgrep -x dah_recomp) -ex 'set pagination off' \
    -ex 'handle SIGSEGV nostop noprint pass' -ex 'continue' -ex 'bt 8'
```

`handle SIGSEGV nostop noprint pass` is required, or gdb stops on every emulated
MMIO fault.

The main thread's real stack:

```
#0 veh_sighandler                       ← servicing an MMIO fault
#2 sub_001E1E86            recomp_0046.c:28639   MEM32(edx) = eax
#3 D3D_SetTileNoWait       recomp_0046.c:9735
#4 CDevice_InitializeFrameBuffers  recomp_0046.c:18637
#5 D3DDevice_Reset         recomp_0046.c:7886
#6 sub_000E0510            recomp_0021.c:22252
#7 sub_000E3BE0            recomp_0022.c:10284
```

So the main thread is inside **`D3DDevice_Reset` re-initialising frame buffers**,
storing to register addresses that fault. The stuck audio voices are downstream
of that, not the cause — the whole MCPX/AC97 line of investigation was chasing a
symptom. `sub_001E1E86` is reached from `D3D_SetTileNoWait`, i.e. it is D3D
video-memory tiling code, not an audio path.

Caveat on what gdb can tell you: the guest registers are C locals in the lifted
code and the build is `-O2`, so `print eax` says "No symbol in current context"
and `info registers` shows *host* registers that mean nothing. gdb gives you
stacks and faulting instructions, not guest register values. For values, go back
to probes.

######## The toolkit already has this exact mechanism — `NV2A_ACK[]`

`third_party/xboxrecomp/src/kernel/xbox_memory_layout.c:424` documents a table-driven
GPU-acknowledgement facility, and its comment answers the honesty question this note
kept circling:

```c
/*  mov  [eax+0x100410], edx     ; set 0x10000
 *  L: test [eax+0x100410], 0x10000
 *      jne  L                   ; wait for the GPU
 *
 *  Clearing those bits from a thread is not a hack around the handshake, it is
 *  the handshake: on hardware the GPU clears them asynchronously, which is
 *  exactly what this does. Work that would have been submitted is being done by
 *  the D3D11 layer instead, so acknowledging immediately is honest.
 *
 *  ponytail: table-driven, extend as more handshakes turn up. A spin on a bit
 *  that is not listed still hangs -- run the title and the watchdog sample will
 *  name the register. */
static const struct { uint32_t offset; uint32_t busy_mask; } NV2A_ACK[] = { ... };
```

So "is clearing the word a lie?" has a documented answer: **no, provided the work it
stands for is actually being done.** The toolkit's rule is that immediate
acknowledgement is honest when the submission is serviced by the emulation layer.

**The gap:** `NV2A_ACK[]` is keyed by an offset into the **NV2A aperture**
(`0xFD000000 + offset`). Our mailbox is at `0x80774810` — contiguous guest RAM, not
an aperture register. So the mechanism exists but does not cover this case, and the
work is to extend it from "aperture register busy bits" to "RAM-resident handshake
word", or to establish that this particular word is serviced by the NV2A driver path
the bridge already models.

Before extending it, confirm the honesty condition holds for request state 3: is the
work it represents pushbuffer/GPU work that `RECOMP_PB_EXEC` genuinely completes? If
it is, immediate clear is correct by the toolkit's own standard. If it is not, the
clear must be gated on the thing that actually finishes the work.


Two corrected searches over the full disassembly:

1. `add reg, 0x810` — **exactly one site in the whole image: `0x001F072C`, the
   posting site itself.** (The first attempt returned nothing because the disassembly
   pads columns with trailing spaces, so an anchored `$` never matched.)
2. `+ 0x810]` displacement — two sites, both on an unrelated structure, neither
   storing 0.

So **no code in the lifted image ever clears this mailbox.** The consumer is not
missing because it is unscheduled; it is missing because it is not in the game
executable. On real hardware it would be serviced by something outside the lifted
image — the Xbox kernel or the NV2A driver's interrupt/DPC path — which is exactly
the layer this project emulates.

That reframes the fix: it belongs in the bridge/toolkit, not in game code, and it is
the same class of work as the AC97 and MCPX audio handlers already implemented here.

Also worth correcting: `3` is not a request code. The disassembly at the post site is
a memcpy tail with a cheap immediate load:

```asm
0x001F0720  shr ecx, 2
0x001F0723  rep movsd dword ptr es:[edi], [esi]   ; copy dwords
0x001F0725  mov ecx, eax
0x001F0727  push 3
0x001F0729  pop eax                               ; eax = 3 (immediate load)
0x001F072A  and ecx, eax                          ; low 2 bits = byte remainder
0x001F072C  add ebx, 0x810
0x001F0732  rep movsb                             ; copy remainder bytes
0x001F0734  mov dword ptr [ebx], eax              ; store 3
```

So the routine copies a payload and then stores the constant 3 as a **state marker**,
and waits for it to return to 0 — a submitted/complete handshake word, not a command
opcode. `len=0` in the probe just meant the payload was already consumed by the dword
pass.


The disassembly lives at `third_party/xboxrecomp/tools/disasm/output/asm/` (Intel
syntax, `mov eax, dword ptr [edi + 0x810]`). Searching every `.asm` for a `+ 0x810]`
**displacement** finds only two instructions in the whole image:

```
0x001E5C4B  c7871008000040000000   mov dword ptr [edi + 0x810], 0x40
0x001E5CBB  8b8710080000           mov eax, dword ptr [edi + 0x810]
```

Both belong to a different structure (they write `0x40`, not our request code `3`),
and neither is our mailbox. **No instruction anywhere stores 0 through a `+0x810`
displacement.**

That is not evidence the consumer is absent — it means the query was wrong. The
posting site reaches the mailbox with a runtime `add ebx, 0x810`, not a memory
displacement, so a consumer written the same way would also use `add`. The correct
search is for `add reg, 0x810` (encoding `05 10 08 00 00` / `81 C? 10 08 00 00`),
then check which of those sites stores 0 through the result.

Worth keeping: when a static search comes up empty, check that the search matches how
the compiler actually emitted the address before concluding the code does not exist.


`gdb` `thread apply all bt` on a stalled run, seven threads:

| Thread | Doing |
|---|---|
| 1 | main (guest) |
| 2 | guest thread in `xbox_NtWaitForSingleObjectEx(0x5a000020, INFINITE)` |
| 3 | `kernel_timer_thread` — `xbox_HostTimerSleepNs` |
| 4 | `dah_sem_thread` — publishes the write semaphore once, then `usleep(1000)` polls |
| 5 | `mcpx_apu_frame_thread` — `SleepConditionVariableCS(..., INFINITE)` |
| 6 | `SDLAudioP15` — `DUMMYAUDIO_WaitDevice` |
| 7 | `nv2a_ack_thread` — `Sleep(ms)` loop |

Every host helper is accounted for and doing its own job; `dah_sem_thread` idling is
correct behaviour (it publishes the semaphore target once and then only watches for
the device pointer changing). So **there is no thread that could service the
mailbox** — the consumer has to be guest code that never gets scheduled, which fits
the earlier observation that only two guest workers were ever created and both are
the ones spinning.

This also means the two spinning threads and thread 2 are the entire guest-side
activity: main waits on the workers, workers wait on a mailbox, and nothing is left
who could answer it.


Probe at the post site (`recomp_0047.c:24373`), printed once:

```
[POST] code=3 ebx=0x80774810 len=0 esi=0x80778868 edi=0x80798DE4 ebp=0x00F7FCA4
```

`len=0` — the `rep movsb` copied nothing, so this is a **pure request code with no
payload**. `esi`/`edi` match the watchdog's registers, and the mailbox is at `+0x810`
inside a structure at `0x80774000`. Posted exactly once.

The consumer is not findable statically (it computes the address through the same
pointer chain), and only two threads were created, both running the same worker
routine:

```
[KERNEL] PsCreateSystemThreadEx #1: routine=0x000B3F79 ctx1=0x000B2747
[KERNEL] PsCreateSystemThreadEx #2: routine=0x000B3F79 ctx1=0x000DD5B0
```

So the picture is: **main thread waits INFINITE on those workers; the workers are
the two threads spinning on the mailbox; nobody services the mailbox.** That is a
three-way wait, and it looks like a missing participant rather than a slow one —
nothing in the run ever writes the word.

Answering the question this was chasing: "do we solve it by using our GPU?" — not
directly. There is no payload and it is not a pushbuffer submission, so the GPU path
(`RECOMP_PB_EXEC`, and the deferred SDL3 renderer) does not reach it. The fix has to
be whatever consumes request code 3. If that turns out to be "the GPU finished",
completing it honestly is right; if it is a resource or asset request, clearing the
word would be a lie.

Next step: identify the consumer by finding every guest function that reaches the
`*(*(x+8)+0x10) + 0x810` chain — `xrefs.json` in `tools/disasm/output/` should give
the callers of the accessor, and the consumer will be a *reader* of that offset.


Reading the lifted code just above the loop (`recomp_0047.c:24350-24376`) settles the
shape. The code computes the mailbox address, **writes a request into it**, then
spins for the consumer to clear it:

```c
    ebx = ebx + 0x810;
    ...  /* rep movsb: copies ecx bytes from esi to edi */
    MEM32(ebx) = eax;            /* post the request */

loc_001F0736: ;
    if (CMP_NE(MEM32(ebx), 0)) goto loc_001F0736;   /* wait for the consumer */
```

So this is **not** the `requested > available` space check from the docs — it is a
mailbox: write a code (observed `3`), optionally copy a payload, then wait for the
consumer to zero it. The documented `device+0x30 = device+0x2C` self-referencing fix
would not help here, and applying it blindly would have been wrong.

Timing, from a gdb hardware watchpoint attached 0.4 s after start:

```
AT-ATTACH val=3
Hardware watchpoint 1: -location *$a      (never fires in 50 s)
```

The word is already 3 at 0.4 s and is never written again, so the post happens in
very early init and **no consumer ever clears it**. A watchpoint cannot catch the
posting because it cannot attach early enough, and the process cannot be started
under gdb (fixed-address guest mmap fails).

**Next step:** probe the write site at `recomp_0047.c:24373` (`MEM32(ebx) = eax`)
printing `ebx`, `eax`, `esi`, `edi` and `ecx` (the payload length and address). That
names what is being requested and where the payload is, which is what identifies the
consumer that should be running. The consumer is a guest thread, not the host
`nv2a_ack_thread`.


Walking the caller chain statically:

```
sub_001EC953 -> sub_001F083C -> sub_001F05CF   (the spin loop)
```

All three are in `0x001EC–0x001F0`, which is the **D3D8LTCG runtime region**, not
game code — the game's worker was `0x000B3F79`, a different region entirely. So the
thing spinning is the stock XDK D3D library waiting on the GPU, and the toolkit docs
name that pattern:

> `docs/technical/d3d8ltcg-device-context.md:81` — "The D3D8LTCG code contains a
> **spin-wait loop** at the push buffer management level":
>
> ```c
> do {
>     gpu_read = MEM32(MEM32(device + 0x30));
>     available = pb_write_seq - gpu_read;
> } while (requested > available);
> ```
>
> "On real Xbox hardware, the GPU consumes push buffer data and advances the read
> pointer. In a recompilation without a real GPU, this loop spins forever."
>
> **Documented fix:** `MEM32(device + 0x30) = device + 0x2C;` — point the read
> pointer at the write-sequence counter itself, so `gpu_read == write_seq`,
> `available == 0`, and the space check always passes.

The doc also says this is stock XDK, seen in other titles, and to *replace the fence
wait rather than wrap it*.

**Discrepancy to check first:** this project's `dah_nv2a_sem_start()` publishes
`dev+0x30` as a pointer to a **semaphore** (`0x8080C000` in the earlier session,
`0x80002000` in the current log), not as `device + 0x2C`. That was the right fix for
`D3D_BlockOnTime`, but this loop dereferences `device+0x30` **twice**
(`MEM32(MEM32(...))`) and compares against a write sequence — a different contract.
Our own spin shape is `while (*(*(this+8)+0x10) != 0)`, i.e. waiting for a word to
reach 0, which is not literally the space-check loop above, so confirm which of the
documented loops this is before applying the documented fix.

This is the third time this line of work has ended with the answer already in the
toolkit docs. Searching them first is not a formality.


Probe at the loop (`sub_001F05CF`, `recomp_0047.c:24375`):

```
[SPIN] ebx=0x80774810 val=0x00000003
```

The loop waits for the word to become 0; it sits at 3. The address matches the
watchdog's `ebx=80774810`, so this is the same stall. It is a runtime-computed heap
pointer into the contiguous window, not an immediate — grepping the lifted code for
`0x80774810` finds nothing, so the writer cannot be located statically.

**A gdb hardware watchpoint settles the question.** Attach to the running process,
compute the host address from the global `g_xbox_mem_offset` (observed
`0x7f2888800000`, varies with ASLR), and watch:

```
set $a = (unsigned int*)((unsigned long)g_xbox_mem_offset + 0x80774810)
watch -l *$a
continue
```

Attached 3 s after start, the watchpoint **never fired in 60 s**. So the word is not
merely uncleared late — nothing writes it at all during the run. The producer that
should set or clear it never executes.

So the question is no longer "who writes this" but "what was supposed to run and
did not". Value 3 looks like a state, not a counter. Productive next moves:

- find what writes 3 (it is already 3 by the time we attach, so attach earlier or
  watch from process creation via `RECOMP_WATCHDOG_SECS` plus a store trace once the
  generator half is ported);
- identify the structure: `ebx` is loaded from a pointer chain, so walking it in
  gdb from a thread in the loop will name the owning object;
- check whether the third worker that would do the work was ever spawned — the trace
  shows only two `PsCreateSystemThreadEx` calls.


`gdb` attach with `thread apply all bt 12` put two threads in the same lifted
loop, `src/recomp/gen/recomp_0047.c:24375`, inside `sub_001F05CF`:

```c
loc_001F0736: ;
    _fa = (uint32_t)(MEM32(ebx)) & 0xFFFFFFFFu;
    _fb = 0;
    if (CMP_NE(_fa, _fb)) goto loc_001F0736;   /* jne */
```

That is a guest **busy-wait**: `while (*(uint32_t *)ebx != 0) ;`. Two threads sit
in it. So the game is not blocked on a kernel object at all in the interesting
sense — the worker spins on a dword that nothing ever writes, and the main thread
waits INFINITE for that worker to exit. The `NtWaitForSingleObjectEx` on
`0x5a000020` is downstream of this, not the cause.

This is the first blocker in this whole line of work that is a plain "who was
supposed to write this word" question, which makes it the right first target:

1. Print `ebx` at the loop to get the guest address being polled.
2. Find the writer. This is exactly what the ported store tracer is for — it is
   guest RAM, not MMIO, so it is in scope; it just needs the generator half, or a
   hand-placed `recomp_store_log()` at candidate sites.
3. Likely candidates: a completion flag written by an ISR/DPC, a pushbuffer ack, or
   a worker-to-worker handshake where the peer worker is the other thread seen in
   the same loop.

Note both threads being in the same loop suggests a handshake where each waits for
the other, or two workers waiting on a third that never ran.


The kernel trace puts the wait in context — it is the very next call after a
thread spawn:

```
[KERNEL] PsCreateSystemThreadEx #2: routine=0x000B3F79 ctx1=0x000DD5B0 ctx2=0x0025B1F4
[KERNEL] PsCreateSystemThreadEx: spawned worker 0x000B3F79 (ctx=0x000DD5B0, stack top 0x01110FF0)
[KERNEL] NtWaitForSingleObjectEx: token=0x48000002 handle=0x5a000020 timeout=INFINITE
```

`0x5a000020` is not a bridge handle (those are tagged `0x48000000`,
`kernel_bridge.c:4047`), and the ordering says what it is: the main thread spawns
worker routine `0x000B3F79` and then blocks until that worker exits. **The worker
never completes**, so the join never returns. That is why the game is parked at
1568 icalls with no rendering — an init worker is stuck.

This also explains why vblank changes nothing: the worker is stuck long before
anything would enable PCRTC interrupts.

**Next step:** the watchdog only dumps the main thread, so the worker's stack is
the missing piece. Get a per-thread dump (gdb attach works on a running process:
`gdb -batch -p $(pgrep -x dah_recomp) -ex 'handle SIGSEGV nostop noprint pass'
-ex 'thread apply all bt 6'`) and find where worker `0x000B3F79` is blocked. Its
stack top is `0x01110FF0`, which identifies the thread among the host threads.


`RECOMP_VBLANK` unset, empty or `0` means **no vblanks at all** (`kernel_bridge.c:3055`).
We had never set it. Setting it does produce a correct frame clock:

```
RECOMP_VBLANK=paced
  [NV2A] vblank 600:  last 600 in  9983 ms, gap 16.6-16.7 ms, ack give-ups 0
  [NV2A] vblank 1200: last 600 in 10000 ms, gap 16.7-16.7 ms
```

60.0 Hz exactly. **It does not unblock the game.** The watchdog after
`RECOMP_VBLANK=paced` is byte-for-byte the same stall: 1568 icalls, same
registers, same `FE000168`. So the INFINITE wait is not waiting for a retrace.

Two secondary observations worth keeping:

- `RECOMP_VBLANK=1` logs `[NV2A] vblank -> ISR declined it` — the title's ISR is
  installed and actively refusing the interrupt.
- `RECOMP_VBLANK=paced` logs `vblank held: PCRTC_INTR_EN_0 off` — the title has
  not enabled the PCRTC interrupt, so it is deliberately not taking retraces yet.

That reframes the stall: the game is not waiting for a vblank it never gets; it
has not turned vblanks on, which suggests it is blocked on something *earlier*
than the frame loop — some init step that would have enabled them.

Still worth doing regardless of this blocker: decide whether `RECOMP_VBLANK=paced`
should be a default in `main.c` alongside the other `RECOMP_*` defaults, since a
title that does enable PCRTC interrupts currently gets no frame clock at all.


The watchdog said the main thread is parked, not spinning — 1568 icalls total, and
`recent ICALL targets: FE000168` repeated (kernel slot `0x168/4` = 90). The kernel
trace says what it is parked on:

```
[KERNEL] NtWaitForSingleObjectEx: token=0x48000002 handle=0x5a000020 timeout=INFINITE
[KERNEL] KeConnectInterrupt: vector 3 -> routine 0x001E0CC0 context 0x001EA598
[KERNEL] KeConnectInterrupt: vector 5 -> routine 0x001F1632 context 0x01111214
[KERNEL] KeConnectInterrupt: vector 6 -> routine 0x001F729A context 0x01111230
```

Vector 5 is AC97 audio and its context `0x01111214` is the same value the watchdog
printed in `edx`, so this is the same stall seen from two sides. The game connects
its interrupt handlers and then blocks forever on an event.

**The toolkit has a vblank mechanism and it is not firing.** `kernel.h` defines
`XBOX_IRQ_VBLANK`, `xbox_VblankCount()`, and an `[IRQ]` summary line printed once
per 600 vblanks — and the log contains no `[IRQ]` or vblank line at all.

**Hypothesis, stated as a hypothesis:** vblank is raised per flip, but the title
waits for a vblank before it issues its first flip. That is a deadlock, and it
would explain 0 flips with no crash. Test it by finding what calls the vblank
raise and whether it is gated on a flip having happened; if so, start a timer
thread that raises `XBOX_IRQ_VBLANK` at ~60 Hz independent of flips.

Note the earlier "title screen renders, 823 flips" baseline predates this state,
so it is not evidence the vblank path ever worked here.


After the group-1 fix the game reaches `sub_001F6A38+0x193` and dies there. The
APU's own diagnostic names it exactly:

```
[APU] MMIO decode fail at PC=0x1ce5473 insn=180204F7 offset=0x2000
```

Bytes `F7 04 02 18 ...` = `testl $imm32, (%rdx,%rax,1)` — a **read** of MCPX
audio DMA register `0xFE802000`. `veh_instr_is_write` classifies `0xF7` as `-1`
and `mmio_emulate_x86_64` (`src/platform/mmio_decode_x86_64.h:241`) has no case
for the `0xF6/0xF7` group, so `apu_decode_and_handle` returns false.

**Why that is fatal rather than merely unmodelled:** in `xbox_PosixMmioFault` the
APU branch is

```c
if (va >= MMIO_APU_BASE && va < MMIO_APU_END)
    return g_apu_state && apu_hook_handle_mmio_posix(ucv, fault, va, 0);
```

It `return`s the verdict, so an address *inside* the range that the APU cannot
handle is never offered to anyone else — unlike the OHCI path, which was made
fall-through in this line of work. A range owner that cannot handle a fault should
not convert "not modelled" into "fatal".

Two independent fixes, in order of value:

1. Add `0xF6/0xF7` to `mmio_emulate_x86_64`: `/0` is `test` (read-only, imm8 for
   `0xF6`, imm32 for `0xF7`), `/6,7` are `div/idiv` (also reads). Mirror an
   existing read case for the RIP advance and register writeback.
2. Make the APU branch fall through when it cannot handle, as OHCI now does, so a
   decode gap degrades to the generic fallback instead of killing the title.

Also: the plan's "title screen renders, 823 flips" baseline is **stale** — plain
boot at HEAD crashed at `0x1804`. Re-measure before trusting any flip count.


Proven by probes, not inferred (`ae4f038`, now reverted by `git revert`):

1. `mmio_fault_va` translates the fault correctly: `[MMIOVA] fault=0x7F...1804
   va=0xFD001804`.
2. Execution gets past APU and AC97: `[MMIOVA] va=0xFD001804 past APU+AC97`.
3. **OHCI does not own it** — the `OHCI owns` probe never fired, so the earlier
   OHCI-superset theory was wrong.
4. The NV2A branch is reached and calls the handler (`[NV2ABR] ... calling`), but
   it never returns (`handled=` never printed).
5. The second `[CRASH]` at `0xFFFFFFFFFFF9FE3C` is **inside** the handler — a
   garbage RIP resume, not `print_guest_context` as first assumed. With the branch
   reverted the run shows one clean crash again.

Root cause: `nv2a_hook_handle_mmio(PCONTEXT ctx, ...)` takes a **Windows-layout
`CONTEXT`** (`ctx_reg64` reads `ctx->Rax`, `ctx->Rcx`, …; `xbox_winnt.h:177`),
not a POSIX `ucontext_t`. Casting `(PCONTEXT)ucv` makes it read `ucontext` bytes
as registers, decode against a bogus RIP, and resume at garbage.

**The actual fix:** the compat layer already has the bridge — `veh_fill(CONTEXT*,
const mcontext_t*)` and `veh_store(mcontext_t*, const CONTEXT*)` at
`win32_compat.c:2482`/`2495` — but both are `static`. Either export them, or add a
POSIX entry point in `nv2a_mmio_hook.c` that takes the `ucontext`, fills a local
`CONTEXT` via that bridge, calls `decode_and_handle`, and stores the result back.
The second route is cleaner: it keeps the register-layout knowledge in the file
that owns it, and matches how `veh_sighandler` already does it.

Until then NV2A writes to `0x1804` stay fatal, which is the honest state: a clean
report beats a resume at garbage.


Lifted body (`src/recomp/gen/recomp_0046.c:27227`):

```c
loc_001E1831: ;
    MEM32(ecx) = 0xFD000000u;      /* not the fault: ecx is guest RAM */
    eax = MEM32(0xFD001804u);      /* read NV2A + 0x1804 -- succeeds, PROT_READ */
    eax = eax | 4;                 /* set bit 2 */
    MEM32(0xFD001804u) = eax;      /* write it back -- THIS faults */
    MEM32(-44039872) = 0;          /* 0xFD400000 */
    MEM32(-50294464) = 0;          /* 0xFD000000 */
```

So the guest instruction is `or dword [0xFD001804], 4` — opcode **`0x81 /0`**
(`or Ev, Iz`). `decode_and_handle` in `nv2a_mmio_hook.c` dispatches on
`opcode[0]` for `0x88/0x89` (mov), `0x08/0x09` (or) and `0x20/0x21` (and) — it
has **no `0x81` (or/and/xor with a 32-bit immediate) form**, so it cannot decode
this and returns false, which is why the fault stays unattributed.

Note the lift splits the read-modify-write into a separate load and store, so the
host store is a plain `mov [abs], reg` (`0x89`) — which *is* handled. That means
the decode-failure theory needs confirming before acting on it: the next step is
one `fprintf` in the NV2A branch added in `ae4f038` to print whether the branch
is reached and what `nv2a_hook_handle_mmio` returned. Do that before widening the
decoder.

Also: the second `[CRASH]` line in the new-game log is a **host** fault
(`0xFFFFFFFFFFF9FE3C`, sign-extended) — our own reporter dying inside
`print_guest_context` while reporting the real fault. That is a separate bug in
`main.c`'s reporter and it masks the actual fault site.


Traced to the mechanism, not guessed:

- The boot log says `[NV2A] register aperture write-trapped: 0x7f61c6000000 (16
  MB)` — the whole NV2A aperture is a **read-only** page, so reads succeed and
  every guest write faults by design. Set up in
  `src/nv2a/nv2a_mmio_hook.c` around line 514.
- `xbox_PosixMmioFault()` (`src/kernel/xbox_memory_layout.c:932`) dispatches
  **APU, AC97 and OHCI only — there is no NV2A branch**. So an NV2A write that
  reaches the generic handler is not attributed, `main.c` prints the report and
  the process dies.
- Therefore `sub_001E1831+0x2B` writing `NV2A + 0x1804` (NV_PBUS, the
  framebuffer aperture registers) is fatal for want of a dispatch branch, not
  because the register is unemulated.

**Next step:** find the function in `nv2a_mmio_hook.c` that already services
these traps — the tile writes to `0x400900` demonstrably work, so a handler
exists and is reached by some other route — and add an NV2A branch to
`xbox_PosixMmioFault` that routes `XBOX_NV2A_BASE..+XBOX_NV2A_SIZE` to it. Start
by reading `nv2a_mmio_hook.c` near line 514 and grepping that file for the
handler it installs; the earlier `^(int|void) ... (ucv|fault|sig)` grep found
nothing, so the signature is different from what was assumed.


`tools/run_newgame.sh` ends in a segfault by design, and the crash report names
the site precisely:

```
[CRASH] signal 11 at RIP=..., fault addr=0x7F61C6001804 (access)
  in sub_001E1831+0x2B
```

Xbox fault VA **`0xFD001804`** — NV2A + `0x1804`, which sits in the **NV_PBUS**
block (the framebuffer aperture registers live around `0x1000`–`0x1C00`: FB
config, offset, limit). The toolkit has no handler for it, so the access is not
attributable to MMIO and the run dies instead of resuming.

This is the first concrete, actionable blocker found for new-game, and it is a
missing-register gap rather than a logic bug. **Search the toolkit docs for
`0x1804` / PBUS / FB aperture before writing anything** — a register the title
reads during a device reset is exactly the sort of thing `d3d8ltcg-device-context.md`
may already describe.

Note the earlier `sub_001E1E86` tile-write finding is the same code region
(`0x001E1xxx` is the D3D device-reset area), so the two are the same subsystem.

## Store tracer port — landed, disabled

`recomp_store_trace.c` + `templates/runtime/recomp_store_trace.h` are ported and
compile clean against v0.18.0 with three shims (the `RECOMP_TRACE` keys parsed
locally, `recomp_exit_hook_add` no-op since `atexit` covers POSIX, and
`recomp_fatal_on_death` no-op). `nv2a_pb_flips()` was added to `nv2a_pb_exec.c`
for its periodic flush. It is **commented out of `src/kernel/CMakeLists.txt`**
until there is a caller, because:

- the generator half (`--trace-stores`) is not ported, so nothing emits rows;
- **it cannot trace MMIO.** `recomp_store_log()` reads the value back from guest
  memory, and an MMIO address has no host mapping — pointing it at `0xFD400900`
  segfaulted. It is a guest-RAM tool: device struct, semaphore, pushbuffer.
- `templates/runtime` must **not** go on the kernel target's PUBLIC include path;
  it shadows the generated `recomp_types.h`. It is scoped to the one file via
  `set_source_files_properties`.


Found via the burnout3-recomp reference, not our own docs — which is the point.

- **`RECOMP_WATCHDOG_SECS=<n>`** — already in our toolkit, works, and is the best
  hang tool here: guest regs, guest stack dump, ICALL ring and NV2A PUT/GET, all
  at the hang. Use it before any probe or gdb attach.
- **`--trace-stores`** — **not** in our toolkit; fork-only
  (`references/blinx2-xboxrecomp`, `apexJCL/xboxrecomp` @ `blinx2/portability`,
  based on v0.16.0). Port cost, measured rather than guessed:

  | piece | ours | fork | note |
  | --- | --- | --- | --- |
  | `recomp_store_trace.c` | — | 540 lines | the tracer |
  | `templates/runtime/recomp_store_trace.h` | — | 4 KB | the lifted-code half |
  | `tools/recomp/store_trace.py` | — | 5.6 KB | reader |
  | `recomp_exit_hook.h` | **have it** | — | no work |
  | `recomp_env.h/.c` | — | 912 lines | shim it: only `recomp_env()` and `recomp_env_ulong()` are used, both parse `RECOMP_TRACE=k=v` |
  | `recomp_fatal.h/.c` | — | 463 lines | **additive reporting only** — it defers to handlers the game installed, so it does not fight the crash handler fixed in `bcd66c2`; can be skipped initially and the on-death flush added later |
  | generator `--trace-stores` | — | `__main__/lifter/translator.py` | the real risk: their lifter is v0.16.0, ours v0.18.0 |

  Cheapest useful order: runtime + shims first (no generator needed —
  `recomp_store_log()` can be called by hand from lifted code, which already
  beats an `fprintf` probe: ring-buffered, thread-safe, flushed by the watchdog),
  then the generator only if a case appears that needs whole-program coverage.
  Runtime keys: `RECOMP_TRACE=stores=LO+LEN`, `stores_out=PATH`, `stores_max=N`.
- Other fork commits worth a look: `kick_nap` (ack-loop yield/spindelay),
  `pb_exec: trim the walker's per-word decode overhead`, `recomp: assign flags at
  unknown joins`, and `d3d11: dxvk-native build of the D3D11 backend on Linux` —
  a real GPU path on our architecture, which beats the SDL3 port in the deferred
  list.

## Next step — the retry is above the tile write, not at it

Making `NV_PGRAPH_TILE_STATUS` read idle was correct on its own terms but **did
not move the hang** (376 flips, unchanged; toolkit commit `3dc4a43`, kept
because it is right and free). No regression: 2.90 fps / 823 flips unchanged.

The reason it cannot have worked is visible in the stack: `D3DDevice_Reset` is
not stuck *inside* one reset — it is being **called over and over**. The tile
writes are simply what a reset does, so they dominate the profile while the
actual failure is that each reset does not satisfy whatever the caller checks.

So the next measurement is the return value and the caller, not the register:

1. What does `D3DDevice_Reset` return, and does the caller at
   `sub_000E0510` (`recomp_0021.c:22252`) treat it as failure and retry?
2. If it returns success and the game still re-resets, the retry is the game's
   own frame loop asking for a reset every frame — which means a surface or
   format check keeps disagreeing, and the thing to compare is what the reset
   produces against what `CDevice_InitializeFrameBuffers` asked for.

Probe the return value at the `RECOMP_ABI_CALL` site rather than inside the
function: guest registers are `-O2` C locals, so gdb cannot read them and every
value has to come from a probe in the generated code. The pattern that works,
including the include the generated chunk lacks:

```c
#define RECOMP_GENERATED_CODE
#include <stdio.h>   /* TEMPORARY PROBE */
...
    { static int np_; if (++np_ <= 24)
        fprintf(stderr, "[PROBE] #%d edx=0x%08X eax=0x%08X\n", np_, edx, eax); }
```

Generated code is untracked: hand-revert probes, `git checkout` will not help.


A probe at `recomp_0046.c:28639` (gdb could not read the guest registers, so this
had to be a probe) gave the values the store uses:

```
[TILEPROBE] #1 edx=0xFD400900 eax=0x00204001 esi=0xFD000000
[TILEPROBE] #2 edx=0xFD400910 eax=0x0045C003 esi=0xFD000000
[TILEPROBE] #3 edx=0xFD400900 eax=0x00204001 esi=0xFD000000
...
```

`esi = 0xFD000000` is the NV2A register base, so the stores go to PGRAPH
`0x400900` and `0x400910` — the **tile engine** registers (`TILE_BEGIN` and
`TILE`/`TILE_STATUS`). `D3D_SetTileNoWait` programs a block-linear↔linear tile
operation and needs the engine to report completion.

`grep -rn "0x400900|0x400910|TILE_BEGIN|TILE_STATUS" third_party/xboxrecomp/src/`
returns **nothing**. The toolkit does not model the tile engine at all, so every
access to that window faults into the generic MMIO path and the title never gets
a completion it recognises. The repeated identical values are the title retrying.

What to implement, in the toolkit's NV2A register read/write path:

- accept writes to `0x400900`–`0x400910` (begin, end, block-linear, kick) and
  record them;
- make the status read report **not busy and not dirty**, since a tile operation
  that is accepted and immediately complete is exactly what a CPU rasteriser
  needs — there is no real tile engine to wait for;
- re-measure: the expectation is `D3DDevice_Reset` finishes and new game gets
  past framebuffer init.

Note the two distinct fault sets that were conflated earlier: the main thread
faults in the NV2A range (`0xFD4009xx`), while `0xFE801000`/`0xFE802000` come
from elsewhere. The audio numbers were real but downstream.


## Superseded — the MCPX/AC97 line (kept so the reasoning is not lost)

`sub_001E1E86` is not AC97. Reading the lift (`recomp_0046.c:28503`, 494 bytes,
7 params): it computes `0xEA0000 | ((ch*4 + 0x10) & 0x1FFC)` and friends, and
writes `MEM32(base + 0x100244)`, `+0x100248`, `+0x400904`, `+0x400908`. That is
the **MCPX audio DMA channel** register block — physical `0xEA0000`, which the
Xbox maps at virtual `0xFE802000`. So the faulting `0xFE802000`/`0xFE801000`
accesses are the title programming audio DMA channels, and this function is
called over and over because the DMA never makes progress.

Who owns what:

- our POSIX trap in `src/main.c` only claims `0xFD000000..0xFE000000` (NV2A).
- `0xFE800000..0xFE87FFFF` (MCPX APU) is the toolkit's `apu_mmio_hook.c`, backed
  by `mcpx_apu_init_standalone()` — which does initialise here (the log shows
  `Using SDL2 audio backend`).
- `0xFEC00000` (AC97) is the AC97 write trap.

So the writes are serviced, not lost. The likely failure is that the APU model
never advances the channel's current-address register, so the title's "has the
DMA moved?" check fails and it reprograms the channel forever.

Next measurement, and it needs to be exact: log the first ~50 accesses in the
`0xFE802000` page with offset, read/write and value. Page-aligned addresses in
the log are real offsets, not truncation — `0xFE801100` appears elsewhere, so
the handler prints exact addresses. If one offset is read repeatedly and never
changes, that is the register the APU model has to advance.

### Measured with the toolkit's own switch

`RECOMP_APU_TRACE=1` (no probe needed) prints a voice position dump, and it is
not moving:

```
[APU] voice 64 pos=1/31
[APU] voice 65 pos=1/31
[APU] voice 66 pos=1/31
[APU] voice 67 pos=1/31
```

5,999 identical lines over 60 s. Four voices, stuck at position 1 of 31, forever.
So the APU is accepting voices and never advancing them — which is consistent
with the title reprogramming the DMA channel endlessly.

**Open question that must be answered before fixing anything:** is
`sub_001E1E86` on the main thread or the audio thread? The profiler aggregates
all threads, so 11.94% could be a worker spinning while the main thread is
blocked on something else entirely. If it is the audio thread, the audio stall
is a symptom and the real blocker is still unidentified. Split the profile by
thread (the sampler already runs per-process; it needs a `tid` per sample and a
per-thread rollup) before writing another fix.

## Signal overhead is the bottleneck, and it is the main thread

Per-thread CPU from `/proc/PID/task/*/stat` after 55 s of the hang:

```
tid 845581 (main)   utime=1939 stime=3548
tid 845582          utime=1323 stime=4137
tid 845583 SDLAudioP15  utime=2 stime=0
(others: ~40 ticks each)
```

Two things follow.

1. **`stime` dwarfs `utime`** — 35 s and 41 s of kernel time against 19 s and
   13 s of user time. That is signal delivery, not emulated work. Every trapped
   MMIO access costs a fault/return round-trip through the kernel, and at ~930
   a second it dominates everything else.
2. **The main thread is one of the two hot threads**, so it is genuinely inside
   the fault-generating loop. The "maybe it is only an audio worker" worry from
   the previous section is answered: no.

So the fix with the largest expected effect is not modelling one more register —
it is **stopping the MCPX audio register page from being signal-trapped at all**.
The toolkit already has precedent for exactly this: the PFIFO `DMA_PUT`/`GET`
page is deliberately left writable ("ack thread reads it from RAM") so the
executor polls it in ordinary memory instead of taking a fault per access.
Doing the same for `0xFE800000..0xFE87FFFF` — real mapped memory the guest
reads and writes directly, with the APU model scanning it from its own thread —
removes the cost instead of reducing it.

Order of work:

1. Make the MCPX APU register window plain mapped memory; have the APU model
   read the channel registers it needs instead of being notified per write.
2. Re-measure. If the voices still sit at `pos=1/31`, the stall is inside the
   APU model's advance logic, not the transport — and it will now be cheap
   enough to instrument.

### The concrete shape of step 1 — MEASURED, and it is the wrong fix

`RECOMP_APU_TRACE` aside, a temporary opcode classifier in
`apu_hook_handle_mmio_posix` counted what the trapped accesses actually are, over
20,000 APU faults:

```
load=3558  store=13752  other=2690
```

**Stores are 69%; loads are 18%.** A `PROT_READ` shadow page removes loads, so
it would have bought about a fifth of the fault traffic — not the fix the
section above hypothesised. Recorded so nobody implements it expecting the big
number. It is still a reasonable small perf item later.

Stores cannot be removed by page protection: a store has to trap or the model
never sees it. The only way to cut them is to stop the title issuing them, and
it issues them because it is reprogramming audio DMA channels that never make
progress.

### What `pos=1/31` means, and where the bug actually is

From `apu_vp.c:1718`, the dump prints

- `pos` = `NV_PAVS_VOICE_PAR_OFFSET.CBO` — current buffer offset
- `/31` = `NV_PAVS_VOICE_PAR_NEXT.EBO` — end buffer offset

so voices 64-67 are on the active list, with a buffer that ends at 31, and a
current offset that never leaves 1. The voice processor is not consuming their
samples. That is the bug: not the transport, not the fence, not AC97.

Next step is inside the voice processor: find why an active voice's CBO does not
advance — either the voice is on the active list but not on the list the VP
walks, or it is walked and stalls on an empty segment. `RECOMP_APU_SSL_ADVANCE`
(`apu_vp.c:34`, "a stream voice passes through an empty segment") is the toolkit
acknowledging exactly that second case, so try it first: it is one environment
variable and it is the kind of thing this title would trip.

`MemoryLayoutInit` **unmaps** the APU window on purpose (`MMIO_APU_BASE`,
"what MemoryLayoutInit unmaps for the APU") so every access faults into
`apu_mmio_hook.c`. That is the design, not an oversight — but it means every
read costs a signal too.

The cheap version of the fix is to map the window `PROT_READ` instead of
leaving it a hole:

- reads stop faulting entirely and get whatever the APU model last published
  into the page — free, and correct as long as the model keeps the page fresh;
- writes still fault, so the model still sees every state change;
- the APU model gains one job: mirror its register state into the page after
  anything changes it.

That is the same trick the PFIFO `DMA_PUT`/`GET` page already uses, and it
removes the read side of ~930 faults/s rather than making each one cheaper.
Do this before touching the APU's advance logic; the stall may disappear with
the timing change, and either way the instrumentation afterwards is affordable.

## Phase AC97 — the AC97 channel poll (second priority)
`sub_001E1E86` is the guest loop generating the faults (11.94% of samples; the
profiler maps host RIP back to guest functions, which is the only way to get a
"guest PC" out of a static recompiler — there is no `g_eip`, and a comment in
`src/main.c` now says so where someone would otherwise reach for one).

Start by reading `sub_001E1E86` in `src/recomp/gen/` and finding which AC97
offset it polls and what bit pattern it wants. Then compare against
`ac97_clear_reset_bits()` in the toolkit, which currently clears the ready bit
at the written offset plus a fixed `0x10B..0x17B` sweep — the offsets actually
faulting here are `0x114/0x115/0x11B/0x170/0x174/0x175/0x17B/0x17C`, which may
or may not be covered.

Second, separate, problem: every AC97 and MCPX access costs a signal because the
AC97 page is permanently read-only so writes can be trapped. ~930 faults/s at
~79% of CPU. Worth its own fix (a readable backing page with the write trap
narrowed to the writable window), but only after the poll is satisfied.

## Phase B (deprioritised) — replacing the fence wait, if it ever matters again

Kept because the analysis is done and the fence may resurface once audio stops
eating the machine. Attempt 1 tried to make the wait *succeed*; attempt 2 made it
*terminate*: a manual override at `sub_001DF2D0` (0x001DF2D0) that reproduces the
function with the spin capped at 250 ms.

What is known about it, from the lift at `src/recomp/gen/recomp_0046.c:20700`:

- cdecl, 2 stack params, `fpo_leaf`. At entry `arg0 = [esp+4]` = device, and
  `arg1 = [esp+8]`; if `arg1 == 0` it skips the wait entirely.
- `edx = [dev+0x934]` register base, `edi = [dev+0x30]` semaphore pointer.
- spin: `while (((*[edi] << 2) ^ *(edx+0x400B10)) & 0x7C) ;`
- then, at `loc_001DF303`, it does real work: reads `DMA_GET` via
  `[dev+0x1C20]+0x44 | 0x80000000`, compares against `[dev+0x24]` and
  `[dev+0x28]`, then compares `[dev+0x30]`'s pointee against `[dev+0x2C]`.
  **The override must reproduce all of that** — it is a "how far behind" query,
  not just a spin, and its return value is used by `sub_001DF430`.

Caller is `sub_001DF430` (0x001DF430), cdecl leaf, reads `ecx`, called at three
sites (`0x001DF5A9`, `0x001DF5F9`, `0x001DF63F`).

Safer alternative if reproducing the tail proves fiddly: keep the generated
function and bound only the spin, by having the toolkit write a latch that
satisfies the test *after a timeout* — i.e. the same mechanism as attempt 1 but
armed only once the wait has run long enough to be a hang (>50 ms), instead of
ever tick.

## SDL3 GPU back end — milestone 0 done (clears)

The toolkit defines a render back end in `src/kernel/nv2a_backend.h`: three
functions (`clear`, `draw`, `flip`) plus an optional `present_sync`, registered
with `nv2a_backend_register()`. The executor hands the back end work already
decoded — surface, triangles in surface pixels (clipped at the near plane,
colour, `1/w`, texel-space UVs), one texture, and NV2A-native blend/depth/
cull/stencil state. Nothing in the toolkit implements it; DAH is the first.

This is the correct route to hardware 3D for a title like ours. DAH calls the
Xbox flat `D3DDevice_*` API (100 distinct entry points in the lifted code), so
bridging to the PC-shaped `xbox_d3d8` COM layer would mean reimplementing the
XDK surface — the pushbuffer back end is how the toolkit handles flat-API
titles, and Burnout 3 is the proof.

`src/dah_gpu_sdl3.c` implements milestone 0: colour clears on the GPU, with
`.draw = NULL` so the CPU rasteriser still draws and the picture stays correct
while the clear path is validated. Anything not supported on the GPU (16-bit
surfaces, depth/stencil-only clears) is filled on the CPU in this file, so
registering the back end never *loses* a clear.

Measured, 30 s at the title screen: **800 colour clears on the GPU, 0 CPU
fallbacks, 1 skipped** (the initial Z/stencil-only clear). Output correct, frame
rate unchanged (23.5 vs 22.7 fps).

Needs a real video driver — SDL's dummy driver has no GPU backend, and this
shell has no `DISPLAY`:

```sh
XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
SDL_VIDEODRIVER=wayland DAH_GPU_SDL3=1 ./build/dah_recomp
```

X11 fails here for want of an xauth cookie. Off unless `DAH_GPU_SDL3=1`.

Next is milestone 1: implement `.draw` for flat 2D batches, which flips the
executor out of the CPU rasteriser (`nv2a_pb_exec.c:807`) and makes the back end
own the frame. The three gotchas the toolkit documents for a back end are window
z compared as-is (no per-draw rescaling), stencil must be honoured, and culling
must be decided from projected positions.

## Log

(newest first, one line per meaningful step, with the commit hash if there was
one)

## Level-load stall: root cause (2026-12-01)

The farm level load stalls deterministically: `d:\blocks\sites\farm\stream.pkg`
stops at 16,712,197 of 18,364,424 bytes and never advances.

Causal chain, each link measured:

1. An undecodable trapped-MMIO instruction appears exactly once:
   `F7 04 02 18 00 00 00` = `testl $0x18,(%edx,%eax,1)` at `0xFE802000`.
   `0x18` is `NV_PAPU_SECTL_XCNTMODE`. The shared decoder in
   `src/platform/mmio_decode.h` accounts for a SIB byte when measuring
   instruction length but does not service the SIB form of TEST-immediate.
2. `xbox_PosixMmioFault()` cannot decode it, so it takes the documented gap
   path (`xbox_memory_layout.c:955`) and makes the whole page
   `PROT_READ|PROT_WRITE` so the title survives.
3. That page now holds the APU register block. Every later guest access to it
   lands in plain RAM and never reaches the APU model. This is why exactly one
   "undecodable" line appears: after the first, nothing faults any more.
4. Confirmed at the stall by reading the model directly:
   `g_state->regs[NV_PAPU_SECTL]=0`, `regs[NV_PAPU_SSL]=0`, `regs[NV_PAPU_ISTS]=0`,
   `set_irq=true`. The guest does write `0xFE802008` (SSL) and the SECTL block;
   the writes are simply not observed.
5. The APU posts `NV_PAPU_ISTS_SSLINTSTS` only when `ssl != 0` and
   `sample_count >= ssl` and `(sectl & XCNTMODE) != OFF` (`apu_core.c:1385`).
   With both registers stuck at zero that condition can never fire.
6. `CMcpxAPU_ServiceDeferredCommandsLow` (guest, `sub_001F0D51`) writes SSL and
   then loops on `KeStallExecutionProcessor(10000)` waiting for the completion
   flag. It never arrives, so the game's main thread never returns from
   `DirectSoundDoWork`.
7. Because the main thread never returns, it never releases the stream buffer,
   so the streaming thread blocks in `WaitForSingleObject` and the read pointer
   freezes.

Evidence for step 6/7, not just inference: during a farm stall the game's
per-frame manager tick `sub_0005A3C0` is called **zero** times in 22 s, and the
main thread's stack is identical across samples taken 6 s apart, all inside
`CMcpxAPU_ServiceDeferredCommandsLow`.

Fix, in order of preference:

- Teach `mmio_decode.h` the SIB form of `F7 /0` (TEST imm32). TEST's flags are
  fully determined by the value read, so the objection in the gap comment
  ("emulating the test without setting ZF would misbranch") does not apply to
  this opcode: compute `value & imm`, set ZF/SF/PF, clear OF/CF, skip the
  instruction.
- Failing that, stop the gap path from disarming a page that contains modelled
  registers. Making one unmodelled offset land should not silence the whole
  4 KiB block.

### Corrections to earlier notes in this file

- "Stall at 11,594,044" was the **menu** stream (`d:\blocks\shell\main\stream.pkg`)
  going idle, not a level load. Discard that number.
- A single backtrace showing the main thread in `KeStallExecutionProcessor` is
  not evidence of a wedge: `DirectSoundDoWork` stalls 10 ms every frame. The
  discriminator is whether the manager tick still runs, not where the stack
  happens to be.
- `[READ]` logging is capped at 500 lines; the fd position is the only
  trustworthy measure of where reading stopped.

## The APU fix landed: real bug, but it was not the stall (2026-12-01)

The decoder fix is committed in the fork as `a4fcd4d`. It works, and the
measurement comes from a core dump rather than a guess:

| | before | after |
|---|---|---|
| `[MMIO] undecodable` lines | 1 | 0 |
| `g_state->regs[NV_PAPU_SECTL]` | `0x0` | `0xf` |
| `g_state->regs[NV_PAPU_SSL]` | `0x0` | `0x800` |
| threads parked in `KeStallExecutionProcessor` | 1 | 0 |

The guest's sequencer programming now reaches the model and the audio wedge is
gone. **The level load still stalls at exactly 16,712,197 bytes.** The chain
above was a genuine defect on the path, not the cause of the stall.

What the stall looks like now, caught by attaching the instant the fd position
stops moving (`tools/catch_stall.sh`):

- The game loop is alive: the per-frame manager tick `sub_0005A3C0` runs.
- The main thread now reaches the loading state machine:
  `sub_0005A3C0 -> sub_000DAEC0 -> sub_000DE9F0 -> sub_000F0CE0 -> sub_000F09A0 -> sub_000D51D0`.
  `sub_000DAEC0` is the switch that dispatches the stream consumer, so that path
  is being entered now; it was not before.
- Inside it, `sub_000D51D0` executes a `rep stosd` with `edi = 0xFF666742`,
  unaligned, and faults. Guest regs at the fault: `eax=0 ecx=3 edx=0xC
  esi=edi=0xFF666742`.
- Freeze and crash are now one event: the stream stops and the process dies
  within seconds. Before the fix it froze and stayed frozen.

The crash destinations are not random. `0xFF666742`, `0xF800F804`, `0xE73A0842`
all sit in `0xE0000000+`, the AGP/MMIO half of the Xbox map, and nothing in the
memory layout maps an AGP aperture there -- `0xFE000000` is kernel thunks and
`0xFE800000` is APU MMIO. A fill aimed at the aperture faults instead of landing.
Current lead: either the title streams level data into an aperture we do not
provide, or a pointer that should name RAM is getting a high byte set upstream.

Retracting an earlier note: the stall position is **deterministic** at
16,712,197 across every run. "Varies between runs" compared it against
11,594,044, which was the menu stream going idle, not a level load. A
deterministic offset points at data, not a race.

## The crash destination is a colour, not a corrupted pointer (2026-12-01)

Searching the `0x8xxxxxxx` mirror in the core for the fill destination
`0xFF666742` finds it as live data, inside a run of values that are unmistakably
a palette:

```
0xff6e714a  0xff646444  0xff585637  0xff6d6e47
0xff5c5c3b  0xff6c6c48  [0xff666742]  0xff676744
0xff6d704d  0xff515339  0xff494831  0xff494830
```

All opaque, all the same olive family. `0xFF666742` decodes as ARGB
A=255, RGB=(102,103,66). So the `rep stosd` in `sub_000D51D0` was handed a
colour where it wanted an address.

That changes the shape of the bug. It is not memory corruption and it is not a
missing subsystem -- it is a value of the wrong kind reaching a register, which
points at the recompiled code rather than at the emulator's device models.

Ruled out on the way here, each by a measurement rather than by reasoning:

- **Not data from the package.** The value appears zero times in `stream.pkg`,
  `resident.pkg`, `discard.pkg` and `farm.dir`.
- **Not an unresolved indirect call.** The feedback reports
  `guarded arms hit=22372 missed=19`, but a guard miss falls through to
  `RECOMP_ICALL_SAFE_AT`, which resolves dynamically, and an unresolvable target
  returns `eax=0` and logs. There are no such logs in the run, and a miss yields
  NULL, not a colour.
- **Not audio.** `g_state->vp.voice_locked` is all zeroes at the crash -- no
  voice was ever submitted -- while `ep_frame_div` is 91171, so the APU loop is
  alive. Audio initialisation now succeeds; the game dies before it plays
  anything.

Caveat, stated plainly: this proves the value exists as palette data in guest
memory, which is strong evidence for a wrong-kind-of-value bug. It is not a
trace showing the fill read it from that address. The next step is to catch the
write: `esi = this->[0x24] + ecx` and the destination is `esi+4`, so finding
which guest word holds the colour at the moment of the fill gives an address to
put a hardware watchpoint on.

## Fault reduction cannot unlock the debugger (2026-12-01)

Also note the earlier crash addresses (`0xF800F804`, `0xA00FA013`) do **not**
look like colours, so "the destination is always a stray data value" is not yet
established for every crash site.

The idea was that the MMIO storm (~1550 SIGSEGV/s) is why gdb cannot run this
process, so shrinking it would make watchpoints usable. Measured, it does not
work out.

The POSIX path really is missing an optimisation the Windows path has: Windows
maps the voice-processor page read-only, memcpy's the register values in, and
lets reads land for free while writes keep trapping. On POSIX the whole 512 KB
APU region is unmapped, so *every* access faults.

But the traffic is writes, so the trick does not apply:

```
literal VP write sites in the lifted code: 32
literal VP read sites:                    10
```

and the four heaviest addresses are all stores -- `MEM32(0xFE8202F8u) = eax;`
and friends. Those are voice commands with real side effects. No mapping trick
services them; they have to trap.

The only sites a read-only page could serve are the SECTL/ISTS polls, about
15,577 of 85,550 faults, or **18%**. That takes 1550/s to about 1270/s. Making
gdb usable needs roughly 100x. So fault reduction is not the route to a
watchpoint, and the earlier recommendation to do it first was wrong.

## The lock returns a colour: the chain is now named (2026-12-01)

Reading the lifted code end to end settles where the colour enters. The fill
helper's destination is not read from a field at all:

```c
/* sub_000D51D0 */
edi = ecx;                    /* dest = caller's ecx */
ecx = MEM32(esp + 0x10);      /* byte count */
ecx >>= 2;
rep stosd                     /* fills dest */
```

and the caller produced that `ecx` by writing a return value into a table and
reading it straight back:

```c
/* sub_000F09A0, loc_000F0A31 */
PUSH32(esp, 0xC);
call sub_0006B6F0                 /* resource Lock(); returns a pointer */
loc_000F0A38:
    edx = MEM32(esi + 8);
    MEM32(edx + edi * 4) = eax;   /* table[edi] = lock result */
    eax = MEM32(esi + 8);
    ecx = MEM32(eax + edi * 4);   /* read it back */
    call sub_000D51D0             /* fill that pointer */
```

So `edi` in the caller is an index, which is why the store at `loc_000F0A38` did
not fault -- and why the colour only exploded two frames later. **The lock
returned `0xFF666742` where it should have returned an address.**

The lock is a virtual call with a guarded slot:

```
sub_0006B6F0:  call sub_000D8110          ; get the interface
               edx = MEM32(eax)           ; vtable
               call [edx + 4]             ; slot 1, guarded to 0x000D97F0
sub_000D97F0:  call sub_000DA4D0(this, level, flags, MEM8(this + 0x94))
               ebx = eax                  ; the pointer that comes back
```

That also explains why the indirect-call check was a dead end: the guard and the
dynamic lookup both land on `0x000D97F0`, so a guard miss here changes nothing.

The investigation now has a name and a shape. `sub_000DA4D0` computes the address
of a locked resource surface and is returning a palette entry instead. Either it
reads a resource field that holds a colour -- wrong object layout, or a resource
created with bad parameters -- or it adds an offset to something that was never
initialised. That is a bounded question about one function, not a hunt through
the whole loader.

## The resource object is the wrong object (2026-12-01)

The callee-saved registers the fill helper pushed are still on the guest stack at
the crash, which recovers the caller's real values -- the globals were long since
clobbered:

```
[esp]    0x00000011   saved edi  -> index 17
[esp+4]  0x8207c800   saved esi  -> the "resource" object
[esp+8]  0x8207c7c4   saved ebx
[esp+c]  0x000f0a50   return address, matches loc_000F0A50
```

So the code did `table = MEM32(0x8207c800 + 8)` = `0x820d9570`, then wrote and
read `table[17]` at `0x820d95b4`. But `0x820d9570` is not an array of pointers.
All three of the object's fields point at the same kind of thing:

```
0x8207c800: 0x820d9520  0x820d9540  0x820d9570  0x00000020

0x820d9520: 00000001 020d9400 00000000 ff4e5025 ... 820d9508 0000001c 0025e45c ffffffff
0x820d9540: 00000001 020d9430 00000000 ff393b1c ... 820d9530 0000001c 0025e45c ffffffff
0x820d9570: ff353715 ff3e401f ff3c401d ff3a3e1b 820d9558 00000a75 0025e45c 00000000
```

Each entry points at a record of about `0x1c` bytes that contains inline ARGB
colours and a pointer to `0x0025e45c`. **Correction:** `0x0025e45c` is not a
vtable. Reading it gives `0x002338d8, 0x81dfa000, 0x820da000, 0x820d9580` -- a
static table in the image's data section holding buffer pointers, not method
pointers. So "small object with vtable `0x0025e45c`" was an over-reading and the
class-inference built on it does not hold.

What survives the correction, and it is the part that matters: `0x820d9570 + 17*4
= 0x820d95b4` sits in a region whose neighbours are all `0xff??????` ARGB values,
and the lock returned one of those values. The caller then used it as a fill
destination.

`0x820d9570 + 17*4 = 0x820d95b4` is also **forty bytes past the end of a
twenty-eight byte record**, sitting in the middle of the next record's colour
data.

So the lock really did hand back `0xFF666742`: the caller wrote the lock's return
value to `0x820d95b4` and read the same word straight back, and that word is the
colour. The write did not fault because the address is ordinary RAM -- it just
lands in the middle of a neighbouring object's colour data, forty bytes past the
end of a twenty-eight byte object.

The deeper point is what that tells us about the object. A lock that returns a
palette entry, into a table slot that is already full of palette entries, means
this code path was handed a colour record where it expected a buffer. The wrong
thing is not the lock; it is the object that reached it.

The expression that produced the bad pointer is in `sub_000F09A0`:

```c
esi = MEM32(ebp + 0x24);   /* ebp = this, inherited from sub_000F0CE0 */
esi = esi + ecx;
```

## `this` is a member offset, and the resource was stored one instruction earlier (2026-12-01)

`sub_000F0CE0` does this immediately before the call:

```c
loc_000F0CE0:
    eax = MEM32(esp + 4);      /* the resource pointer, an argument */
    MEM32(ecx + 8) = eax;      /* store it into the object */
    ecx = ecx + 0xFFFFFFE4u;   /* ecx = this - 0x1C */
    call sub_000F09A0
```

and `sub_000F09A0` starts with `ebp = ecx`, then `esi = MEM32(ebp + 0x24) + ecx`.

Those two line up exactly: `(this - 0x1C) + 0x24 == this + 8`, which is the slot
the resource pointer was just written into. So

```
esi = <resource pointer just stored> + <an offset>
```

and `esi` is known to be `0x8207c800`. The bad pointer is therefore **resource +
offset**, not a wild value: either the stored resource pointer is not a resource,
or the offset added to it is too large. That is a much smaller question than the
one this started as.

What is still missing is `this` itself, and it is not recoverable from the core:
`sub_000F09A0` is frameless, `this` arrives in `ecx`, and every callee since has
overwritten that global. The pushed `ebp` on the stack is the inherited SEH frame,
not `this`.

Two routes to it, both needing something new:

- The manual-function table cannot help: `0x000F09A0` and `0x0006B6F0` are both
  **direct** calls in the lifted code, so `recomp_lookup_manual` is never asked
  about them. Only the virtual slot at `0x000D97F0` goes through it, and only on
  a guard miss.
- gdb is out for the reason above.

## Correction: the offset is zero and the object is the one the game passed (2026-12-01)

The stack layout answers the question without a new instrument. `sub_000F0CE0`'s
return address sits at `0xf7fcc0`, so its argument is the word above it:

```
f7fcc0: 0x000debf4   return address into sub_000DE9F0
f7fcc4: 0x8207c800   <-- the argument, the resource pointer
```

That is **exactly** the `esi` recovered from the callee's saved registers. So the
offset added in `esi = MEM32(ebp + 0x24) + ecx` is zero, and `0x8207c800` is not
a computed or corrupted pointer at all -- it is the object the game's own loader
handed down the call chain.

That retires the "wrong object reached the lock" framing from the previous note.
What is left is narrower and stranger: the object is legitimate, `MEM32(obj + 8)`
is a legitimate field, `table[17]` is a legitimate slot -- and the lock returned a
palette entry instead of an address. The anomaly is inside the lock's return
value, not in who called it.

Which puts the next question on `sub_000DA4D0`, the function that computes the
locked address, and on what it read to produce a colour.

## The lock's return formula (2026-12-01)

Three of `sub_000DA4D0`'s exits compute the result the same way:

```c
eax = MEM32(edi + 0x10);   /* edi = this */
eax = eax + ebp;           /* + the level/offset argument */
```

So the locked address is `this->[0x10] + level`. For the crash value to be a
palette entry, either that field already held a colour, or a different exit
produced it -- the function also has exits computing `MEM32(esp+0x10)`,
`eax + ecx + 0xC`, and `eax | 1`.

The object in question is **not** the `0x8207c800` resource. It is what
`sub_000D8110` returned one call earlier, which `sub_000D97F0` held in `esi` and
pushed -- but that frame was popped and overwritten by the later fill frame, so
the value is gone from the core. Checking each of the six addresses holding
`0xFF666742` as a candidate `obj + 0x10` came up empty: at `obj + 0` they hold
colours or `0xffffffff`, not a vtable. So the colour did not sit in a field of a
recognisable object.

## The lock chain is the expected path, not the actual one (2026-12-01)

The throwaway probe worked, and it contradicts the section above.

Caught live, in the run that crashed at the expected address:

```
[FILL] dest=FF666742 obj=8207C800 idx=00000011 table=820D9570
```

So the value really is read back out of the table slot the lock had just written
-- the lock did return it. But the companion probe on `sub_000D97F0`'s return,
which would have to fire for any lock that went through the guarded vtable slot,
**never reported a bad result in that run**. Five lock results were sampled and
all were ordinary pointers or zero.

The two facts together mean the virtual lock call in the crashing path did not
reach `sub_000D97F0` at all. The guard missed and a different vtable target ran,
and that function is what returns a colour. So `6B6F0 -> D97F0 -> DA4D0` is what
the lifter predicted, not what executed -- and everything concluded from `DA4D0`
above is about a function the crash never entered.

A third probe now records the real vtable target (`dah_lock_probe_vt`) and prints
it with the `[FILL]` line. It is built and waiting; the runs since have not
reproduced the `0xFF666742` crash -- four runs gave three different fault
addresses, which is the non-determinism again, and a probe only helps on a run
that crashes the same way.

Note on method, since it nearly produced a wrong answer twice: the generated code
is not tracked by git, so these probes are free to add and free to lose --
`git status` shows only `src/recomp_manual.c` modified. Every probe is marked
`THROWAWAY`.

## Correction to the correction: the guard did not miss (2026-12-01)

The previous section was wrong, and the third probe settled it. On a run that
reproduced the crash:

```
[FILL] dest=FF666742 obj=8207C800 idx=00000011 table=820D9570 lock_vt_target=000D97F0
```

The vtable slot really is `0x000D97F0`. The guard hit; the chain is what the
lifter said it was.

What the probe on `sub_000D97F0` at `loc_000D980F` -- the instruction right after
`sub_000DA4D0` returns -- showed instead: it fires on every lock call, and across
the crashing run it never once saw a value at or above `0xE0000000`. Every value
it saw was an ordinary pointer or zero.

So `sub_000DA4D0` returned a **good** pointer, and `sub_000D97F0` turned it into
`0xFF666742` somewhere between `loc_000D980F` and its own return. The function
that produces the bad value is `sub_000D97F0`, in the tail after the sub-call --
not `sub_000DA4D0`, and not a misresolved call.

That is the narrowest this has been: one function, one region of it, with the
input known good and the output known bad.

## The `0x80000000` mirror does not alias physical RAM (2026-12-01)

The tail probes contradicted the lock theory. `sub_000D97F0` has exactly one
return, it was probed, and across a run that reproduced the crash it never once
returned a value at or above `0xE0000000`. The three sub-calls in its tail were
probed too: nothing bad. So the lock returned a good pointer -- and the caller
still read a colour back out of the slot it had just written.

A store and a load of the same guest address disagreeing points at the mapping,
and the mapping is wrong. Comparing physical RAM with its uncached mirror in the
core:

```
physical 0x0207c800:  00000000 00000000 00000000 00000000
mirror   0x8207c800:  820d9520 820d9540 820d9570 00000020

physical 0x020d95b0:  00000000 00000000 00000000 00000000
mirror   0x820d95b0:  ff4e4f2a ff666742 ff52532e ff5d5d37
```

They are supposed to be the same pages. The toolkit says so explicitly at the
mirror setup: *"All views alias the same physical pages, so reads and writes"*
through one are visible through the other. They are not the same pages here. The
mirror is a separate allocation, and the object the game built through the mirror
simply does not exist in physical RAM.

This also explains a startup warning that had been treated as harmless:

```
WARNING: contiguous window at 0x80000000 (native 0x800001a00000) failed
         (error 8); pinned physical allocations will fault
```

Error 8 is ENOMEM. The contiguous window that would have made the aliases share
pages failed to map, the layout code fell back, and the fallback silently produced
independent memory where the design requires shared memory. Everything downstream
inherits that.

Why this fits the symptoms better than anything before it:

- **Non-deterministic crash addresses.** Whether a given structure is reached
  through the aliased view or the independent one depends on allocation order,
  which is not stable.
- **A store that appears not to land.** It landed. In the other copy.
- **A colour where a pointer belonged.** The mirror copy held palette data at that
  offset because the object was never built there -- the colour was never written
  by this code path at all.

## Retraction: the separate mirror is deliberate, not a fallback failure (2026-12-01)

The previous section is wrong on the key point, and the code says so in plain
words directly above the code that does it:

> *"Deliberately NOT a view of the 64 MB RAM mapping. On hardware this window
> aliases physical RAM, but we load the XBE image into the low addresses of that
> same region, so aliasing would put a title's pinned pools on top of its own
> code. Separate storage costs an extra mapping and behaves correctly; nothing
> here depends on the aliasing."*

So `0x8207c800` differing from `0x0207c800` is the intended design, not a
degradation. The measurement was right; the interpretation was invented. Reading
the comment before writing the conclusion would have taken ten seconds.

Two further errors in the same note, both worth recording:

- The warning's `0x80000000` is the **base**, not the size. `XBOX_CONTIG_SIZE` is
  64 MB (`kernel.h:405`). "Why is it asking for that much" was a question that
  had already been answered.
- "The fallback silently produced independent memory" -- there is no silent
  fallback. The separation is the primary design.

What survives is smaller still, and the log settles it. In a normal run the window
maps without trouble:

```
Contiguous window: 64 MB at Xbox VA 0x80000000
  RAM mirror: 28/28 views mapped (covers 1856 MB)
  Tiled aperture: 64 MB at Xbox VA 0xF0000000 (aliases the contiguous window)
```

The ENOMEM appears only in the gdb runs, because the debugger's inferior has a
different address-space layout. So there is no mapping failure to find, and the
"toolkit predicts the symptom" reading was reaching again.

What is actually established, all of it measured:

- The fill destination is `0xFF666742`, read back from a slot the resource lock
  had just been written to.
- The lock resolves to `sub_000D97F0` through the guarded vtable slot, as the
  lifter predicted.
- `sub_000D97F0` has one return, probed, and never returned a value at or above
  `0xE0000000` in a run that reproduced the crash. Its three tail sub-calls were
  probed and were clean.
- The object is `0x8207c800`, index `0x11`, table `0x820d9570` -- all inside the
  contiguous window, which is separate storage by design.

## The store and the load use different addresses (2026-12-01)

The last probe settled the contradiction. On a reproducing run:

```
[FILL] dest=FF666742 stored=820D9570 obj=8207C800 idx=00000011 table=820D9570
```

`MEM32` is `volatile` (`recomp_types.h:640`), so the store cannot have been
reordered or eliminated. The store wrote `0x820D9570` and the load returned a
colour -- which means they were not the same address. The table base changed
between them, and the store is what changed it:

- The store target is `edx + idx*4` where `edx` is the table base **before** the
  store.
- The load target is `eax + idx*4` where `eax` is `MEM32(obj + 8)` **after** it.
- If the old base was `0x8207C7C4`, then `0x8207C7C4 + 0x44 = 0x8207C808`, which
  **is `obj + 8`**. The store overwrote the table pointer itself.

And `0x8207C7C4` is not a guess: it is the saved `ebx` recovered from the crash
stack earlier, sitting right below the saved `esi = 0x8207C800`.

So the sequence is: the lock returns a buffer pointer, the caller writes it into
what it believes is slot 17 of the old table, that write lands on the object's
table-pointer field, the caller then reloads the table pointer -- now the lock's
return -- indexes slot 17 of it, and finds palette data where a pointer should be.

Stated as inference, not measurement: the arithmetic and the recovered register
agree, but `edx` was never printed directly. Printing it is the one probe that
would close this, and it is the same edit as the others.

If it holds, the bug is that the table base and the object's own fields are
adjacent and the index is large enough to reach the header -- which is a question
about how the resource's table is sized, not about the emulator.

## Confirmed: the store lands on the object's own table pointer (2026-12-01)

The `edx` probe was added, and it came back exactly as predicted:

```
[FILL] dest=FF666742 stored=820D9570 store_base=8207C7C4 obj=8207C800 idx=00000011
```

`0x8207C7C4 + 0x11*4 = 0x8207C808`, which is `obj + 8` -- the table-pointer field
itself. The store overwrote the pointer that the very next instruction reloads.

So the mechanism is fully closed:

1. `obj + 8` holds `0x8207C7C4`, a base **0x3C bytes below the object**.
2. The lock returns `0x820D9570`.
3. Writing it to `base + 17*4` lands on `obj + 8`, replacing the table pointer.
4. The reload yields `0x820D9570`; slot 17 of *that* is `0x820D95B4`, which holds
   palette data.
5. The fill is handed a colour and faults.

The half that is wrong is the **base**. A table whose slot 17 is meant to be a
pointer should not start 60 bytes below the object that owns it, so slot 17
aliases the owner's header. That is a resource-layout question -- how this
resource's table was allocated and what `obj + 8` was supposed to point at -- not
an emulator question.

Worth noting how this was reached: the prediction was written down before the run
that confirmed it, which is the only reason the confirmation means anything. Every
earlier conclusion in this chain was stated after the fact and three of them were
wrong.

## Which half is wrong: the index, not the base (2026-12-01)

Dumping the table at `0x8207C7C4` from the core settles it:

```
0x8207C7C4: 820d9450  820d9480  820d94a0  820d94d0   slots 0-3
0x8207C7D4: 0  0  0  0
0x8207C7E0: 0  820d94f0  0  0                        slot 7
0x8207C7F0: 0  0  0  0
0x8207C800: 820d9520  820d9540                       <- obj
```

Five populated pointers, all inside the first eight slots, then zeros, then the
object. The table is about eight entries long. The code writes slot **17**.

So the base was fine and the index is out of bounds: slot 17 is nine entries past
the end of the table, which is exactly where `obj + 8` sits. The colour was never
the mystery -- the write went off the end of an array and clobbered the next
allocation's header, and the read-back picked up whatever palette data was
already there.

That makes the remaining question a normal one: where does `edi = 0x11` come from,
and why is it larger than the resource's slot count. The lock was called with
`0xC` pushed as an argument, which is a different number again, so the two are not
simply the same value passed through.

## The loop bound: 32 iterations over a 15-slot table (2026-12-01)

`edi` is not a constant. It is a loop counter, and the bound is a field:

```c
loc_000F0A0F:
    eax = MEM32(esi + 0xC);   /* the count */
    edi = 0;
    if (eax <= 0) goto done;
loc_000F0A27:                 /* body: lock, store table[edi], advance */
```

In the core `obj + 0xC = 0x00000020` -- **32 iterations**.

The table starts at `0x8207C7C4` and the object starts at `0x8207C800`, which is
`0x3C` = 60 bytes = **15 slots** later. So slots 0 through 14 are real table, and
slot 15 onwards overlaps the object's own header. Slot 17 is `obj + 8`, the table
pointer.

That also explains why the crash is at 17 and not at 8 -- with a caveat. Slots 8
through 14 read as zero in the core, so writing them would not have changed
control flow, and slot 17 is the first that does. But the dump shows only **five**
populated slots, not seventeen, and the loop body does have a conditional skip
(`if (CMP_EQ(...)) goto loc_000F0A69`). So most iterations do not store at all,
and "it corrupted the object for two iterations before becoming fatal" is not
supported. What is supported: the loop can reach slot 17, slot 17 is `obj + 8`, and
that is where it died.

So the mismatch is 32 versus 15. Either the count field is wrong for this resource,
or the table was allocated far too small. Given the table holds five populated
pointers, a real count near 5 or 8 is more plausible than 32, which points at the
count.

## Update: the 32 comes from the D3D runtime (2026-12-01)

Only two places in the lifted code store `0x20` to a `+0xC` field, and both are
high-address library routines in the same region as `D3DResource_Register`
(`0x001DD4C0`):

> **Correction:** that grep was wrong. `= 0x20` matched the prefix of `= 0x20DD40`.
> With an exact match there is exactly **one** such store, in unrelated device code
> at `esi + 0x418` scale, and it is not our object. See the next section.

```
recomp_0050.c:13819  in sub_002245D6
recomp_0049.c:9265   in sub_0020E090
```

So `obj + 0xC = 32` is written by the title's own Direct3D runtime, not by anything
this port controls. That weakens "the count is wrong" and moves suspicion to the
other half: **`obj + 8` points at a table that is too small**. It held
`obj - 0x3C`, a region that runs out fifteen slots later exactly where the object
begins, while a 32-slot table needs 128 bytes. Either that pointer is wrong, the
allocation behind it is undersized, or the field was never properly initialised.

That is the next thread, and it is a fresh-context job: chasing which write
initialises `obj + 8` across the lifted code needs more room than is left here.

## The object is not one of its own kind (2026-12-01)

Chasing writers was the wrong move; printing the loop's own header at entry was
not. Every resource that reaches this loop, with its bound and table pointer:

```
[LOOP] #1  obj=8122D900 bound=0   h8=00000000
[LOOP] #2  obj=8122D920 bound=7   h8=81245518
[LOOP] #3  obj=825CD600 bound=7   h8=825D494C
[LOOP] #5  obj=8173F000 bound=0   h8=00000000
[LOOP] #6  obj=8173F020 bound=7   h8=81756C18
[LOOP] #8  obj=8176E000 bound=2   h8=8176E550
[LOOP] #10 obj=8207C800 bound=32  h8=8207C7C4   <- ours
```

Two things stand out, and they agree:

- **Bound.** Every legitimate one is 0, 2 or 7. Ours is 32.
- **Table location.** Legitimate tables live in a different region entirely
  (`0x8124xxxx`, `0x825Dxxxx`, `0x8175xxxx`, `0x8176Exxxx`). Ours is
  `obj - 0x3C` -- immediately below the object, which is why slot 17 lands on the
  header.

Legitimate objects also come in pairs at stride `0x20` (`8122D900`/`8122D920`,
`8173F000`/`8173F020`); ours has no partner.

So the answer to "who initialises `obj + 8`" is: **nobody, not in the way the
others are**. The object at `0x8207C800` is not a properly constructed member of
this family. Its header is data that happens to sit at that address -- which is
also why the only lifted store of `0x20` to a `+0xC` field turned out to be
unrelated device code. The value was never written as a bound.

That reframes the crash for the third time today, and this time the control group
is what does it: the same code path, nine other times, with sane values. The
question is no longer "why is the bound 32" but "why was a non-resource handed to
a resource loop", which is upstream in whatever produced `0x8207C800`.

## The bad resource is a computed pointer, not an allocation (2026-12-01)

Probing the entry of `sub_000F0CE0` for the resource argument and its return
address gives exactly one hit in a whole run:

```
[RES] #1 res=8207C800 ret=000DEBF4
```

One call, one caller -- and the caller is `sub_000DEDF0`, the same routine whose
conditional `Signal()` stalled the stream load. The stall and the crash are
reaching the same object.

At `0x000DEBF4` the pointer is `ebx = eax`, the return value of `sub_0019F410`,
which is not an allocator at all. It is a four-line getter:

```c
eax = MEM32(esp + 4);               /* index */
edx = MEM32(ecx + 8);
eax = eax + eax * 4;                /* index * 5 */
eax = MEM32(edx + eax * 8 + 0x10);  /* table lookup, stride 8 */
eax = eax + MEM32(ecx);             /* + container base */
```

So `0x8207C800` is `container_base + table[i] + 0x10`, computed from a table of
40-byte records. A stale entry there yields a pointer that looks plausible and
points at unrelated memory -- exactly the shape of what the loop found: a header
whose bound is 32 and whose table sits 60 bytes below it.

Next probe is `sub_0019F410`'s inputs -- `ecx`, the index, the raw table entry and
`MEM32(ecx)` -- to say which one is stale. That is the last link.

## Correction: not the getter (2026-12-01)

The getter probe printed nothing across a full run while the bad resource still
arrived, so `sub_0019F410` is not the producer. Reading the code between the
return address and the call properly gives the real one:

```c
loc_000DEBD3:
    eax = MEM32(ebp);
    edx = eax + eax * 2;                 /* index * 3 */
    eax = MEM32(esp + 0x18);
    ecx = MEM32(eax + edx * 8 + 0x18);
    eax = eax + edx * 8 + 4;
loc_000DEBE9:
    eax = MEM32(eax + 0xC);              /* per-record offset */
    eax = eax + MEM32(esi + 0x14);       /* + container base */
    PUSH32(esp, eax);                    /* -> the "resource" */
```

So the resource is `container_base + record.offset`, where the base is
`MEM32(esi + 0x14)` and the offset is read from a record selected by an
index-times-three, stride-eight table. Same family of idiom as the loop bound,
which was also a `+0xC` read.

The probe that finishes this prints three numbers at `loc_000DEBE9`: the record
address, `MEM32(record + 0xC)`, and `MEM32(esi + 0x14)`. Whichever of the last two
looks like it belongs to something else is the stale one.

Worth recording that the getter theory was wrong within one turn of being written
down, and the only reason it was caught is that the probe was gated to print only
the culprit -- an empty result was informative rather than merely absent.

## The last link: the record offset is zero (2026-12-01)

```
[REC] off=00000000 base=8207C800 res=8207C800
```

The per-record offset at `record + 0xC` is **zero**. The "resource" is nothing but
the container base, because the record it was read from was never populated.

That closes the chain, and it ties the crash back to the stall:

- The stream thread stopped because the main thread's consumer stopped releasing
  buffers.
- The table the consumer fills therefore was never filled.
- Something iterated that table anyway, took a zero offset, and got the container
  base back.
- The base is not a resource. Its `+0xC` field happens to read 32, its `+8` field
  happens to point 60 bytes below itself.
- The resource loop ran 32 iterations over a 15-slot pseudo-table, wrote slot 17
  onto the header, and died.

So the crash is not an independent bug. It is the consumer proceeding on an
unfilled table after the stream stalled -- the same failure, one stage later. The
real question goes back to why `sub_000DEDF0` stopped releasing buffers, which is
where the investigation started before it detoured into memory layout.

The control group is what made this leg possible: nine well-formed resources with
bounds of 0, 2 and 7 told us the tenth was not one of its kind, instead of us
trying to explain a header that had no coherent explanation.

## The consumer is a linked-list dequeue, so the stall is countable (2026-12-01)

`sub_000DEDF0`'s release path at `loc_000DEF18` is a textbook intrusive
list unlink:

```c
ecx = MEM32(edi + 4);   /* next */
eax = MEM32(edi);       /* prev */
MEM32(ecx) = eax;       /* unlink */
MEM32(eax + 4) = ecx;
MEM32(edi) = 0; MEM32(edi + 4) = 0; MEM32(edi + 8) = 0;   /* clear node */
MEM32(ebx + 0x10) = MEM32(ebx + 0x10) - 1;                /* pending count */
edi = eax;
```

and the "I moved something" flag is set on the sibling path (`loc_000DEF5C`),
which also does `edi = MEM32(edi)` and decrements a second counter at
`esi + 0x13C0`.

So the conditional `Signal()` means exactly what it looked like: **the consumer
signals only when it actually unlinked a node.** The stream thread waits forever
when the list is empty.

That turns a vague "the consumer stopped" into a question with two answers and a
measurement that distinguishes them:

- **List empty** -- the producer stopped enqueueing, so the consumer is correctly
  idle and the fault is upstream of both threads.
- **List non-empty** -- items are queued and nobody is looking: a lost wakeup, and
  the bug is in how the consumer is woken.

The measurement is the pending count at `ebx + 0x10` and the list head, sampled
once at the stall. `esi + 0x13C0` and `esi + 0x13D4` are the companion counters and
are worth taking in the same sample.

## The list is empty: the consumer is correctly idle (2026-12-01)

Sampling the pending count on every change gives fifteen transitions in a whole
run, oscillating between 1 and 2 -- a depth-two pipeline, working normally -- and
the last one before the stall is:

```
[Q] pending=1 c13C0=0     (printed before the decrement, so it goes to 0)
```

**The queue drains and stays drained.** So of the two hypotheses, it is the first:
the consumer is not stuck and has not lost a wakeup -- it has genuinely nothing to
do. The producer stopped enqueueing.

That matters because the stream thread is parked waiting for a buffer release, and
the release comes from this dequeue. Empty queue, no release, stream thread sleeps,
main thread waits for the next step. Both threads are behaving correctly with
respect to each other; the thing that stopped is whatever feeds the queue.

Next instrument is the **enqueue** side -- whoever links nodes onto this list -- to
see whether it stopped because the stream thread never produced the item, or
because a separate gate ahead of it is closed. The unlink site is
`loc_000DEF18`; the matching link site is what to find.

## Sharp form of the next experiment (2026-12-01, handoff)

There is an inconsistency worth attacking first, because it may not need the
enqueue site at all.

Established in the same run:

- the consumer's queue **drains to zero**,
- the consumer signals the buffer-release event **once per dequeue**,
- the stream thread is parked waiting on that release event.

If the queue drained, every dequeue should have released, and the stream thread
should have been woken. It was not. So one of these is true, and they are cheap to
tell apart:

1. **Counts diverge** -- more dequeues than signals, meaning some dequeue paths
   skip the `Signal()`. The flag at `esp + 0x13` is set on only one of two dequeue
   paths (`loc_000DEF5C` sets it, `loc_000DEF18` does not), so a run that drains
   the queue through the silent path would release nothing while looking healthy.
   **This is the leading hypothesis** and it fits the evidence exactly.
2. **Different event instances** -- the release the stream thread waits on is not
   the one the consumer signals, despite matching tokens.

Experiment, one run:

- raw counter at `loc_000DEF18` (dequeues) and at `loc_000DEF5C` (flag-setting
  dequeues), printed at exit or every 100;
- the existing `RECOMP_WAIT_LOG` count of `Signal` on the release token.

If dequeues > flag-dequeues and the gap matches the missing releases, the bug is
that `loc_000DEF18` releases silently -- and the fix is to set the same flag there,
or to signal unconditionally when a buffer was freed.

Probes are uncommitted and marked `THROWAWAY`; `git checkout src/recomp_manual.c`
plus a rebuild clears them. `tools/run_farm.sh <dir> 170` reproduces the stall.

## Reading the join point: hypothesis 1 is structurally real (2026-12-01)

The three blocks after the two dequeue paths, read directly:

```asm
loc_000DEF63:  if (edi != ebx) goto loc_000DEEE7   ; still draining, loop
loc_000DEF67:  if (MEM8(esp+0x13) == 0) goto DEF77 ; nothing moved, no signal
loc_000DEF6F:  ecx = esi + 8                       ; -> SetEvent (release)
```

So the release is checked **only once the drain loop finishes** (`edi == ebx`), and
only `loc_000DEF5C` sets the flag. The other dequeue path, `loc_000DEF18`, unlinks
a node, decrements the pending count, sets `edi = eax` and jumps to the join point
**without setting the flag**.

A drain that finishes through that path therefore frees buffers and releases none
of them. That is consistent with everything measured: the queue empties, the
consumer looks healthy, the signal count is short, and the stream thread sleeps.

**What is still not measured:** whether the failing drain actually exits through
`loc_000DEF18` rather than `loc_000DEF5C`. The structure allows it; the counters
in the experiment above would prove it. Given how many confident readings have
been wrong on this bug, that check should run before anything is changed.

## Counters: the silent path dominates, but that is not yet proof (2026-12-01)

Raw counts over a run that reproduced the stall:

```
[CNT] silent=58 flagged=20
```

78 dequeues total, 58 of them through the path that does not set the flag. So the
silent path is the common case, roughly three to one -- it is not an exotic branch.

Two things this does **not** establish, and they are the reason no change was made:

1. The flag is checked once per call, at loop exit, not per dequeue. A call that
   took the silent path fifty times and the flagged path once still releases.
   The quantity that matters is *calls that dequeued and exited with the flag
   clear*, and that is not what was counted.
2. This is the title's own code. A three-to-one ratio may be exactly what real
   hardware produces. Without a reference measurement, "dominant" is not
   "wrong".

So the hypothesis survives, unconfirmed. The next measurement is the per-call one:
a counter at the top of `sub_000DEDF0` and one at `loc_000DEF6F`, and the number
of interest is the gap between calls entered and releases taken, restricted to
calls that dequeued at least once.

The cheaper version, and probably the better one: compare against xemu. The same
code runs there; if xemu shows the same 3:1 ratio, this whole branch is a dead end
and the difference is somewhere else entirely.

## The silent-path hypothesis is disproven by its own counters (2026-12-01)

Adding the two missing counters -- calls into `sub_000DEDF0` and releases actually
taken at `loc_000DEF6F` -- gives the complete picture for a run that stalls:

```
[CNT] silent=55 flagged=20 calls=1398 releases=35
```

Read against what the hypothesis predicted:

- **Releases (35) exceed flagged dequeues (20).** If the silent path were starving
  releases, the opposite would hold. The flag clearly has setters this probe did
  not instrument, so the "drains silently and releases nothing" story is wrong.
- **The consumer is alive at the stall.** 1398 calls, still incrementing in the
  last samples, with only 75 dequeues behind them. It is polling, finding an empty
  list, and behaving correctly.

So the silent path is a red herring, and the earlier 3:1 ratio was just what a
busy consumer looks like. Retired by measurement rather than by argument, which is
the only kind of retirement worth having after four of these.

What the numbers do confirm, firmly: **the consumer is not the problem.** It is
running, it drains whatever it is given, and it releases more than it dequeues by
the flagged path. The fault is entirely on the production side -- something that
should be linking nodes onto that list stopped doing so.

Next step, and it is a different search than any tried here: find the **enqueue**
site. The unlink at `loc_000DEF18` is

```c
ecx = MEM32(edi + 4); eax = MEM32(edi);
MEM32(ecx) = eax; MEM32(eax + 4) = ecx;
```

so the matching link writes a node into `MEM32(head+4)` and `MEM32(node)` /
`MEM32(node+4)` together, and probably increments a counter the way the unlink
decrements `ebx + 0x10`. Grepping the lifted code for stores that write a pointer
to both `MEM32(x)` and `MEM32(x + 4)` of a node, near an increment of a `+0x10`
field, should find it.

## The enqueue site, and the frozen/advancing split (2026-12-01)

The grep found the link, at `loc_000DF08F` in the consumer's own module:

```c
MEM32(ecx)     = edx;   /* node.prev = tail */
MEM32(ecx + 4) = esi;   /* node.next = head */
MEM32(ecx + 8) = eax;   /* payload */
MEM32(edx + 4) = ecx;   /* tail.next = node */
MEM32(esi)     = ecx;   /* head.prev = node */
MEM32(edx + 0x10) = MEM32(edx + 0x10) + 1;   /* the counter the unlink decrements */
```

Counting it gives the clearest single observation of the whole investigation:

```
[CNT] enq=57 silent=56 flagged=20 calls=1464 releases=35
```

Across the last samples `enq`, `silent` and `calls` keep advancing while
`flagged` and `releases` are **frozen**. So:

- the producer did **not** stop enqueueing -- that earlier conclusion was wrong,
  and it was wrong because the count was read at one instant instead of watched
  for movement;
- the consumer keeps dequeuing, but only through the silent path;
- the flagged path stopped, and with it the releases.

That is the silent-path hypothesis returning, in a sharper form than before. The
earlier disproof -- releases 35 exceeded flagged 20 -- still stands as a fact, so
the flag has setters other than `loc_000DEF5C` earlier in the run. What the new
data says is narrower: **at the stall, the flagged path and the releases stop
together while everything else keeps moving.**

Stated honestly, this investigation has now asserted and then retracted both
directions on this question. The reliable content is the frozen/advancing split,
which is a measurement, not an interpretation. The next step is to find what the
flagged path requires that the silent path does not -- the two differ only in that
`loc_000DEF5C` does `edi = MEM32(edi)` and decrements `esi + 0x13C0`, so the
question is what makes that branch reachable.

So the practical option is a throwaway edit to the generated file at the
`loc_000F0CE0` call site, printing `ecx` and `eax`, regenerated away afterwards.
Generated output, so it is disposable -- but it is a deliberate edit to a
regenerated file and worth saying out loud before doing it.

Why the earlier routes were wrong, kept for the record: gdb cannot run this
process at all (it dies with SIGSEGV within 128 lines of output, before the
level load), so no watchpoint is available from that side; and the fault storm
cannot be shrunk enough to matter, because the traffic is stores with real side
effects.

## The flagged path is gated on a blocking wait's return value (2026-12-01)

The only jump to `loc_000DEF5C` -- the path that sets the release flag -- is guarded
by a comparison against a constant:

```asm
loc_000DEF3E:
    eax = MEM32(ebp + 0x20)
    push eax                 ; handle
    push 0xFFFFFFFF          ; INFINITE
    goto loc_000DEEFA        ; -> a blocking wait
loc_000DEF46:
    if (eax != 4) goto loc_000DEF5C    ; flagged: sets the release flag
    ; else fall through to DEF4B -> DEF18   ; silent: frees without flagging
```

So the two dequeue paths are not two kinds of queue node. They are **two outcomes
of a wait**: return value 4 takes the silent path, anything else takes the flagged
one.

That states the frozen/advancing split precisely. At the stall this wait is
answering 4 every time. The consumer keeps running, keeps dequeuing, keeps taking
the silent branch, and never releases -- because the branch that releases is
reserved for a different wait result.

The open question is what `4` means here, and it is answerable: log the return
value of the wait at `loc_000DEEFA` together with the handle `MEM32(ebp + 0x20)`,
for a run that stalls. If the value is 4 on every iteration past some point, the
whole stall reduces to one object being in a state that makes that wait answer 4
instead of the usual result -- a concrete object with a concrete handle, rather
than a thread that mysteriously stopped.

This also explains why the earlier aggregates looked contradictory: releases
exceeded flagged dequeues because the flag can be set by an earlier iteration of
the same call, so per-call and per-dequeue counts are not comparable. Both earlier
readings were artifacts of counting the wrong thing, not paradoxes in the code.

## That gate does not fire either: the wait answers 0, never 4 (2026-12-01)

Logging the wait result and handle gives eleven transitions across a stalling run,
and the result is never the value the silent branch is keyed on:

```
[W] res=0 handle=08000000
[W] res=0 handle=08000001
[W] res=0 handle=08000002
```

`res = 0` every time -- the success result -- so `if (eax != 4)` takes the
**flagged** branch. The "the wait answers 4 at the stall" reading, written down an
hour ago, is wrong.

The probe says something else as well: eleven transitions is very few visits.
Against `silent=57` dequeues, most silent dequeues are not arriving through
`loc_000DEF3E` at all -- there is a route into `loc_000DEF18` this investigation has
never enumerated.

Honest summary: the release-side logic has now been examined three times and found
innocent three times, and each suspicion came from reading lifted code rather than
from a measurement that discriminated between possibilities. The only measurements
that have held up are the counting ones -- enqueue advances, silent dequeue
advances, flagged and releases frozen. That split is the fact; every offered
explanation of it has been withdrawn.

What would actually discriminate, and has not been tried: enumerate every
predecessor of `loc_000DEF18` and count arrivals from each. If most silent dequeues
come from a route nobody has looked at, that route is the problem and the two paths
examined here are irrelevant.

## Every silent dequeue arrives the same way: the `loc_000DEF09` fallthrough

Counting arrivals by predecessor, with the two routes into `loc_000DEF18` labelled:

```
[CNT] enq=46 silent=45 flagged=16 calls=1079 releases=28 via_fall=45 via_wait=0
```

`via_fall` equals `silent` exactly, and `via_wait` is zero. So **all** silent
delequeues come in through `loc_000DEF09`, which falls through:

```asm
loc_000DEF09:
    MEM32(esi + 0x13C0) = MEM32(esi + 0x13C0) - 1
    ecx = MEM32(esi + 0x13D4)
    MEM32(ebp) = ecx
loc_000DEF18:            ; falls through -- the silent dequeue
```

and the post-wait silent route (`loc_000DEF4B`, taken when the wait returns 4)
**never fires at all** -- which is consistent with the wait always answering 0, and
closes that thread for good.

`loc_000DEF09` is therefore the thing to understand. It decrements a different
counter (`esi + 0x13C0`) and writes `esi + 0x13D4` into the current slot, which
looks less like a consumer taking work and more like a completion or flush path.
If that is the dominant way this queue is drained, then "silent" was never a
missing release -- it is the normal drain, and the releases (28) come from
somewhere else entirely.

Next: predecessors of `loc_000DEF09`. Same method, one grep and one counter.

## `loc_000DEF09` is a return site, not a branch target

There are no `goto`s into it. The only way in is that the preceding indirect call
returns:

```c
PUSH32(esp, eax);
eax = MEM32(ebp + 4);
PUSH32(esp, eax);
RECOMP_ICALL_SAFE_AT(MEM32(edx), ..., 0x000DEF07u);   /* returns into DEF09 */

loc_000DEF09:      /* decrement esi+0x13C0, write esi+0x13D4, fall into DEF18 */
```

So the dominant "silent drain" is what happens **after a callback returns**. The
callee is a dynamic dispatch through `MEM32(edx)` with two arguments, one of them
`MEM32(ebp + 4)`. That is a completion callback, which supports the reading from the
previous note: this path is the normal drain, not a broken one.

It also means the interesting quantity is the **call target**, not the branch. If
the callback is the thing that is supposed to arrange the release, then the
question is which function is being dispatched to, and whether that is the one the
title expected at this point in the load.

Next probe, and it is the narrowest one yet: log `MEM32(edx)` at `loc_000DEF07`
coalesced on change. One value, printed once per distinct target. If it is a single
stable address, the dispatch is fine and the release must be the callee's
responsibility -- which moves the investigation into that function, a specific and
small place rather than a thread interaction.

## The dispatch is healthy: two stable callees (2026-12-01)

Ten transitions across a stalling run, between exactly two targets:

```
[ICALL] target=000D2DB0
[ICALL] target=000DCDE0
```

They alternate and neither is garbage or zero, so the callback dispatch is doing
what it should and the release is one of those two callees' responsibility.

`0x000DCDE0` is in the same module family as the consumer (`0x000DExxx`), which
makes it the likely completion handler; `0x000D2DB0` is a different family and is
probably the queue or allocator.

Next step is ordinary code reading rather than instrumentation: open `sub_000DCDE0`
and look for the call that releases a buffer -- a `SetEvent` through the same
`esi + 8` idiom seen at `loc_000DEF6F`, or a store marking a slot free. If such a
call exists and is not reached at the stall, the condition guarding it is the bug,
and it will be a local one.

## What `sub_000DCDE0` actually is, and a probe placement error (2026-12-01)

It is not a completion handler with a release inside it. It is a **six-way state
machine dispatcher**:

```asm
loc_000DCDE0:  eax = MEM32(esp + 0x10)
loc_000DCDEB:  edx = MEM32(ecx + 8);  edx = edx - 3
loc_000DCDF6:  edx = ZX8(MEM8(edx + 0xDCE74))     ; state byte from a static table
               jump through MEM32(edx*4 + 0xDCE5C) ; 6 entries
```

and each arm tail-jumps to a different routine (`DC050`, `DC970`, `DC090`, `DC0C0`,
...). So the release, wherever it is, lives in one of six handlers chosen by a state
byte read out of a static table.

**The probe was wrong and the numbers it printed mean nothing.** It was inserted at
`loc_000DCDF6`, which is *before* the `ZX8` load, so it printed `MEM32(ecx+8) - 3`
-- the offset used to fetch the state byte -- rather than the state byte itself.
Values of 9, 0, 4, 5, 14, 9 are offsets, not handler indices, and the observation
that some of them exceed the six-entry table is an artifact of reading the wrong
variable, not a finding.

Fix is one line: move the probe to the statement *after* the `ZX8` load so it
prints the actual index. Until that is done, nothing is known about which handler
runs at the stall.

Same failure mode as the `[READ]` log capped at 500 lines and the per-frame counter
read as a total: an instrument that measures something adjacent to what was asked
for, and returns it confidently.

## Corrected probe: the state machine is cycling normally (2026-12-01)

With the probe moved after the `ZX8` load, the indices are in range and the machine
is progressing:

```
[SW] idx=1  idx=2  idx=3  idx=0  idx=1  idx=2  idx=4  idx=3   (21 transitions)
```

All values are 0..4, inside the six-entry table, and they keep changing through the
end of the run. So there is no stuck state and no out-of-range dispatch -- the
dispatcher is healthy, which is the third time the release-side machinery has come
back innocent.

What transitions do **not** show is volume. Twenty-one transitions could be two
visits each or two thousand visits concentrated in one state. The quantity that
matters is **arrivals per index**, which would say whether the stall pins the
dispatcher into a handler that does not release. That is six counters instead of
one, and it is the next thing to run.

If arrivals are spread evenly across states at the stall, then this dispatcher is
not where the release is lost either, and the search should stop here and go to
whichever of the six handlers actually contains the release -- findable by grepping
the six for the `esi + 8` SetEvent idiom, rather than by watching traffic.

## The arithmetic impossibility, resolved: the flag has two setters (2026-12-01)

`releases=35` against `flagged=20` could not be right, because `loc_000DEF6F` is
only reachable when the flag is set -- releases could never exceed the flagged
count. Grepping every write of that flag inside the function explains it:

```
MEM8(esp + 0x13) = 0;   at function entry          (initialise)
MEM8(esp + 0x13) = 1;   at loc_000DEEC4            <-- never probed
MEM8(esp + 0x13) = 1;   at loc_000DEF5C            <-- the probed one
```

`loc_000DEEC4` is reached from a comparison (`if (eax == ebx) goto DEEC4`) in a
different part of the routine. So the real flagged count is roughly 20 plus whatever
`DEEC4` contributes, which is exactly the ~15 needed to make the releases add up.

Consequences, stated carefully:

- the inconsistency is gone; nothing about the code is paradoxical, the model was
  just missing a setter;
- **"flagged is frozen at 20" is not established.** It shows one of two setters is
  frozen. Whether `DEEC4` is still firing at the stall is unmeasured;
- if `DEEC4` is still firing and releases are still frozen, then the flag is being
  set and the release is still not happening, which would put the fault after the
  flag check rather than before it.

Next: a counter at `loc_000DEEC4`. That is the missing number, and it is the first
open quantity in this area rather than a hypothesis.

## The books balance: releases = flag1 + flag2, exactly (2026-12-01)

With both flag setters counted:

```
[CNT] enq=47 silent=46 flag1=16 calls=1269 releases=28 via_fall=46 via_wait=0 flag2=12
```

`flag1 + flag2 = 16 + 12 = 28 = releases`. Exact. So the release logic is fully
accounted for and internally consistent: every release traces to exactly one flag
set, and no release is going missing somewhere hidden.

Both setters are frozen while `enq`, `silent` and `calls` keep advancing. So the
statement is now precise rather than interpretive: **the two code paths that set the
flag are no longer being entered**, while the consumer keeps running and keeps
draining the queue through the callback-return fallthrough.

That is the cleanest description of the stall this investigation has produced, and
it came from counting, not from reading a branch and wanting a story. The remaining
question is correspondingly narrow: what gates entry to the region containing
`loc_000DEEC4` and `loc_000DEF3E`? Both sit earlier in the same routine, and the
wait path was already seen to be visited only a handful of times.

Next: predecessors of `loc_000DEEC4` and of `loc_000DEEBF`/`loc_000DEEC9` -- the
comparison that guards it -- and a counter on each. Same method that produced every
durable fact in this investigation.

## The value that gates the release: 3 or 4 at the stall, never 0 (2026-12-01)

`loc_000DEEC4` -- one of the two flag setters -- is reached only when a status value
is zero. Three comparisons in a row read it:

```asm
loc_000DEEB6:  if (eax == 5) goto loc_000DEE54
loc_000DEEBB:  if (eax == 0) goto loc_000DEEC4   ; sets the release flag
loc_000DEEBF:  if (eax != 4) goto loc_000DEEC9   ; skips past it
```

Logging that value gives, for the whole stalling period:

```
[W] res=3 handle=000DEEBB
[W] res=4 handle=000DEEBB
```

**3 or 4, never 0.** So the branch that would set the flag is not taken because this
status is not zero -- which is the first concrete, named quantity that explains a
frozen setter rather than merely observing that it is frozen.

The value is a small result code, and the same routine also compares it against 4
on the wait path, so it is a shared status rather than a local fluke. Whatever
produces it is the thing to look at next: find the call or load that writes `eax`
before `loc_000DEEB6`, and ask why it answers 3 or 4 once the load stalls instead of
0. That is a producer with an address, and it is the first place in this
investigation where a measurement points at a specific value rather than at a
thread, a queue, or a branch.

## Two things found while tracing that status (2026-12-01)

**A second dequeue site.** Immediately before the status check there is another copy
of the unlink idiom -- unlink the node, clear it, decrement `MEM32(ebx + 0x10)` --
but it jumps to `loc_000DEECB` instead of falling into `loc_000DEF18`. So the queue
has at least two consumers-of-nodes, and the `silent` / `via_fall` counters only
cover the `DEF18` one. Any total drawn from those counters is a partial, which is
exactly the mistake flagged earlier in this document and worth repeating because it
is easy to make again here.

**What the status gates.** When the status equals 2, the routine makes a four-
argument indirect call through `MEM32(MEM32(ebp + 0x10C))`, and the return path is:

```asm
loc_000DEEA3:
    MEM32(ebp + 0x10C) = 0
    MEM32(ebp + 4) = 3          ; state := 3
    goto loc_000DEEC9            ; skips the flag setter entirely
```

So the path that *does* make progress ends by setting state 3 and jumping past the
flag. The logged status at the stall is 3 or 4 -- the same numbers. That is
suggestive: the routine may be parked in the state that the post-call path leaves
behind, and re-entering it never routes back through the release.

Stated as a hypothesis, not a finding, because it has not been measured: the stall
leaves `ebp + 4` at 3 or 4, and nothing in the observed traffic resets it to a value
that routes through `loc_000DEEC4`. The test is a counter on the `eax == 2` branch
at `loc_000DEE7B` alongside a log of `MEM32(ebp + 4)` -- if the `== 2` branch stops
being taken and the state stays at 3, that is the mechanism.

Also recorded as a dead end: the two handler candidates were not the release.
`sub_0019E980` is a struct copy (four fields into `this`) and `sub_000DC830` is a
container accessor using the same index-times-five, stride-eight idiom seen
elsewhere. The grep-the-handlers shortcut came up empty.

## The state-3 hypothesis fails too (2026-12-01)

Two probes, and the predicted half is wrong:

```
[W] res=3 handle=000DEE7B             ; state is 3, as predicted
[CNT] ... releases=28 ... stat2=14    ; but the status==2 branch fires 14 times
```

The routine is in state 3, but the branch that state was supposed to have disabled
**is** being taken -- fourteen times -- while the release count stays put. "Parked in
state 3, never routes back through the release" is not supported.

That is the eighth explanation offered for this stall and the eighth withdrawn. The
durable measurements are unchanged and narrow: releases stop, both flag setters stop,
the consumer keeps being called, the queue keeps draining, and the status gating the
flag reads 3 or 4 instead of 0.

The one structural gap left, and it is a gap rather than another interpretation: the
second dequeue site has no counters. Until every writer of `ebx + 0x10` and every
setter of the flag is counted, "the books balance" describes only the instrumented
subset, not the routine. That is the next thing to close.

## The books balance exactly -- and that closes the lost-release framing (2026-12-01)

With the second dequeue site counted:

```
[CNT] enq=16 silent=16 flag1=16 calls=281 releases=28 via_fall=16 via_wait=0
      flag2=12 stat2=14 deq2=12
```

Three independent sums agree:

- dequeues: `silent(16) + deq2(12) = 28`
- releases: `28`
- flag sets: `flag1(16) + flag2(12) = 28`

**Every dequeue produced a release.** Nothing is lost, nothing is skipped, no branch
is silent. The consumer took 28 items and released 28 buffers. The premise that
something in this routine was failing to release is now closed -- not narrowed,
closed, by arithmetic.

What is frozen instead is `enq`: sixteen enqueues, then nothing, while `calls` keeps
climbing. The consumer drains an empty queue forever and the stream thread waits for
a buffer that was never queued. So the question is not why the release is missing but
why production stopped -- and the earlier claim that "the producer did not stop"
was made on a longer run where the count was still moving; in this run it plainly
has.

Both readings were taken from a single sample of a changing number. The lesson, again:
watch movement, do not read a value.

Next: the enqueue site's callers. `loc_000DF097` is the link; find who calls into it
and what gates that caller. That is the first question in this whole investigation
that the measurements actually license.

## The enqueue is called from the stream thread's own family (2026-12-01)

`loc_000DF097` lives in `sub_000DF010`, which has exactly one caller:

```
sub_000DD540        (recomp_0021.c:14529)
```

`sub_000DD540` sits immediately next to `sub_000DD5B0` -- the routine on the stream
thread's stack (`XapiThreadStartup -> sub_000DD5B0 -> ...`). So the producer of this
queue is the stream thread itself: it reads, it links a node, and then it parks
waiting for a buffer release.

**One loose end, flagged rather than smoothed over.** The books balanced as
`dequeues(28) = releases(28) = flags(28)`, but enqueues were only 16. Dequeues exceed
enqueues by twelve, which means either items were already linked before the probe
began counting, or there is a second enqueue site that has not been found -- exactly
like the second dequeue site, which was also missed until it turned up by accident.
Until that gap is closed, the enqueue side is not fully enumerated and the balance is
still partly inferred.

Next: grep for every site that increments a `+ 0x10` counter alongside a node link,
the way the dequeue sites decremented it, to find the missing twelve.

## Five more enqueue sites -- the missing twelve are probably here (2026-12-01)

The grep came back with five additional sites in the same module, each linking a
node and incrementing a `+ 0x10` counter, exactly mirroring the dequeue sites:

```
sub_000DE380     sub_000DE520     sub_000DE580     sub_000DE690     sub_000DE840
```

Together with `sub_000DF010` (the one already counted), the queue has **at least six
producers**. The twelve unaccounted enqueues are almost certainly spread across
these, which also means the earlier statement "the stream thread is the producer"
is too strong: `sub_000DF010` is one producer among several, and the others are in
the `0x000DExxx` family rather than the stream thread's `0x000DDxxx` family.

Next step is mechanical and bounded: a counter at each of the five increment sites,
one run, and the twelve appear. That completes the enqueue side and makes the
balance a fact rather than an inference.

This is where the session stops. The state of the investigation, in one paragraph:
the consumer is exonerated by arithmetic (every dequeue released), the crash is a
symptom of the stall, the stall is production stopping, and production has six
entry points of which only one has been counted. Everything else offered as an
explanation has been tried and withdrawn.

## The five extra enqueue sites are dead -- so the twelve are elsewhere (2026-12-01)

Counters on all five came back zero across a full run:

```
[CNT] enq=16/0/0/0/0 deq=28/0 rel=28 flg=16/12 calls=270
```

`sub_000DF010` produced 16; `DE380`, `DE520`, `DE580`, `DE690` and `DE840` produced
nothing at all. They are structurally enqueue-shaped but this title never reaches
them. So the twelve are not there, and the "six producers" reading was a grep
artifact, not a finding.

**The consumer conclusion still stands**, because it never depended on the enqueue
count: `dequeues(28) = releases(28) = flags(28)` is an internal balance within the
consumer and it holds.

What the gap now suggests, as a possibility rather than a conclusion: the dequeue
counters and the enqueue counter may not be the same queue. They were matched on
shape -- a `+ 0x10` counter, a doubly-linked node -- not on identity. If the consumer
drains a queue that was populated elsewhere, or populated before the probe's site was
reached, then twelve pre-existing items explain the difference without any missing
producer.

The test is identity, not shape: log the queue object address (`ebx` at the dequeue,
`edx` at the enqueue) and check they are the same object. If they differ, several
conclusions in this document were built on two queues treated as one, and that needs
rechecking rather than extending.

## Identity check passes: one queue, and the twelve are pre-linked (2026-12-01)

Both sites report the same object, unchanged for the whole run:

```
dequeue queue obj: 2477004   (0x0025C00C)
enqueue queue obj: 2477004   (0x0025C00C)
```

So the two-queue worry is dispelled and the conclusions built on the balance stand.

The address is itself informative: `0x0025C00C` is in the image's **static data**
region, alongside the static tables seen earlier (`0x0025E45C`). A queue living in
static data can arrive with nodes already linked, which accounts for the twelve
without inventing a producer: 12 pre-linked + 16 enqueued = 28 dequeued, matching
the release and flag counts exactly.

That closes the accounting gap. The queue is one object, its consumption is fully
balanced, and nothing is missing from the books.

Which leaves the original question clean and unsoftened: **why does the stream thread
stop enqueueing after sixteen items?** Everything around it has now been measured and
found correct -- consumer, releases, flags, dispatch, state machine, queue identity.
The remaining possibility is that the stream thread is not deciding to stop but is
blocked, and the earlier evidence for that was its own wait on a buffer release that
the consumer had already granted. The next thing to look at is therefore the stream
thread's wait condition itself: what buffer it is waiting on, and why a release it
already received does not satisfy it.

## gdb hardware watchpoints DO work here (2026-12-01)

Every earlier conclusion that the debugger could not be unlocked was **wrong, and it was
the script's fault, not the environment's.** Two separate defects:

1. **`disable-randomization` must be OFF.** gdb's default (on) makes the toolkit's pinned
   guest-window allocations fail: `contiguous window at 0x80000000 ... failed (error 8)`,
   and the same for the NV2A, MCPX and flash apertures. With
   `set disable-randomization off` before `run`, all of those map cleanly.
2. **This gdb has no `watch -a`.** It parses `-a` as an expression and dies with
   `No symbol "a" in current context`. Plain `watch *$addr` works, and so does a
   conditional write watchpoint: `watch *$w if *$w == 0x8207C800`.

Recipe that finally worked, and the general way to watch a guest address:

```gdb
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707          # g_xbox_mem_offset is assigned here, not before
run
next                      # executes the assignment
set $w = (unsigned int *)(g_xbox_mem_offset + 0x811F1114)
watch *$w if *$w == 0x8207C800
continue
bt 14
```

`XBOX_PTR(addr)` is `addr + g_xbox_mem_offset` (`src/recomp/gen/recomp_types.h:635`), and
the offset is only valid after `src/main.c:707`, so arming at `main` watches a bogus host
address and silently catches unrelated writes. Script kept at `/var/tmp/dah-bink/watch.gdb`.

## The producer of the bad resource, caught by watchpoint (2026-12-01)

Chased from the crash (`sub_000D51D0+0xF6`, a `rep movsd` whose src and dst were both the
palette colour `0xFF666742`) backwards, each step measured:

1. The faulting `rep movsd` is at `loc_000D52DD`, not at the `scasb` the reporter
   attributes it to. `esi == edi == 0xFF666742`, `ecx == 3`: a self-copy of 3 dwords from
   a colour. The fast-path guard `esi < 0xFD000000 && edi < 0xFD000000` correctly rejects
   it and takes the slow `MEM32()` path, which faults on the guest address -- so this is a
   genuine guest bad pointer, **not** a recompiler address-translation bug.
2. The colour arrives as the fill destination of `sub_000D51D0`, called from
   `sub_000F0A38` in `sub_000F09A0` (the resource loop).
3. `sub_000F09A0` reads the object as `this->[0x24]`; `sub_000F0CE0` is a thunk that
   stores its argument at `this->[8]` and then calls with `this - 0x1C`, so the object is
   simply the argument handed to `sub_000F0CE0`.
4. `[RES] #1 res=8207C800 ret=000DEBF4` -- exactly one resource is ever handed to the
   loader in a new-game run, and it is the bad one.
5. `[REC] off=00000000 base=8207C800` -- it is produced as `MEM32(esi + 0x14) + 0`, i.e.
   the consumer's arena base with a **zero** record offset.
6. `[GET]` never fires, which disproves the earlier getter hypothesis outright.
7. `[RECH]` shows the consumer at `0x811F1100` is a manager object, not a resource:
   `c+24` points at itself, several fields are code addresses that also appear in the crash
   backtrace, and the address is identical across runs (deterministic, therefore watchable).

The watchpoint then caught the writer:

```
new value = 8207c800
#0  sub_000DE580   recomp_0021.c:17662
#1  sub_000DC160   recomp_0021.c:11339
#5  sub_0005A3C0   recomp_0007.c:28981     <- the level-load-stall dispatch gate
#13 mainXapiStartup

eax=0x86800000 ecx=0x8207C800 (the value) edx=0x811F1114 (dest)
ebx=0xFFF9FE3C esi=0x00F7FC80 edi=0x811F10FC
```

`sub_000DE580` does not allocate. It materialises the pointer with mask-and-shift
arithmetic -- a base-relative address computation:

```c
ecx = MEM32(ebp + 0x10);            /* mask base   */
eax = (MEM32(edx + 8) + ecx) & ~ecx;
eax = sar(eax, LO8(MEM32(ebp + 0xC)) & 31);
eax = shl(eax, LO8(MEM32(MEM32(esp+0x14) + 0x10)) & 31);
ebx = ebx + eax;
```

This confirms the earlier note "the bad resource is a computed pointer, not an
allocation", and it moves the bug onto the **inputs**: a record field, the mask base, or
one of the two shift counts. Not an allocator.

Also established in the same session: the new-game path **does reach the farm level** --
`farm.dir`, `resident.pkg`, `stream.pkg` and `discard.pkg` all open successfully before the
crash -- and the CPU rasterizer is then fed garbage (`1578147 degenerate/NaN` triangles,
bounding boxes like `x -3.2e12..2.2e33`). That matches the observed partial loading image,
black screen and torn graphics at the point where xemu shows the "Destination Earth" card.
So the shape is: level packages open, buffers get allocated, the relative-address
computation yields a pointer into palette data, and the rasterizer draws uninitialised
memory.

Next: print the four inputs (`MEM32(edx+8)`, `MEM32(ebp+0x10)`, `MEM32(ebp+0xC)`,
`MEM32(MEM32(esp+0x14)+0x10)`) and `ebx` at the watchpoint, and compare against a healthy
resource's values. A wrong mask or shift is obvious against a control group.

## It is a use-after-free, not a bad computation (2026-12-01)

The inputs turned out to be **correct**, which rules out the "wrong mask or shift" theory.
At the write, the guest frame held:

```
guest ebp+0x0C = 0x0000000B    shift = 11
guest ebp+0x10 = 0x000007FF    mask  = ~0x7FF
```

`((x + 0x7FF) & ~0x7FF) >> 11` is align-up-to-2048 then divide by 2048, and the value is
shifted back and added to a running pointer. So `sub_000DE580` is a **bump allocator
walking an arena in 2048-byte units**, and `consumer->[0x14]` is that cursor. The
arithmetic is sound.

Two further watchpoints then settled the diagnosis:

1. **Nothing ever writes `0x811F1100` with the class pointer `0x000932A1`** that the object
   header shows. Its stability across runs is only the determinism of the whole run, not
   evidence of construction.
2. **Watching every write to `0x811F1100`** shows the writer is `sub_0019ECB0`
   (`recomp_0039.c:28024`), a byte-wise copy/zero routine, and the dword evolves as
   `fd0fb700 -> fd0f0000 -> fd000000` -- bytes being cleared one at a time. Earlier values
   are `811f1110`, `811f1108`, `811f4108`, `81024108`: self-relative list pointers belonging
   to a previous occupant.

So `0x811F1100` is **recycled heap memory**, and the "consumer" read by `sub_000DE9F0` is a
stale pointer into a freed and reused block. That single fact explains everything measured
so far: the resource-loop bound of 32 against a 15-slot table, the table sitting exactly 60
bytes below the object (it was never a table), the arena cursor landing in palette data,
and the header fields differing between runs.

The question is no longer "what is wrong with the resource" but **who holds a stale pointer
to `0x811F1100`**, and who freed it while that pointer was live. Note this also connects to
the farm stall: `sub_0005A3C0` is in the producer backtrace and is the same dispatch gate
the stall investigation identified.

Caveat to carry forward: the CPU rasterizer was measured receiving garbage (`1578147
degenerate/NaN` triangles, bounding boxes to `2.2e33`) after the farm packages open. That
is downstream of this, not a separate rendering bug.

## The stale pointer is stack-resident (2026-12-01)

> **CORRECTION, same day.** The section above concluded use-after-free. It was wrong, and
> the ordering test below settles it: the block is **constructed before the pointer is
> taken**, so the reference is valid. Everything claiming a dangling pointer is retracted.
> What survives from that section is only the method (scan the low range too) and the fact
> that no long-lived heap owner holds this object -- which is normal for a stack-scoped
> temporary, not evidence of a bug.

A C scan of guest RAM for pointers to `0x811F1100` (gdb's `find` over 64 MB times out via
ptrace; the scan in `dah_rec_probe` covers 84 MB in milliseconds) found only:

```
0x811F1124 -> 0x811F1100     the object's own self-link at +0x24
0x00F7FCBC -> 0x811F1100     guest STACK, = esp+0x3C of the loader frame
                             (0x04/0x08/0x0C F7FCBC are mirror aliases)
```

**No heap structure owns this object.** The only reference is a stack local, which is why
the block could be recycled underneath it. Note the first scan covered only `0x80000000..`,
which is the physical mirror; the game's image, low heap and stack live in
`0x00000000..0x0FFFFFFF` and must be scanned too -- that is what found it.

Watching the stack slot gave both writes, both from inside the misusing function itself:

```
hit 1: sub_000DB1F0  recomp_0021.c:7947   called from sub_000DE9F0 :18465
hit 2: sub_0019EC10  recomp_0039.c:27755  called from sub_000DE9F0 :18599
```

and the origin is `loc_000DEA12` in `sub_000DE9F0`:

```c
esi = MEM32(edi + 8);      // stale pointer read from a stack local (edi = 0xF7FCB4)
PUSH32(esp, esi);
RECOMP_ABI_CALL(0x000DB1F0u, sub_000DB1F0);
```

So the pointer is handed in by the caller chain through stack storage, never held by any
long-lived owner, and the block it names is recycled by `sub_0019ECB0` before it is used.
The remaining question is narrow: which earlier step wrote `0x811F1100` into that stack
local, and what freed the block between then and `loc_000DEA12`.

## Ordering test: the object is fine, the arena is empty (2026-12-01)

Two watchpoints in one run, on the block and on the stack slot that holds the pointer, to
establish which comes first. Result, in order:

```
SEQ 1..9    BLOCK 0x811F1100 written: 811f1110, 811f1108, 811f4108, 81024108,
            24108, fd0fb700, fd0f0000, fd000000, 0     <- previous occupant cleared
SEQ 10..11  BLOCK written: 1, then 30000001            <- NEW object constructed
SEQ 12..13  STACK SLOT <- 0x811F1100                   <- pointer taken, after
              #0 sub_000DB1F0   recomp_0021.c:7947  (from sub_000DE9F0:18465)
              #0 sub_0019EC10   recomp_0039.c:27755 (from sub_000DE9F0:18599)
```

The byte-at-a-time writes at SEQ 1..9 are a *reuse* of freed memory by a new allocation,
not a free under a live pointer. The object is constructed at SEQ 10-11 and only then
handed to the loader. **There is no use-after-free.**

Also measured, and it points elsewhere: a per-ordinal kernel-call histogram (`DAH_KSTAT=1`,
`kernel_stats_dump_if_due` in `kernel_bridge.c`) diffed the crashing new-game path against
the surviving load-game path. Both call **exactly the same 66 ordinals, none unique to
either**. So the title is not taking a different kernel-API branch in the failing run, which
closes off "the emulator returned an error and the game took a cleanup path" as an
explanation at API-selection level.

What is left, and it is the original shape of the complaint: the consumer object is real,
the bump allocator's arithmetic is real, and the arena it hands back at `0x8207C800`
contains

```
0x8207C800:  0  0  0  0x0000000A  0x158  0x328  0x00030028  0 ...
```

-- a plausible header and then nothing. The arena was **allocated but never filled**. That
is the level data not arriving, which is what the torn-then-black screen and the garbage
vertex stream have been pointing at all along.

Next test: watch writes to `0x8207C800` and see whether anything ever writes level content
into it. If nothing does, the failure is the read that should have populated it, and the
question becomes which file offset should have landed there.

## Result: two owners for one range (2026-12-01)

Watching the arena's first dword gave nine writes and three writers:

```
values: 31ffe7, f6a0fb23, 0, 630088ff, 63008800, 63000000, 0, 820d9400, 820d9520
writers: sub_0019ECB0 x3 (byte-wise copy), sub_000F09A0 x2 (the resource loop),
         sub_0020D880 x1
```

Two unrelated things land on the same address. `sub_0019ECB0` copies **image data** there --
`63 00 88 ff` is pixel/RGBA data, and this is where the earlier "the pointer is a palette
colour" observation came from; it was never a corrupted pointer, it was a texture byte
string read back as a word. `sub_000F09A0`, the resource loop, writes **pointers** there:
`0x820D9400`, `0x820D9520`.

So the range is simultaneously a texture buffer and a resource arena. That is an overlap
between two allocations, and it is the first concrete defect in the chain rather than an
inference: the bump allocator in `sub_000DE580` handed out a range that image data also
occupies, and whichever writes second wins.

Everything earlier in this chain -- the bound of 32, the "table" 60 bytes below the object,
the arena base reading back as a colour -- is consistent with that overlap and needs no
separate explanation.

Open question, and it is now narrow: which of the two is the legitimate owner of
`0x8207C800`, and what made the other one claim the same range. Compare the allocation that
produced the image buffer against the bump allocator's base, both in this run and in the
surviving load-game path.

## Control group: the object is the wrong kind of thing (2026-12-01)

The "two owners for one range" framing above was also too strong and is superseded by this.
All ten resource-loop instances from one new-game run, with `obj->[8]` expressed as an
offset from `obj`:

```
obj=8122D900 bound=0   h8=00000000   null table
obj=8122D920 bound=7   h8=81245518   +97272 above obj
obj=825CD600 bound=7   h8=825D494C   +29516 above obj
obj=825CD620 bound=0   h8=00000000   null table
obj=8173F000 bound=0   h8=00000000   null table
obj=8173F020 bound=7   h8=81756C18   +97272 above obj
obj=8179F400 bound=0   h8=00000000   null table
obj=8176E000 bound=2   h8=8176E550   +1360 above obj
obj=8176E020 bound=0   h8=00000000   null table
obj=8207C800 bound=32  h8=8207C7C4   -60 BELOW obj      <-- the only one
```

Three discriminators, all consistent:

1. Every healthy table is **null when `bound == 0`, or at a positive offset above `obj`**.
   The failing instance is the only one whose table lies below the object. That is a
   back-pointer to a containing block, not an array.
2. Healthy objects come **in pairs at stride `0x20`** (`900/920`, `D600/D620`, `F000/F020`,
   `E000/E020`), one member `bound=0` and the other populated. `0x8207C800` has no partner
   at `0x8207C820`.
3. `bound` is `32` against a healthy set of `{0, 2, 7}`.

Conclusion, with a control this time rather than inference: **`0x8207C800` is not a
constructed resource object.** Its `+8` is a parent pointer and its `+0xC` is not a count.
This is the same thing the very first measurement said, in different words -- the resource
handed to the loader was `arena_base + 0`, a zero record offset, i.e. the arena header
handed out as if it were the first record.

The question is now a single arithmetic one: what should the record offset have been. The
bump allocator in `sub_000DE580` advances in 2488-byte units from a base, and the consumer
reads `MEM32(esi + 0x14) + offset` with `offset == 0`. If records begin after a header, the
first record is `base + header_size`, and a zero offset is an off-by-one-header bug.

## Found: entry[0]'s arena offset is 0 where the progression says 0x400 (2026-12-01)

The offset is not a constant. It is a table field. At `loc_000DEBE9` in `sub_000DE9F0`:

```c
eax = MEM32(ebp);                  // record index
edx = eax + eax*2;                 // index*3
eax = MEM32(esp + 0x18);           // entry table base
ecx = MEM32(eax + edx*8 + 0x18);   // entry->[0x18]  <- validity guard
eax = eax + edx*8 + 4;             // entry+4, stride 0x18
if (ecx == 0) goto loc_000DEBF4;   // skip invalid
eax = MEM32(eax + 0xC);            // entry->[0x10]  <- the arena offset
res = eax + MEM32(esi + 0x14);     // arena base + offset
```

Dumping the field address and value for the first eight entries (`dah_rec_addr_probe`,
`[RECA]`), table at `0x828A08B0`, stride `0x18`:

```
entry 0  0x828A08B0  offset = 0x00000000   <-- bad
entry 1  0x828A08C8  offset = 0x00000580
entry 2  0x828A08E0  offset = 0x00000700   +0x180
entry 3  0x828A08F8  offset = 0x00000880   +0x180
entry 4  0x828A0910  offset = 0x00000A00   +0x180
entry 5  0x828A0928  offset = 0x00000B80   +0x180
entry 6  0x828A0940  offset = 0x00000D00   +0x180
entry 7  0x828A0958  offset = 0x00000E80   +0x180
```

Entries 1..7 are a strict `+0x180` arithmetic progression. Extrapolating backwards, entry 0
should be `0x580 - 0x180 = 0x400`. It is **0**, and its validity guard `entry->[0x18]` is
non-zero, so the consumer accepts it and computes `arena_base + 0` -- the header, handed out
as record 0. That is the whole causal chain resolved to one missing value.

### Trap: do not paste addresses from a normal run into a gdb run

Watching `0x828A08B0` and `0x828A08C8` under gdb produced five writes each, ending in ASCII
(`'s','st','sto','stoo'` and `'r','ra','rac','ract'`), and **none** of entry 1's writes had
the value `0x580` that the normal run's probe read. So those host addresses are not the
entry table under gdb: **the guest heap is laid out differently under gdb**, and an address
harvested from a normal run is invalid there. The "string data overwrites the entry table"
reading was an artifact of that mismatch and is discarded.

To watch a runtime-discovered address under gdb, derive it inside the gdb session -- break
on the probe function and read its argument -- rather than copying a constant in.

## Falsified: forcing entry[0] = 0x400 does not fix the crash (2026-12-01)

The section above predicted that entry 0's zero offset was the bug, back-extrapolated from
the `+0x180` progression of entries 1..7. Tested directly, and it is **wrong**.

The experiment was applied at the consumer's own read, not by writing to the table, because
a write to the address the probe computed provably did not affect the load: the probe wrote
`0x400`, read it back as `0x400`, and the very next guest instruction still loaded `0`. So
the address the probe derived and the address the consumer loads are not the same host byte.
That is worth remembering independently -- a probe that prints an address is not proof the
consumer reads that byte.

With the override applied in the lifted code (`dah_rec_fix`, env `DAH_FIXENTRY=1`):

- **19 entries carry offset 0 in a normal run.** Zero is an ordinary value for this field,
  not a missing write. The `+0x180` progression of entries 1..7 was over-fitted to eight
  samples and does not imply entry 0 should be `0x400`.
- The run still crashes.

So the chain is *not* closed at the entry table. What is still solid, because it was
measured and not inferred: the consumer receives a resource equal to the arena base, the
object it then walks has a table pointer below itself where every healthy instance has one
above or null, and it has no stride-`0x20` partner where every healthy instance does. Those
two anomalies are real. The story connecting them to a zero offset is not.

Lesson recorded the hard way, third time this session: every conclusion here has been a
narrative built from a few samples, and every one that was tested has broken. Run the
experiment before writing the chain up.

## There is no surviving control path (2026-12-01)

`tools/run_farm.sh` (LOAD GAME -> save -> hanger -> Turnipseed Farm) was treated throughout
as the run that reaches the farm level and survives, and was used as the control for the
crashing new-game path. **It is not a control. It crashes identically.**

```
[FILL] dest=FF666742 stored=820D9570 store_base=8207C7C4 obj=8207C800 idx=00000011 table=820D9570
[CRASH] signal 11 at RIP=0x1193606, fault addr=0x7FF7B8C66742 (unmapped)
```

Byte-identical to the new-game crash: same object, same index 17, same fault address. The
`[LOOP]` instance lists from the two runs are also identical, all ten entries, including the
anomalous `8207C800/32/8207C7C4`.

Consequences:

- The new-game crash and the farm level-load failure are **one bug on one code path**, not a
  new-game-specific defect. Nothing about the new-game menu flow is implicated.
- Comparisons made today "against the surviving path" are void, including the kernel-ordinal
  histogram result (66 ordinals in both). That experiment compared a crash against the same
  crash and proved nothing.
- The only control that holds is the **intra-run** one: the nine healthy `[LOOP]` instances
  with tables above the object or null, and stride-`0x20` partners. That comparison is
  inside a single run and is unaffected.

The mechanism the `[FILL]` probe shows is self-referential and worth stating plainly: the
table is at `obj - 0x3C`, so index `0x11` lands at `obj - 0x3C + 0x44 = obj + 8`, which is
the table-pointer field itself. The loop reads its own header as an entry, gets `0x820D9570`,
and uses it as a fill source. Bound 32 over a 15-slot gap is what makes index 17 reachable.

## Measured difference in how the bad object is built (2026-12-01)

With watchpoints working, the same field -- `obj->[0xC]`, the loop bound -- was traced on
both a healthy instance and the bad one, and the writers are different code:

| instance | bound value | written by |
|---|---|---|
| `0x8176E000` (healthy) | `2` | `sub_0019ECB0` byte copy, from `sub_000DC160:11053` -- **package file data** |
| `0x8207C800` (bad) | `32` | `sub_000DA4D0`, from `sub_000D97F0` -- **a value already on the caller's stack** |

The healthy object's header is filled by a memcpy of file contents. The bad object's header
is filled by a computed store from a different subsystem. That is a measured difference, not
an interpretation, and it is the strongest remaining lead: the resource loop is being handed
an object that a different subsystem built, whose `+8` and `+0xC` mean something else in that
subsystem.

Also corrected here: the cursor is **written once**, not walked. Twelve writes to
`0x811F1114` in a run, eleven of them recycled garbage, the twelfth `0x8207C800`. The
"bump allocator walking an arena" framing in the section above is wrong -- the arithmetic in
`sub_000DE580` is real but executes once for this field.

What is established, with nothing inferred on top of it:

- one bug, one code path; both the new-game and load-game flows die at the same instruction
- the loop bound of 32 over a table 15 slots below the object makes index `0x11` alias the
  object's own header, and that aliased value is then used as a fill source
- the bad object's header is built by a different code path than a healthy object's
- the healthy intra-run control (nine instances, tables above or null, stride-`0x20`
  partners) is the only control that holds

## Negative result: the gdb line attribution does not name a constructor (2026-12-01)

The plan was to ask whether `sub_000DA4D0` legitimately builds resource objects elsewhere,
by instrumenting the two stores in it that the earlier backtrace implicated.

It does not, and the routine is not a constructor. Both instrumented stores sit on a **hot
generic path**: destinations march through `0x8100003C`, `0x81000258`, `0x81000374`,
`0x81040390`, ... with small decreasing values, and the second store writes a **fixed stack
slot** `0x00F7FD70` on every call. Neither store is the one that put `32` into
`0x8207C80C`.

The transferable point, and it is worth more than the result: **line attribution in the
lifted code is off by several lines**, so a `bt` frame naming `recomp_0021.c:5159` does not
identify the semantic operation that wrote a field. Watchpoints give a reliable *address and
value*; they do not give a reliable *source line*. Anything that reads like "function X
constructs this object" and was derived from a backtrace line should be re-derived from the
value's origin, not trusted.

Probes for this experiment were removed rather than left in place, so their absence is not
mistaken for an untried idea.

## The bound of 32 is a capacity cap, not corruption (2026-12-01)

Tracing the *value* rather than the line paid off where the line did not. A watchpoint on the
stack slot that held the bound (`0xF7F1D0`, conditional on `== 32`) fired inside
`sub_000DA4D0` at `recomp_0021.c:4931`, and reading that site shows where the number comes
from:

```c
PUSH32(esp, 0x000DA510u); RECOMP_ABI_CALL(0x000DA190u, sub_000DA190);
loc_000DA510: ;
    /* cmp eax, 0x20 */
    if (CMP_AE(eax, 0x20)) goto loc_000DA74E;   /* >= 32 -> early return */
    eax = edi + eax * 4 + 0x14;                 /* < 32 -> index the table */
```

`loc_000DA74E` is the epilogue: `eax = ebx; ... ret 12`. So `32` is a **hard 32-entry
capacity limit** with an explicit bail-out, and `sub_000DA190` returned exactly the cap.

Consequences, stated without a narrative attached:

- "the bound is corrupt" is wrong. `32` is a legitimate sentinel the code tests for by name.
- the routine hit its own capacity and took the early-out path. That is a *resource exhaustion*
  shape, not a memory-corruption shape, and it is the kind of thing an emulator can cause by
  registering something repeatedly where the original registers it once -- retries, repeated
  level-entry, or a cleanup that does not decrement a count.
- this is now the most promising direction, and it is testable without more watchpoints:
  count how many times `sub_000DA190` is called and what it returns each time, and check
  whether the count climbs monotonically without ever being released.

Note the method point again, because it is the third time: the backtrace line from a
watchpoint sent me to a generic routine and was useless; watching the *value* at the address
that held it led directly to the code that produces it.

> **CORRECTION, same day.** The capacity-cap reading above is also wrong, and it fell within
> one turn. Instrumenting the call to `sub_000DA190` directly showed returns of **4..18 over
> the first 40 calls, never 32**, and the `>= 32` bail-out was never taken. So the `32` in
> `obj->[0xC]` did not come from that call. The `cmp eax, 0x20` near the store is real code,
> but it is not the origin of this value. Fourth conclusion of the session overturned, this
> one by a direct measurement of the thing it was about.


## The static read: the walk is two-pass, and element 0 is a placeholder (2026-12-01)

Option 1 -- reading the lifted code instead of watching memory -- produced the first
structurally clean picture of this loop, because it removed the attribution problem
entirely.

`sub_000F0CE0` is a thin wrapper, and it explains the layout that looked like corruption:

```c
eax = MEM32(esp + 4);        // caller's argument: the table pointer
MEM32(ecx + 8) = eax;        // store it at X+8
ecx = ecx + 0xFFFFFFE4u;     // ecx -= 0x1C
call sub_000F09A0
```

The table pointer is written **by design** at `X+8`, and the loop's object sits at a fixed
offset from `X`. The measured "table at `obj - 0x3C`" is consistent with `obj = X + 0x44`.
So the table being below the object is layout, not corruption. That reading was wrong.

Inside `sub_000F09A0` the walk is `base = ebp+0x24`, `count = ebp+0x28`, plus a **stride**
taken from the frame. Logging all three at loop entry shows every array is visited **twice**,
once with stride 0 and once with stride `0x20`:

| base | count | stride | element | that element's bound |
|---|---|---|---|---|
| `0x8122D900` | 2 | `0` | `+0` | 0 -- placeholder, loop skips |
| `0x8122D900` | 2 | `0x20` | `+0x20` | 7 -- real work |
| `0x8176E000` | 2 | `0` | `+0` | 0 |
| `0x8176E000` | 2 | `0x20` | `+0x20` | 2 |
| **`0x8207C800`** | 2 | `0` | `+0` | **32** |
| `0x8207C800` | 2 | `0x20` | -- | **never reached** |

> **Correction.** The table above has the two passes backwards, and the pairing is easy to
> check directly: `[ARR] #8 stride=0` is followed by `[LOOP] #8 obj=8176E000 bound=2` (real
> work), and `[ARR] #9 stride=0x20` by `[LOOP] #9 obj=8176E020 bound=0` (placeholder). So
> **element 0 is the real slot and element 1 is the placeholder**, not the reverse. The bad
> array's element 0 is therefore in the *same* role as a healthy element 0 -- the difference
> is purely that its `+8`/`+0xC` hold list links instead of a table pointer and a count.

So element 0 of a healthy array is a placeholder whose bound is 0, and the loop's own
`if (entry == 0) continue` makes that pass a no-op. The bad array's **element 0 carries
bound 32**, so the placeholder pass does real work on a placeholder and dies before the
legitimate stride-`0x20` pass can run.

That reframes the question for the third time today, and this version is narrower and better
posed than any before it: not "why is the table below the object" (it is supposed to be) but
**why does the object at `0x8207C800` have a non-zero count where every healthy element 0 has
zero**. The comparison is now exact: same field, same role, same position in the array, and
healthy is 0.

## Two owners of one address: a tagged list insert writes the resource loop's fields (2026-12-01)

Watching `obj+8` (guest `0x8207C808`) for the exact value `0x8207C7C4` fired **once**, with a
backtrace, and the code at that site settles it. `sub_000DA4D0` is an intrusive list insert:

```c
eax = ebp | 1;            // tag the low bit
MEM32(esi + 4) = edx;
MEM32(ecx + 4) = eax;     // tagged pointer
eax = eax & ~1;
MEM32(ecx + 8) = edi;     // next = edi
MEM32(ecx)     = esi;     // prev = esi
edx = MEM32(edi + 8);     // successor's next
if (eax + ecx + 0xC >= edx) goto loc_000DA671;
MEM32(eax) = ecx;         // back-patch predecessor's next
```

The watchpoint fired on `MEM32(ecx + 8) = edi` with `ecx = 0x8207C800`. So the list node and
the resource object **occupy the same address**, and these are the same four bytes:

| offset | list insert's meaning | resource loop's meaning |
|---|---|---|
| `+0x00` | `prev` | (unused) |
| `+0x04` | tagged pointer | (unused) |
| `+0x08` | `next` | **table pointer** |
| `+0x0C` | list bookkeeping | **entry count** |

That is why the "table" points 60 bytes below the object and points at what is plainly data
(`8207C788, 00000038, 0025E45C, 00000038, 0025E45C, 008B0000`) rather than resource entries,
and why the count is 32 -- `0x20` is not a count at all. A healthy element 0 has `+8 = 0`
and `+C = 0` because nothing ever inserted a list node over it, and the loop's own
`if (entry == 0) continue` makes that case harmless.

Chain of custody, all measured:

- `sub_000DA4D0` writes `0x8207C7C4` into `0x8207C808`, once per run, from `sub_000D97F0`
- that instruction is a list-insert `next` store, with `ecx` = the resource object's address
- the resource loop reads `+8` as a table and `+0xC` as a count, and skips zero entries
- the bump allocator writes the consumer's arena cursor to `0x8207C800`, once per run

What is still inference, stated as such: that the bump allocator handed out a block that the
list already occupies, rather than the resource loop being handed a wrong object pointer. The
decisive test is to watch `0x8207C800` for both writers in one run and compare their order
against the loop's read, and to check the allocator's block extent against the node's extent.

Note the reversal: "two owners for one range" was retracted earlier in the session as too
strong. It was right after all -- the earlier refutation measured write *ordering* and found
no overlap, but the overlap is between two *subsystems'* uses of the same field, which an
ordering test on one address cannot see.

### Ordering, measured in one run (2026-12-01)

Both watchpoints in a single run, so the order is not an inference across runs
(`tools/gdb/order_two.gdb`):

```
[ORDER 1] ALLOCATOR wrote cursor 0x811F1114 = 0x8207C800   sub_000DE580 <- sub_000DC160
[ORDER 2] LIST INSERT wrote 0x8207C808 = 0x8207C7C4        sub_000DA4D0 <- sub_000D97F0
```

The allocator publishes `0x8207C800` first; the list insert writes its node there second.
`0x8207C800` is the arena **cursor** -- the next-free position -- and it is also the value the
resource loop receives as its array base. So the cursor address is simultaneously "where the
next allocation goes" and "the array the loop is reading", and a list insert then treats it
as a free node.

The question is now about the allocator's contract rather than the game's data, and it is
narrow: **who handed `sub_000D97F0` the node pointer `0x8207C800`?** If it came from the same
bump allocator, the allocator returned the cursor position as an allocation without advancing
past it. If it came from reading the cursor field directly, a caller is using the cursor as a
pointer instead of allocating from it. Either is a small, findable bug -- watch where `ecx` is
set in `sub_000D97F0` before the call.

## The chain is closed; one question remains (2026-12-01)

Reading the consumer's own expression at `recomp_0021.c:18716` removed the last inference:

```c
eax = MEM32(eax + 0xC);
eax = MEM32(eax + 0xC);            // record -> [0xC] -> [0xC]   = record offset, 0 here
eax = eax + MEM32(esi + 0x14);     // + consumer->[0x14]         = arena base
PUSH32(esp, eax);                  // virtual call -> sub_000F0CE0
```

So `resource = record_offset + consumer->[0x14]`, and `consumer->[0x14]` is the same field
the bump allocator writes. The full chain, every link measured:

1. `sub_000DE580` writes `consumer->[0x14] = 0x8207C800` -- the arena base for this consumer
2. `sub_000DE9F0` computes `0 + 0x8207C800` and passes it as the resource
3. `sub_000F0CE0` stores it at `X+8`, shifts `X -= 0x1C`, calls the loop -- which is why the
   loop's `ebp+0x24` *is* that slot, and why the base looked "computed"
4. `sub_000F09A0` walks it as `{table at +8, count at +0xC}`
5. `sub_000DA4D0`, via `sub_000D97F0`'s `this`, uses `0x8207C800` as a lock-free list head and
   writes `prev`/tagged/`next` into `+0/+4/+8`

A hypothesis worth recording as dead, because it was the obvious candidate: the consumer
reading the **post-increment** cursor instead of the block start. It is wrong. In
`sub_000DE580` the store `MEM32(edx + 0x14) = ebx` executes *before* `ebx = ebx + eax`, so the
consumer gets the block start and the allocator's arithmetic is correct.

That leaves exactly one open question, and it is a small one: **what base was the allocator
handed, and why does it overlap a live lock-free list head?** The arithmetic is right, so the
input is wrong. The next step is to log `sub_000DE580`'s incoming arena base and the caller
that supplied it, and compare against where the list head at `0x8207C800` was allocated.

## The allocator is innocent (2026-12-01)

Logging the block start at every `sub_000DE580` allocation refutes the overlap theory:

```
#1 81DFA800   #2 81F26800   #3 81F7C000   #4 81FD1800   #5 82027000
#6 8207C800  <- the "bad" base            #7 820A8800   #8 820D3800
#9 820FE800  #10 82129800  #11 82150800  #12 82176000
```

Monotonic, evenly strided (`0x55800`, then `0x2B000`), and `0x8207C800` is allocated exactly
once. It is not a recycled address, not a double allocation, and not a bad input base -- it is
the next block in a normal bump sequence.

So the two owners of `0x8207C800` are not racing for a block the allocator gave twice. They
are two uses of **one** block, both at offset 0: the consumer's record array, and a lock-free
list head. That makes the interesting question a design question rather than an allocator bug
-- whether the block header is *meant* to hold a list head, in which case the resource loop
should not be reading offset 0 as a record, or whether the list head legitimately clobbered a
header the loop was entitled to read.

The healthy arrays support the first reading: their element 0 is all zero and the loop's
null-entry check makes it a no-op, while their real data sits at `+0x20`. The bad array's
element 0 is occupied by a live list head, so the placeholder pass does real work on it.

## Who holds the bad address: the stack, not a container (2026-12-01)

Scanning guest memory for holders of `0x8207C800` at the moment the loop touches it returns
only stack slots -- `0xF7FC84`, `0xF7FC94`, `0xF7FCC4`, `0xF7FCF4`, `0xF7FCFC` (the
`0x04F7xxxx` duplicates are an alias of the same stack, not separate holders). Nothing in the
`0x80000000` mirror holds it.

That rules out the "long-lived list object registered in a container" reading. The pointer is
live only in the arguments and locals of the current call chain, which fits the code exactly:
`sub_000D97F0` takes `this` in `ecx`, copies it to `esi`, and passes it straight through as the
node to `sub_000DA4D0`. So some caller handed the consumer's arena base to that routine as if
it were a list node.

Net position: the allocator is correct, the consumer's arithmetic is correct, the loop's
interpretation is correct for a well-formed record -- and the value that reaches the loop is a
block that a *different* call also received as a node. The remaining fault is a caller passing
the wrong pointer, reachable only through `sub_000D97F0`'s callers, which are indirect
(vtable) and not reachable by a conditional breakpoint because guest registers are C locals.

## The "list insert" is the object's own lock method (2026-12-01)

Watching the first stack slot that received `0x8207C800` names the caller unambiguously:

```
#0 sub_000D97F0    the tagged-pointer "list insert"
#1 sub_0006B6F0    virtual-call trampoline
#2 sub_000F09A0    the resource loop
#3 sub_000F0CE0    the wrapper that passed the resource
```

The resource loop makes a **virtual call on the resource object**, and the existing docs
already identify that call: it is the lock, and there is a lifted guard that expects the slot
to resolve to `0x000D97F0`. So `sub_000D97F0` is not a foreign subsystem inserting into the
object -- it is the object's own lock routine, and the tagged pointer plus intrusive queue it
writes at `+0/+4/+8` is a **wait queue embedded in the lockable object**.

That makes the collision a field overlap inside one object rather than two subsystems fighting
over an address:

| offset | lock's use | resource loop's use |
|---|---|---|
| `+0x00` | queue link / state | (unused) |
| `+0x04` | tagged pointer | (unused) |
| `+0x08` | wait-queue `next` | **table pointer** |
| `+0x0C` | queue bookkeeping | **entry count** |

The testable consequence, and the natural next step: healthy records also carry a lock, so the
lock's uncontended path must leave `+8`/`+0xC` alone, and only the **contended** path writes the
queue. If that holds, the bug is "the loop reads its table and count from the same bytes the
lock uses when it blocks", and the fix is either that the loop must hold the lock while reading
them, or the record layout in the recompiled image is off by the size of the lock header.

## Confirmed: the lock writes `+8` only when it blocks (2026-12-01)

Watching a healthy record's `+8` (`0x8176E008`) for the whole run gives four writes and no
more:

```
[H8 1-3] 07001800 / 07000000 / 00000000   sub_0019ECB0 <- sub_0019EDC0   (package byte copy)
[H8 4]   8176e550                        sub_0019EAE0 <- sub_0019EC10   (installs the table)
```

`sub_000D97F0` -- the lock -- **never** appears. So the uncontended lock path leaves `+8` and
`+0xC` untouched, and the bad record's `+8` holding a wait-queue link means that record's lock
**took the contended path**.

That is the root cause, and it is a single sentence: the resource loop reads its table pointer
and entry count from the same four-byte fields the object's lock uses for its wait queue, so if
the lock ever blocks, the loop proceeds and interprets lock internals as resource data. The
loop does not appear to treat a failed acquisition as fatal -- it went straight on to read the
table.

Two consequences worth acting on, in order of value:

1. **Find who holds that lock.** Something acquired the resource's lock and had not released it
   when the loop tried to take it. That is very likely the same stalled producer behind the farm
   level-load stall, which would make the crash and the stall one bug with a single fix.
2. **Why is this record contended and the nine healthy ones not?** If contention here is an
   artifact of the recompiler -- a wakeup that never arrives, a release path that is stubbed, a
   thread that is never scheduled -- then fixing that removes the slow path and the crash
   together, without touching the loop at all.

## Correction: the lock write is incidental -- the table was never installed (2026-12-01)

Sequencing **every** write to the bad record's `+8` (`0x8207C808`) rather than only the one
value that looked suspicious reorders the whole story:

```
1-3  texture decode      sub_0020AB70 memmove, sub_0020D880
4    fill routine        sub_000D5200
5-8  package byte copy   sub_0019ECB0: 52e9db00 -> 52e90000 -> 52000000 -> 00000000
9    lock / queue insert sub_000DA4D0: 8207c7c4
10   the loop itself     sub_000F09A0: 820d9570   (writes back at table+0x44 == obj+8)
```

Put beside the healthy record's `+8`, which received package copy and then **`sub_0019EAE0`
installing the real table `0x8176E550`**, the difference is not the lock at all:

| | healthy `+8` | bad `+8` |
|---|---|---|
| package byte copy | yes | yes |
| **table installed** | **yes -- `sub_0019EAE0`** | **never** |
| later writes | none | lock queue link, then the loop's own write-back |

So the defect is a **missing initialization**: the resource record at the arena base was never
given a table by `sub_0019EAE0`/`sub_0019EC10`, so the slot still held raw loaded data when the
loop read it. The lock's contended-path write happened afterwards into a field that should
already have held a table pointer -- it is a bystander, not the cause.

The lock finding is still worth keeping: it explains why the value that ended up in the slot
looks like a queue link rather than random bytes, and it explains why a healthy record is never
touched by the lock at all. But the question to chase is now: **why did the table installer
never run for this record?** That is a load/registration question, not a locking one.

Method note, fifth instance of the same lesson: a watchpoint conditioned on a suspicious value
finds one write and invites a story about it. Watching the field unconditionally and taking the
whole sequence is what showed the missing step. Condition on value to *confirm*; watch all
writes to *understand*.

## Confirmed: the table installer never processed the bad record (2026-12-01)

Instrumenting the store in `sub_0019EAE0` that fills record `+8` with its table pointer:

```
[TBL] healthy record table installed: 8176E008 = 8176E550 (n=69398)
[TBL] HIT  (any write in 8207C800..8207C900): none -- zero occurrences in the run
```

The routine ran tens of thousands of times and filled healthy records, but **never touched a
single dword of the block at `0x8207C800`**. That is the missing initialization the write
sequence implied, now confirmed positively rather than by absence of evidence.

The installer's loop is bounded by a count read from its container (`MEM32(esi + 4)`, indexed
by `eax`), so the two candidate explanations are:

1. the record at `0x8207C800` was never added to the container the installer iterates, or
2. the container's count is short, so the installer stops before reaching it.

Both are load/registration defects rather than locking or allocator defects, and both are
directly testable by logging the installer's container pointer and count on the call that
handles the healthy record, then checking whether a container exists whose count would have
included `0x8207C800`.

This is where the investigation now stands: **one missing call**, with a named routine
(`sub_0019EAE0`), a named field (`record+8`), a working control (the healthy record, filled at
call #69398), and a bounded search for why the bad record was not in the iteration.

## Caveat on the "missing installer" finding (2026-12-01)

Extending the probe to report its container gave real numbers -- `container=0x823DA000`,
`count=61072`, `cont[1] = 0xEE90` matching the count -- but the same probe also logged writes
**into the loaded image**:

```
[TBL] 0022B4F0 = 358637BD
[TBL] 0022B500 = 656C6572      <- "resl"
[TBL] 0022B504 = 00657361      <- "ase"
```

Writing ASCII into the image means the store I instrumented is a **generic routine**, not a
purpose-built table installer. That is the sixth time a store chosen by line attribution turned
out to be shared infrastructure, so "the installer never ran for the bad record" inherits the
same weakness as the five conclusions before it: it may be describing a generic copy loop that
legitimately never had reason to touch that address.

What survives, because it was measured directly on the record rather than inferred from who was
supposed to write it:

- the bad record's `+8` held texture data, then zeroed package data, then a queue link -- it
  never held a table pointer
- a healthy record's `+8` held a real table pointer (`0x8176E550`) installed by a store at the
  same instruction, and that record survived
- the loop reads `+8` as a table and `+0xC` as a count, and skips zero entries

The honest next step is not another probe on a guessed store site. It is to find the writer of a
healthy record's table by **watching the healthy record's `+8` and taking the backtrace** --
which was already done (`sub_0019EAE0 <- sub_0019EC10`) -- and then asking, from the *caller's*
side, what set of records that call was handed. Watching the destination is reliable; naming the
routine from a line number is not.

## The dispatcher gate: the bad block's stream status is negative (2026-12-01)

Instrumenting the gate in the stream dispatcher -- a 16-bit signed status read from the stream
descriptor at `+0x10` -- produced the first clean discriminator in this whole investigation.
The `d14` field of each descriptor is exactly the allocator's block start, so streams and
allocations can be joined directly:

| stream | status | block (`d14`) | path |
|---|---|---|---|
| #1 | `00000002` | `811B1000` | base |
| #2 | `0000145A` | `828A9000` | base |
| #3 | `00000002` | `811F1000` | base |
| #4 | `00000021` | `823F0000` | base |
| #5 | `FFFFFE30` (-464) | `81EF0800` | offset |
| #6 | `000001DA` | `81242000` | base |
| #7-#11 | `FFFFFFFE` | `81DFA800`, `81F26800`, `81F7C000`, `81FD1800`, `82027000` | **sentinel -> skipped** |
| **#12** | **`FFFFFF58` (-168)** | **`8207C800`** | **offset** |

Two things fall out of this at once.

**First, the five skipped streams are the five allocator blocks that precede the bad one.** The
`0xFFFFFFFE` sentinel means "not ready", and those blocks were allocated but their streams were
never dispatched for processing.

**Second, the bad block's stream descriptor is the consumer object itself** (`desc = 0x811F1100`),
and its status is **-168**. Healthy streams carry small positive statuses; the skipped ones carry
the sentinel; this one is negative and therefore takes the dispatcher's offset path:

```c
esi  = MEM32(edx + 0x14);        // block base, 0x8207C800
esi += MEM32(edx + 8);           // + size, 0x00B86000
esi += eax;                      // + status, -168
```

That computes a pointer near the *end* of the region rather than at its start, which is exactly
the kind of value that would leave the record at the block base uninitialised -- matching what
the record's `+8` was observed to contain (loaded data, never a table).

A negative status on a stream that has a full-size block allocated is the shape of a **counter
underflow**: more released than enqueued. That is a plausible single root cause for both this
crash and the farm stall, and it is now testable directly -- watch the 16-bit status at
`0x811F1110` and log every increment and decrement to find where it goes negative.

## The counter-underflow theory does not survive (2026-12-01)

Watching the 16-bit "status" halfword at `0x811F1110` gave seven writes, all from the package
byte-copy routine `sub_0019ECB0`, with values `4384, 4480, 16768, 5381, -2811, -2816, 0`.

There is no increment/decrement structure to that at all. It is **loaded data**, and the address
is just `consumer + 0x10`. So the negative status the dispatcher gated on for the bad block is
not an underflowed counter -- it is whatever the loader wrote into that field, and the
dispatcher read a halfword of loaded content as a stream status.

That leaves the dispatcher observation intact as a *description* and void as a *cause*:

- **still true and measured:** the dispatcher gates on a 16-bit signed value read from the
  descriptor at `+0x10`; for the bad block that value is negative, so it takes the offset path
  `base + size + status`; the five preceding blocks carry the `0xFFFFFFFE` sentinel and are
  skipped outright
- **not supported:** that a counter went negative through release/enqueue imbalance

The open question is now what the descriptor layout actually is -- whether `0x811F1100` is
genuinely a stream descriptor or the dispatcher's index arithmetic landed on the consumer
object by coincidence. That is answerable by reading the code that *builds* the stream table at
`MEM32(ecx + 8)`, rather than by watching more fields.

## The loader both allocates and installs -- and the dispatcher decides which (2026-12-01)

A deep backtrace on the healthy record's table-install write gives the full chain:

```
sub_000DB0E0 -> sub_000DB450 -> sub_0005A3C0 -> sub_000DAEC0 -> sub_000DC160
                                                            -> sub_0019EC10  (dispatcher)
                                                            -> sub_0019EAE0  (installs table)
```

`sub_000DC160` is the same routine that calls the bump allocator (`sub_000DE580 <- sub_000DC160`,
from the ordering test). So **one level-loader routine both allocates the block and installs its
table**, and the dispatcher in the middle is what decides whether the install lands at the block
base or somewhere else.

That restores the dispatcher as relevant after I had written it off. The offset path it took for
the bad block computes `base + size + status`, which is why nothing was installed at the base --
the install went to a different address in the same region.

One caution that must travel with this: the status value is **not stable across runs**. The
dispatcher probe saw `-168`; a separate run watching the same halfword ended with `0`, and none
of the seven values that watch recorded was `-168`. So the field is written at runtime, not read
statically from the package, and any conclusion that depends on its particular value is
run-dependent. What is run-independent is the *shape*: the dispatcher gates on it, the gate
selects between installing at the base and installing elsewhere, and the bad block's stream did
not take the base path.

The question that now actually matters, and it is a small one: **what writes that status field,
and should it have been non-negative by the time the dispatcher read it?** A runtime-written
gate value that is sometimes negative and sometimes zero smells like a race or a missing
synchronisation point between the loader and the dispatcher -- which would also be a perfectly
good explanation for the farm stall.

## The two sides disagree about where the records live (2026-12-01)

With the gate value shown to be **loaded package data** -- assembled byte-by-byte into
`consumer+0x10` before the dispatcher reads it, and stable in meaning across runs -- the
dispatcher's "offset path" is legitimate, not a fault. Computing it:

```
block base  consumer->[0x14] = 0x8207C800
+ size      consumer->[0x8]  = 0x00B86000
+ status    gate, loaded     =       -168
                               ----------
                               0x82C02758     (tail of the block)
```

Instrumenting the installer for that region settles it:

| location | installer writes | loop reads |
|---|---|---|
| block **head** `0x8207C800..0x8207C900` | **0 writes** | **yes** -- and crashes |
| block **tail** `0x82C02000..0x82C03000` | **68 writes** (`82C02044`, `82C02048`, `82C020BC`, ...) | no |

So the records are tail-allocated inside the block, the installer installed their tables at the
tail, and the loop was handed the block **head** and interpreted raw loaded data as a table
pointer and count.

The loop's own expression is `record_offset + consumer->[0x14]`, and `record_offset` was
measured as **0**. That is the defect: the offset that should relocate the loop from the block
head to the tail is zero, so it reads the head. Everything else in this investigation -- the
bogus "table" pointing 60 bytes below the object, the impossible count of 32, the lock's queue
link landing in the slot, the loop walking its own header at index 17 -- is downstream of that
one zero.

This also closes the loop with the session's very first finding, where entry offsets in a table
showed a `+0x180` progression and entry 0 read `0`. That was not a coincidence: the offset field
is the thing that is wrong, and forcing it to a guessed value (`DAH_FIXENTRY=1`, `0x400`) failed
because the correct value is the tail displacement, not a stride.

**Next step, concrete:** find what is supposed to fill that record offset with the tail
displacement. It is read as `rec->[0xC]->[0xC]`, so the writer is whoever populates the object
at `rec->[0xC]`. That is one field, one indirection, and now a known expected value.

## Negative: the tail offset is computed, not stored (2026-12-01)

Scanning all of guest memory for the value the loop's record offset should have held
(`0xB86000 - 168 = 0xB85F58`) returned **zero hits** over 67,092,480 + 16,777,216 dwords.

So that displacement exists nowhere in memory. It is produced by the dispatcher's arithmetic
(`base + size + status`) and never stored as a value. The plan of "find the field holding the
expected offset" is therefore void -- there is no field to find, and the loop's
`rec->[0xC]->[0xC]` mechanism is a different mechanism that legitimately expects a stored
offset.

Two readings remain, and they are not distinguishable from the evidence so far:

1. the loop was handed the wrong record -- one whose stored offset really is 0 because it is
   not the tail-allocated stream the installer populated
2. the loop's base should have been the dispatcher's computed tail pointer, and the field it
   reads (`consumer->[0x14]`) holds the block base where the recompiler or the game expected the
   computed tail

What is established and does not depend on which of those is true:

- the installer wrote 68 table entries at the block **tail** (`0x82C02044` and neighbours)
- the installer wrote **nothing** at the block **head**
- the loop read the block **head**, found loaded data, and treated it as a table and count
- the loop's record offset was 0, and no memory anywhere holds the value that would have been
  needed

The crash register dump adds one small clue worth a look: `ebx = 0x82070000`, page-aligned,
while the block base is `0x8207C800` -- so something in the fill path is working from a page
base rather than the block base.

## The page-base clue is dead; the fill is a strncpy with src == dst (2026-12-01)

`ebx = 0x82070000` in the crash dump looked like a 64 KB chunk mask on the block base. It is
not. The faulting routine `sub_000D52C0` is a strncpy-style copy -- scan forward for a NUL from
the source, take `length = eax - esi`, then `rep movsd` plus a `rep movsb` tail -- and it
touches only `eax`, `esi`, `edi`, `ecx`. `ebx` is never read or written in it, so the value is a
stale register from the caller. No page-base arithmetic exists here.

What the routine does show is worth keeping: at the fault `esi == edi == 0xFF666742`, i.e. the
caller handed the **same pointer as both source and destination**. A copy onto itself of a
NUL-terminated string is not something a healthy caller does. That is the same defect seen from
the other side -- the loop read a header field as an entry and then used that one value in two
places that should have held two different pointers (the resource and its payload).

So the two readings from the previous section stand, and this adds a cheap way to test them: the
call site in the resource loop should be checked for whether it derives source and destination
from **one** loaded value or from **two**. If two, and the second is read from the same wrong-end
block, then reading the head explains both at once.

## Corrected by addr2line: the fault is a memset, not a strncpy (2026-12-01)

A probe at the entry of `sub_000D52C0` (the strncpy-style routine) logging `src`, `dst` and the
real return address **never fired** -- zero hits. So the faulting routine was not the strncpy,
and the `esi == edi` "self-copy" reading from the previous section is void.

Resolving the crash RIP directly settles it:

```
$ addr2line -f -C -e build/dah_recomp 0x1193c86
sub_000D51D0    recomp_0020.c:9404
```

`sub_000D51D0` is a **memset**: `rep stosd` + `rep movsb` tail, destination in `ecx`, fill value
from the low byte of `edx`, count from the stack. The fault address `0x7F8862666742` is
`XBOX_PTR(0xFF666742)`, so the memset is **writing to the bogus pointer**.

That makes the chain shorter than believed, and consistent with everything still standing:

```
resource loop reads an entry from the wrong end of the block
  -> gets 0xFF666742 (a live palette address in the image)
  -> passes it as the DESTINATION of a memset
  -> unmapped in the host mapping -> SIGSEGV
```

**Method note, and it is the cheapest lesson of the session:** `addr2line` on the recorded crash
RIP is definitive and takes one second. Eight theories in this session came from interpreting
which function a report or backtrace *named*; this is the first fault attribution resolved by
symbolising the address itself, and it immediately contradicted the one in the crash report.
Symbolise the RIP before reasoning about the function.

## Confirmed end to end: the loop overwrites its own table pointer (2026-12-01)

A watch on the slot `0x8207C808` recorded **ten writes, all on the main thread** -- so there is
no race, and the earlier "another thread must write this" reading is void. The last two are the
mechanism:

```
[SLOT 9]  0x8207C808 = 8207c7c4   table-pointer field, holding its own table base
[SLOT 10] 0x8207C808 = 820d9570   the resource loop's own store
```

The arithmetic that makes this self-referential:

```
obj                       = 0x8207C800
table base  obj->[8]      = 0x8207C7C4      (obj - 60, i.e. 15 dwords below obj)
loop bound  obj->[0xC]    = 32              -> index 17 is reachable
slot address for index 17 = 0x8207C7C4 + 17*4 = 0x8207C808  ==  obj + 8
```

Index 17 **is** the table-pointer field. So in `sub_000F09A0`:

```c
edx = MEM32(esi + 8);  MEM32(edx + edi*4) = eax;   // stores the allocation result
eax = MEM32(esi + 8);  ecx = MEM32(eax + edi*4);   // re-reads the table -- through the
                                                    // pointer it just overwrote
```

The store writes the lock-and-allocate result (`0x820D9570`) into the field that *holds the table
base*. The next statement reads the table base again, gets `0x820D9570`, indexes it, and obtains
`0xFF666742` -- a live palette address in the image -- which then becomes the destination of a
`memset` and faults.

This closes the loop that has been open all session. Every odd observation was a consequence of
this one aliasing store: the "table" appearing 60 bytes below the object, the impossible bound of
32, the lock's queue link appearing in the slot, and the loop appearing to read its own header.

**What is still not explained, and is now the only open question:** the bound of 32 against a
15-slot table. The bound and the table base both come from the block the loop was handed, and the
installer populated the *tail* of that block, not the head. So the loop was pointed at the wrong
end, read a bound and a table base out of unrelated loaded data, and the aliasing made the result
fatal rather than merely wrong.

## RETRACTION: "tail-allocated records / wrong end of block" is wrong (2026-12-01)

The head-vs-tail dump settles it, and it goes against the conclusion two commits up:

```
head @8207C800:  820D9400  820D9430 [8207C7C4] [00000020]  0025E45C  FFFFFFFF ...
                 +0 heap    +4 heap  +8 table   +0xC bound=32
tail @82C02758:  00000000  00013F80  0EFEDB78  0EFEDB74 ...
```

The head is the **structured** one: two heap pointers, a table pointer, and a bound of 32. The
tail is not a record at all. So the loop was **not** handed the wrong end of the block, and the
"installer populated the tail, the loop read the head" story is void. That was the ninth theory
this session to die on measurement, and it was mine from the same day.

What the dump and the watchpoint do support is narrower and more mundane:

- the record at `0x8207C800` is real, with `bound = 32`
- its `+8` holds `0x8207C7C4`, i.e. `obj - 60`, and a 32-entry table needs 128 bytes, so the
  table and the record **overlap** -- which is exactly why index 17 lands on `obj + 8`
- the write that put `0x8207C7C4` there came from the allocator (`sub_000DA4D0`) reached through
  a *different* consumer: `sub_000CF2F0 -> sub_0006B6F0 -> sub_000D97F0 -> sub_000DA4D0`

So `0x8207C7C4` is an **allocation result** that some other path stored into this record's `+8`,
and that allocation is adjacent to -- and if it is 128 bytes, overlapping -- the record itself.
Healthy records get a table pointer *above* the object (`8176E000 -> 8176E550`); this one got a
pointer 60 bytes *below* it.

The question is now an allocator question, and a familiar one: **did the allocator hand out two
overlapping blocks**, one at `0x8207C7C4` and one at `0x8207C800`? The self-aliasing store, the
"table" 60 bytes below the object, and the fatal memset all follow from that single overlap. The
watchpoint on the slot already shows both values arriving (`8207c7c4` then `820d9570`), which is
consistent with two owners for one range.

This is where the session's earlier "two owners for one range" phrasing -- which I also retracted
as too strong -- turns out to have been closer than the refined version I replaced it with.

## The overlap theory does not survive either (2026-12-01)

Filtering the allocator's return values to the page around the record produced **zero** matches:
`sub_000DA4D0` never returned anything in `0x8207C000..0x8207D000`. The 68 `[ALLOC]` lines in the
log are the older bump-allocator probe, which independently flags:

```
[ALLOC] #6 BAD base: start=8207C800 arena_cur=811F1E3C mask=0000001C
```

So `0x8207C7C4` is **not** an allocation result. It is computed as `obj - 60` by whatever writes
`obj + 8`, and the frame that the watchpoint blamed (`sub_000DA4D0`) is a line-attribution
artefact -- the tenth instance of that failure mode, and the reason the overlap story looked
plausible for about ten minutes.

**Where this honestly stands.** Established by direct observation and still standing:

1. the record at `0x8207C800` is real: two heap pointers at `+0`/`+4`, a table pointer at `+8`,
   a bound of 32 at `+0xC`
2. its table pointer is `obj - 60`, so a 32-entry table would overlap the record; index 17
   therefore lands exactly on `obj + 8`
3. the loop stores through that slot and then re-reads the table through the pointer it just
   overwrote, obtaining `0xFF666742`, which becomes a `memset` destination and faults
4. all ten writes to the slot are on one thread -- no race
5. the faulting routine is a `memset` (`sub_000D51D0`), confirmed by `addr2line` on the crash RIP

Not established: *why* the table pointer is `obj - 60` when healthy records get a pointer above
the object. That is the remaining question, and every attempt to answer it from a backtrace has
failed here.

**Retractions this session, for the record:** use-after-free, allocator double-allocation, the
capacity cap, `sub_000DA4D0` as a constructor, the lock as cause, the missing installer, counter
underflow, the strncpy self-copy, tail-allocated records, and overlapping allocations. Ten. The
nine that survived were all produced by watching an address and reading lifted C; the ten that
died all involved naming a function from a backtrace line.

## Reconciliation: `obj - 60` is the lock's queue link, not a table (2026-12-01)

Today's `obj - 60` finding and the session's original root cause are the same fact seen from two
ends. The full write history of `obj + 8`, from the slot watch, is:

```
texture decode data -> zeroed package bytes -> 0
                  -> 8207c7c4   the lock's wait-queue link (previous node)
                  -> 820d9570   the resource loop's own store
```

`0x8207C7C4` is therefore **not a table pointer at all**. It is the intrusive wait-queue link the
lock writes when it blocks, and it happens to point 60 bytes below the object because that is
where the previous queue node sits. The loop reads `+8` expecting a table, gets a queue link, and
the aliasing at index 17 turns that into a fatal `memset`.

So the two statements are consistent and both are needed:

- **why the value is wrong:** the table was never installed at `+8` (original finding; healthy
  records get a real table above the object, e.g. `8176E000 -> 8176E550`)
- **why the wrong value is fatal rather than merely wrong:** the table-pointer field sits inside
  the range the loop indexes, so storing through index 17 overwrites the field and the re-read
  follows a corrupted base

The open question is unchanged and is the original one: **why did this record never get its table
installed.** Everything else is now explained.

## Negative: forcing the dispatcher's base path does not prevent the bad record (2026-12-01)

`DAH_FORCEBASE=1` rewrites the gate to `0` for the stream whose descriptor is the consumer
object, which sends the relocation pass down the head path instead of `base + size + status`.
It fired exactly once (`[FORCEBASE] gate FF58 -> 0 for desc 811F1100`) and the run still
produced the same bad fill.

So the negative gate value is **not** the defect, and the "relocations landed at the tail because
the gate was negative" reading is void -- which also retires the run-to-run-varying-gate /
loader-race line of reasoning that grew out of it.

What the relocation pass *is*, read directly from `sub_0019EAE0` rather than inferred:

```c
edi = MEM32(edx + 0x14);                          // section base
for (eax = 0; eax < MEM32(esi + 4); eax++) {
    ebx = MEM32(esi + eax*8 + 0x20);              // offset to write at
    edx = MEM32(esi + eax*8 + 0x24) + edi;        // pointer to install
    MEM32(edi + ebx) = edx;
}
```

It is a **relocation/fixup pass**: it installs absolute pointers into a loaded section from an
offset/pointer table. That accounts for the healthy record's `+8 = obj + 0x550` exactly
(`ebx = 8`, `edx = 0x550`) -- it was never a hand-written table pointer, it is a relocated field.

Which sharpens the open question into something checkable rather than archaeological: **was the
relocation entry that should have written `obj + 8` present in the table at all?** The pass is
bounded by `MEM32(esi + 4)`, so either the entry is missing from the relocation table, or the
table was processed against a different base. Both are properties of the loaded data, and the
probe already logs every `(dest, value)` pair the pass writes.

## Closing finding: the relocation pass never writes this record's `+8` (2026-12-01)

Three independent measurements agree, and together they answer the question that was open all
session:

1. the relocation probe recorded **zero** writes in `0x8207C800..0x8207C900`
2. the slot watch on `0x8207C808` recorded ten writes, **none** from the relocation pass -- they
   are texture data, zeroed package bytes, the lock's queue link, and the loop's own store
3. forcing the dispatcher onto the head path, which is the branch that would make the relocation
   base this block, **did not change the outcome**

So the relocation entry that should have installed a pointer at `obj + 8` is **absent from the
relocation table**, and the record's `+8` is left holding whatever the loader and the lock put
there. The loop then reads that as a table pointer.

This is the end of what the instrumentation can settle without the game's own format
documentation. What remains is a data question, not a code question: the relocation table for
this section genuinely has no entry for offset `0x8`, where the equivalent healthy sections do
(the healthy record's `+8 = obj + 0x550` is exactly such an entry, `ebx = 8`, `edx = 0x550`).

Two possibilities, and distinguishing them needs the package format rather than more probes:

- the recompiler extracted or sized this section's relocation table short, so the entry exists in
  the package but never reached the table the pass iterates (bounded by `MEM32(esi + 4)`)
- the section is genuinely unrelocated here and the loop's expectation that `+8` holds a pointer
  is wrong for this record type -- i.e. the loop was handed a record it should not have processed

**Recommended next step, concretely:** compare `MEM32(esi + 4)` (the relocation count) and the
full `(offset, value)` table for the healthy section against the same fields for this one. Both
are already reachable from the existing probe's `esi`. If the counts differ from what the package
declares, the defect is in the recompiler's extraction, which is a fixable bug with a clear owner.

## Relocation tables enumerated; the ordering hypothesis is raised but NOT confirmed (2026-12-01)

Six distinct relocation tables run during level load:

```
table=82DD8000 count=3437    table=811F0000 count=19806   table=828A2000 count=2373
table=8126B000 count=3529    table=81EF4F6C count=54      table=823DA000 count=61072
```

The last one is the big table that installs healthy records. Its destinations are processed in
**ascending order** -- the observed span grew `81242000 -> 813E0E84 -> 8163F2E8 -> 8181B088` --
and it had not reached `0x8207C808` before the run died.

That raises an obvious hypothesis: **the resource loop may consume the record before the
relocation pass reaches it**, which would explain why `+8` is still raw data, why the healthy
records (lower addresses, already relocated) are fine, and why forcing the dispatcher's base path
changed nothing.

**It is not confirmed, and the runs meant to confirm it did not run.** After adding the span
comparison, subsequent runs stopped at 23 and 39 frames, never reaching the big table or the bad
record at all. That is a harness or run-script variance that needs resolving before this
hypothesis is worth anything. Recording it as a question, not a result.

The test that would settle it is already written: `[ORDER]` prints the big table's span at the
moment of the bad fill and says whether the record was reached. It needs a run that gets that far.

## CONFIRMED: the resource loop runs ahead of relocation (2026-12-01)

With the run-script variance resolved (two consecutive runs both reached the bad fill), the
ordering probe answered the question directly:

```
[FILL]  dest=FF666742 obj=8207C800 idx=00000011
[ORDER] big-table span at this moment: 81242000 .. 81C18E90   record=8207C800
        reached=NO -- loop ran ahead of relocation
```

The big relocation table (`823DA000`, 61072 entries) processes destinations in ascending order
and had reached `0x81C18E90` when the resource loop consumed the record at `0x8207C800`. The
record's `+8` had therefore **not been relocated yet** -- which is exactly why it held a lock
queue link instead of a pointer, why every lower-addressed record was fine, and why forcing the
dispatcher's base path changed nothing.

**This is an ordering defect, not a data defect.** The consumer is processing a record from a
section that is still being relocated.

**What is not established:** that relocation would ever have reached this record. `DAH_SKIPBAD=1`
makes the fatal fill a no-op and it fired once, but the run still terminated shortly after and
the probe never reported a relocation write to `0x8207C808`. So the two halves must be kept
apart:

- **confirmed:** relocation had not reached the record when the loop used it
- **not confirmed:** that it ever would have

**Fix direction, for whoever picks this up.** On original hardware the loader and the consumer are
two guest threads synchronised by something -- an event, a priority, a completion port -- that the
recompiler is not reproducing faithfully here. The productive places to look are therefore the
thread synchronisation around level load, not the resource loop and not the allocator. Concretely:
find what the game waits on between "section loaded" and "resources consumed", and check whether
that wait is being satisfied too early by the recompiler's kernel emulation.

## RETRACTION: relocation did not run late -- it completed and does not cover that address (2026-12-01)

The ordering probe's `reached=NO` was read as "not yet". The entry counter says otherwise:

```
[ORDER] big-table span at this moment: 81242000 .. 81C18E90   record=8207C800
[ORDER] big-table entries processed: 61072 of 61072 (100.0%)
```

The relocation pass was **finished**. Its destinations simply stop at `0x81C18E90`, so
`0x8207C800` is outside the region that table relocates and never will be touched by it. The
"loop ran ahead of relocation" conclusion is void -- eleventh retraction of the session, and the
second of my own conclusions to fall within minutes of being written.

Two further measurements that came out of the same probes, and which do hold:

- **same thread.** The relocation pass and the resource loop both ran on `tid=2677868`, so this is
  not an inter-thread race and the "missing synchronisation between loader and consumer" framing
  is also void.
- **a clean discriminator.** The healthy record at `0x8176E000` lies **inside** the relocated span
  (`0x81242000..0x81C18E90`). The bad record at `0x8207C800` lies **outside** it. Every block the
  bump allocator hands out (`0x81DFA800`, `0x81F26800`, `0x82027000`, `0x8207C800`, ...) is above
  the span's end.

That reframes the whole thing more simply than any earlier version: **relocation only ever covers
the loaded image region.** Healthy records are inside the image and get relocated pointers, which
is why their `+8` looks like a table. The bad record is a **heap block**, and heap blocks are built
at runtime, not relocated -- so its `+8` was always going to hold whatever runtime code left there.

Which means the session's very first root-cause statement was right after all, and the relocation
detour was a wrong turn: **some runtime step that should have initialised this heap record's `+8`
never ran.** The loop then treated a heap block as if it were a relocated image record.

The question is now well-posed and narrow: what is supposed to initialise `+8` on a freshly
allocated resource record, and why did it not run for the block at `0x8207C800`?

## Record layouts side by side: the bad record does not match the shape the loop expects (2026-12-01)

Same loop, same run, dumped identically:

```
bad     @8207C800: 820D9400 820D9430 [8207C7C4] [00000020] 0025E45C FFFFFFFF FFFFFFFF FFFFFFFF
healthy @8176E000: 81F9C5D0 81F9C600 [8176E550] [00000002] 00000018 00000029 00010028 8176E4C0
healthy @8173F000: 81F25F20 81F25F50  00000000  00000000  00000573 00000D8A 00060028 8174E5F8
healthy @8122D900: 7327AE5D 00000F9B  00000000  00000000  00000000 00000000 00000000 00000000
```

Reading the columns as the loop reads them (`+8` table, `+0xC` count):

- **`+0`/`+4`** -- both records hold a pair of heap pointers `0x30` apart. Same shape, so the
  header start is genuinely common.
- **`+8`** -- healthy points **above** itself (`obj+0x550`); the bad one points **below** itself
  (`obj-60`). Only one properly initialised record exists in this run, and its table is above.
- **`+0xC`** -- healthy count is `2`; the bad one is `32`.
- **`+0x10`..`+0x1C`** -- healthy holds small integers and a pointer back into its own block.
  The bad record holds `0025E45C` then a run of **`FFFFFFFF`**.

Two of the "healthy" instances (`8173F000`, `8122D900`) have `+8 = 0` and `+0xC = 0`, which is why
they survive: the loop's zero-entry skip makes them no-ops. So there is exactly **one** properly
initialised record in this run, and the bad record matches none of the three shapes seen.

The `FFFFFFFF` run at `+0x14..+0x1C` is the most concrete new lead in some time. It is a sentinel
pattern, not data: it suggests the bad record is either uninitialised past `+0x10`, or is a
**different struct type** whose `+0xC` is not a count at all. If the latter, the loop was handed
an object of the wrong kind, and the "table pointer below the object" is simply what an unrelated
field looks like when read at the wrong offset.

**Where to look next, stated as a question about data rather than about code:** what distinguishes
`8176E000` from `8207C800` in the list the consumer walks? Both were handed to the same loop; one
was initialised and one carries a sentinel fill. That difference is presumably set by whatever
created the entry, and it is visible in the entry itself rather than in a call stack.

## The bad "record" sits inside heap allocator bookkeeping (2026-12-01)

A 48-dword window at `0x8207C7C0` shows what the region actually is:

```
+000: 00000000 8207C788 00000038 0025E45C
+040: 820D9400 820D9430 8207C7C4 00000020 0025E45C FFFFFFFF FFFFFFFF FFFFFFFF
+06C:          ... 8207C808 00000030 0025E45C
+0A8:          ... 8207C834 00000038 0025E45C
```

`0x0025E45C` recurs at a fixed stride alongside small size fields (`0x38`, `0x30`) and pointers
into the same block. That is a **heap chunk header pattern** -- `[owner][size][magic]` -- and the
value `0x0025E45C` is the same one seen at `record + 0x10`.

So the object the loop is walking is not a resource record at all: `0x8207C800` lands **inside
heap allocator bookkeeping**, and the loop is reading chunk headers as a table pointer and a
count. The "table pointer 60 bytes below the object" is a neighbouring chunk header field, and
the "count of 32" is a size field.

The `FFFFFFFF` lead dies with it: it is three dwords between chunk headers, not a poison fill,
so "uninitialised record" is not the explanation.

**This is the most economical explanation found all session, and it needs no call stack:** the
consumer handed the resource loop a pointer into the heap allocator's own metadata instead of a
constructed record. Everything downstream -- the aliasing at index 17, the corrupted table base,
the `memset` to a palette address -- follows from a pointer of the wrong provenance.

**Where to look next:** the value the consumer dequeued (`consumer->[0x14]`, written by the bump
allocator as a block start). The question is what the recompiler's heap and the game's own
allocator consider the boundary between them -- specifically whether the bump allocator is
handing out a region the game's allocator already owns, which would put a chunk header exactly
where a record was expected.

## Negative: the bad record cannot be skipped -- it is genuinely required (2026-12-01)

`DAH_SKIPALIAS=1` makes the resource loop skip a record whose table span overlaps the record
itself -- an arithmetically impossible layout, and the same exit path the existing `bound <= 0`
case already uses. It fired exactly once:

```
[SKIPALIAS] record=8207C800 table=8207C7C4 bound=32 -> table span reaches the record
```

Outcome, measured against the baseline:

| | baseline | with `DAH_SKIPALIAS` |
|---|---|---|
| fatal `memset` fill | yes | **none** |
| process lifetime | dies with core dump | **survives to the full timeout** |
| rendering resumes | no | **no** |

So the guard removes the crash but does **not** restore progress. That rules out the "wrong kind
of record, safe to ignore" reading: the game needs this record's contents. Skipping converts the
crash into a stall, which is precisely the farm level-load stall this repo already documents as
the same bug -- and that equivalence is now demonstrated rather than inferred.

**Consequence for the fix.** The record must be *constructed*, not bypassed. Combined with the
previous section -- the pointer lands in heap chunk metadata -- the defect is that the consumer
received a pointer to memory that was never built into a record. The productive question is what
was supposed to build it, and the answer is not reachable by watching this loop any further.

**Diagnostic left in place:** `DAH_SKIPALIAS=1` in `src/recomp_manual.c` (`dah_bad_layout`),
called from the resource loop. Off by default; it is the cleanest way to separate "crash" from
"stall" when testing any future fix.

## The defect as plain arithmetic: the loop's bound exceeds the table's capacity (2026-12-01)

Dropping all interpretation of what the structures *are*, the numbers are:

```
table base        0x8207C7C4   (the value read from record+8)
size field +8     0x38 = 56 bytes = 14 dwords
table end         0x8207C7FC
record start      0x8207C800   -> adjacent, 4 bytes after the table ends
index 17          0x8207C7C4 + 68 = 0x8207C808  = 12 bytes PAST the table end
declared bound    32      capacity 14      overrun 18 entries
```

So this is not aliasing, corruption, a race, or a relocation gap. It is an **out-of-bounds read**:
`sub_000F09A0` iterates `bound = 32` over a table that holds 14 entries. Entries 14..31 read past
the end of the table, and because the very next allocation is the record itself, the overrun reads
-- and then writes -- the record's own header.

The healthy record is consistent the same way: bound `2`, table above the object, no overrun.

**Caveat, stated plainly:** the `0x38` at `table+8` is *assumed* to be a size field. The support for
that is circumstantial but strong -- it makes the table end exactly 4 bytes before the next
allocation begins, which is what two back-to-back heap allocations look like. If `0x38` is not a
size, the overrun claim needs re-deriving.

**The question this leaves, and it is now a single one:** which of the two is wrong -- the bound of
32, or the 56-byte table? Both originate in guest data, so the recompiler is not obviously at fault
for either. But if the table's *size* was computed by guest code from a value the recompiler
supplies incorrectly (a capacity, an element count, a size field), then the short allocation is
ours. That is a bounded thing to check: find the allocation that produced `0x8207C7C4` and read the
requested size. Note that it was **not** produced by `sub_000DA4D0` -- that was measured directly
earlier -- so the allocation path is still unidentified.

## What the pointer in `record+8` actually belongs to (2026-12-01)

A watchpoint on the chunk size field at `0x8207C7C8` caught exactly **one** write of `0x38`, from
`sub_000DA4D0` (the game's allocator), reached from `sub_000CF2F0`. That caller computes its
allocation size in plain arithmetic:

```c
esi = arg;                       // a count
eax = esi + esi*4;               // count * 5
eax = eax << 2;                  // count * 20   <-- requested size
call sub_0006B6F0                // lock-and-allocate
```

So the chunk at `0x8207C7C4` was allocated as **count x 20 bytes**. With a 16-byte header,
`0x38` (56) means **count = 2**:

```
count 1 -> 20  +16 = 36   (0x24)
count 2 -> 40  +16 = 56   (0x38)   <-- matches
count 3 -> 60  +16 = 76   (0x4c)
```

**So the pointer in `record+8` is not a truncated table -- it is a pointer to an unrelated
two-entry allocation.** The record declares 32 entries; the object `+8` points at was sized for
two. There was never a 32-entry table anywhere.

That finally makes the session's original finding fully concrete, with no attribution guessing
left in it:

1. the record at `0x8207C800` is a heap block whose `+8` was **never given a table**
2. `+8` instead holds a stale pointer to a 2-entry (40-byte) allocation from `sub_000CF2F0`
3. the loop reads `+8` as a table and iterates its declared bound of 32, overrunning a region
   sized for 14 dwords
4. index 17 lands on `record+8` itself; the store corrupts the pointer, the re-read follows it,
   and the `memset` faults

**The question is now a single, well-scoped one:** what is supposed to write a real table pointer
into `+8` for a heap-allocated resource record, given that the healthy record's `+8` came from
relocation and therefore does not apply here. That is a question about the title's resource
construction, and answering it needs either the format or a comparison against a run where the
level actually loads -- and no such run exists in this build.

## Closing synthesis: `+8` should point into the stream's tail region (2026-12-01)

Putting the two independent measurements side by side, without re-asserting the retracted
relocation claim:

- the stream descriptor for this block reads `base = 0x8207C800`, `size = 0xB86000`,
  `status = -168`, so the stream's computed location is `base + size + status = 0x82C02758`
- the installer wrote **68 pointer pairs** in `0x82C02044..0x82C02138` -- inside that tail
  region, and they look like real tables: consecutive pointers `0x82C02044 -> 0x82C02088`,
  `0x82C02048 -> 0x82C02090`, and so on
- the record at the block **head** holds, in `+8`, a stale pointer to an unrelated 2-entry
  allocation instead of a pointer into that tail region

So the missing step is specific and nameable: **something should have stored a tail-region
pointer into `record + 8`**, and did not. The loop then used the stale value as a table base,
iterated a bound of 32 over a region sized for 14 dwords, and index 17 wrote over the pointer
field itself.

This is consistent with everything that survived measurement today, and unlike several earlier
versions of this story it does not depend on naming a function from a backtrace:

| measured | value |
|---|---|
| record | `0x8207C800`, bound `32` at `+0xC` |
| `+8` holds | `0x8207C7C4`, a 2-entry allocation (`count*20+16 = 0x38`) |
| capacity at that pointer | 14 dwords |
| index 17 lands on | `0x8207C808` = `record + 8` |
| real tables live at | `0x82C02044..`, inside `base+size+status` |
| fatal instruction | `memset` (`sub_000D51D0`) to `0xFF666742` |

**Target for the fix:** find the step that should publish the stream's relocated table pointer
into the record header. It is a missing store, not a wrong value, which is why every attempt to
trace "who wrote the bad value" found only innocent bystanders -- the bad value was never written
by anyone. It is simply what was already there.

## Supplying a table pointer removes the crash but does not restore rendering (2026-12-01)

`DAH_FIXTBL=1` writes a real installer-produced table pointer (`0x82C02044`) into `record+8`
where the stale 2-entry allocation pointer used to be. It fired once, and:

| | baseline | `DAH_SKIPALIAS` | `DAH_FIXTBL` |
|---|---|---|---|
| fatal `memset` fill | yes | none | **none** |
| process lifetime | dies | survives to timeout | survives to timeout |
| rendering resumes | no | no | **no** |

So the loop now walks the supplied table without faulting -- the crash mechanism is confirmed and
is fully accounted for by the missing store. **But the level still does not come up.**

Two explanations remain and this experiment cannot separate them, because `0x82C02044` is a *guess*
at the table pointer, not the correct one:

1. the supplied table is the wrong table, so the loop dutifully initialises the wrong objects and
   the level never assembles
2. the crash and the stall are after all **two separate defects**, and fixing the crash simply
   uncovers the stall that `docs/level-load-stall.md` describes

Distinguishing them needs the correct table pointer, which is exactly the thing that is still
unknown. What is now settled regardless:

- the crash mechanism is proven, end to end, and is a missing store into `record+8`
- removing the crash does **not** by itself get into the mission
- therefore the claim "the new-game crash and the farm stall are one bug" is **not supported** by
  this evidence; they share a code path, but the stall survives the crash being fixed

Anyone continuing should treat the crash and the stall as separate work items until shown
otherwise, and should find the correct table pointer rather than guessing at it again.

## With the crash patched, the loop walks the NEXT bogus record -- so the array itself is bogus (2026-12-01)

`DAH_FIXTBL` does not merely stop the crash: the run reaches **547 flips** before dying, versus an
early death at baseline. The frame-bmp count of 2 was a misleading metric -- `flips` from the
self-profile line is the real progress signal, and it shows substantial forward movement.

The new death is **the same loop, the next record**:

```
[LOOP] #10 obj=8207C800 bound=32        h8=8207C7C4  hC=00000020   frame=8208B590
[LOOP] #11 obj=8207C820 bound=656900547 h8=B071000E hC=272781C3   frame=8208B590
```

`h8=B071000E` and `hC=272781C3` are the raw bytes previously seen at `0x8207C860` -- i.e. record
#11's header is raw stream data. Patching record #10 simply let the loop advance to record #11,
which is equally bogus. **So the whole array is raw data, not records, and the defect is upstream
of the records** -- in whatever handed the consumer an array of uninitialised memory.

The healthy records show a pattern the bad frame violates:

| frame | records produced |
|---|---|
| `81F0AA00` | `8122D900` bound 0, `8122D920` bound 7 |
| `81F236F0` | `8173F000` bound 0, `8173F020` bound 7 |
| `81F9BD70` | `8176E000` bound 2, `8176E020` bound 0 |
| `8208B590` | `8207C800` bound 32, `8207C820` bound 656900547 |

Healthy frames emit a **pair** at `obj` and `obj+0x20`, one with a small bound and one with bound
0. The bad frame emits two garbage records.

**A comparison that did NOT hold up, recorded so it is not repeated:** I dumped the six frame
objects' `+0x0C` / `+0x24` fields at the moment of the bad record, hoping `+0x0C` would separate
bad from healthy. It does not -- and more importantly the dump is **invalid**: the healthy frames
were read long after their own loops ran, by which time their memory had been recycled (`+0x24`
reads as garbage for frames that had produced perfectly good records). Reading a reused object
after the fact is the same class of error as a single-instant count. To compare frames they must be
sampled at their own loop iteration, not afterwards.

## The valid frame comparison: frames and descriptors are all healthy (2026-12-01)

Sampling each frame **at its own loop iteration** (the earlier after-the-fact dump was invalid) gives
a sound comparison. All six frames are structurally identical:

```
frame       +08        +0C +10 +14        +18        +20        +24(array) +28(count)
81F0AA00  81F0AA70     0   1  811F1110  0000004E  811EF568  8122D900   2
81E62560  81E62520     0   1  82653158  0000004E  828A1114  825CD600   2
81F236F0  81F20B00     0   1  813AED08  FF00004E  81204E04  8173F000   2
81F93490  81F93500     0   1  81552B7C  FF6E000E  812051DC  8179F400   1
81F9BD70  81F9BDC0     3   1  814468A8  FF96000E  81204E34  8176E000   2
8208B590  8208B600     0   1  81443840  022C006E  81204CFC  8207C800   2
```

Each frame's `+0x14` descriptor is also well-formed and identically shaped -- magic `7C6FF505`,
an id matching `frame+0x04`, `3F800000` (float 1.0) at `+08` and `+1C`, plausible float
parameters between:

```
desc@814468A8 (good): 7C6FF505 192560F4 3F800000 00000000 00000000 36980000 00000000 3F800000
desc@81443840 (bad) : 7C6FF505 CA032B08 3F800000 00000000 00000000 38E5A800 00000000 3F800000
```

**Two candidate causes are now eliminated**: the frame object is not bogus, and its descriptor is
not bogus. The bad frame is a normal, well-formed object whose `+0x24` array base happens to
point at `0x8207C800` -- which is a **stream destination buffer** (the stream descriptor for this
block reads `base = 0x8207C800`, `size = 0xB86000`), not a constructed record array.

So the defect is narrowed to one step: **something should have parsed/constructed two 0x20-byte
records at the head of that stream buffer, and did not.** The frame, the descriptor, the
allocation and the stream transfer are all healthy; only the record construction is missing.

That is the same conclusion the earlier rounds reached from a different direction, now arrived at
by elimination rather than by inference -- which makes it the most trustworthy statement in this
document.

## The heap boundary conflict, measured: two allocators, one 176 KiB range (2026-12-01)

The original "audit the heap boundary" question now has a measured answer.

The bump allocator handed `0x8207C800` to the record/stream system as a block ending at
`0x820A8800` (176 KiB). The title's own heap allocator (pool `0x0025E45C`) then handed out **35
blocks inside that same range**:

```
bump block      0x8207C800 .. 0x820A8800        (176 KiB)
heap blocks     0x8207C820 .. 0x8207CFB0       (35 of them, all inside the bump block)
stream claims   size 0xB86000                  (11 MiB -- 67x the block)
```

**The first heap block is `0x8207C820` -- which is precisely record #11**, the record whose header
read as `bound=656900547`, `h8=B071000E`. It was not raw stream data after all: it was
**reallocated by the heap for something else**, so the record's fields now hold unrelated
allocations.

That reframes the "array is raw data" conclusion from earlier today, and corrects it: the array
region is not raw, it is *shared*. Two owners, one range.

Two further numbers bear on how far this reaches:

- the stream's size field is `0xB86000` (11 MiB) against a 176 KiB block -- a **67x** mismatch, and
  the installer really did write at `base + 0xB85844`, i.e. 67 blocks' worth past the block start
- but a watch on `0x8207C800` recorded only **8 writes ever**, ending with constructed record
  content (`820D9400`, `820D9520`), so the stream never actually performed the 11 MiB transfer.
  The overwrite theory is dead; the block head holds real record data.

**What is settled:** the record array's memory is double-booked between the bump allocator and the
title's heap. That is a concrete, quantified defect at exactly the boundary this task was pointed
at, and it explains both bad records without invoking raw data, corruption, or a race.

**What remains:** whether the overlap originates in the recompiler's memory layout (a region
reserved twice, or a heap base/limit that lets the title's heap grow into a bump arena) or in the
title's own allocator usage. That is now a question about two specific address ranges and the code
that reserves them -- not a mystery.

## Heap-boundary audit: the answer, and its honest limit (2026-12-01)

The recompiler's own startup banner states the layout:

```
Heap: 48 MB at Xbox VA 0x00F80000-0x04000000
Contiguous window: 64 MB at Xbox VA 0x80000000
Physical names: heap pages below 64 MB alias into the first RAM mirror
```

`0x8207C800 - 0x80000000 = 0x0207C800`, and `0x00F80000 < 0x0207C800 < 0x04000000`. **So the
address the game reaches through the contiguous mirror lands inside the recompiler's heap
range.** The banner says as much in its third line.

Two supporting facts from the same audit:

- `NtAllocateVirtualMemory` is **not** how the arena got there -- only two calls happen in the
  whole run, a 1 MB reserve with `base=0` and a `MEM_COMMIT` no-op at `0x00F90000`. Neither is
  near `0x0207C800`.
- The bridge already documents the general hazard, and admits the specific gap: *"The heap path
  below never honours a base; it substitutes whatever its cursor is at, which breaks any title
  that checks what it got against what it asked for"* (`kernel_bridge.c`, `RECOMP_EXT_VMA`
  comment), plus an explicit alias warning for bases above the mapped RAM.

**The honest limit, and it matters:** the double-booking measured above is between **two guest
allocators** -- the title's bump allocator (`0x8207C800`) and the title's heap (`0x8207C820` and
34 more). Neither is the recompiler's allocator. So this audit has established a *region* overlap
between recompiler heap and game-addressed RAM, but has **not** shown that a recompiler
allocation actually sits at `0x0207C800` and collides with the game. The recompiler's heap cursor
may well still be far below it.

Stated precisely: the boundary is wrong in the sense that recompiler heap and game heap are
allowed to occupy overlapping addresses through two different windows onto the same RAM. Whether
that overlap is what breaks *this* record is unproven, and the check is cheap -- log
`g_heap_next` and see whether the cursor ever crosses `0x0207C800`.

## Heap-boundary audit: closed as a negative (2026-12-01)

The cheap check named in the previous section, run: the recompiler's own allocations visible in a
full run are thread stacks topping out at `0x012FCFF0`, plus small objects in `0x000xxxxx`–
`0x007xxxxx`. **The recompiler's heap cursor never crosses `0x0207C800`.**

So the region overlap between recompiler heap and the contiguous mirror is **real but latent** --
it does not reach the addresses in this bug. The double-booking at `0x8207C800`/`0x8207C820` is
between two of the title's own allocators, and the recompiler is not a party to it.

**The heap-boundary audit item is therefore closed with no recompiler-side cause found.** That is
a real result, not a shrug: it removes the last hypothesis that placed this bug in our code, and
it was cheap to establish once the question was asked precisely.

What is left, stated as one sentence: the title's bump allocator and the title's heap both hand
out the same 176 KiB range, so the record array at `0x8207C800` is overwritten by 35 unrelated
heap allocations -- and the reason the title does that is a question about the title's allocator
state, not about the recompiler.

## The collision, proven with ordering and monotonicity (2026-12-01)

An earlier section claimed the record array was "double-booked" on the strength of *35 heap blocks
found inside the bump block*. That evidence was insufficient, and two holes in it are now closed:

**Hole 1 -- were these even different allocators?** Yes, verified: the two log lines come from
different probes on different routines (`dah_lock_probe_result` observes the lock-and-allocate
return inside `sub_000D97F0`; `dah_alloc_probe` observes the bump allocator `sub_000DE580`).

**Hole 2 -- could the blocks inside the block be normal arena sub-allocation?** No. The general
allocator's returns are **strictly monotonic across the whole log**:

```
21 blocks ending at 0x8207C7D0      (below the bump block)
35 blocks starting at 0x8207C820    (inside it), up to 0x8207CFB0
monotonic across the entire log: True
```

And the ordering is pinned in one stream:

```
line 4659  bump allocator takes 0x8207C800 as a block ending at 0x820A8800
line 4833  general allocator returns 0x8207C360   (below the block, climbing)
line 4843  general allocator returns 0x8207C590
   ...     general allocator crosses 0x8207C800 and continues to 0x8207CFB0
```

So the general allocator was **walking upward through the region and walked straight into the block
the bump allocator had already taken**, with no gap, no reuse, and no awareness of it. This is not
sub-allocation from a shared arena -- a sub-allocator would not have 21 blocks sitting *below* the
arena it supposedly lives in.

**Two candidate mechanisms remain, and they are different bugs:**

1. the bump allocator requested a block and the general allocator's free pointer was not advanced
   past it -- a bookkeeping failure in the general allocator;
2. the bump allocator was handed a *small* block and treated it as a large arena. The "176 KiB
   block" is an inference from the next bump start (`0x820A8800`), never from an observed
   reservation size.

Distinguishing them needs the requested size at the bump allocator's own allocation call -- one
probe on the argument to `sub_0019F390`. That is the next concrete measurement, and it is cheap.

**Also corrected:** `arena_cur` in the `[ALLOC]` output is a misnomer. It prints `MEM32(esi+4)`,
which is a list node pointer (`0x811Fxxxx`), not an arena cursor. It was never evidence of
anything about cursor position.

## The arena base is installed once, and it is the game's own choice (2026-12-01)

The probe intended to read a "requested size" at `loc_000DE5BA` instead revealed something more
useful: the value there is **not a size at all**. It fired **once** with `0x81DFA800` while the
block probe fired 12 times -- so that call *installs the arena base*, and the 12 blocks are
carved from it by a loop that does not pass through this site. My "requested quantity" label was
wrong; the site is arena setup, not allocation.

That pins the geometry down:

```
arena base installed   0x81DFA800        (once)
blocks carved from it  0x81DFA800, 0x81F26800, 0x81F7C000, 0x81FD1800,
                       0x82027000, 0x8207C800 <- the record block, 0x820A8800, ...
general allocator      walks 0x8207C360 -> 0x8207CFB0, straight across 0x8207C800
```

**The recompiler did not hand out this arena.** The only 1 MB `MEM_RESERVE` in the run was
satisfied at `0x00F90000..0x01090000` in the low heap, and the recompiler's heap cursor sits at
`0x01090000` -- nothing like `0x01DFA800`, which is what `0x81DFA800` mirrors. The game chose this
address itself and then let its general allocator walk through it.

This is the third independent confirmation that the collision is guest-side: not the recompiler
heap (cursor never reaches the range), not `NtAllocateVirtualMemory` (two benign calls), and not
the reserve (wrong region entirely).

**Where that leaves the investigation.** The mechanism is fully characterised -- two of the title's
allocators share a region, so the record array is overwritten -- but *why* the title's general
allocator is permitted to walk into a granted arena requires reverse-engineering that allocator's
bookkeeping, which is a substantially larger and quite different task from anything attempted
here. It is a real task with a real answer; it is not another watchpoint.
