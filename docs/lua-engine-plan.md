# Plan: stock Lua 4.0 → wasm → a headless engine in TypeScript

Goal: run the game's own Lua scripts outside the recompiled executable, on the official
Lua 4.0 VM compiled to WebAssembly, under a headless engine written in TypeScript that
supplies the engine bindings. When that runs and is verified against the real game, pick
a renderer (Babylon.js or three.js) for a future reimplementation. That choice is **out of
scope here**.

Background, already established (`docs/lua-api.md`, "The Lua VM in the executable"):
- the executable links **Lua 4.0** (2000-11-06), not 4.0.1, built with `float` numbers;
- its instruction set is stock (49 opcodes); 290 source functions are matched by content;
- four platform hooks: allocator, `print`/`_ALERT` (no-op), `errormessage`, `lua_dofile`;
- libraries: base, `string`, `math` without `random`/`randomseed`; no `io`, no `debug`;
- still unchecked: each opcode handler's behaviour, and the garbage collector (`lgc.c`).

## Rules that apply to every phase

- Python is `.venv/bin/python -I`, never system `python3`.
- **Nothing from the game goes in the repo:** no scripts (bytecode, source, decompiled),
  no script-side names or constants, no disc data. Tools print **counts only**; anything
  derived from the scripts is written under `game_files/` (gitignored). Engine binding
  names from the XBE may appear in docs.
- Lua 4.0 source is fetched from lua.org into `references/` (gitignored) and checked
  against SHA-256 `b476abc737bf82781cb215e59a259bf23adbdc82425907b51f37ba29c0e71337`, as
  `tools/build_luac4.sh` does for 4.0.1. It is not vendored.
- Nothing is committed without the user asking. Never `git add -A`.
- `third_party/xboxrecomp` is not touched.
- Every clean result states what was run and on how much input.

## Phase 1: prove the VM is stock Lua 4.0

**1a. Make the match reproducible.** Promote the content matcher (which matched 290
functions) to `tools/lua_vm_match.py`. It takes the XBE and a Lua 4.0 source tree, and
prints counts. Add the garbage collector: anchor `lgc.c` through its callers
(`luaC_checkGC`/`luaC_collect` from `ldo`/`lstate`/`lapi`) and its order between `lmem`
and `lfunc` (19 unmatched executable functions sit there; `lgc.c` has 21).

**1b. Opcode by opcode.** Locate `luaV_execute`'s 49 handlers through the jump table at
`0x197090` (`0x196760`). For each one, compare against the matching `case` in `lvm.c`:
- the operands it decodes (`GETARG_U/S/A/B`);
- the stack effect;
- the functions it calls (by matched name).

Write a table: opcode, handler address, verdict, notes.

**1c. Behavioural differential test.** Run the same test programs on the recompiled VM
and on a stock native build, and compare their output:
- **Test corpus.** Lua 4.0 test scripts written for this (not game scripts). Cover every
  opcode, `float` arithmetic edge cases, string coercion, tables and `next` order, tag
  methods, closures and upvalues, `for` loops, errors with `pcall`-style `call`, and a
  garbage collection run.
- **Stock side.** A native harness on the 4.0 source with `LUA_NUM_TYPE=float`.
- **Recompiled side.** A debug-only hook, guarded by an environment variable: after the
  game creates its Lua state, call the recompiled `lua_dobuffer` (`0x192B10`) on each test
  chunk. Results go into a global table, which is read back with the recompiled API.
- **If the hook proves impractical:** say so, write down why, and rely on 1a and 1b.

**Done when:** 1a and 1b are reproducible from a script, 1c passes or is ruled out with
reasons, and `docs/lua-vm-validation.md` gives a verdict.

## Phase 2: Lua 4.0 to wasm

- **Toolchain:** emscripten (`brew install emscripten`). Lua 4.0 uses
  `setjmp`/`longjmp`, which emscripten supports.
- **Build:** `tools/build_lua4_wasm.sh` fetches and checks 4.0, compiles with
  `-DLUA_NUM_TYPE=float`, links only the base, `string` and `math` libraries, and drops
  `math.random`/`randomseed` as the game does. Output goes to `build/lua4wasm/`.
- **The game's hooks, as host callbacks:** `print`/`_ALERT` and `errormessage` call JS;
  `lua_dofile` asks the host for a buffer; the allocator is the default.
- **A small C shim** exports what the TS side needs (state, `lua_dobuffer`, the stack
  API, `lua_ref`/`lua_getref`, C closures that trampoline into JS host functions). Its
  sources live in `web/lua4/`.
- **The TS wrapper** (`web/lua4/src/`) implements the `VM` contract below.
- **Match the game, not stock** (decided 2026-12-09): `tools/lua4_game_patch.sh`,
  `web/lua4/csrc/msvc_crt.c` and `x87_math.c` reproduce what the game measurably does
  differently (unary minus, the MSVC CRT's number text, `strtod`, `_ftol`, the math
  library on the x87 at single precision). Against the game's own VM, 0 of 1,474 test
  lines differ, after fixing a bug in the recompiled game's `fmod`
  (`docs/lua-vm-validation.md`, "Matching the game").

**Done when:**
- the wasm VM loads every game chunk (1661) without an undump error;
- the Phase 1c test corpus gives byte-identical output on wasm and a native build of
  the same (patched) source;
- a TypeScript test suite covers the contract.

### The `VM` contract between Phase 2 and Phase 3

```ts
type Value = undefined | boolean | number | string | Table | Func | Userdata; // undefined = nil
interface Table { readonly kind: "table"; ref: number }
interface Func { readonly kind: "function"; ref: number }
interface Userdata { readonly kind: "userdata"; ptr: number; tag: number }
type HostFn = (args: Value[]) => Value[];          // results returned to Lua
interface VM {
  doBuffer(chunk: Uint8Array, name: string): void;  // throws LuaError(message, traceback)
  getGlobal(name: string): Value;
  setGlobal(name: string, v: Value): void;
  newTable(): Table;
  get(t: Table, k: Value): Value;
  set(t: Table, k: Value, v: Value): void;
  next(t: Table, k: Value): [Value, Value] | undefined;
  host(fn: HostFn, name?: string): Func;              // a C closure calling into JS
  call(f: Func, args: Value[], nresults?: number): Value[]; // nresults omitted = all
  newUserdata(ptr: number, tag?: number): Userdata;   // engine handles are lightuserdata-like
  unref(v: Table | Func): void;
  gc(): void;
  hooks: { print?(s: string): void; alert?(s: string): void; error?(s: string): void;
           loadFile?(name: string): Uint8Array | undefined };
}
```

Phase 3 codes against this contract with a mock until Phase 2 lands. A change to the
contract is agreed in this file first.

## Phase 3: the headless engine in TypeScript

`web/headless/`: a Node package (TypeScript as a dev dependency) that can later run in a
browser too.

- **Catalogue as data.** `tools/lua_api_scan.py --json PATH` writes the binding
  catalogue as JSON: table, name, C function, CRC, reads, returns, and the per-object
  groups. A generator turns it into `web/headless/src/bindings.generated.ts` with one
  stub per binding: correct arity, a logged call, and plausible return types. Being from
  the XBE, this file may be committed. Script-derived names (for example `SetParam`
  parameter names) go only into a local `.d.ts` under `game_files/`.
- **Script loading.** Read the extracted chunks under `game_files/scripts`, or the
  package format directly (`docs/formats/pkg.md`).
- **Boot order, from the engine code:**
  - which scripts the engine runs at start-up, and in what order;
  - which globals and tables it sets before and after them;
  - what a mission load runs.

  Document it in `docs/lua-boot-order.md`.
- **Real implementations** for the systems already traced in `docs/lua-api.md`:
  - script threads (`Start`/`Stop`/`Sleep`/`Wake`, the per-frame tick);
  - objectives;
  - the progress store and its save format;
  - tags and behaviours (registry only);
  - layers (bookkeeping, no spawning);
  - the radar lists;
  - sound categories.

  Everything else stays a logging stub.
- **A frame loop.** Fixed `dt`, ticking threads and layers, no rendering.

**Verification, in order:**
1. **Load:** all 1661 chunks load.
2. **Boot:** the start-up scripts run with no Lua error.
3. **Mission:** one mission loads and runs N frames with no Lua error. The calls made
   per binding are counted, with the full log under `game_files/`.
4. **Differential:** the same mission in the recompiled game, with a binding-call trace
   (a debug-only, env-guarded hook in the dispatchers' entry), gives the same first K
   calls in the same order.

**Done when:** verification 1 to 3 pass, and 4 passes or its gap is written down.

### Verification 4, result (2026-12-09)

**How.** `DAH_LUA_TRACE=<file>` (`src/dah_lua_trace.c`, debug only) wraps Lua's
`callCclosure` (`0x192850`): every call from Lua into C, with the C function, the
closure's selector upvalue and the argument count, plus markers from the per-frame
routine (`0x0DB450`) and the group switch (`0x0DC160`). `tools/lua_trace_compare.py`
names the calls through the binding catalogue and compares them with the headless
engine's call log, over the same group and number of frames.

**Run.** The game on `tools/routes/farm_from_title.txt` for 300 s (title, LOAD GAME,
the farm entered at frame 2195, then the route's inputs), 0 `Warning:` lines; the
headless engine entering `sites/farm` with progress from the player's save, for the
same 7,881 frames. 96% of the game's calls name a catalogued binding by (function,
selector); the rest are Lua's own libraries. `camera.GetCurrent`/`GetDebug` and the 14
names on the empty function `0x0C7CA0` cannot be told apart by a trace (their upvalue
is not a selector) and are counted together.

| | |
|---|---|
| opening | **the first 435 calls after entering the group are identical, in order, with the same argument counts.** Call 436: the game asks `gui.display.GetSafeArea`, the headless engine goes on to `mission.RegisterType` |
| bindings called | game 142, headless 106; **every binding the headless engine calls, the game calls too** |
| call counts | 77 of the 106 shared bindings are called exactly as often |
| first use | 103 of the 106 in the same relative order |

**The gap, written down.** Per frame the game makes about 27 binding calls, the headless
engine 6. The six are the same start of the frame (input access, focus, axes,
`player.Move`); after that the game runs work the headless engine does not:
- **input.** The route presses buttons; the headless engine has no pad, so scripts take
  other branches (`gui.input.GetAnalog`, `player.SendWeaponEvent`, ...).
- **callbacks the engine calls from C every frame:** the HUD and weapon handlers
  (`camera.GetCurrent` then `camera.SetParam`, twice a frame; `gui.display.Call` and
  `CallRemote`; `playerCharacter.GetHealthFrac`). The headless frame loop ticks threads
  and layers only.
36 bindings are game-only for these reasons; none of them is a binding the headless
engine lacks.

**Next, for the headless engine:** a scripted pad (the same route file), and the
engine's per-frame callbacks into scripts (which C code calls which registered Lua
function each frame), then re-run this comparison.

## Phase 4 (later, not started): renderer

**three.js** (decided 2026-12-09). The headless engine already owns the frame loop,
scene state and bindings, so what is needed is something that draws, not a second
engine; the look comes from custom shaders matching the NV2A's combiners and vertex
programs, which three.js takes as raw shader materials. Babylon.js was the alternative:
a full engine whose loop, physics and GUI would duplicate or compete with the game's own
logic. Fallback, if three.js's abstractions get in the way of matching the shaders: our
own WebGPU renderer. Pin the three.js version and upgrade deliberately.

Before any renderer: the disc formats for textures and geometry, decoded and checked
against what the recompiled game uploads to the GPU (`docs/formats/`). Then a thin
`web/render` package reading the headless engine's state.

**Status (2026-12-09).**
- **Done:** `web/assets` decodes the directory, blocks, textures and geometry with its
  draw groups, checked against the game's own GPU uploads
  (`docs/formats/assets.md`). `web/render` shows them, one asset at a time.
- **Done (2026-12-10):** the static level's placement (terrain, checked against the
  game) and the material lists of nearly all draws; `web/render`'s level mode shows
  the farm's terrain in place.
- **Done (later the same day):** the pointer relocations, so every material's
  textures, the `meshdata` lists, terrain materials and `instances`.
- **Open:** where game objects (buildings, trees, fences, actors) are placed. Not by
  the scripts: they make no spawn calls on the farm; the engine creates them from
  `type` records. Settling it needs a hook on the engine's object creation; only then
  does "the headless engine's state drives the view" have objects to drive.

## How the work is split

The first three agents run in parallel, on disjoint files:

| agent | phases | writes |
|---|---|---|
| validate | 1a, 1b, 1c | `tools/lua_vm_match.py`, `tools/lua4_native_harness/`, a debug hook in `src/` if 1c is feasible, `docs/lua-vm-validation.md` |
| wasm | 2 | `tools/build_lua4_wasm.sh`, `web/lua4/` |
| headless | 3, up to verification 3, against a mock VM | `tools/lua_api_scan.py` (`--json`), `web/headless/`, `docs/lua-boot-order.md` |

No agent edits `docs/lua-api.md`; findings are merged into it afterwards. Integration
comes after all three report: Phase 3 on the real wasm VM, then
verification 4.
