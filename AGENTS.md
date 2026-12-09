# AGENTS.md — Destroy All Humans! Xbox decomp

Static recompilation of **Destroy All Humans!** (XDK 5849, retail, 2005-05-04)
with the [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) toolkit on
**Linux**.

**`DECOMP_LOG.md` is the source of truth** for what was actually run, with numbers
and workarounds. Read it before pipeline work — upstream's `GETTING_STARTED.md` is
Windows-oriented and several steps differ. Current status lives there, not here.

## How to use this file

**Rules only.** A procedure, a fact lookup, or a status line does not belong here —
put it in `docs/` and leave one pointer. Never write current state in this file: it
goes stale, and staleness in a rulebook misleads worse than verbosity does.

Budget: **~180 lines.** If it passes that, delete something before adding. Every
rule here exists because ignoring it cost hours; new ones should meet that bar.

## Layout

```
my_xbox_game/
├── DECOMP_LOG.md          full step-by-step log — read this first
├── AGENTS.md              this file (rules only)
├── docs/                  everything moved out of here: see the index below
├── analysis/              committed Ghidra name maps (recovery path for names)
├── scripts/               our Linux adaptations
│   └── ghidra_scripts/    PyGhidra export script + analysis options
├── third_party/xboxrecomp submodule @ v0.18.0  — edits go on a branch
├── game_files/            default.xbe + disc data (gitignored except analysis json)
├── references/            third-party docs, xemu-src, reference recomp projects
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
   real message so it can be pushed to a fork and PR'd -- not squashed into project
   work. Everything DAH-specific stays in `scripts/`. Note the parent repo's
   gitlink then points at a commit that exists only locally until the fork is
   pushed.
4. **Re-running `tools.disasm` wipes all 409 applied names.** Restore commands in
   `docs/pipeline-reference.md`. Expect `409 / 814`. No Ghidra needed.
5. **Ghidra 12.2 has no Jython.** Never run upstream's `run_ghidra.sh`; use
   `scripts/run_ghidra_linux.sh` / `run_ghidra_export.sh` / `run_ghidra_xbe.sh`.
6. **`brew upgrade ghidra` silently removes the ghidra-xbe extension** (it is
   unzipped into the Cellar). Re-unzip after any Ghidra upgrade.
7. **Names ending `_<hex address>` are correct, not broken.** `memmove_00139DE0`,
   `strcmp_00141D51` etc. are deliberate: `merge_names.py` suffixes anything in the
   C/CRT reserved list so it cannot clash with `<string.h>`/`<math.h>` in generated
   code. Do not strip the suffixes.
8. **Build with brew's SDL2.** Fedora 45 has no `SDL2-devel`, and
   `sdl2-compat-devel` is blocked by a Bazzite `mesa-libGLU-devel` filter that must
   not be overridden. Configure with `-DCMAKE_PREFIX_PATH="$(brew --prefix)"` —
   brew's `sdl2-compat` is SDL3-backed. Reasoning: `DECOMP_LOG.md` § Build
   environment.
9. **Treat every `Warning:` line from a pipeline step as blocking.** Read it, then
   either act on it or write down why not, before debugging anything downstream. A
   machine-generated actionable diagnostic outranks any inference you have formed,
   including one you are confident in. This rule exists because a boot hang cost a
   full day while a warning naming the exact flag printed on every run — full story
   and the mechanism in `docs/pipeline-reference.md`.
10. **Bound a write against an external fact, never against a value derived from
    the state you are checking.** When guest state may be corrupt, a check computed
    from that state cannot detect that the state is corrupt -- it will agree with
    itself. xemu never estimates: `nv_dma_map()` returns pointer *and* length and
    every access is checked (`assert(offset < semaphore_dma_len)`, `pgraph.c:2776`;
    `assert(offset < report_dma_len)`, `:3074`), and `pfifo.c:302` tests
    `dma_get_v >= dma_len`. Our external sources are `xbox_ContiguousBlockSize(va)`
    (the allocation table `contig_take` builds), a DMA object's `limit`, and the
    VRAM/RAM size. Anything shaped like `(clip_y + clip_h) * pitch`, `sw * sh`, or
    "the size these fields imply" is an **estimate, not a bound**. If the only
    number available comes from the state under test, the check is decoration: stop
    and go find the external source instead of shipping it.

    Audit: `grep -n "mem + " third_party/xboxrecomp/src/kernel/nv2a_pb_exec.c` and
    ask, per site, what bounds it. Nine sites, and only the ones consulting the
    allocation table are real bounds.
11. **State the observation window with every clean result.** "0/30 crashes" means
    nothing without "at 200 s". The header-mask fix looked total at 200 s (18/18
    alive) and still crashed 1 run in 7 at 400 s, via the same corruption reached
    another way. A timeout that stops being thought about becomes a blind spot.
12. **Check the reference before writing a probe, in this order:** toolkit docs →
    toolkit env switches → handshake tables → `references/xemu-src` →
    xboxdevwiki. Detail and reliability notes: `docs/reference-criticism.md`.

## Debugging — before you write a probe

**Search the toolkit docs for the symptom.**
```bash
grep -ril "<symptom>" third_party/xboxrecomp/docs/
```
36 documents, 516 KB, describing the toolkit's own failure modes in prose, with
reasoning. Also indexed for semantic search: `ctx_index` source `xboxrecomp-docs`,
596 chunks — `ctx_search({queries:["..."], source:"xboxrecomp-docs"})` finds the
passage where the doc words the symptom differently than you do, which is the case
keyword grep misses. The alternative is hours of probes that produce confident,
wrong answers; one session produced two (a `rep movsd` read as "16 GB", and a
`esi+0x30` probe placed before the load that fed back a stale value).

**List what the toolkit already provides.** A facility can exist without being easy
to find in the docs — `RECOMP_WATCHDOG_SECS` dumps guest registers, the guest
stack, the ICALL ring and NV2A `PUT`/`GET`, and was reinvented twice by hand before
anyone looked:
```bash
grep -rhoE '"RECOMP_[A-Z0-9_]+"' third_party/xboxrecomp/src/ | sort -u
```
One command, the whole inventory. Read the ones you have never used.

**On any hang, run the watchdog before writing a probe.**
```bash
RECOMP_WATCHDOG_SECS=20 ./build/dah_recomp
```
**It is a timer, not a hang detector:** it fires N seconds after start whether or not
anything is stuck, then `_exit(3)`s the process. Its dump is a snapshot at N s, and
any run with it set ends at N s, so set it longer than the hang takes to appear and
never leave it on a measurement run (one session read three 20 s snapshots as hangs).
One run names the register being spun on. A whole session spent ~50 retractions
histogramming an aperture offset this would have named immediately, then built
three fixes at the wrong layer for it.

**Find the data-driven extension points.** Many handshakes are table-driven, and a
table is invisible to both greps above:
```bash
grep -rn "^static const struct\|^static struct" \
  third_party/xboxrecomp/src/kernel/xbox_memory_layout.c
```
`NV2A_ACK[]` (bits that must **clear**), `NV2A_IDLE[]` (bits that must read
**SET**), and the PFIFO `DMA_PUT → DMA_GET` pair are the sanctioned way to answer a
GPU handshake. **If you are about to emulate a register read or write, grep the
offset against these tables first.** A spin on an unlisted bit is a signal to *add
a row*, not to write a handler. The tables' own comments say so.

**Name the mechanism class before choosing where to fix.** "Register read returns
the wrong value" and "handshake never acknowledged" are different bugs with
different homes. If the guest polls a bit until the GPU clears it, that is a
handshake and it belongs in a table, not in `nv2a_mmio_read` or a write handler.
Choosing the layer by instinct instead of by class produced three consecutive no-op
fixes: each was correct at its layer and inert for that reason.

**Audio counters:** `RECOMP_AUDIO_HOST=1` (or `RECOMP_APU_TRACE`) prints
`[AUDIO-HOST]` once a second. Those fields are **cumulative** — read the delta
between lines, never a single snapshot. `pending_ms` negative means the device
still has data; positive and climbing means it is running dry.

### Toolkit docs that would have answered it already

| doc | would have answered |
| --- | --- |
| `technical/lessons-learned.md` | read before any GPU or kernel work |
| `technical/d3d8ltcg-device-context.md` | the fence wait (`D3D_BlockOnTime`) is meant to be **replaced**, not wrapped; bounded at 250 ms |
| `technical/pushbuffer-executor.md` | fence and semaphore, `set_semaphore_target`, the contiguous window |
| `technical/register-model.md` | where NV2A register state actually lives |
| `technical/memory-layout.md` | apertures, mirrors, the contiguous window |
| `technical/xemu-debugging.md` | hardware watchpoints against real hardware |
| `xbox_memory_layout.c` tables | `NV2A_ACK` / `NV2A_IDLE` / PFIFO `DMA_PUT→GET`: the sanctioned fix for a GPU handshake spin |

## Running the game

`tools/play.sh` (`DAH_GPU_SDL3=1 DAH_GPU_DRAW=1`, flip pacing on by default). Full
command, the two rasterizer traps, and the vblank-pacing notes: **`docs/rasterizer-paths.md`**.

Repro drivers: `tools/run_newgame.sh` (PRESS START → NEW GAME) and
`tools/run_farm.sh` (LOAD GAME → Turnipseed Farm). They use **different key
sequences**.

## Index — what moved out of this file

| file | contents |
|---|---|
| `docs/runtime-environment.md` | tmux/live-terminal discipline, screenshots on this compositor, gdb specifics |
| `docs/rasterizer-paths.md` | CPU vs GPU rasterizer, run command, BINK intro freeze |
| `docs/reference-criticism.md` | xemu / xbox.Rmd.md / xboxdevwiki: what each is good for and where it is unreliable |
| `docs/pipeline-reference.md` | pipeline commands, Ghidra name restore, title facts, known analysis limits |
| `docs/apu-list-corruption.md` | the pushbuffer header-mask investigation, in full |
| `docs/gpu-diagnostics.md`, `docs/gpu-device-loss-plan.md`, `docs/posix-nv2a-port.md` | GPU work |
| `docs/boot-freeze-bink-audio.md`, `docs/level-load-stall.md`, `docs/newgame-plan.md`, `docs/arena-double-booking.md`, `docs/unresolved-icall-0013F420.md` | specific investigations |
| `docs/routines/README.md` | readable-C work plan: procedure, per-routine checklists, shadow harness (`src/readable/`) |
| `docs/release-builds-plan.md` | self-contained Linux/Windows/macOS releases: only the OS, a GPU driver and the player's disc |
| `docs/graphics-improvement-plan.md` | mipmaps, anisotropic filtering, internal resolution, MSAA, post, LOD: each a switch, off = today's output |
| `docs/lua-engine-plan.md` | stock Lua 4.0 check, Lua 4.0 to wasm, headless TypeScript engine: phases, contract, rules |
| `docs/macos-build-plan.md` | Apple Silicon build: what already works, phases with checklists |
| `docs/HANDOFF.md` | where things stand when a session ends |
