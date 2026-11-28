# Destroy All Humans! — Xbox Decomp Log

Working notes for bringing **Destroy All Humans!** up with
[`xboxrecomp`](https://github.com/sp00nznet/xboxrecomp) on **Linux**.

Written so the next person can repeat every step without re-deriving the
workarounds. Upstream's `xboxrecomp/docs/GETTING_STARTED.md` is written for
Windows and an older Ghidra; where this log diverges from it, this log is what
was actually run here.

Last updated: 2026-11-28. State: **through Step 4.6b** (analysis complete,
nothing recompiled yet).

---

## Environment

| | |
|---|---|
| Host | `jarvis` (Bazzite, Fedora Atomic) |
| Project dir | `/var/home/paul/Projects/agents/dah/my_xbox_game` — **this is the project** |
| Layout | `my_xbox_game/` is the project: docs, scripts, venv, and `third_party/xboxrecomp` as a **git submodule** |
| System Python | 3.15.2 — **too new for capstone**, do not use it |
| Pipeline venv | `my_xbox_game/.venv/` — CPython 3.12.16 + capstone 5.0.9 + PyGhidra 3.2.0 |
| Ghidra | 12.2 via `brew install ghidra` (+ openjdk@25 25.0.5.1) |

### The XBE

| field | value |
|---|---|
| title | Destroy All Humans! (`title_id 0x54510026`) |
| type / build date | retail, 2005-05-04 |
| XDK version | **5849** |
| internal build path | `e:\builder-src\main\branch1\build\output\xbox\release\layout\Xbox NTSC Gold Master\ufo-release.exe` |
| PDB path (string only) | `p:\src\code\branch1\projects\ufo\output\Xbox\Release\ufo.pdb` |
| base_address | `0x00010000` |
| image_size | `0x0028FEC0` (2,685,984) |
| **entry_point** | **`0x000B27BB`** |
| kernel_thunk_addr | `0x00225A20` |
| TLS | index_addr `0x00270948`, zero_fill 144 |
| kernel imports | 107 |
| libraries | XAPILIB, XBOXKRNL, LIBCMT, XMV, D3D8, XGRAPHC, DSOUND (all 1.0.5849) |

Codename for the project was **ufo**. Useful when grepping strings.

28 sections. The ones that matter: `.text` `0x00011000` / 1.7 MB, `.rdata`
`0x00225A20`, `.data` `0x002441A0` (raw 92 KB, rest is BSS), then XDK library
sections `XMV`, `D3D`, `XGRPH`, `DSOUND`, `XPP`, `DOLBY`, a large **Bink** block
(~20 sections, matches `game_files/movies/*.bik`), and non-executable
`$$XTIMAGE` / `$$XSIMAGE` segment images.

---

## Setup

```bash
cd /var/home/paul/Projects/agents/dah/my_xbox_game

# Pipeline venv — system python is 3.15 and has no capstone wheel.
uv venv --python 3.12 .venv
uv pip install -p .venv/bin/python capstone

# Ghidra + JDK
brew install ghidra          # pulls openjdk@25
```

Every pipeline command below runs **from inside `third_party/xboxrecomp/`** (that
is where `tools/` lives). Set this once per shell and use `$PY` — upstream writes
`py -3`, which is the Windows launcher, and the system `python3` is 3.15 with no
capstone wheel:

```bash
PY=../../.venv/bin/python
```

---

## Step 1 — Extract the XBE

Already done before this log started. `my_xbox_game/game_files/` holds
`default.xbe` (2.5 MB), `movies/` (Bink `.bik` + `.pmv`) and `blocks/`.

## Step 2 — Parse the XBE

```bash
cd third_party/xboxrecomp
"$PY" -m tools.xbe_parser ../../game_files/default.xbe \
    --json ../../game_files/dah_analysis.json
```

Produces the table above. **Step 3 auto-detects this file** — it must sit next to
the XBE and be named `*_analysis.json`.

Note: the entry point `0x000B27BB` is unaligned (odd address). Upstream's own
example is `0x001D2807`, same shape, so this is normal for this parser.

## Step 3 — Disassemble

```bash
"$PY" -m tools.disasm ../../game_files/default.xbe --text-only -v
```

31.9 s. Output in `tools/disasm/output/`: `functions.json`, `xrefs.json`,
`labels.json`, `strings.json`, `summary.json`, `asm/text.asm`.

| metric | value |
|---|---|
| instructions | 603,447 |
| functions | **11,739** |
| xrefs | 91,246 (29,199 call / 35,655 cond_jump / 7,332 jump / 19k data) |
| labels / strings | 13,608 / 1,762 |
| kernel calls | 238 across the 107 imports |

Detection breakdown: 5,832 call-target, 3,863 cc-boundary, 902 prologue,
712 tail-jump alias — i.e. mostly cross-reference driven, which is what an
optimized MSVC build gives you. The Bink codec sections yield 0 functions;
they are hand-written asm reached through Bink's own dispatch.

## Step 4 — Identify library functions

```bash
"$PY" -m tools.func_id ../../game_files/default.xbe -v
```

1.3 s → `tools/func_id/output/identified_functions.json`.

| | count |
|---|---|
| total functions | **14,031** (+2,292 vtable thunks func_id discovered) |
| Game (classified) | 6,770 (48.3%), of which 4,106 vtable methods |
| Unknown | 7,252 (51.7%) |
| CRT/MSVC | **9** |
| RenderWare | 0 |

Reads:

- **RenderWare 0 is correct.** DAH is Pandemic's in-house engine, not RW.
  `rw_modules.json` is legitimately empty. Ignore that column for this title.
- **CRT 9 is too low.** Only math helpers (`_allmul`, `_alldiv`, `_allshr`,
  `_aullshr`, `_ftol`, `_ftol2`, `fmod`) plus `memmove`, `strcmp`. No
  malloc/free/memcpy/strlen/printf. func_id's CRT signature DB does not match
  this XDK 5849 LIBCMT build. Unidentified CRT gets recompiled as game code —
  correct but slow. Known gap, not a blocker.
- **51.7% unknown** is the real work item.

## Step 4.5 — Recover calling conventions

```bash
"$PY" -m tools.abi_analysis ../../game_files/default.xbe -v
```

→ `tools/abi_analysis/output/abi_functions.json`, 11,739 entries.

| field | distribution |
|---|---|
| calling_convention | cdecl 8,765 · thiscall 2,974 |
| return_hint | int_or_void 11,304 · float_sse 224 · int_zero 211 |
| frame_type | fpo_leaf 10,730 · standard_frame 1,009 |
| estimated_params | 0→6,023 · 1→3,300 · 2→1,265 · 3→584 · 4→355 … max 18 |
| confidence | min 0.50 · mean 0.64 · max 0.90 · ≥0.8: 1,974 |

Three things to remember:

1. **The 2,292 vtable thunks have no ABI data.** abi_analysis iterates the
   disasm function list (11,739), not func_id's merged list (14,031). Step 5
   will recompile those thunks with no convention info. Fix before or during
   Step 5 if it bites.
2. **43% got the low-confidence default** (5,023 at exactly 0.50: cdecl, 0
   params). A real thiscall compiled as cdecl means ECX garbage — expect these
   to surface as crashes in Step 8.
3. **91% fpo_leaf** — no frame pointer. The runtime stack walker cannot rely on
   EBP chains, which matters for the ICALL trace.

## RTTI — negative result

```bash
"$PY" -m tools.rtti ../../game_files/default.xbe \
    -o build/rtti/rtti.json --seeds build/rtti/seeds.json --names build/rtti/names.json -v
# -> "No MSVC RTTI in this image (C title, or RTTI disabled)."
```

Not part of `GETTING_STARTED.md` at all — it is a separate track
(`docs/technical/rtti-recovery.md`) and its `--help` says to run it **before**
`tools.disasm` with `--seed-functions`. Verified the negative independently
rather than trusting the tool:

| check | result |
|---|---|
| `.?AV` TypeDescriptor strings | 0 |
| `.?AU` strings | 0 |
| MSVC-mangled names (`?...@@`) | 0 |
| strings containing `@@` | 11, all binary garbage |

**Consequences.** No class names from RTTI, ever, for this title. func_id's 766
vtables / 12,416 virtual methods are heuristic scans with no COL/TD proof. And
because the result is empty there was nothing to seed, so Step 3 did **not**
need re-running — which matters, see the names caveat below.

---

## Step 4.6 — Ghidra naming

### Install

```bash
brew install ghidra        # Ghidra 12.2 (2026-10-22) + openjdk@25
```

`GHIDRA_HOME=/home/linuxbrew/.linuxbrew/opt/ghidra/libexec`
`JAVA_HOME=/home/linuxbrew/.linuxbrew/opt/openjdk@25/libexec`

### Ghidra 12.2 dropped Jython — upstream's script does not run

Two blockers in `tools/ghidra_naming/run_ghidra.sh`:

1. It invokes `support/analyzeHeadless.**bat**` (Windows batch) and `py -3`.
2. Its post-script `ExportXbeNames.py` is `@runtime Jython`, and **Ghidra 12.2
   ships no Jython**. Fails with
   `Ghidra was not started with PyGhidra. Python is not available`.

Fix, in order:

```bash
# PyGhidra, from the wheel bundled in the Ghidra tree (no network needed)
uv pip install -p ../my_xbox_game/.venv/bin/python \
    --find-links $GHIDRA_HOME/Ghidra/Features/PyGhidra/pypkg/dist pyghidra
```

Then local copies of the Ghidra scripts in `scripts/ghidra_scripts/` (the toolkit
clone stays untouched):

- `ExportXbeNames.py` — copy with `@runtime Jython` → `@runtime PyGhidra`
- `SetAnalysisOptions.java` — copy, later extended (see 4.6b)

And two runners:

| script | what it does |
|---|---|
| `scripts/run_ghidra_linux.sh` | POSIX `analyzeHeadless`: build flat image + import + analyze |
| `scripts/run_ghidra_export.sh` | `pyghidraRun -H` + `-process -noanalysis`: re-open and export only |

Why two: analysis runs fine under plain `analyzeHeadless`, but the `.py` export
script needs the PyGhidra runtime, which only `pyghidraRun -H` boots. Analysis
is cached in the Ghidra project, so re-export is seconds.

### Flat-image pass

Ghidra has no XBE loader built in, so upstream flattens the XBE to a raw image
at base `0x10000` (`extract_for_ghidra.py`) and imports it as
`x86:LE:32:default` / cspec `windows`. ~2.5 min.

```bash
"$PY" tools/ghidra_naming/extract_for_ghidra.py \
    ../../game_files/default.xbe --out-dir tools/ghidra_naming/work
../../scripts/run_ghidra_linux.sh    # import + analyze
../../scripts/run_ghidra_export.sh   # export under PyGhidra
```

Export: 8,981 functions, 58,584 symbols.

```bash
"$PY" tools/ghidra_naming/merge_names.py            # dry run
"$PY" tools/ghidra_naming/merge_names.py --apply    # writes .bak
```

→ **166 names applied** (267 meaningful found, 166 matched a function `start`).
Mostly MSVC CRT: `vsnprintf`, `snprintf`, `sprintf`, `strrchr`, `strncpy`,
`stricmp`, `wcs*`, `memmove`, `atexit`, `onexit`, `copysign`, `isnan`,
`fpclass`, `_allmul`, `_alldiv`, `__SEH_prolog`, `__SEH_epilog`,
`global_unwind2`, `abnormal_termination`.

### Four analyzers were silently skipped

`SetAnalysisOptions.java` prints `analyzer not present (skipped)` for:
**Library Identification**, **Demangler Microsoft**, **Windows x86 PE RTTI
Analyzer**, **Windows x86 PE Exception Handling**.

Measured, not guessed: a probe (`ProbeAnalyzers.py` via
`scripts/run_ghidra_probe.sh`) shows 119 analyzers offered for
`x86:LE:32:default` / cspec `windows` / format **Raw Binary**, and none of the
four are in that set.

- The two **PE** analyzers exist in 12.2 but are PE-format-gated — they read the
  RTTI0/RTTI1 and exception entries out of the PE optional header. An XBE has
  no PE header, so they would find nothing even if offered. Not a real loss.
- **Demangler Microsoft** exists in `MicrosoftDemangler.jar` but is not offered;
  the `MicrosoftCodeAnalyzer` classes live in a `prototype` package. Not pinned
  down further.
- **Library Identification** has no analyzer registering that name in 12.2.
  Function ID already does that job.

Note on merge_names' `rtti` bucket: it is **namespace-based**, not RTTI-derived
(`merge_names.py` classifies anything with a namespace as `rtti`). Do not read
it as evidence of RTTI — we proved there is none.

## Step 4.6b — ghidra-xbe + XbSymbolDatabase

[XboxDev/ghidra-xbe](https://github.com/XboxDev/ghidra-xbe) is an XBE loader
extension that **integrates XbSymbolDatabase** (bundled as
`os/linux_x86_64/XbSymbolDatabaseCLI`), so one install covers both. Latest
release `build-202610161023` is built for **Ghidra 12.1.4**; it loads on 12.2
without complaint.

```bash
# Installed into the brew-managed tree. NOTE: `brew upgrade ghidra` wipes this.
curl -L -o /var/tmp/ghidra-xbe.zip \
  https://github.com/XboxDev/ghidra-xbe/releases/download/build-202610161023/ghidra_12.1.4_PUBLIC_20261016_ghidra-xbe.zip
unzip -q -o /var/tmp/ghidra-xbe.zip \
  -d /home/linuxbrew/.linuxbrew/Cellar/ghidra/12.2/libexec/Ghidra/Extensions/
```

Two gotchas found while wiring this up:

- `-loader xbeloader.XbeLoader` and `-loader "Xbox Executable Format (XBE)"` are
  both rejected as `Invalid loader name`. **Omit `-loader`** — auto-detection
  picks `Xbox Executable Format (XBE)` correctly, and reports
  `Using Language/Compiler: x86:LE:32:default:windows`.
- `-cspec windows` without `-processor` aborts with
  `Compiler spec specified without specifying language`. The XBE loader picks the
  cspec itself, so drop the flag.

`SetAnalysisOptions.java` (local copy) was extended to enable the two analyzers
the extension adds:

```java
enable(opts, "Xbox Symbol Database Analyzer");
enable(opts, "Xbox XTLID Symbol ID Analyzer");
```

Runner: `scripts/run_ghidra_xbe.sh` — imports the real `default.xbe` into a separate
project (`work_xbe/`, project `dah_xbe`), analyzes, exports to
`tools/ghidra_naming/export_xbe/`. ~165 s.

Result: **814 meaningful names, 409 matching function starts** — up from
267/166. `Xbox Symbol Database Analyzer` ran 1.088 s; `Xbox XTLID Symbol ID
Analyzer` 0.000 s (no XTLID match for this title).

```bash
"$PY" tools/ghidra_naming/merge_names.py \
    --export-dir tools/ghidra_naming/export_xbe \
    --out tools/ghidra_naming/ghidra_names_xbe.json --apply
```

→ **243 more names applied, 409 total.** Breakdown of named functions now:
XDK D3D/DirectSound 181, XDK/kernel 36, CRT/other 192.

This is the payoff the flat-image pass could not deliver — XDK internals:
`D3DDevice*` (93), `CDirectSound*`/`IDirectSound*` (114), `D3DRS*` (23),
`CDevice_*`, `CMcpxBuffer`/`CMcpxStream`/`CMcpxVoice`, `Av*`, `Ke*`, `Nt*`,
`XMountUtilityDrive`, `XLaunchNewImageA`, `XcSHAUpdate`.

---

## `merge_names.py` — how it works

`third_party/xboxrecomp/tools/ghidra_naming/merge_names.py` is the bridge
between Ghidra (or IDA — `tools/ida_naming` writes the same two files) and the
recompiler. Worth understanding, because its name-mangling rules explain why
half our names look odd.

**Inputs** — one of:

- `--export-dir DIR` (default `tools/ghidra_naming/export`) containing
  `functions.json` + `symbols.json` as written by `ExportXbeNames.py`. Buckets
  are derived from the symbol metadata.
- `--names-json FILE` — a prebuilt `{addr: name}` map, which **skips the export
  entirely**. This is the fast path and the one that works from a fresh clone.
  Caveat: the map carries no source metadata, so every name reports as
  `symbol` and the bucket counts become meaningless.

**Output** — `--out` (default `tools/ghidra_naming/ghidra_names.json`), a
`{ "0x00352560": "name" }` map. With `--apply` it additionally writes
`tools/disasm/output/functions.json` in place, setting `name` on entries whose
`start` matches. It writes `functions.json.bak` first but **will not overwrite
an existing `.bak`** — the backup stays the original pre-naming file.

Without `--apply` it is a pure dry run and prints how many addresses would
match. Always run it that way first.

**What gets dropped.** Ghidra's auto-generated placeholders never make it into
the map: `FUN_*`, `LAB_*`, `DAT_*`, `SUB_*`, `UNK_*`, `EXT_*`, `OFF_*`,
`thunk_FUN_*`, `switchD_*`, `caseD_*`, `j_*`, plus empty and purely-numeric
names. That is why 59,271 exported symbols collapse to 814 names.

**Why names look like `memmove_00139DE0`.** Every name is sanitised to a valid C
identifier, then two collision rules apply, both of which append `_<addr>`:

1. the name collides with another name in the map, or
2. the name is in `RESERVED` = C keywords **plus a large C/CRT/POSIX stdlib
   list** (`memcpy`, `strcmp`, `vsnprintf`, `_ftol2`, `_allmul`, `isnan`, the
   whole `wcs*`/`wmem*` family, …).

Rule 2 is deliberate and important: the generated C already gets those
declarations from `<string.h>`/`<math.h>`, so importing a bare `strcmp` would
clash with the host header. **So `memmove_00139DE0` is not a failed match — it
is a correct match, namespaced.** Do not "fix" these by stripping the suffix.

**Bucket priority** when the same address has several candidates:
`fidb/library` > `demangled` > `rtti` > `symbol`. Remember the `rtti` bucket is
**namespace-based, not RTTI-derived** — this title has no RTTI at all.

### Committed name maps

Both maps are committed under `analysis/` so the naming survives a fresh clone:

| file | names | from |
|---|---|---|
| `analysis/ghidra_names_flat.json` | 267 | flat raw-image Ghidra pass |
| `analysis/ghidra_names_xbe.json` | 814 | ghidra-xbe + XbSymbolDatabase pass |

To rebuild `functions.json` naming after a fresh clone, or after Step 3 wiped
it, no Ghidra needed:

```bash
cd third_party/xboxrecomp
"$PY" tools/ghidra_naming/merge_names.py \
    --names-json ../../analysis/ghidra_names_flat.json --apply
"$PY" tools/ghidra_naming/merge_names.py \
    --names-json ../../analysis/ghidra_names_xbe.json --apply
```

Flat first, xbe second, so the richer pass wins on overlap. The second call
reports **409 / 814** matching function starts — that is the expected state.

## Things that will bite you

1. **Re-running Step 3 wipes all names.** `tools.disasm` rewrites
   `functions.json` from scratch. Re-apply from the committed maps in `analysis/`
(see the `merge_names.py` section) — no Ghidra needed, and it takes seconds.
2. **Never use system `python3`** (3.15) for the pipeline — no capstone wheel.
3. **`brew upgrade ghidra` removes the ghidra-xbe extension** (it lives under
   `Cellar/`). Re-unzip it after any Ghidra upgrade.
4. **The toolkit is a submodule pinned at `37b61d5`** and its tree is unmodified
   — all our adaptations live under `my_xbox_game/scripts/`.
5. **abi_analysis misses the vtable thunks** (see Step 4.5 note 1).

## Files in the project

| path (relative to `my_xbox_game/`) | what |
|---|---|
| `.venv/` | pipeline venv: capstone, PyGhidra |
| `analysis/ghidra_names_flat.json` | committed name map, flat-image pass (267) |
| `analysis/ghidra_names_xbe.json` | committed name map, ghidra-xbe + XbSD pass (814) |
| `scripts/run_ghidra_linux.sh` | Ghidra import + analyze (flat image) |
| `scripts/run_ghidra_export.sh` | PyGhidra export pass (flat image project) |
| `scripts/run_ghidra_xbe.sh` | ghidra-xbe import + analyze + export |
| `scripts/run_ghidra_probe.sh` | read-only probes (analyzers, loaders) |
| `scripts/ghidra_scripts/` | PyGhidra `ExportXbeNames.py`, extended `SetAnalysisOptions.java`, `ProbeAnalyzers.py`, `ProbeLoaders.py` |
| `my_xbox_game/game_files/dah_analysis.json` | Step 2 output |
| `../third_party/xboxrecomp/tools/ghidra_naming/{work,work_xbe,export,export_xbe}/` | Ghidra projects + exports (gitignored inside the submodule) |
| `../third_party/xboxrecomp/tools/disasm/output/functions.json` | carries the 409 applied names (`.bak` = pre-naming) |

## Not done / open

- **Step 5 recompile** — `tools.recomp --all --split 250 --gen-dir ../my_xbox_game/...`
- **Step 6+** — game project config (`xbox_memory_layout.h` with the values
  above), build, boot, debug.
- **CRT identification** — 9 is too low; IDA + FLIRT (`tools/ida_naming`) is the
  lever if a license is available.
- **`xbox.h` types** — ghidra-xbe's README points at
  [mborgerson/xbox-includes](https://github.com/mborgerson/xbox-includes);
  *Parse C Source* + *Apply Function Datatypes* would add XDK prototypes and
  types. Not tried yet.
- **No static symbol source for game code.** RTTI is absent, XbSD only names
  library code. The 7,252 unknowns will have to come from strings, the
  `game_render`/`game_audio`/`game_ui` buckets, and runtime traces in Step 8.
