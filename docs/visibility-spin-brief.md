# Brief: the visibility-test spin (and what became of the "one bug" theory)

> **RESOLVED 2026-12-05 (the objectives-menu freeze).** The pushbuffer walk refused
> D3D's legitimate ring-wrap JUMP: `pb_flow_allowed()` (`third_party/xboxrecomp/src/
> kernel/nv2a_pb_scan.c`) measured the jump target against PUT with a half-lap rule, so a
> wrap back to the ring start read as "past PUT" and the walk parked for good. Fences
> stopped advancing, the report slot stayed pending, and `GetVisibilityTestResult` spun.
> Fix: a jump/call inside the ring is allowed when the target is no further ahead of the
> current position than PUT is, `(target - at) % ring <= (put - at) % ring`. Confirmed
> live by the user (menu opened, play continued); headless 150 s and 230 s runs clean.
> Why the stencil-as-colour redirect seemed to hide it is **not verified**; the likely
> reason is that its extra batches shifted the pushbuffer layout so the wrap landed where
> the old check happened to allow it. `DAH_PB_DROPLOG=1` logs every walk resync. Committed in the
> submodule as `9d0b868`, on its own branch `fix/pb-ring-wrap` (AGENTS.md rule 3).
>
> **SUPERSEDED 2026-12-04 by `docs/gpu-progress-plan.md`.** This brief is still the
> right description of the freeze and its instruments are still the ones to use, but it
> proposes a next experiment (the `DAH_PB_MODPUT` on-side A/B) that has since been
> overtaken. The forward plan is the new file. The unresolved discrepancy below —
> probe says `FFFFFFFF`, live gdb says `00000000` — is carried into it as Phase 2 and
> is still undone.

Status: **root cause NOT located.** An earlier version of this brief presented a complete
causal chain. **One link in that chain was wrong**, the chain collapsed, and what follows is
the honest state after the collapse. Full evidence trail:
`docs/apu-list-corruption.md` — read the section titled *"RETRACTION: the report-table
pointer is not the field audio overwrites"* before anything else.

## The symptom

Destroy All Humans! freezes during play — observed live at **4043 flips (~3.4 min)** while
a human was driving. The main thread is at **638% CPU, state R**: a spin, not a deadlock,
not a crash.

```
#0 D3DDevice_GetVisibilityTestResult   recomp_0046.c:7402
#1 sub_000EA0D0 -> sub_000EAAE0 -> sub_000EBB40 -> ...  (the game's own frame loop)
```

The spinning instruction:

```c
eax = MEM32(eax);
if (CMP_NE(eax, MEM32(ecx + 0x2C))) goto loc_001DA8B9;   /* exit */
```

Reproduce interactively with `tools/play.sh` (see below). Roughly 1 in 3 runs at ~200 s.

## Detecting it cheaply — new, and the most useful thing here

Healthy runs poll the visibility slot in bursts, **longest identical streak ~200-220**.
A frozen run reaches **2168 and keeps going**. **Streak > 1000 separates them cleanly**
across every run measured. This is the first in-band signal this bug has had; before it, a
freeze was only visible as a dead window.

Run with `DAH_VISIT=1` and measure the longest run of consecutive identical
`(slot, done)` pairs.

## What is established

| fact | how |
|---|---|
| The spin is entered from the title's own render loop, not from anything we call | live backtrace |
| Report-table field `0x1E9144` = `0x80D85000` in **frozen and healthy** runs | live gdb read + `DAH_VISIT` |
| `D3D_g_pDevice` (`0x1E8968`) = `0x001E8970`, correct | live gdb read |
| An XDK audio routine really does write inside the D3D device object, at `0x1E9160/64/6C` | gdb hardware watchpoint |
| `done=FFFFFFFF` is the **normal** not-ready value (~33k polls/run) | `DAH_VISIT`, six runs |
| `DAH_PB_MODPUT=0` gives 1 frozen in 4 — matches the historical rate | A/B, off-side only |

## The unexplained discrepancy — start here

`DAH_VISIT` reported the frozen slot's done field as **`0xFFFFFFFF`**. A live gdb read of
the frozen process says **`0x00000000`**. Both cannot be the same measurement.

Either the probe samples a different slot than the one the spin is stuck on, or the field
changes after the probe's last print, or the probe's formatting misleads. Resolving it
needs one run with `DAH_VISIT=1` that actually freezes, so probe output and a live gdb read
can be compared on the same process. **Do this first** — it is cheap and it may be the whole
bug.

## The open question, restated

The earlier brief asked "who wrote the pointer field that hands audio a D3D address". That
question is now **secondary**. The primary one is:

> **What distinguishes a frozen run from a healthy one, given the report-table pointer, the
> device global, and the done field all look the same in both?**

Three candidate answers, none tested:

1. **A dropped command.** If the visibility query is never issued because a desynced walk
   skipped it, the poll can never complete. This is testable and cheap — see the A/B below.
2. **The audio write at `dev+0x7F4`.** Real, measured, and its consequence is completely
   unaccounted for. It is *not* the report table (32 bytes away), but it is inside the
   device object and something must read it.
3. **A retry-budget interaction.** Healthy bursts cap near 200; the frozen streak is 2168.
   If there is a budget near 200, the frozen case is exceeding it rather than being
   different in kind.

## The experiment that should be run next

Half of it is already done.

| `DAH_PB_MODPUT` | result |
|---|---|
| `0` | 1 frozen in 4 (streak 2168) |
| `1` (default) | **never run** |

If the bound suppresses freezes as well as crashes, the freeze is a desync symptom and this
brief collapses into the pushbuffer work. If it does not, they are separate. Four runs at
200 s each. Use the streak detector, not wall-clock observation.

## Hypotheses already tested and rejected

Do not re-derive these.

| hypothesis | how it died |
|---|---|
| **audio corrupts the report-table pointer** | **the table field is `0x1E9144`; audio writes `0x1E9160/64/6C`. Different fields, 32 bytes apart. This was the load-bearing link in an earlier version of this brief.** |
| pool base never initialised | free-list head is a sane heap address from allocation #1 |
| a second, bad pool instance | only one instance exists in the whole run |
| D3D device init incomplete | `Direct3D_CreateDevice` runs once at startup (attach-late artifact made this look false) |
| `sub_001DEE10` installs the report table | it *frees* the 64 tagged slots — teardown, not install |
| APU and D3D double-booked separate arenas | both addresses are inside one title allocation |
| event-pairing deadlock | `tools/waitgraph.py` finds no cycle; healthy runs identical |
| walk starvation / zero-progress stall | `DAH_PB_STALL` never fired |
| `GET_REPORT` never executes | watchpoint caught it executing correctly |

## Instruments that exist and work

- `tools/play.sh [logfile]` — **the sanctioned interactive launch.** Not `run_newgame.sh`,
  not a hand-rolled command. `RECOMP_HEADLESS` must not be set for play (it selects the
  dummy audio driver and skips the toolkit window, so nothing drains the DirectSound
  deferred-command queue and it faults in `CMcpxAPU_ServiceDeferredCommandsLow` a minute
  or two in). The Enter pulse must be **counted** or the pause menu strobes. `KEY=''`
  suppresses injected keys entirely.
- `DAH_VISIT=1` — prints slot, done field, device, table, index from inside the title's
  `GetVisibilityTestResult`. **Note the open discrepancy above before trusting its `done`
  value.**
- `DAH_POOL=1` — enumerates pool instances, flags a free-list head inside the image.
- `DAH_PTR=1` — checks the audio object pointer read from `esi+0x1C`; clean in every
  healthy run so far.
- gdb hardware watchpoints, **with `handle SIGSEGV nostop noprint pass`** — the runtime
  installs its own SIGSEGV handler for guest fault recovery and gdb swallows it otherwise.
- Guest→host address mapping: `g_xbox_mem_offset + (0x80000000 | phys)`. Omitting the high
  bit reads below the RAM window and returns garbage that looks like absence.
- File-qualified gdb symbols: `'nv2a_pb_scan.c'::s_get`. Bare names collide with host
  registers or are optimised out.
- Ghidra XBE import: `scripts/run_ghidra_xbe.sh`, ~2.5 min, exports `functions.json` /
  `symbols.json` with XDK names.

## The traps that cost the most time

- **Guest registers are not visible to gdb** (`nm` shows no `eax`). The generated code in
  `src/recomp/gen/` names the destination register outright. **Read the lift before
  building a probe.**
- **A counter that prints nothing is not a measurement of zero.** Every "never happens"
  needs a working control that proves the counter can fire.
- **Attach-late plus a working control is still not evidence of absence** for boot-time
  events. Start gdb before the inferior.
- **A rate that vanishes under observation is not a rate.** Ten consecutive runs produced no
  freeze, against ~1 in 3 earlier. Probe perturbation is a live possibility.

## Direct observation worth keeping

Mission-start graphics were reported **correct** by a human driver. That is the only direct
evidence on appearance rather than counters, and it says the residual clobber rate (~1 bad
write per 65 s) is not visually destructive at mission start. It does not say the hanger is
correct, and the same run froze shortly after.
