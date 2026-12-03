# Brief: guest heap / object integrity — D3D device object handed to audio

Status: **root cause located, not fixed.** This is a starting brief for a scoped
investigation, not a finding writeup. Full evidence trail:
`docs/apu-list-corruption.md` (see the sections from *"The freeze: a guest busy-wait on a
visibility report"* onward).

## The symptom, so you can reproduce it

Destroy All Humans! halts around flip ~1140 (roughly 3 minutes in, deterministic). The
main thread is at **99.6% CPU, state R** — not blocked — spinning inside the title's own
`D3DDevice_GetVisibilityTestResult`, ~390,000 iterations, on one slot that never changes.

Reproduce: `tools/crashloop.sh` with `MAXRUN=6 RUN_SECS=200`. Roughly 1 in 3 runs halts.
`DAH_VISIT=1` prints the poll from inside the title's function.

## The chain, every link measured

| # | link | how it was established |
|---|---|---|
| 1 | A guest pool allocator returns a block at guest `0x1E9160` | watchpoint + reading `sub_001F295F` (rounds size to 8, walks free list, best fit) |
| 2 | XDK audio splices a doubly-linked list node there | watchpoint hits in `sub_001F25EB`; named neighbours confirm DirectSound/Mcpx |
| 3 | That writes `0x1E9160` and `0x1E9164` | the watched write is `MEM32(eax + 4)` with `eax = 0x1E9160` |
| 4 | `0x1E9164` **is** `D3D_g_pDevice + 0x7D4 + 8*4` — D3D's visibility report-table pointer | Ghidra names `0x1E8968` = `D3D_g_pDevice`; offset arithmetic read from the lift |
| 5 | D3D reads the audio list pointer (`0x80D85000`) as a report table and polls `+0x2C` | `DAH_VISIT` prints `slot=80D85020 done=FFFFFFFF` unchanged for 390k iterations |
| 6 | The flag never clears → spin → halt | CPU state + backtrace |
| 7 | Reverse direction: a real `GET_REPORT` write into that region corrupts audio list nodes | watchpoint: our handler and the audio splice both land on the same four bytes |

Link 7 is why the original APU-list-corruption crash and this freeze are **one bug**.

## What is exonerated

The pushbuffer walk, the `GET_REPORT` handler, and the modular PUT bound all behave
correctly with respect to each other. Four independent phase detectors came back negative
because they were measuring symptoms of a memory bug. Do not start by looking at the GPU
side.

## The open question, stated once

An audio routine receives its object pointer from a pointer field:

```c
ecx = MEM32(esi + 0x1C);   // caller of sub_001F6D16
```

and that field holds `0x1E9140` — an address inside the D3D device object. **Who wrote
that pointer field, and why does it name D3D's object?**

Everything else follows from that.

## Constraints on the answer, already measured

- The region `0x1E8BD4 .. 0x1E92A8` is unsymbolised but **surrounded by D3D render-state
  globals** (`D3DRS_*` on both sides). It is D3D's device object interior. There is no
  audio static in it.
- The device object spans **at least `0x1C20` bytes** — `dev+0x24` holds the pushbuffer
  ring (`0x812ED000`) and `dev+0x1C20` holds the NV2A register base (`0xFD800000`).
- The colliding block is inside the **loaded XBE image** (`0x11000 .. 0x22597c`), so it is
  not a legitimate heap block.
- The pool seen first is **sane**: `this=0x01111764`, free-list head `0x80DB5010`, and it
  is the only pool instance in the run.

## Hypotheses already tested and rejected

Do not re-derive these.

| hypothesis | how it died |
|---|---|
| pool base never initialised | free-list head is a sane heap address from allocation #1 |
| a second, bad pool instance | only one instance exists in the whole run |
| D3D device init incomplete | `Direct3D_CreateDevice` runs once at startup (attach-late artifact made this look false) |
| `sub_001DEE10` installs the report table | it *frees* the 64 tagged slots — teardown, not install |
| APU and D3D double-booked separate arenas | both addresses are inside one title allocation, and inside the device object |
| event-pairing deadlock | `tools/waitgraph.py` finds no cycle; healthy runs look identical |
| walk starvation / zero-progress stall | `DAH_PB_STALL` never fired |
| `GET_REPORT` never executes | watchpoint caught it executing correctly |

## Instruments that exist and work

- `DAH_VISIT=1` — prints from inside the title's `GetVisibilityTestResult`: slot, done
  field, device, table, index.
- `DAH_POOL=1` — enumerates pool instances and flags a free-list head inside the image.
- gdb hardware watchpoints, **with `handle SIGSEGV nostop noprint pass`** — the runtime
  installs its own SIGSEGV handler for guest fault recovery and gdb will swallow it
  otherwise.
- File-qualified gdb symbols: `'nv2a_pb_scan.c'::s_get`, `'kernel_hal.c'::…`. Bare names
  collide with host registers or are optimised out.
- Ghidra XBE import: `scripts/run_ghidra_xbe.sh`, ~2.5 min, exports
  `functions.json` / `symbols.json` with XDK names.

## The trap that cost the most time

Guest registers are **not visible to gdb** (`nm` shows no `eax` symbol). The temptation is
to build instrumentation for them. Don't — the generated code in `src/recomp/gen/` names
the destination register outright, and reading it answered in one command what three
instrumented attempts did not. **Read the lift before building a probe.**

## Suggested first action

Set a watchpoint on the pointer field at `esi + 0x1C` — i.e. find the object that owns
that field, then watch it — and catch the write that puts `0x1E9140` there. That is the
first link in the chain that has no explanation yet, and it is the only one that matters.
