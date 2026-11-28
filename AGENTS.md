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
3. **Do not modify the submodule.** `third_party/xboxrecomp` stays clean at its
   pinned commit. All adaptations live in `scripts/`.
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

## Pipeline quick reference

Run from `third_party/xboxrecomp/` with `PY=../../.venv/bin/python`:

| step | command |
|---|---|
| 2 parse | `"$PY" -m tools.xbe_parser ../../game_files/default.xbe --json ../../game_files/dah_analysis.json` |
| 3 disasm | `"$PY" -m tools.disasm ../../game_files/default.xbe --text-only -v` |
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
