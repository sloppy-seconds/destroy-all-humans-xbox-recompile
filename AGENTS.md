# AGENTS.md — Destroy All Humans! Xbox decomp

Static recompilation of **Destroy All Humans!** (XDK 5849, retail, 2005-05-04)
with the [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) toolkit on
**Linux**.

**`DECOMP_LOG.md` is the source of truth.** It records every step actually run
here, with numbers and the workarounds. Read it before doing pipeline work —
upstream's `GETTING_STARTED.md` is Windows-oriented and several steps differ.

Current state: **analysis complete through Step 4.6b**. Nothing recompiled yet.

## Layout

```
my_xbox_game/
├── DECOMP_LOG.md          full step-by-step log — read this first
├── AGENTS.md              this file
├── analysis/              committed Ghidra name maps (recovery path for names)
├── scripts/               our Linux adaptations
│   └── ghidra_scripts/    PyGhidra export script + analysis options
├── third_party/xboxrecomp submodule @ v0.18.0  — do not edit
├── game_files/            default.xbe + disc data (gitignored except analysis json)
└── src/                   main.c, recomp_manual.c
```

## Hard rules

1. **Never use system `python3`.** It is 3.15 and has no capstone wheel. Always
   `.venv/bin/python`. From inside the toolkit: `PY=../../.venv/bin/python`.
2. **Never commit `game_files/` contents.** It is 2.2 GB of ripped disc data
   (`movies/` 1.5 GB, `blocks/` 734 MB). Only `dah_analysis.json` is tracked.
   Check `git status` before any `git add -A`.
3. **Submodule edits go on a branch, and stay isolated.** `third_party/xboxrecomp`
   is normally clean at its pinned commit. When a fix genuinely belongs upstream
   (e.g. the POSIX `XInputGetState` rename), commit it on its own branch with a
   real message so it can be pushed to a fork and PR'd -- not squashed into
   project work. Everything that is DAH-specific stays in `scripts/`. Note the
   parent repo's gitlink then points at a commit that exists only locally until
   the fork is pushed.
4. **Re-running `tools.disasm` wipes all 409 applied names** — it rewrites
   `functions.json` from scratch. Restore with:
   ```bash
   cd third_party/xboxrecomp
   "$PY" tools/ghidra_naming/merge_names.py --names-json ../../analysis/ghidra_names_flat.json --apply
   "$PY" tools/ghidra_naming/merge_names.py --names-json ../../analysis/ghidra_names_xbe.json --apply
   ```
   Expect `409 / 814`. No Ghidra needed.
5. **Ghidra 12.2 has no Jython.** Never run upstream's `run_ghidra.sh`. Use
   `scripts/run_ghidra_linux.sh` / `run_ghidra_export.sh` / `run_ghidra_xbe.sh`.
6. **`brew upgrade ghidra` silently removes the ghidra-xbe extension** (it is
   unzipped into the Cellar). Re-unzip after any Ghidra upgrade — instructions in
   DECOMP_LOG.md § Step 4.6b.
7. **Names ending `_<hex address>` are correct, not broken.** `memmove_00139DE0`,
   `strcmp_00141D51` etc. are deliberate: `merge_names.py` suffixes anything in
   the C/CRT reserved list so it cannot clash with `<string.h>`/`<math.h>` in
   generated code. Do not strip the suffixes.
8. **Build with brew's SDL2.** Fedora 45 has no `SDL2-devel`, and
   `sdl2-compat-devel` is blocked by a Bazzite `mesa-libGLU-devel` filter that
   must not be overridden. Configure with
   `-DCMAKE_PREFIX_PATH="$(brew --prefix)"` — brew's `sdl2-compat` is SDL3-backed.
   Full reasoning in `DECOMP_LOG.md` § Build environment.
9. **Treat every `Warning:` line from a pipeline step as blocking.** Read it, then
   either act on it or write down why not, before debugging anything downstream.
   A machine-generated actionable diagnostic outranks any inference you have
   formed, including one you are confident in.

   This rule exists because the boot hang cost a full day for this reason. The
   disassembler printed, eight times per run, on every run:
   ```
   Warning: 124 call target(s) into unswept code section D3D (e.g. 0x001D7E40);
            their callees will be stubs. Add it with --extra-sections D3D.
   ```
   That was the answer, with the flag named. Instead: gdb `record full`, hardware
   watchpoints, TLS-offset archaeology, a 95-address seed fanout, a plan to patch
   the toolkit's disassembler, and a confident-but-wrong theory about an upstream
   v0.6.0 -> v0.18.0 regression. Every one of those was downstream of the warning.

   The unswept sections were `D3D XGRPH DSOUND XPP XMV BINK`. Leaving a code
   section unswept does not merely lose functions in it: `recursive_descent`
   excludes it, so nothing inside is `reachable`, so the tail-jump closure pass
   skips every jump there, so `_find_function_end` cannot extend past a cut, so
   functions get truncated at their own tail jumps and the lifter emits a
   cross-function call where a `goto` belonged. Shared epilogues then never run
   and callers come back with `esp`/`ebx`/`esi`/`edi` wrecked -- which surfaces
   much later as a garbage pointer in a completely unrelated function.

## Debugging

**Before instrumenting anything, search the toolkit docs for the symptom.**

```bash
grep -ril "<symptom>" third_party/xboxrecomp/docs/
```

36 documents, 516 KB, and they describe the toolkit's own failure modes —
in prose, with the reasoning. One command. The alternative is hours of probes
that produce confident, wrong answers; one session produced two (a `rep movsd`
read as "16 GB", and a `esi+0x30` probe placed before the load that fed back a
stale value and sent the diagnosis somewhere it was never).

Also indexed for semantic search: `ctx_index` source `xboxrecomp-docs`, 596
chunks. `ctx_search({queries:["..."], source:"xboxrecomp-docs"})` finds the
passage where the doc words the symptom differently than you do, which is the
case keyword grep misses.

**Then list what the toolkit already provides, before writing anything.** A
facility can exist without being easy to find in the docs — `RECOMP_WATCHDOG_SECS`
dumps guest registers, the guest stack, the ICALL ring and NV2A `PUT`/`GET` at a
hang, and was reinvented twice by hand before anyone looked:

```bash
grep -rhoE '"RECOMP_[A-Z0-9_]+"' third_party/xboxrecomp/src/ | sort -u
```

One command, the whole inventory of switches. Read the ones you have never used.

**Then find the toolkit's data-driven extension points.** Many handshakes are
table-driven, and a table is invisible to both greps above — it is not a doc and
not a switch:

```bash
grep -rn "^static const struct\|^static struct" \
  third_party/xboxrecomp/src/kernel/xbox_memory_layout.c
```

`NV2A_ACK[]` (bits that must **clear**), `NV2A_IDLE[]` (bits that must read
**SET**), and the PFIFO `DMA_PUT → DMA_GET` pair are the sanctioned way to answer
a GPU handshake. **If you are about to emulate a register read or write, first
grep the offset against these tables.** A spin on an unlisted bit is a signal to
*add a row*, not to write a handler. The tables' own comments say so: "extend as
more handshakes turn up. A spin on a bit that is not listed still hangs."

**On any hang, run the watchdog before writing a probe.**

```bash
RECOMP_WATCHDOG_SECS=20 ./build/dah_recomp
```

It names the register being spun on, the guest stack, the ICALL ring and NV2A
`PUT`/`GET`. One run. A whole session spent ~50 retractions histogramming an
aperture offset this would have named immediately, and then built three fixes at
the wrong layer for it.

**Name the mechanism class before choosing where to fix.** "Register read returns
the wrong value" and "handshake never acknowledged" are different bugs with
different homes. If the guest polls a bit until the GPU clears it, that is a
handshake and it belongs in a table, not in `nv2a_mmio_read` or in a write
handler. Choosing the layer by instinct instead of by class produced three
consecutive no-op fixes: each was correct at its layer and inert for that reason.

The ones that have already cost us time:

| doc | would have answered |
| --- | --- |
| `technical/d3d8ltcg-device-context.md` | the fence wait (`D3D_BlockOnTime`) is meant to be **replaced**, not wrapped; bounded at 250 ms |
| `technical/pushbuffer-executor.md` | fence and semaphore, `set_semaphore_target`, the contiguous window |
| `technical/lessons-learned.md` | read before any GPU or kernel work |
| `technical/register-model.md` | where NV2A register state actually lives |
| `technical/memory-layout.md` | apertures, mirrors, the contiguous window |
| `technical/xemu-debugging.md` | hardware watchpoints against real hardware |
| `xbox_memory_layout.c` tables | `NV2A_ACK` / `NV2A_IDLE` / PFIFO `DMA_PUT→GET`: the sanctioned fix for a GPU handshake spin |
| `references/.../work/dah-recomp/INTERNAL_BRINGUP.md` | what the reference project actually achieved — "interactive main menu at 30 FPS: **not yet achieved**", "never menu evidence". Read it before treating their README as a solved problem |

Disassembly and probes are for what the docs do not cover, not for what has not
been looked up yet. Two tells that the answer is written down: a probe returns
something physically impossible — a store to a writable page that reads back
zero — or the symptom is one a title would only hit if the runtime were doing
something it knows not to do.

## Running long commands (tmux / live terminal)

The live terminal pane is a **rendering**, not a source of truth. Scraping it has
already cost real information here: scrollback is limited, lines are re-wrapped,
and the Bazzite MOTD pushes actual output off the top.

The pattern, every time:

1. **Redirect to a file, then read the file.**
   `cmd > /var/tmp/dah-<what>.log 2>&1` and read it with `read`/`ctx_execute`.
   Never `capture-pane` to recover results, and never `cat` a log into the pane
   just to look at it.
2. **Wait on a sentinel, not on `exit`.** `wait_for.event="exit"` fires when the
   wrapper script exits, which is often within milliseconds of the launch and
   says nothing about the real work. End the command with a marker and match it:
   ```bash
   { cmake --build build -j"$(nproc)"; echo "DONE rc=$?"; } > /var/tmp/dah-build.log 2>&1
   ```
   then `wait_for.regex = "DONE rc="`.
3. **Never pipe live output through `head`/`tail`.** `tee f | head -60` kills the
   producer with SIGPIPE and the log looks mysteriously truncated. Write the whole
   thing, then read the slice you want from the file.
4. **Do not wrap in `timeout` and then poll.** If a run may exceed the budget,
   start it detached (`cmd > log 2>&1 &`), then poll the log from a *separate*
   call. A `timeout` wrapper whose watcher got aborted leaves the process running
   with nobody attached -- that is how a 280 s gdb run was reported on while still
   alive.
5. **Check the process is alive before describing it.** `pgrep -f <name>` first.
   "It finished" and "I gave up watching it" are different statements.
6. **No arbitrary `sleep` guesses.** If there is no sentinel to wait on, there is
   no reason the run should be in a live terminal at all -- run it in `bash` with
   a timeout and read the log.

### gdb specifics on this runtime

- **Always `set disable-randomization off`.** gdb turns ASLR off by default, which
  changes where the toolkit maps guest memory and produces crashes that do not
  happen in a normal run. Attaching with `gdb -p` is safe; `gdb --args run` is not.
- `record full` is far too slow to be useful here -- recording from the entry of a
  frequently-called function never reached the point of interest inside any
  sensible budget. Trace the emitted assembly statically instead; the recompiler's
  guest registers are `__thread` variables (`&g_eax - $fs_base == -0x601C4`), so a
  `mov %fs:(-0x601C8),%eax` in the disassembly is a read of guest `ecx`.
- Hardware watchpoints on guest memory work well: attach, then
  `watch *(unsigned int *)((char *)g_xbox_mem_offset + 0xADDR)`. Put a condition on
  it (`if *addr == 1`) rather than stopping on every write, and never on a
  hot register slot -- that one stalled a run to five kernel calls in 280 s.


Run from `third_party/xboxrecomp/` with `PY=../../.venv/bin/python`:

## Pipeline quick reference

| step | command |
|---|---|
| 2 parse | `"$PY" -m tools.xbe_parser ../../game_files/default.xbe --json ../../game_files/dah_analysis.json` |
| 3 disasm | `"$PY" -m tools.disasm ../../game_files/default.xbe --text-only -v --extra-sections D3D,XGRPH,DSOUND,XPP,XMV,BINK` |
| 4 func_id | `"$PY" -m tools.func_id ../../game_files/default.xbe -v` |
| 4.5 abi | `"$PY" -m tools.abi_analysis ../../game_files/default.xbe -v` |
| 4.6 ghidra | `../../scripts/run_ghidra_xbe.sh` then `merge_names.py --apply` |
| 5 recomp | `"$PY" -m tools.recomp ../../game_files/default.xbe --all --split 250 --gen-dir ../../src/recomp/gen` |
| 7 configure | `cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix)"` (from project root) |
| 7 build | `cmake --build build -j$(nproc)` — run from the project root, exe is `build/dah_recomp` |

Step 2's `*_analysis.json` must sit next to the XBE — Step 3 auto-detects it.

## Facts worth having

| | |
|---|---|
| entry point | `0x000B27BB` |
| base / size | `0x00010000` / `0x0028FEC0` |
| kernel thunk table | `0x00225A20` |
| TLS | index `0x00270948`, zero_fill 144 |
| functions | 11,739 disasm · 14,031 after func_id · 409 named |
| internal codename | `ufo` (grep strings for it) |

## Known gaps

- **No RTTI in this title** — verified independently. No class names are
  available for game code; expect to learn the 7,252 unknowns from strings and
  runtime traces instead.
- **RenderWare = 0 is correct** — Pandemic's in-house engine, not RW.
- **CRT identification is weak** (9 found). IDA + FLIRT via `tools/ida_naming`
  is the lever if a license appears.
- **`tools.abi_analysis` skips the 2,292 vtable thunks** func_id discovers — it
  iterates the 11,739 disasm list, not the 14,031 merged list. Those thunks get
  no calling-convention info.
- **43% of functions got a low-confidence ABI default** (cdecl, 0 params).
  Expect crashes from misdetected thiscalls during bring-up.

## Next

Step 5 recompile → Step 6 game project config (`xbox_memory_layout.h` with the
values above) → build → boot → debug.

**Step 6 will need `CMakeLists.txt` fixes** — it is still the untouched template:
`project(your_game_recomp C)` and `XBOXRECOMP_DIR` pointing at `../xboxrecomp`,
which no longer exists now that the toolkit is a submodule. Correct value is
`third_party/xboxrecomp`. `src/main.c` also still needs its three constants from
the Step 2 output.
