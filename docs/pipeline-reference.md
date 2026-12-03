# Pipeline and title facts — reference

Lookup material moved out of `AGENTS.md`. The rules that *reference* these
procedures stay in `AGENTS.md`; the commands live here.

## Pipeline quick reference

Run from `third_party/xboxrecomp/` with `PY=../../.venv/bin/python`:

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

## Restoring Ghidra names after a re-disasm

Re-running `tools.disasm` wipes all 409 applied names — it rewrites
`functions.json` from scratch. Restore with:

```bash
cd third_party/xboxrecomp
"$PY" tools/ghidra_naming/merge_names.py --names-json ../../analysis/ghidra_names_flat.json --apply
"$PY" tools/ghidra_naming/merge_names.py --names-json ../../analysis/ghidra_names_xbe.json --apply
```

Expect `409 / 814`. No Ghidra needed.

## Ghidra specifics

- **Ghidra 12.2 has no Jython.** Never run upstream's `run_ghidra.sh`. Use
  `scripts/run_ghidra_linux.sh` / `run_ghidra_export.sh` / `run_ghidra_xbe.sh`.
- **`brew upgrade ghidra` silently removes the ghidra-xbe extension** (it is
  unzipped into the Cellar). Re-unzip after any Ghidra upgrade.
- **Names ending `_<hex address>` are correct, not broken.** `memmove_00139DE0`,
  `strcmp_00141D51` etc. are deliberate: `merge_names.py` suffixes anything in the
  C/CRT reserved list so it cannot clash with `<string.h>`/`<math.h>` in generated
  code. Do not strip the suffixes.

## Title facts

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

## Known limits of the analysis (still true)

- **No RTTI in this title** — verified independently. No class names are available
  for game code; expect to learn the 7,252 unknowns from strings and runtime traces
  instead.
- **RenderWare = 0 is correct** — Pandemic's in-house engine, not RW.
- **CRT identification is weak** (9 found). IDA + FLIRT via `tools/ida_naming` is
  the lever if a license appears.
- **`tools.abi_analysis` skips the 2,292 vtable thunks** func_id discovers — it
  iterates the 11,739 disasm list, not the 14,031 merged list. Those thunks get no
  calling-convention info.
- **43% of functions got a low-confidence ABI default** (cdecl, 0 params). Expect
  crashes from misdetected thiscalls during bring-up.

## Sweeping every code section matters

This is the story behind hard rule 9 (`Warning:` lines are blocking). The
boot hang cost a full day while the disassembler printed, eight times per run, on
every run:

```
Warning: 124 call target(s) into unswept code section D3D (e.g. 0x001D7E40);
         their callees will be stubs. Add it with --extra-sections D3D.
```

That was the answer, with the flag named. Instead: gdb `record full`, hardware
watchpoints, TLS-offset archaeology, a 95-address seed fanout, a plan to patch the
toolkit's disassembler, and a confident-but-wrong theory about an upstream
v0.6.0 -> v0.18.0 regression. Every one of those was downstream of the warning.

The unswept sections were `D3D XGRPH DSOUND XPP XMV BINK`. Leaving a code section
unswept does not merely lose functions in it: `recursive_descent` excludes it, so
nothing inside is `reachable`, so the tail-jump closure pass skips every jump
there, so `_find_function_end` cannot extend past a cut, so functions get truncated
at their own tail jumps and the lifter emits a cross-function call where a `goto`
belonged. Shared epilogues then never run and callers come back with
`esp`/`ebx`/`esi`/`edi` wrecked -- which surfaces much later as a garbage pointer in
a completely unrelated function.
