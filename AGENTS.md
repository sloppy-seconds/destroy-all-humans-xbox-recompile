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

## Which rasterizer, and why it matters

There are **two** rasterizers and they are not equivalent. Confusing them has already produced a
false "regression" report here.

- **CPU** — `third_party/xboxrecomp/src/kernel/nv2a_pb_exec.c`. This is **the one to use.** It is
  what `RECOMP_FB_DUMP` reads, and it renders the game correctly: blue Earth, the title-screen
  saucer with its laser, the hanger scene.
- **GPU** — `src/dah_gpu_sdl3.c` + `src/dah_gpu_draw.c`, SDL3/Vulkan, enabled by `DAH_GPU_DRAW=1`
  (see `dah_gpu_sdl3.c:963`). **Deprioritized** while the farm mission start is being chased on CPU.
  It has real defects the CPU path does not: desaturated Earth, and the title-screen saucer missing
  with a black rectangle where it should be. Those are GPU-path bugs, not regressions.
- **GPU path, open latent defect: the BINK intro freeze.** Working on the GPU path introduced a
  freeze on the boot movies that the CPU path does not have. It was "fixed" once by changing AC'97
  `CR` deposit semantics -- **that was a mask, not a fix, and it has been reverted** (control run:
  CPU path reaches the same point with and without it). A rasterizer switch has no plausible causal
  path to AC'97 register semantics, so the real mechanism is most likely timing or thread
  scheduling somewhere in the GPU path. **If the intro freeze reappears on GPU, diagnose it from
  scratch; do not re-apply the archived change** (`archive/ac97-unverified` in the submodule).
  See `docs/boot-freeze-bink-audio.md` § *Correction*.

Two traps:

1. `DAH_GPU_DRAW=1` leaves the CPU surface empty, so `RECOMP_FB_DUMP` writes **pure black** frames.
   A black dump means the wrong renderer was on, not that nothing rendered. `tools/run_farm.sh`
   deliberately omits `DAH_GPU_DRAW` for this reason.
2. Never compare a `RECOMP_FB_DUMP` frame (CPU) against a `spectacle` screenshot (GPU) and conclude
   something broke. Different renderers, different output.

So the run command is `DAH_GPU_SDL3=1` **without** `DAH_GPU_DRAW=1`:

```bash
cd /var/home/paul/Projects/agents/dah/my_xbox_game
env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 SDL_VIDEODRIVER=wayland \
  SDL_ASSERT=ignore DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 \
  RECOMP_VBLANK=immediate ./build/dah_recomp
```

Add `DAH_GPU_DRAW=1` only when deliberately working on the Vulkan back end. And **never** use
`RECOMP_VBLANK=paced` unless Paul asks: it freezes flips at 0.00 fps through Wayland occlusion and
looks exactly like a frozen guest. `tools/run_farm.sh` is the one exception and passes
`EXTRA_ENV="RECOMP_VBLANK=immediate"`.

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

**Then check xemu -- it already implements the device.** xemu plays this game, so
its MCPX and audio code is working reference, not speculation. You cannot port a
device wholesale (it is a dynamic emulator: QOM devices, PCI BAR dispatch, a real
audio backend; we flat-map 4 GB), but **per-register semantics** port cleanly and
that is exactly what the tables above carry.

```bash
grep -rn "<offset or bit name>" references/xemu-src/hw/xbox/mcpx/apu/ \
                                references/xemu-src/hw/audio/ \
                                references/xemu-src/hw/xbox/mcpx/aci.c
```

**Start there for any audio spin.** `hw/audio/ac97.c` holds the real bus-master
semantics (`CR_RR`, `reset_bm_regs`, `nabm_writeb`); `hw/xbox/mcpx/aci.c` gives
the address map (NABM at ACI+`0x100`, and `MKREGS(SO, SO_INDEX*16)` with
`SO_INDEX=7` puts `SO_CR` at `0x7B`, so guest `0xFEC0017B` is the SPDIF channel's
control register). One lookup there settled in minutes what probing had not.

**But this is reference material, not a fix we applied.** A deposit-time `CR_RR` change was
once landed on the strength of "the intro played after I made it" with no control run; the
control showed the CPU rasterizer never needed it, and it was reverted. See
`docs/boot-freeze-bink-audio.md` § *Correction*. If an AC'97 spin reappears, diagnose it fresh
-- do not treat the archived change (`archive/ac97-unverified`) as the answer.
Caveats so it is not over-trusted: only 4 of 8 bus-master channels are wired
(`PI`/`PO`/`MC`/`SO`), `aci.c` has a commented-out BAR block and a `// FIXME`
vmstate, and `DEBUG_AC97` is compiled off.

**`RECOMP_AUDIO_HOST=1`** (or `RECOMP_APU_TRACE`) prints `[AUDIO-HOST]` once a
second: `starves starved_ms underruns pending_ms q_min refused gap_max_ms
trap_spells`. Those are **cumulative** -- read the delta between lines, never a
single snapshot (the usual mistake here). `pending_ms` negative means the device
still has data; positive and climbing means it is running dry.

**And search xboxdevwiki.net.** It has per-device pages (`APU`, `DSP`, `ACI`,
`NV2A`, ...) with register-level detail nobody else bothered to write, and is
often the only source that names a register at all. Third party, not gospel --
`[FIXME]` and `[citation needed]` are scattered through it, and `/DSP` says of
itself "very incomplete and not much was tested on hardware either". Trust order
is in the reference notes below.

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
| `references/xbox.Rmd.md` | third-party prose architecture tour. **No register tables** — do not go to it for offsets. Go to it for the *block split*: the APU "is responsible for processing audio data, but can't output sound directly"; that is the **Audio Controller Interface (ACI)**, which "reads audio data from RAM" and outputs PCM. i.e. APU and AC'97 are two devices, and a spin in one is not a bug in the other |

### Third-party references — how to use them

`references/xbox.Rmd.md` is a well-written community architecture explainer, saved
2026-12-01. It is **not** a hardware reference and must not be quoted as gospel: it
has no MMIO offsets, no bit definitions, and its register-level claims are absent
rather than wrong. Its value is that it names the *hardware blocks and their
responsibilities*, which is exactly the layer where we keep choosing the wrong one
to fix. Cross-check any claim it makes against `xbox_memory_layout.c` comments or
`references/xemu-src`.

It is also the cheapest confirmation that MCPX is a rebadged nForce MCP, which is
why the audio controller's bus-mastering registers follow the Intel ICH AC'97
nAABM layout rather than anything Microsoft-invented.

### xboxdevwiki.net — `APU`, `DSP`, `ACI`

https://xboxdevwiki.net has real register-level pages, and it is the only
third-party source that names the ACI channel bases. Also **not gospel**: the APU
page is littered with `[FIXME]` and `[citation needed]`, and the DSP page says of
itself *"This section is very incomplete and not much was tested on hardware
either"*. Trust order for audio: **measured guest behaviour > `xbox_memory_layout.c`
> xemu > xboxdevwiki > xbox.Rmd.md**.

What it gets right that we had only inferred:

- **`/ACI`**: the Xbox ACI "provides AC97", is "similar to the **AMD-768 ACI**, but
  it is accessed through **MMIO** instead" — which is exactly why it sits in our
  `0xFEC00000` aperture rather than in PCI IO space. Register addresses it lists:
  **`0x110` PCM** and **`0x170` SPDIF**. So a control byte at `0xFEC0017B` is
  `0x170 + 0x0B` = the **SPDIF** channel, and the channel table the title walks
  (`0x10`, `0x70`, … at guest `0x20A158`) is PCM and SPDIF, not three PCM
  channels. The AMD-768 datasheet (archived link on that page) is the authority
  for the control/status bit definitions.
- **`/ACI`**: "AC97 is only used to receive buffers from the APU" — one-way. It is
  not the owner of the audio pipeline, so an ACI spin is a missing acknowledge, not
  a missing device.
- **`/APU`**: "The APU does only audio-processing but no audio output. Hence, one of
  the DSPs typically uses programmable DMA to transfer the finished audio to system
  memory, where it can be read by other components (such as AC97)." Confirms the
  chain our stubbed GP/EP short-circuits.

Useful tooling it links: `JayFoxRox/xbox-tools` `python-scripts/aci.py` (dump ACI
registers and AC97 input buffers) and the APU register / voice buffer scripts —
better reference for "what does real hardware put here" than reading xemu alone.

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
7. **Repro scripts live in `tools/`, never in `/var/tmp`.** A procedure that only exists
   outside version control gets lost, and then someone re-derives it badly from scratch.
   `/var/tmp` is for *output* (logs, dumps, frames), not for the scripts that produce it.
   The canonical drivers are `tools/run_newgame.sh` (PRESS START then NEW GAME) and
   `tools/run_farm.sh` (LOAD GAME path to the Turnipseed Farm level load). Note they use
   **different key sequences** -- the farm script's timings will not start a new game.

8. **Trust `build.ninja`, not the build tree, for what is compiled.** CMake leaves objects and
   archives from earlier configurations behind, and they look live. `build/xboxrecomp/src/d3d/`
   held `d3d8_gl.c.o` and `libxbox_d3d8.a` from a config that no longer builds D3D8 at all --
   `grep -c <file> build/build.ninja` returned **0** for both. A dead `GetDeviceCaps` stub in a
   dead object sent a whole investigation down the wrong path. To check what a binary actually
   contains: `grep -A3 "^build dah_recomp:" build/build.ninja` for the linked archives, and
   `grep -c <object> build/build.ninja` before believing an artifact is part of the build.

### Screenshots on this runtime

The `capture_screenshot` tool **does not work in this session** -- it returns
`Could not determine a supported screenshot backend for this session Backend:
unknown`, because the agent shell has no `WAYLAND_DISPLAY` and no
`XDG_CURRENT_DESKTOP`. Do not conclude screenshots are impossible from that.

Compositor is `kwin_wayland` (KDE Plasma). `grim` is not installed, `wlr-randr`
fails ("compositor doesn't support wlr-output-management-unstable-v1"), and
ImageMagick's `import -window root` cannot open a display. What works:

```bash
env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
    spectacle -b -n -o /var/tmp/<dir>/shot.png
```

**The gotcha that makes this look broken: `spectacle -b` returns immediately and
writes the file asynchronously.** Exit code 0 means nothing yet, and an `ls` in
the same command sees no file and reads as a failure. Wait, then verify:

```bash
sleep 2; identify /var/tmp/<dir>/shot.png
```

The capture is the whole display (2560x1440) and the game window is a small part
of it, so crop before reading it if you need detail:
`convert shot.png -crop WxH+X+Y +repage game.png`.

For "is the game actually rendering", prefer the emulator's own dumps to a desktop
capture -- they show what the GPU wrote rather than what the compositor
composited: `DAH_GPU_DUMP=<path-prefix>` with `DAH_GPU_DUMP_EVERY=<n>` (and
`DAH_GPU_DUMP_TARGET`) write render targets as `.ppm`.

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
| MCPX apertures | `0xFE800000` APU (512K, trapped → emulated APU) · `0xFEC00000` AC'97 / ACI bus-master (nAABM) · `0xFED00000` USB · `0xFEF00000` NIC |
| AC'97 channel control byte | NABM + channel base + `0x0B`; **bit 1 = RR, "Reset Registers"**. Channel bases: `0x110` PCM, `0x170` SPDIF (xemu `SO_INDEX=7`), so `0xFEC0017B` = SPDIF `SO_CR`. Titles raise RR, read it back *once*, and spin on that stale register. **RR must never be deposited** -- `ac97_posix_wr` applies xemu's rule at deposit time; `ac97_clear_reset_bits` is only a backstop |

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
