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
├── issues/                what is needed, one .md per issue (gitignored; see its README)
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
13. **Never give a port an input you made up.** Every value a translated routine
    consumes comes from the game: its producer ported (readable C verified, then TS
    from the C) or the disc read as the game reads it. No defaults, no "always true",
    no approximation, no probe-inferred behaviour shipped as the port. Producer not
    ported: stop and plan it (`docs/mind-read-fidelity-plan.md`). Replaying the game's
    recorded inputs is sound; a page running a port on its own world is not.
    One exception (user's decision, 2026-12-17): `src/recomp/gen` compiled unchanged
    to wasm is the game's own code, not a translation, so it needs no readable C;
    it is verified by running it on captured live states instead
    (`docs/physics-step-plan.md` § "wasm"). Hand-written TS still needs readable C.
14. **`issues/` is the list of what is needed.** One `.md` per issue; epics, the
    format and the definition-of-done standard are in `issues/README.md`. Start a
    session there, not in `docs/`. When work lands, update or close its issue in the
    same commit, and write any finding that contradicts a doc **into that doc** — a
    correction left in a closed issue is a correction nobody reads. When
    `docs/HANDOFF.md` passes ~200 lines, move finished snapshots to
    `docs/HANDOFF-done.md`: the live file is current state plus pointers, not a log.

15. **Keep `references/recomp_index.json` in step with the C it indexes.** Run
    `python3 tools/recomp_index.py` after any substantial change to hand-written C — a
    readable routine added, renamed or moved, a `registry.c` row gained — and after
    `src/recomp/gen/` is regenerated. The index is a derived artifact, not a build
    input: it never goes near `CMakeLists.txt` or `build.ninja`, and `references/` is
    gitignored, so a stale index is invisible until it misleads someone. Query it with
    `tools/recomp_query.py` instead of grepping 1.4 M lines of lifted C, and read the
    source tag on every hit: a `gen` body with a `replacement` on the same VA is not
    what runs. Skill: `.agents/skills/recomp-index/SKILL.md`.

## Debugging — before you write a probe

**Read `docs/reference-criticism.md` § "Before you write a probe" first, in full.**
It is procedure, so it lives with the reference notes rather than here, but every
part of it is a rule in substance: search the 36 toolkit docs for the symptom (and
the `xboxrecomp-docs` semantic index for the wording they use that you did not);
inventory what the toolkit already provides before reinventing it; on any hang run
`RECOMP_WATCHDOG_SECS` before writing a probe, remembering it is a timer and not a
hang detector; grep a register offset against `NV2A_ACK[]` / `NV2A_IDLE[]` / the
PFIFO `DMA_PUT → DMA_GET` pair before writing a handler for it — a spin on an
unlisted bit means *add a table row*; and name the mechanism class before choosing
which layer to fix, because three correct-at-their-layer no-op fixes came from
choosing by instinct instead.

## Running the game

`tools/play.sh` (`DAH_GPU_SDL3=1 DAH_GPU_DRAW=1`, flip pacing on by default). Full
command, the two rasterizer traps, and the vblank-pacing notes: **`docs/rasterizer-paths.md`**.

Repro drivers: `tools/run_newgame.sh` (PRESS START → NEW GAME) and
`tools/run_farm.sh` (LOAD GAME → Turnipseed Farm). They use **different key
sequences**.

## Index — what moved out of this file

| file | contents |
|---|---|
| `docs/HANDOFF.md` | current state, then pointers. Finished snapshots: `docs/HANDOFF-done.md` |
| `docs/runtime-environment.md` | tmux/live-terminal discipline, screenshots on this compositor, gdb specifics |
| `docs/rasterizer-paths.md` | CPU vs GPU rasterizer, run command, BINK intro freeze |
| `docs/reference-criticism.md` | xemu / xbox.Rmd.md / xboxdevwiki: what each is good for and where it is unreliable |
| `docs/pipeline-reference.md` | pipeline commands, Ghidra name restore, title facts, known analysis limits |
| `docs/apu-list-corruption.md` | the pushbuffer header-mask investigation, in full |
| `docs/gpu-diagnostics.md`, `docs/gpu-device-loss-plan.md`, `docs/posix-nv2a-port.md` | GPU work |
| `docs/boot-freeze-bink-audio.md`, `docs/level-load-stall.md`, `docs/newgame-plan.md`, `docs/arena-double-booking.md`, `docs/unresolved-icall-0013F420.md` | specific investigations |
| `docs/routines/README.md` | readable-C work plan: procedure, per-routine checklists, shadow harness, capture/replay (`src/readable/`). Agents doing the work: `.agents/skills/readable-c/SKILL.md`, checked by `tools/readable_check.py` |
| `docs/release-builds-plan.md` | self-contained Linux/Windows/macOS releases: only the OS, a GPU driver and the player's disc |
| `docs/level-load.md` | where the front end hands a level over (`driver.Load` / `Switch`), and what the farm inherits |
| `docs/physics-step-plan.md` | the player's position: Havok's character proxy and the world cast, sized and phased (issue 042) |
| `docs/graphics-improvement-plan.md` | mipmaps, anisotropic filtering, internal resolution, MSAA, post, LOD: each a switch, off = today's output |
| `docs/vr-plan.md`, `docs/vr-camera.md` | VR on the Quest: decisions, results (a Quest 2), switches; how the third-person camera moves |
| `docs/lua-engine-plan.md` | stock Lua 4.0 check, Lua 4.0 to wasm, headless TypeScript engine: phases, contract, rules |
| `docs/macos-build-plan.md` | Apple Silicon build: what already works, phases with checklists |
| `docs/recording-a-session.md` | recording a live play session: one command, trace live not replay, input/trace/shot clocks |
| `docs/quest.md` | installing and playing on a Quest, for a player: steps, controls, options, saves, trouble |
| `docs/HANDOFF.md` | where things stand when a session ends |
