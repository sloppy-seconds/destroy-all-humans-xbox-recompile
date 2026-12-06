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

## Build environment (Bazzite / Fedora 45)

Immutable base, so packages are layered with `rpm-ostree` and each batch costs a
reboot. Current layered set relevant to this project:

```
libepoxy-devel openssl-devel libglvnd-devel libX*-devel alsa-lib-devel
binutils-devel cmake clang ninja-build ccache lld          (pre-existing)
mold strace ltrace valgrind                                (added for this)
```

**SDL2 does not exist on Fedora 45.** `SDL2-devel` was dropped from the repos, so
upstream's `tools/linux/install_deps.sh` package list cannot be satisfied as
written. The replacement is `sdl2-compat-devel` (SDL2 API on SDL3), but that and
`SDL3-devel` both require `pkgconfig(glu)` → `mesa-libGLU-devel`, which Bazzite
filters out to protect the NVIDIA stack:

```
package sdl2-compat-devel-2.32.74-1.fc45.x86_64 requires pkgconfig(glu),
  but none of the providers can be installed
package mesa-libGLU-devel-9.0.3-9.fc45.x86_64 is filtered out by exclude filtering
```

The exclusion is baked into the image — it is not in `dnf.conf`, the repo files,
or `rpm-ostreed.conf`. Do not try to override it.

**Resolution: use the linuxbrew sdl2-compat.** It is already installed
(`sdl2-compat 2.32.74` + `sdl3 3.4.20`) and ships a CMake package config, so the
toolkit's `find_package(SDL2 REQUIRED)` resolves with one extra flag:

```bash
export PKG_CONFIG_PATH="$(brew --prefix)/lib/pkgconfig:$PKG_CONFIG_PATH"
cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
```

`PKG_CONFIG_PATH` is only needed for `pkg_check_modules(EPOXY epoxy)` if you
also want brew's epoxy; the **system** `libepoxy-devel` already satisfies it, so
in practice only `CMAKE_PREFIX_PATH` is required.

sdl2-compat `dlopen`s `libSDL3.so.0` at runtime, so `ldd` on `libSDL2-2.0.so`
shows no SDL3 dependency. That is normal, not a broken link.

**Since 2026-12-06, SDL3 and glslang are bundled and linked statically**
(`DAH_BUNDLED_DEPS`, default ON, `cmake/dah_bundled_deps.cmake`). Pinned tarballs
(SDL3 3.4.22, glslang 16.7.0), SHA-256 checked, built at -O2. `ldd build/dah_recomp`
now lists only libc, libm, libstdc++ and libgcc_s, with no RUNPATH. Notes:
- The binary no longer links SDL2 at all (it hasn't since the SDL3 window), so the
  sdl2-compat workaround above matters only to `-DDAH_BUNDLED_DEPS=OFF`.
- `CMAKE_PREFIX_PATH="$(brew --prefix)"` is still needed: CMake adds it to
  pkg-config's search, and that's where SDL finds the headers for its Wayland,
  X11, PipeWire and PulseAudio back ends (loaded with dlopen at run time, so not
  link dependencies). `brew install libxkbcommon pipewire` was added for this;
  without them SDL silently builds without Wayland and PipeWire.
- OpenSSL is answered by `cmake/shims/FindOpenSSL.cmake` (an empty target): the
  toolkit's kernel links it but uses software SHA-1/HMAC/RC4 and calls no
  OpenSSL symbol.
- No static libstdc++ on this image (`libstdc++-static` isn't layered), so the C++
  runtime stays dynamic; CMake prints a status line saying so.
- libdecor is off (as in Homebrew's SDL3): Wayland windows on GNOME get no title
  bar. KDE is unaffected.
- The macOS plan that this prepares for: `docs/macos-build-plan.md`.

Everything else the toolkit requires is system-side and already present:
`find_package(OpenSSL)` → openssl-devel 4.0.3, `pkg_check_modules(EPOXY)` →
libepoxy-devel 1.5.10, `find_package(Threads)` → always, GL headers →
libglvnd-devel. **ffmpeg is not required** despite being in upstream's list — no
`find_package`/`pkg_check_modules` in the build looks for it.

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

## Step 7/8 — build, first boot, and the current hang

### What it took to build on Linux

The template `main.c` is Windows-only. To compile on a POSIX host it needed:
`#define _GNU_SOURCE` (C11 mode hides `dladdr` and `REG_RIP`); guarded
`windows.h`/`dbghelp.h`; `dladdr()` in place of `SymFromAddr`; a `sigaction`
handler calling the toolkit's `xbox_PosixMmioFault` (the documented POSIX twin
of `xbox_VehMmioFault`); a `main()` that does not call
`WinMain(GetModuleHandle(...))`; the missing `recomp_types.h` include; and
`src/recomp/gen` on the include path.

### Symbol shadowing: the class of bug that cost the most time

A `/MT` title links the CRT statically, so the recompiler lifts CRT internals
under their bare names. On Windows they are `_close`, `_read`, ... and nothing
collides. On a POSIX host they are bare, and **a strong definition in the
executable silently wins over the shared libc** -- no linker diagnostic, because
shared-library symbols never conflict with executable definitions. `close`,
`read`, `write`, `lseek`, `fsopen`, `tzset`, `isatty` were all shadowed. The
first symptom was a backtrace that looked like a memory-layout bug:

    #4 sub_00142DA3  #5 close  #6 xbox_path_init  #7 WinMain

Fixed by `scripts/rename_libc_collisions.py`, which derives the reserved set
from the host's own libc (`nm -D`, version suffix stripped) and renames the
guest side to the `name_<ADDR>` convention `merge_names.py` already uses. The
guest does not own the host's C namespace; renaming the *host* stub would be the
wrong direction, and making it `weak` is worse -- the lifted function takes no
host arguments and reads guest registers.

Same class, in the toolkit: its POSIX `XInputGetState` stub collided with the
title's lifted XDK `XInputGetState` at `0x002216B5`. Renamed to
`host_XInputGetState` in `src/platform/win32_compat.{c,h}`.

### ICALL feedback loop

Wired: `RECOMP_ICALL_FEEDBACK` + `RECOMP_ICALL_FEEDBACK_PATH` in
`add_compile_definitions` (before `add_subdirectory`, so it reaches both the
toolkit and the generated code -- the observe lives in the ICALL macros in
`recomp_types.h`), `RECOMP_ICALL_FEEDBACK_INIT()` before the entry point, and
`RECOMP_ICALL_FEEDBACK_DUMP()` in both crash handlers **and** a `SIGTERM`/`SIGINT`
handler. The signal handler is not optional: the watchdog prints and then leaves
the process running, and `atexit` does not run for a signal-killed process --
which is exactly the hang case. First merge: 134 targets, all already known
function starts, so seeding buys nothing yet.

### gdb disables ASLR, and this toolkit notices

**Always `set disable-randomization off` before debugging this runtime.** gdb
turns off randomization by default, which changes where the toolkit maps guest
memory; under a plain gdb the offset came out as `0x800002410000` -- a
*guest-shaped* address, not a real mmap address -- and the title died with a null
derivative deref inside XAPI's `INIT`-section scan that does not happen when run
normally. Two different failure modes from the same binary, and the debugger was
the difference. Attaching (`gdb -p`) is safe; `gdb --args run` is not.

### The current hang, localized

Not a crash: the main thread spins in `Direct3D_CreateDevice`:

```nCDevice_KickOff();
while ((*(esi+0x1C20))[0x44] ^ *(esi+0x24)) & 0xFFFFFFF)
    sub_001DEFC0();   /* 400-iteration delay loop */
```

`+0x44` is `NV_USER_DMA_GET`, `+0x40` is `DMA_PUT`: the title submits a pushbuffer
and waits for the GPU's GET to catch up. The toolkit already implements exactly
this acknowledgement for Halo (`NV2A_USER_DMA_PUT/GET` at aperture offset
`0x800040`/`0x800044`, applied from `nv2a_ack_thread`), but `RECOMP_PB_EXEC=1`
changes nothing because **`DMA_PUT` never moves** -- the title is not writing the
Halo location.

Because of that, the reason is upstream: `[dev+0x1C20]` holds **`1`** instead of
the channel USER-area base (Halo's equivalent, `[dev+0x2304]`, is `0xFD800000`).
With the base at `1`, the title's `DMA_PUT` writes land at guest `0x41`, so the
acked aperture never sees them. One bad value explains both symptoms.

Caught red-handed with a hardware watchpoint on the guest address (with
randomization left alone):

    watch *(unsigned int *)((char *)g_xbox_mem_offset + 0x001EA590) if ... == 1

The writer is `D3D_EnumAdapterModes`, and the value it stores is **guest `ecx`**
(the disassembly reads `mov %fs:(-0x601C8),%eax` -- and `&g_eax - $fs_base`
== `-0x601C4`, so `-0x601C8` is the `__thread` variable `g_ecx`). So this is the
guest's own `mov [esi+1C20h], ecx`, and `ecx` was `1`. Not a TLS or memory-model
defect.

**Open:** where in `D3D_EnumAdapterModes` does `ecx` become `1`? A stub returning
`TRUE` where a pointer is expected is the usual cause, and the toolkit's own
comment on the Halo ack is a warning about exactly this shape -- it records that
the ack was once removed because the field read garbage, which turned out to be
a downstream symptom of an ordinal with no `stdcall_args_for_ordinal()` entry
walking `esp` wrong.

## Step 9 — `Direct3D_CreateDevice` fails with `E_FAIL`: the console EEPROM

The hang moved. `D3D_BlockOnTime` now returns (the back-end write semaphore at
`0x8080C000` reads the released value), and execution reaches
`Direct3D_CreateDevice` at `0x001D8070`. That call returned `0x80004005`
(`E_FAIL`) and the game stopped there.

Working inwards from the failure, `sub_001DE940` has three `jl` exits. The first
two succeed; `sub_001DDD39` is the one that fails. It is a display-mode lookup
over the 12-byte record table at `0x001E6A7C`, where each record's target field
encodes `(height << 16) | width` — 640x480, 720x480, 640x240, 1920x540,
1920x1080. The caller asked for **0 x 0**, which nothing in that table can match.

The zeros came from the game's own engine object at `0x0027D620`: `[eng+0x228]`
(Width) and `[eng+0x22c]` (Height) were never written. `sub_000E06F0` builds the
present parameters from those two fields at `0x000E0847` and calls
`Direct3D_CreateDevice` at `0x000E08B6`, so a zero width is not a cosmetic
problem — it is what kills device creation.

Nothing in the recompiled guest wrote those fields, and finding the writer needed
a watchpoint on a guest address, which the recompiler cannot do: `gdb` attaching
to `dah_recomp` hangs, and the generated code is not git-tracked, so probe sweeps
have to be hand-reverted.

### Driving xemu instead

xemu (flatpak `app.xemu.xemu`, QEMU 10.2) runs the same disc and accepts QEMU
arguments, which turns it into a debugger for the real game:

    flatpak run app.xemu.xemu -S -gdb tcp::1234 -monitor tcp::4444,server,nowait

- `-S` starts the machine frozen, so `gdb` can set breakpoints before the title
  runs. Without it the stub does not halt on attach and `continue` fails with
  "Cannot execute this command while the target is running".
- xemu already creates an empty `ide0-cd1`, so a second `-drive index=1` on the
  command line is rejected. Mount the disc through the monitor instead:
  `change ide0-cd1 "<path>.iso"` (works while `paused (prelaunch)`).
- `WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=/run/user/1000` is enough to get a
  GL context in a headless agent shell.

The disc build and the recompiled XBE share addresses — `0x001D8070` reads
`a1 1c b1 1e 00 85 c0 75`, byte for byte the disassembly of
`Direct3D_CreateDevice` — so guest addresses are portable between the two.

A hardware watchpoint on `0x0027D848` (`eng+0x228`) caught the writer:

    0xe07e5: movl $0x280,0x228(%esi)     ; 640
    0xe07f5: mov    %eax,0x22c(%esi)      ; 480

Reached from `0x000E076B`, gated on the return value of `sub_00142EB9`:
`1`, `2` or `3` takes the 640x480 path, anything else jumps to `0xE0847` and
leaves both fields at zero. On xemu the game got **1**.

`sub_00142EB9` is a wrapper for `ExQueryNonVolatileSetting(0x103, ...)` returning
byte 1 of the buffer. `0x103` is the config-block-1 id for the **AvRegion**,
which the toolkit did not implement — the index fell through to the default arm
and returned four zero bytes.

    xemu, at 0x142ED8:  Type = 4, Value = 00 01 40 00   -> byte 1 = 1
    ours, default arm:  Value = 00 00 00 00             -> byte 1 = 0

Fixed in the toolkit (`fix/xc1-av-region`, `c5487fb`): answer `XC1_AV_REGION`
with `0x00400100`, the value a retail NTSC console reports.

**Result:** `Direct3D_CreateDevice` succeeds. `D3D_g_pDevice = 0x001E8970`, the
back-end semaphore is published, `KeConnectInterrupt` connects the NV2A handler
at `0x001E0CC0`, and the 640x480 double buffer is allocated at `0x80A10000`
(2400 KB, pitch 2560). The title now runs past device creation and stays alive
for the whole observation window instead of failing.

**Open:** nothing is drawn yet — `[PB] 0 pushbuffer calls followed`, `draws 0`,
and 229 unhandled methods across 140 distinct ids. Separately, caller `0x000B43B2`
asks the contiguous arena for 32 MB, then 16 MB, then an implausible
4292870144 bytes; the arena is at 56 MB of 64 MB, so those are refused. The game
survives all of it, so they are still not the blocker.

*(This last sentence was wrong — see Step 10. The refusals were the blocker, and
the implausible size was a symptom rather than a curiosity.)*

## Step 10 — the DirectSound spin: contiguous frees were not reclaiming

After device creation the title stopped making progress with a guest thread at
99.9% CPU. `RECOMP_TRACE_PROFILE` could not localise it: it counts calls, and a
function entered once that then loops for a minute is invisible to a call
counter. So `src/main.c` gained `RECOMP_SELF_PROFILE=<ms>`, an `ITIMER_PROF`
sampler that names the guest function owning the host PC — the generated
functions are named after the guest address they were translated from.

Two traps on the way, both worth knowing about:

- `dladdr()` from a signal handler deadlocks on the dynamic loader's lock. The
  symbol table is now built once at startup from this executable's own ELF
  symtab, so the report is async-signal-safe.
- `dladdr()` resolves through `.dynsym`, and the generated functions are only in
  `.symtab`, so every guest block came back unsymbolicated. `-Wl,--export-dynamic`
  fixes this for the sampler and for the crash handler, which had the same blind
  spot.

The sampler named `sub_001F05CF` at 62% — inside `IDirectSound_DownloadEffectsImage`.

**A warning about how not to probe.** The first probe placed on that function sat
at a label *before* the instruction that loaded the register of interest, so it
printed a stale value and produced a confident, wrong diagnosis: a `rep movsd`
copying 0xFEDE12B8 dwords into a null destination, about 16 GB, apparently
spinning forever. Placed correctly, the same site reads

```
bytes=296 dwords=74 esi=00004740 edi=807980B4
```

a 296-byte copy into a valid buffer. The copy was never the problem. A probe
prints what the register holds where it is placed, which is not necessarily what
the instruction about to run will use.

The actual spin is a guest busy-wait, and it is the intended behaviour of the
code:

```
0x001F0729  pop eax              ; eax = 3
0x001F072C  add ebx, 0x810
0x001F0734  mov [ebx], eax       ; write 3 to the APU mailbox
0x001F0736  cmp [ebx], 0         ; spin until the APU clears it
0x001F0739  jne 0x1f0736
```

The title posts a command and waits for the APU to consume it. Nothing on our
side ever writes that location, so it spins at full core speed indefinitely.

**Why the mailbox is where it is.** `ebx` is loaded once, from
`ebx = [[[this+8]+0x10]`, and the probe at the function entry reads

```
[CHAIN] this=00000000 [this+8]=00000003 [[this+8]+10]=00000000 desc=00000000
```

`this` is null. The DirectSound object was never created, so every dereference
walks off address zero, the mailbox lands at `0x810`, and the title posts a
command to a mailbox that belongs to nothing and waits for an APU that was never
asked.

**Why they were null.** `0x000B4383` is a thin wrapper over
`MmAllocateContiguousMemoryEx`, and its caller `sub_000D80B0` is a binary search
for the largest contiguous block: allocate `base + probe`, **free it**, double;
on refusal halve and add. Logging the frees as well as the allocations
(`RECOMP_CONTIG_CALLERS`) showed the frees being *accepted* and nothing coming
back — `xbox_ContiguousFree` returns "I own this" without releasing pages unless
`RECOMP_HEAP_RECLAIM` is set, which the toolkit leaves opt-in because real
reclaim moves every later allocation address in every title that frees.

So the probe measured an arena it was filling, concluded 16 MB was the largest
block available, and every allocation after it failed — including DirectSound's.
The `4292870144` request was the title's own arithmetic going negative after
those refusals (`0xFFE00000`), not a separate mystery.

**Fix:** `src/main.c` defaults `RECOMP_HEAP_RECLAIM` on for this title, with
`RECOMP_HEAP_RECLAIM=0` to compare. The probe now settles on 49 MB, the title
claims a 30 MB pool plus its frame buffers, and the arena is no longer the
blocker.

**Result:** a real fix, but not the one it was mistaken for. It removes a
 genuine wall — without it the arena probe under-reports and later allocations
 fail. It does **not** remove the spin, because the spin was never caused by
 failed allocations; see the correction above.

**Open:** the DirectSound object is null at `DownloadEffectsImage`, so the title
posts its APU command to a mailbox at `0x810` and waits for an APU that was
never created. Step 11 finds why.

## Step 11 — why the DirectSound object is null: `DSERR_NODRIVER`

Walking the null `this` upward, one level at a time with a probe per level:

| level | value |
|---|---|
| `sub_001F05CF` `this` | `0x00000000` |
| `sub_001EC953` `this` | `0x00000004` |
| `sub_001ECAD4` arg0 | `0x00000000` |
| `DirectSoundCreate(NULL, &obj, NULL)` | returns `0x88780078`, leaves `*ppDS = 0` |

`0x88780078` is `DSERR_NODRIVER`. The game calls `DirectSoundCreate` once, it
fails, the out-pointer is never written, and every later dereference of the
object walks off address zero — which is how the APU mailbox ended up at `0x810`.

`DirectSoundCreate` only writes `*ppDS` when its worker returns `>= 0`, and the
worker fails in `sub_001F6C4E`, which is the AC'97 codec handshake:

```
0x001F6C4E  mov  eax, [0xFEC0012C]      ; AC97 command register
            or   eax, 2 ; write back   ; request codec access
            ...
0x001F6C8C  test dword [0xFEC00130], 0x100   ; codec ready?
0x001F6C92  je   poll                        ; up to 1000 tries,
                                             ; KeStallExecutionProcessor(20)
0x001F6C96  xor  ebx, ebx                    ; timed out -> 0 -> DSERR_NODRIVER
```

The MCPX aperture reads as zeroes, so bit 8 of `0xFEC00130` never appears, the
poll runs its thousand iterations and reports no driver.

**The toolkit already knows this.** `xbox_memory_layout.c` sets that bit under
`RECOMP_AC97_READY` and explains the trade-off at length: reporting the codec is
the correct answer, but DirectSound then "hands the audio DSP a command block in
RAM and spins until the DSP clears it, and there is no DSP here". That is
precisely the `0x810` mailbox spin found in Step 10, arrived at independently.
The default stays the failing path because it gets further.

So the missing piece has a name: **the APU command-block handshake**. Until
something answers it, enabling the codec trades a hang for the next problem.

**With `RECOMP_AC97_READY=1`** the title now segfaults in the XAPI worker
(`sub_000B3CA1`) a little after heap block 8, instead of spinning in audio init.
That is further along, not a regression, and it is the next thing to look at.

Two tooling notes:

- **Do not debug this binary under `gdb`.** The contiguous window is requested at
  a fixed native address; under gdb that mmap fails with `ENOMEM` and the run
  dies on an unmapped arena, which looks like a real bug and is not. Use a core
  dump or add probes.
- The `SIGSEGV` handler in `src/main.c` produced no output for this crash. Step 12
  fixes that, and the first thing it reported was the answer to this step.

## Step 12 — the crash handler was silent, and what it said once fixed

The handler was correct but fragile in three independent ways, each of which was
sufficient on its own to lose a report:

1. It called the indirect-branch dump before printing. That dump takes locks,
   and `print_guest_context` walks guest memory; with `SA_NODEFER` either one
   dying in the handler kills the report. The report now comes first.
2. `sigaltstack` is per-thread, so the alternate stack installed from `main`
   covered only `main`. A worker faulting on its own stack had nowhere to run.
   Fixed in the compat layer's thread trampoline (`alt-stack-per-thread`).
3. The MMIO dispatcher attributes a fault by address and can claim one that is
   not an MMIO access, reporting "handled" and resuming. Printing after that
   decision meant a misattributed fault produced nothing at all.

A normal run takes **zero** MMIO faults, so printing before the decision costs
nothing and the report is now unconditional.

The first thing it printed answered Step 11's next blocker:

```
[CRASH] signal 11 at RIP=0x2fbd589, fault addr=0x7F421FE01100 (access)
  Xbox regs: eax=0x00000000 ecx=0x00F7FC02 edx=0x01111214 esp=0x00F7FC2C
  Xbox regs: ebx=0x0000029B esi=0x00000000 edi=0x7FF8FFF2
  Xbox VA of fault: 0xFE801100
[CRASH] attributed to MMIO, resuming
```

`0xFE801100` is the **APU / XMA window** — the DSP. With the codec reported
ready, DirectSound proceeds to hand the DSP a command block through its
registers, which is the handshake the toolkit said does not exist. The
independent probe from Step 10 and the toolkit's own comment now agree on the
same missing component from two directions.

**Open:** answer the APU handshake. Until then `RECOMP_AC97_READY` trades the
`DownloadEffectsImage` spin for this fault, and the default path (codec absent)
still gets further.

## Step 13b — the title screen, from two fixes found after Step 13 was written

Step 13 stopped with the legal screen and two open spins. Both are closed, and
the game now reaches its **title screen** — saucer, Earth, logo, `PRESS START` —
rendering in full 3D with textures at a real frame rate.

**The audio spin was a trap race, and it is gone.** The write trap opened the
AC'97 page, emulated the store, and closed it. A store from another thread in
that window landed raw and nothing cleared the RR bit it raised, and the title's
loop reads the register exactly once — so one missed clear loses the thread for
the rest of the run. Applying the store with `pwrite()` against
`/proc/self/mem` means the page is never writable, so every store traps and none
can be missed. `sub_001F6F0C` left the profile completely, and the reported rate
went from `0.00 fps` to a real number.

**The graphics spin was the pushbuffer walk.** `sub_001DF2D0` compares the
semaphore against PGRAPH `0x400B10` and spins until the fence bits agree. The
toolkit latches that register from the kick marker — method `0x0310` on
subchannel 5, `((pb_addr * 8 | fence & 0x1F) << 2) | (wrap & 3)` — but only in
the DMA-engine walk, which `RECOMP_PB_WALK=dma` selects and the default does not
use. A probe on the unhandled-method report showed the marker arriving **1018
times** and falling through unmodelled, so `0x400B10` stayed 0 and the wait could
only end if the semaphore were a multiple of 32.

With the walk on, the latch fires, the wait disappears from the profile, and what
is left is actual rendering: `sample_tex`, `xf_rows`, `nv2a_rc_eval`, `rc_tent`.

Both are now defaulted on in `main.c`, with `RECOMP_PB_WALK=segment` and
`RECOMP_AC97_READY=0` to compare against.

**Open:** `PRESS START` needs input. The remaining rate is about 1.5 fps, which
is emulation speed rather than a stall — the profile is spread across the
rasterizer with nothing dominating.

## Step 13 — the AC'97 write trap was never armed on x86-64 Linux

Step 12 made the crash talk. It faulted on a plain store, `mov %eax,(%rdx)`, to
guest `0xFEC0012C` — the AC'97 command register, inside the codec poll of Step
11. The store is a form the MMIO decoder handles (`case 0x89`), the APU had just
serviced 145 faults through the same decoder, and yet this one came back
unclaimed.

Two separate toolkit bugs, found by printing the range check's inputs:

```
[AC97DBG] out of range: fault=0x7f0f6140012c page=0x7f0f61400000 hsize=0x0 delta=300
```

The page was exactly right — `delta=0x12C`. **`g_ac97_hsize` was zero.**

`ac97_arm_write_trap` bounds the trap with that size, and `xbox_Ac97PosixFault`
rejects anything at or past `g_ac97_page + g_ac97_hsize`. With the size still
zero, every trapped write fell outside the range, the handler answered "not
mine", and the store was reported as a crash.

The size is only set in the `mprotect` branch of the arm function, and that
branch was gated on `__aarch64__`. x86-64 Linux fell through to the Windows path
(`AddVectoredExceptionHandler` + `VirtualProtect`, both provided by the compat
layer), which succeeded and printed its own success line — so the trap looked
armed and healthy while its POSIX half was dead. The guard a few lines earlier
already exempts x86-64 Linux from "no decoder on this host", precisely because
`mmio_emulate_x86_64` is that decoder; the arm simply never followed.

Fix: gate the `mprotect` branch on `!defined(_WIN32)` rather than `__aarch64__`.

Two more were in the way behind it, both in the compat layer:

- `veh_chain` called the chained handler and then unconditionally did
  `SIG_DFL` + `raise`. A handler that returns has handled the fault — that is
  POSIX's convention for resuming — so a handler that legitimately serviced an
  MMIO access was executed and then killed anyway. This was what turned one
  unclaimed fault into a dead process instead of a recoverable one.
- `sigaltstack` is per-thread, so the alternate stack installed from `main`
  covered only `main`.

With all three fixed and `RECOMP_AC97_READY` defaulted on in `main.c`, the game
**renders**. `RECOMP_FB_DUMP` frames show the real legal/copyright screen:

```
[GPU] draws 3902 (3887 with coordinates), 1538714 indices; x 54.5..591.6  y 149.9..316.5
[GPU] 0.00 fps (367 flips)
```

where the default path managed zero draws and zero flips. Indirect-branch
feedback went from 152 resolved targets and 62 guarded-arm hits to 367 and 1988,
which is the measure of how much more of the title actually executed.

**Open:** it does not advance past the legal screen. Frames 0 and 18 are
byte-identical across 205 flips, so the loop runs and presents but the game
state is not progressing, and the reported rate is under 2 fps. Next question is
what the screen is waiting on — a timer, an APU audio callback, or input.

## Step 14 — what the legal screen is waiting on: two spins, one of them a race

`RECOMP_SELF_PROFILE` named the cost directly instead of leaving it to be
inferred. Two guest busy-waits dominate, and which one you see depends on the
configuration, because each one hides the other.

**The audio one, `sub_001F6F0C`.** Its shape is a codec transaction:

```
mov  byte ptr [eax - 0x13ffef5], 2   ; raise RR on a bus-master channel
mov  cl, byte ptr [eax - 0x13ffef5]
and  cl, 2
test cl, cl
jne  <itself>                         ; wait for the controller to drop it
```

The loop body is `test`/`jne` on a register that nothing reloads. It is not a
poll — it reads once. If that one read returns RR set, the thread is gone
forever, and nothing downstream can notice because the other threads carry on.

The emulator clears RR when it services a trapped write, and a probe on the
store showed it working: `wr guest=0xFEC0011B now=0`, the byte already back to
zero immediately after the title wrote 2. Across ~1700 calls, exactly **one**
came back `now=2` — and that one is where a worker never returned from.

The window is inherent to the design. To apply an emulated store the handler must
make the page writable, and while it is writable a store from another thread is
not trapped, so RR is left set in memory with nothing left to clear it. The
toolkit comments call this residual out and assume it cannot happen because
DirectSound's init is single-threaded; here it happens on every run, at the same
place, and `RECOMP_GUEST_LOCK=1` does not prevent it.

So this is not a tuning problem. The trap needs the guest-visible page to be
read-only *permanently*, with the handler applying stores through a second,
writable mapping of the same pages (memfd, mapped twice, one alias `PROT_READ`
for the title and one `PROT_READ|PROT_WRITE` for the emulator). Then no store is
ever invisible and there is no window to lose one in.

Also landed here, though it did not by itself move this: `ac97_clear_reset_bits`
now clears RR at the offset that was actually written, not only at the fixed
sweep of channel control bytes at `+0x0B..+0x7B`. The sweep is a guess at how
many channels exist, and every title that walks a wider table re-creates the
spin the toolkit had already hit once for a channel at `+0x60`.

**The graphics one, `sub_001DF2D0`.** Visible when the audio thread has not hung
and `RECOMP_FENCE_EMU` is off:

```
mov  edx, [esi + 0x934]        ; NV2A registers
mov  edi, [esi + 0x30]         ; the semaphore we publish at 0x8080C000
L:mov  eax, [edx + 0x400b10]   ; pushbuffer pointer register
   mov  ecx, [edi]
   shl  ecx, 2
   xor  ecx, eax
   test cl, 0x7c
   jne  L                       ; wait for the GPU to catch up
```

This is the pushbuffer fence: the title waits for the emulated GPU's pointer to
reach what it submitted. It is the same wait `D3D_BlockOnTime` had, reached from
the other side, and `RECOMP_FENCE_EMU=1` does silence it — but it brings the
audio spin back, so it is trading one for the other rather than solving either.
The real question is why `[PB] 0 pushbuffer calls followed` while 3900 draws
still arrive: the methods are getting to the rasterizer by a path that does not
advance the pointer this wait inspects.

**Open:** the writable-alias AC'97 page. It is the smaller of the two and it is
the one that hangs a thread outright.

## Step 15 — keyboard input reaches the game, and the title screen gives way

The game rendered its title screen but sat on `PRESS START` forever. The obvious
explanation, that nothing was emulating a controller, turned out to be wrong: the
toolkit already had three input paths, and none of them could reach this title.

**What was already there.** `xbox_InputGetState` opens SDL game controllers, so a
physical pad would work at that layer with no driver work. `RECOMP_KEYBOARD=1`
maps the keyboard to port 0 (Enter is START, arrows the d-pad, WASD the left
stick, Z/X/C/V are A/B/X/Y). `RECOMP_USB=1` emulates an Xbox controller on an
emulated OHCI bus, with `RECOMP_PAD_PRESS` for scripted presses.

**Why none of it reached the game.** Destroy All Humans! links the XDK's XInput
statically. Its `XInputGetState` sits at `0x002216B5` in the XPP section and reads
a device object the console's USB stack would have enumerated. It never calls the
toolkit's HLE version, so every poll reported `ERROR_DEVICE_NOT_CONNECTED` —
`0x48F`, which the lifted body sets into `ebx` on its failure path, which is how
the identification was confirmed.

**A toolkit bug on the way.** `recomp_lookup_manual` is documented as running on
"every indirect call and every direct call". Direct calls are bound at compile
time and never consulted it, so the override table was decorative for them. Fixed
by routing every `RECOMP_ABI_CALL` branch through `recomp_manual_dispatch`,
guarded by `recomp_manual_override_count` so a project with no overrides pays one
load and one branch. Verified live: 247 million direct calls then consulted the
table. Note the project builds with `RECOMP_ABI_CHECK`, so the first branch is the
live one — a change to the `#else` branch alone does nothing.

**The actual chain.** Tracing each link with a counting wrapper:

```
0x0005A468 -> 0x000F85D0 -> (tail) 0x000FFB50 -> 0x000FF520 -> XInputGetState
   chain=932      ff520=3724        (plain C)       gated          never
```

The chain was entered once per frame, but `XInputGetState` was never reached, and
neither was `XInputOpen`. The gate is one level earlier: the title calls
`XGetDeviceChanges` and only opens the ports it reports as newly connected. With
no USB stack there is never a change to report, so no port is opened, so the poll
never asks for state. `XGetDeviceChanges` returns zero when `MEM32(ctx+4)` is
zero, and the caller then hands `sub_000FF430` a port mask of `0x00000000` — the
title was asking for no controllers at all.

**Three overrides**, in `src/recomp_manual.c`:

| VA | Function | Returns |
|---|---|---|
| `0x00221584` | `XGetDeviceChanges` | port 0 newly connected on the first call, then settles |
| `0x00221653` | `XInputOpen` | a distinct non-zero handle per port |
| `0x002216B5` | `XInputGetState` | fills the caller's buffer from the keyboard pad |

`XInputOpen` is the subtle one. Its result is stored at `port+8` and **zero reads
as absent**: the open path skips a port whose slot is non-zero, and the poll path
only calls `XInputGetState` when the slot is non-zero. Returning `S_OK` in the
conventional sense therefore reads as failure, and that alone is why no poll ever
followed a successful open.

**The calling-convention trap.** All three are XPP entry points that clean their
own arguments, so the overrides must adjust `g_esp`. The lift writes
`esp += N; return; /* ret M */` where **N is M plus the 4-byte guest return
address** — `ret 8` appears as `esp += 12`. Being short by four does not crash; it
shifts the caller's frame and looks like an unrelated guest spin in
`sub_000D9480`, with `recomp_icall_not_code_log` at 9% of samples as the only
telltale.

**Result.** `XInputGetState` now runs once per frame (931 in 45 s) and delivers
`buttons=0x0010` when Enter is held. The title screen gives way and the game shows
its main menu, `NEW GAME / LOAD GAME`.

**Also added.** `RECOMP_KEY_PRESS=<vk>[:hold:period]` in the toolkit pulses a
virtual key through the same writer the window uses, so input can be driven and
verified from a headless run — the reason this was testable at all without a
focused window. `RECOMP_KEYBOARD=1` now defaults on in `main.c`.

**Open.** A physical Xbox 360 pad should work unchanged, since `xbox_InputGetState`
opens SDL controllers and port 0 is now polled; untested because there is no pad
attached here. `RECOMP_USB=1` remains unnecessary for this title — the overrides
bypass the enumeration the USB path would otherwise have had to satisfy.


## Step 16 — Windows and arm64 builds, from this machine (2026-12-07)

Plans: `docs/release-builds-plan.md` (Windows), `docs/macos-build-plan.md` (macOS).

**Windows.** `tools/windows/build.sh [--release]`: llvm-mingw 20261202 in podman,
`-static`, one `.exe` importing only system DLLs. `tools/windows/wine_run.sh` runs it
under the WineZGUI flatpak's Wine 11.0. Three things found only by running it:

- Wine refuses `WriteProcessMemory` on a read-only page (error 998), so the opaque
  register stores never landed, the fence latch never moved and the title froze in
  `D3D_BlockOnTime` after 61 flips (the watchdog named it). Fallback:
  `VirtualProtect` around the store.
- Wine's X11 driver gives Vulkan FIFO only, which KWin holds to ~21 fps: the same cap
  the native build had with vsync. Wine's Wayland driver gives MAILBOX: 60 fps on the
  title. The Release build was no faster than `-O0` on X11, so 21 fps was never the code.
- Asking SDL for every shader format let it pick Direct3D 12, where the SPIR-V-only
  draw path has no shaders. The device is now created for SPIR-V first (Vulkan).

Result under Wine (Release): title to Turnipseed Farm by scripted keys, 30 fps in the
farm, no crash in 200 s; a `dah_recomp.exe` audio stream running in PipeWire.

**arm64 (for macOS, no Mac here).** `tools/arm64/build.sh` cross-builds an arm64 Linux
binary with clang; `tools/arm64/run.sh` runs it headless through qemu-aarch64. Under
qemu the default span left the contiguous window to collide with the program's own
libraries (`EEXIST`); `RECOMP_EXT_VMA=1` fixes it. 600 s, `-O0`: title, menus and save
list drawn correctly by the CPU rasteriser, 0 shadow mismatches over the 565 readable
routines that ran, no faults beyond the APU traps; only loop ~1130 was reached (qemu is
slow). Release build, 2400 s: loop ~2330, route step 18 of 23, **in Turnipseed Farm**,
the level and the player drawn correctly by the CPU rasteriser; 0 mismatches over 565
routines, no `Warning:`/`WARNING`, no faults beyond the APU traps.

**Main thread.** With a window, the guest now runs on a pthread and the main thread
owns SDL (needed on macOS; Linux takes the same path). The guest's stack mapping
landed on the contiguous window's host range on the second try, so the window path
sets `RECOMP_EXT_VMA=1`. Two 300 s windowed farm-route runs: 0 mismatches, no
warnings, screenshots within run-to-run variation.

**MSL.** SPIRV-Cross (Apple builds, or `-DDAH_SPIRV_CROSS=ON`) translates the shaders
for Metal; `DAH_GPU_MSL_CHECK=1` on Linux: 146 of 146 farm-route shaders translate.
Its old `cmake_minimum_required` made `option()` drop our settings until
`CMAKE_POLICY_DEFAULT_CMP0077 NEW` (configure's CMP0077 warning said so).
