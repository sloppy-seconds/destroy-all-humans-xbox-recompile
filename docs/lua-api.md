# Lua bindings: what the engine gives the scripts

The mission logic lives in the disc's Lua 4.0 scripts (`docs/formats/pkg.md`). The
scripts reach the engine only through the C functions the executable registers with
Lua. That boundary is what a new engine would have to reproduce, so this file
catalogues it (`docs/readable-c-plan.md`, Part 8).

**State on 2026-12-08.** What is done:
- **The catalogue:** every registration in the retail XBE, read from its code.
- **Script usage:** how often the scripts call each binding, and with how many
  arguments.
- **Argument types and result counts,** read mechanically from each binding's code
  (*Reading a binding* below), and the numeric constants the engine sets. See the
  generated summary for the current counts.

- **Effects of the most-called bindings,** read by hand (*What the most-called bindings
  do*): objectives, remote calls, the progress store and its saved form, sound
  categories, cameras.

What is not done:
- **Effects of the rest.** This needs reading each C function. See *Next* below.

Regenerate the generated section with `tools/lua_api_scan.py --write docs/lua-api.md`.
It needs the player's own `default.xbe` and extracted scripts (`tools/lua_decompile.sh`).

Sources and limits:
- **Names** are the strings the executable registers.
- **Script data** is counts only. Names that only the scripts define (their own
  libraries and tables) are counted, never listed: they are the game's content.

## The Lua VM in the executable

The game links **Lua 4.0**, the release of 2000-11-06, not the 4.0.1 bug-fix release:
the executable carries the version string `Lua 4.0`. It is built with `float` numbers
(`LUA_NUM_TYPE=float`, as the scripts' bytecode header also says). The VM is stock,
apart from platform hooks, as far as the checks below reach. Compared on 2026-12-08
against `lua-4.0.tar.gz` from lua.org (157,102 bytes, SHA-256
`b476abc737bf82781cb215e59a259bf23adbdc82425907b51f37ba29c0e71337`,
unpacked under `references/`, which is gitignored):

- **The instruction set is Lua 4.0's.** `luaV_execute` (`0x196760`) decodes
  `op = i & 0x3F` and switches through a 49-entry jump table (`0x197090`) with 49
  distinct targets. Lua 4.0 has 49 opcodes (`OP_END` to `OP_CLOSURE`).
- **The code is Lua 4.0's,** matched by content, not by layout:
  - 290 source functions are matched to executable functions in `0x190AC0`-`0x19E4C0`.
    The anchors are the API functions identified earlier, string literals unique to
    one function, and the `{"name", function}` tables of the libraries. From those
    the match spreads through each pair's calls, then fills gaps by source order.
  - In the matched pairs, 639 of 730 source calls are found in the executable. The
    rest are what MSVC's inlining explains.
  - Each source file's functions keep their source order (221 of 244 consecutive
    pairs). The files are laid out `lapi lauxlib ldebug lstate ldo lmathlib lstrlib
    lbaselib lobject lvm ltm lstring ltable lmem lgc lfunc lcode llex lparser lundump
    lzio`.
  - The functions left unmatched sit where the source has unmatched functions of the
    same file. None calls into the game, except the hooks below.
- **Platform hooks,** where stock Lua uses the C library:

  | stock | in the game |
  |---|---|
  | `realloc` / `free` in `luaM_realloc` | the game's allocator object `[0x28688C]` (`0x138C90`, `0x138CC0`, `0x138CF0`) |
  | `print` and `_ALERT` write to `stdout` / `stderr` | both call `0x29B30`, which is `ret`: script output goes nowhere in the retail build |
  | `errormessage` (`lstate.c`) writes to `stderr` | sends the text to a game output function through `[0x259784]` (`0x138D20`) |
  | `lua_dofile` reads with `fopen` / `getc` | `0x192B90` calls a game open hook `[0x286890]` (it returns a buffer and its size), parses the buffer, then a close hook `[0x286894]` |

- **Libraries:** the base library (35 of 35 functions), `string` (11 of 11) and `math`
  are linked, but `math` lacks `random` and `randomseed` (the game registers a
  `random` table of its own). The `io` and `debug` libraries are not linked: none of
  their functions is registered and most of their strings are absent.
- **Not checked:**
  - opcode by opcode, that each handler does what Lua 4.0's does;
  - the garbage collector (`lgc.c`), which has no strings or registration table to
    anchor it (none of its 21 functions is matched).

  Running the recompiled VM and a stock build side by side on the game's scripts
  would settle both.

## How the engine registers a binding

All registration goes through five methods of the engine's Lua-state wrapper. Each takes
the wrapper in `ecx`. They are built on the stock Lua 4.0 API: `lua_pushstring` is at
`0x190F50`, `lua_pushcclosure` at `0x190FA0`, `lua_settable` at `0x1911D0` and
`lua_setglobal` at `0x1911B0`.

| routine | arguments | does |
|---|---|---|
| `0x139880` | path | gets or creates the table at a dotted path (`"gui.display"`) through `0x139790`, and leaves it on the stack |
| `0x1395F0` | name, f | `top[name] = f`: used in runs after `0x139880` |
| `0x1392F0` | table or 0, name, f, crc or 0 | one function, into the named global table or, with 0, into the globals. A nonzero crc becomes the closure's upvalue |
| `0x1393B0` | table or 0, entries, count | the same for an array of `{name, f, crc}` records, 12 bytes each |
| `0x139790` | path, create | the path walker behind `0x139880` |

There are three kinds of binding:

- **Globals:** `0x1392F0`/`0x1393B0` called with table 0. Only one, `uses`.
- **Named tables** such as `graphics`, `mission`, `camera`, `gui.display`.
- **Per-object tables.** Most `0x1393B0` calls take their table name from their caller,
  at run time. A game object registers its component's functions into a table named
  after the object itself, and the scripts then call `<that object's name>.Function(...)`.
  The catalogue writes these as `<object>.Name` and groups them by the routine that
  registers them. There is no RTTI in the executable, so the group's binding names are
  the best guide to what kind of object it is.

**Dispatchers.** Many bindings share one C function. Each such closure carries a
32-bit upvalue, and the function picks its action by that value. The value is
`string_crc` (`0x0D54A0`, `src/readable/strcrc.c`, seed 0) of either:
- the binding's name, for globals and per-object bindings;
- `table.name`, for bindings in named tables.

So the action IDs inside the engine are CRCs of the script-visible names. A
reimplementation can switch on the same CRCs, or skip them. Five per-object selectors
are still unexplained: presumably the CRC of `<object kind>.name`, where the kind's
name isn't known statically.

Lua's own libraries (math, string, base) are registered from the usual `luaL_reg`
tables at `0x23EB40`, `0x23EC08` and `0x23EE40`, and are not listed here.

## Reading a binding

Bindings never call the Lua API directly for their arguments. They go through more
methods of the same wrapper, each taking the argument index on the stack (`ret 4`).
These were identified from the stock calls inside them; the stock functions were
named by `lapi.c`/`lauxlib.c` source order and by the standard library's own code
(`abs` calls `luaL_check_number` then `lua_pushnumber`, and so on).

| wrapper | stock call inside | role |
|---|---|---|
| `0x139510` | `luaL_check_number` (`0x191A40`) | read a number |
| `0x1394F0` | `luaL_check_number`, then truncate | read an integer |
| `0x139520` | `luaL_check_lstr` (`0x191960`) | read a string |
| `0x1395A0` | `luaL_check_lstr`, then `string_crc` | read a string as its CRC |
| `0x139580` | `luaL_checktype`, `lua_touserdata` | read userdata (an engine handle) |
| `0x139530` | type check, `lua_ref` | read a function, keep a reference to it |
| `0x139430` / `0x139410` | `lua_isnumber` / `lua_isstring` | test |
| `0x139490` / `0x1394B0` / `0x139470` / `0x139450` / `0x1393F0` | `lua_type` | is nil / is absent / is userdata / is table / is function |
| `0x139120` / `0x139100` / `0x1390D0` | `lua_pushnumber` | push a number / an integer / a boolean (1 or nil) |
| `0x139130` / `0x139140` / `0x1390F0` | `lua_pushstring` / `lua_pushusertag` / `lua_pushnil` | push a string / a handle / nil |
| `0x1390A0` / `0x1392D0` | `lua_gettop` / `lua_settop` | argument count / pop |

Lua 4.0 numbers are single-precision `float` in this build (`docs/formats/pkg.md`), so
"integer" means the engine truncates a number, not that Lua has an integer type.

**Dispatch, step by step.** A dispatcher (the `x84` in the C function column means 84
bindings share it):
1. reads its CRC upvalue with `0x139580(-1)` and pops it;
2. for per-object bindings, asks whether argument 1 is userdata and sets an argument
   base to 0 or −1 from the answer. So these bindings accept the object's handle as an
   optional first argument; the catalogue marks them `[obj]` and numbers the other
   arguments as a script sees them when it leaves the handle out;
3. offers the call to the object's component through a virtual call (`[vtable + 0x5C]`);
4. if the component declines, switches on the CRC in a compare tree.

A component's handler switches on the same CRCs, and so does the next dispatcher in a
chain: an unknown CRC goes from a dispatcher's default path to a more general one.
The scan finds the case by indexing every `cmp reg, imm32` in `.text`, and the
catalogue names the function that holds it as `[component 0x......]`.

**How the columns are read.** `tools/lua_api_scan.py` walks every path of the binding's
case from its entry to `ret`, follows direct calls two levels deep, and records:
- each wrapper call with the index it was given (a constant, or the base plus a
  constant, or a value known from a preceding `cmp`/`jne`);
- the pushes;
- the value of `eax` at each `ret`, which is the result count.

It is static and path-insensitive: a read on any path counts, whichever branch a real
call would take.

**Limits** (counts from the run on 2026-12-08):
- **Arguments not accounted for.** The summary counts the called bindings whose
  scripts pass more arguments than the highest read found (20 in the run of
  2026-12-08). Each was checked by hand: the engine ignores the extra arguments, or the
  row pools several object kinds. None is an unfollowed read:
  - **Ignored:** for each, every path of the case reaches `ret` without handing the
    Lua state to code the walk did not interpret, and nothing it calls, two levels
    deep, reads arguments through the global state. Examples: `camera.Attach` never
    reads argument 1, `RemoveTagMarker` and `StartObjective` read one argument where
    some call sites pass two, and `StopOneShot` reads none: its helper `0x1141C0`
    reads a callback's results, not the binding's arguments.
  - **Pooled:** a script call such as `x.SetParam(...)` does not say which object kind
    `x` is, so per-object calls are counted by name across every group that registers
    it. `<object>.SetParam` has three implementations; "seen 1-5" is their union.
  - **Taught to the scan by hand:**
    - `0x11C2A0` finds a script thread from an argument index given in `ecx`, reading
      through the global state (`[0x286768] + 0x3048`), not the wrapper the walk
      follows;
    - `0x70D50`, `0x814B0` and `0x814E0` are optional reads (boolean, integer,
      string) with a default;
    - `camera.SetParam` calls the camera's `[vtable + 0x40]`, which is `0x4CA10`
      (vtable `0x2298B0`).
  - **Jumps across the function list's boundaries:** the recompiler's function list
    starts a new function at some jump targets, so the walk follows a jump into
    whichever body holds the target (a tail call, or the rest of a split compare tree).
  - **Per-object dispatchers that keep the argument base in a register** (`0x83A50`:
    `xor ebp, ebp` and `or ebp, -1` in the prologue, `add ebp, k` in each case) are
    seeded from the prologue.

  Forwarders (`gui.display.Call`, `CallRemote`, `mission.Call`) are recognised: they
  copy the remaining arguments with `lua_pushvalue` in a loop, shown as
  `... any, passed on`.

- **`(empty: does nothing)`:** the C function is `xor eax, eax; ret`. One such
  function, `0xC7CA0`, is registered under 14 names, among them `camera.Shake`,
  `camera.Reset`, `camera.EnableFreeLook`, `mission.Spawn`, `mission.DeleteTag` and
  `perfstats.SetBasisTime`. They were presumably cut from the retail build; the scripts
  still call five of them (58 call sites).
- **`(no handler)`:** the binding's CRC appears in the executable only where it is
  registered (24 registrations, 19 names). Its dispatcher passes an unknown CRC down a
  chain of dispatchers, like a class hierarchy (`0x801C0`'s default path calls
  `0x81CC0`), and no link in the chain has a case for it. So these names do nothing in
  the retail game. The scripts call two of them: 16 and 8 call sites. Checked directly
  for those two by routing the CRC through the compare tree: it reaches the dispatcher's
  `return 0` exit.
- **A trailing `?` on a read:** the code tests for nil or absence first, so the argument
  is optional.
- **`... type`:** a read whose index is computed at run time, normally a loop over the
  remaining arguments.

**Remote calls.** `CallRemote(target, func, ...)` (`0xF8E50` does the work) first
offers `string_crc(func)` to the target's native handler (`[vtable + 0xC]`); if that
declines, it fetches `func` from the target's own script table (a `lua_ref` at
`+0x30`), pushes two context values and every argument from 3 on, and runs it with
`lua_call(n, MULT_RET)`. The results come back to the caller. This is how one script
reaches another's functions, and it is the most-called binding in the game.

## What the most-called bindings do

Read by hand from the code, most-called first. Addresses are retail XBE addresses.

**Objectives** (`mission`). The active mission is `[0x24883C] + 0x34`. It keeps its
objectives in a list at `+0x60` (`0x70840` finds one by the CRC of its name, after
copying the name into a 64-byte buffer). An objective's state is at `+0x48`, using the
values the engine itself publishes: `mission.OBJECIVE_IDLE` 0, `_ACTIVE` 1, `_TRUE` 2
and `_FALSE` 3 (the executable's own spelling).

| binding | effect |
|---|---|
| `mission.StartObjective(name)` | no effect if no mission is active, the name is unknown, or the objective is already active. Otherwise `0x6DF10`: state becomes ACTIVE, the objective script's `Start` function runs, and event `0x84EBAEED` is raised on the objective |
| `mission.StopObjective(name [, ok])` | acts only on an ACTIVE objective. `0x6DF50`: state becomes TRUE if `ok` is absent or non-nil, FALSE if `ok` is nil. Then the script's `Stop` runs, then `StopTrue` or `StopFalse`, then event `0xCC947FB7` is raised. Each handler gets the objective's table, then whatever the script passed after the name (and after `ok`): `0x6DF10` and `0x6DF50` take the first stack index to forward, 2 or 3, not a code for the handler (`docs/lua-boot-order.md`) |
| `mission.GetActive()` | two results: the active mission's name (`+0x10`) and its script table (a `lua_ref` at `+0x5C`), or `nil, nil` |
| `mission.Call(func, ...)` | calls `func` on the script object whose code is running now (below) |

**Behaviours and tags** (`mission`). A *tag* is a name in the registry at
`[0x286774]`: `0x10E3F0` looks up a CRC and returns the entry, or 0 when the search
returns the sentinel `0xA00FA00F`. An entry holds a list of handles, so one name can
stand for several objects.

| binding | effect |
|---|---|
| `mission.SetBehavior(tag, behaviour, ...)`, `mission.SetDefaultBehavior(tag, behaviour, ...)` | collect arguments 3 and on (strings and numbers only, `0x41CA0`) into a list. Then, for every member of `tag` that passes a class check (`[vtable + 0x1C](0xB405C7B6)`) and is alive (`+0xBC`, `[vtable + 0x48]`), install the behaviour through `[vtable + 0x110](behaviour, list)`. `[vtable + 0x110]` returns the member's behaviour holder. The string `SetBehavior` is passed along too; what reads it is not traced. **`SetBehavior`** (`0x41AC0`) finds the behaviour by CRC in a registry at `[0x25B164] + 0x2C` (`0x63E60`), then calls `0x1E430` on the holder with `string_crc(name)` and the list. **`SetDefaultBehavior`** (`0x41B90`) resolves the name as an asset (`0x1E2E0`: asset manager `0xDAAF0`, type `0xBC1CE62D`, then the CRC of the name). On the holder (`0x1E5D0`) it creates an instance (`[vtable + 8]`), initialises it with the list (`[vtable + 0x30]`), and on success releases the old default and keeps the new one in a slot: instance `+0x60`, asset `+0x64`, a copy of the list `+0x68`. Then `0x1E310` starts it from that slot (`0x1E9F0(asset, list, 1)`). So the holder keeps the default in a slot of its own, apart from what `SetBehavior` sets; what later restarts it from that slot was not traced |
| `mission.AddTagMarker(tag, kind)` | looks `tag` up in the same registry and adds a marker keyed by the CRC of its other string (`0x6DA60`, `0x6D640`) to the list at `[0x25FC68]` |
| `mission.RemoveTagMarker(tag)` | removes the markers whose tag CRC (`+0xC`) matches (`0x6D5D0`) |

**Layers.** `mission.StartLayer(name [, n])`, and `StartLayer` in the per-object
group registered by `0x6ABA0`, both call the layer manager at `[0x25B164]`
(`0x65630(&crc, n)`):
- **Already active:** a layer already in the active list (`+0x54` count, `+0x5C`
  data) just has `n` (`+4`) and `+8` refreshed.
- **Defined:** otherwise the layer is looked up by CRC in the level's layer
  definitions (`[+0x50]`), appended to the active list, and given `n` at `+4` and the
  manager's current slice count (`+0x20`) at `+8`.
- **Unknown names** do nothing.

**The engine starts one layer itself.** Creating a level's layer manager (`0x65950`,
from the level set-up `0x5CB60`) loads the layer table (type `0xFE55FFAF`, name
`0x59CE7BCB`; `docs/formats/assets.md`, "Layers"). If there is one, it starts the
layer whose CRC is the constant `0x8F651465`, `string_crc("default")`, with `n` = 0.75.
No script call is involved, so the binding trace does not show it. Every level group
on the disc has a table with a `default` layer. On the farm, the game's layer starts
are this one, then the ignition's `instance.StartLayer`, in the same frame. The
headless engine does the same on entering a level group (`Layers.levelLoaded`).

**What `n` does: the inner edge of where new objects appear.** Each frame the manager
(`0x65E00` → `0x65B50` → `0x65470`) offers every entry of every active layer to that
entry's test, `[vtable + 0xC](camera position, mgr + 0x10, n)`. The entry class read
is `0xA9EE0` (slot 3 of the vtable at `0x2302D0`). Its test walks the entry's points
(`+0x3C`) and passes as soon as one point qualifies. With `r` a range (`0xAADB0`) and
`d` the point's distance from the camera:
1. `d >= r`: the point is out of range; try the next one;
2. the entry is already active: pass;
3. during a camera-jump cooldown: fail;
4. otherwise the point qualifies only if **`n·r < d`**, and then, if the entry has a
   spawn chance (`+0x38 > 0`), only if a random draw (`0xD42C0`, generator `0x278A58`)
   is below `+0x34` (presumably a spawn probability; the draw's range was not checked).

A second entry class has its test at `0xAB360` (vtable `0x230340`) and was not read.

So with the `mission` default of 0.75 (`0x22ADEC`), a layer's objects appear only
between 75% and 100% of their range, out at the edge rather than next to the camera.
The per-object form defaults to 0: anywhere in range.

**The manager's frame** (`0x64020`). `mgr + 4` is the camera position (camera
`[[0x286768] + 0x304C] + 0x14`, then `+0x10`, then `+0x20`). Work is time-sliced:
- **Normally** entries are tested in 4 slices (`+0x20` = 4, mask `+0x24` = 3, slice
  `+0x28`); an entry is tested when its flags masked by `+0x24` equal the slice.
- **After a camera jump** (a move beyond the constant at `0x22ADE0`), everything is
  tested every frame for a 2-frame cooldown (`+0x1C`), and every active layer's `n` is
  reset to 0. So after a cut or a teleport, everything in range may appear at once.

Accepted entries go to a queue (`+0x88`). When it holds more than the budget
(`[+0x50]`), entries are scored (`[vtable + 0x10]`), sorted (`0x64500`) and activated
in order, each costing `[vtable + 0x40]`. Entries that fail their test later are
deactivated (`[vtable + 0x20]`).

**Running a script object's function** (`0x6DD60`, and `0xF8E50` for GUI objects):
1. **Native handler first.** `string_crc(func)` is offered to the object's native
   handler (vtable slot 0 for mission objects, `+0xC` for GUI objects). A result ≥ 0
   means it was handled.
2. **Script function otherwise.** `func` is looked up in the object's script table (a
   `lua_ref`). If it is a function, it is called with the object's table and then the
   forwarded arguments, as `lua_call(n, MULT_RET)`.
3. **The current object.** While the call runs, the object is pushed on a linked stack
   at `0x24888C` (12-byte nodes: vtable `0x248888`, previous, object). `mission.Call`
   uses the top of that stack, which is how a script reaches its own object's
   functions.

**Progress store** (`progress`), the player's progress: the flagged part of it is what
a save holds.
It is a singleton at `[0x249AE4]` (`0x89840` returns it), laid out by `0x8B3A0` as four
sorted arrays with fixed capacity:

| kind | header | capacity | data | record |
|---|---|---:|---|---|
| key | `+0x3A4C` | 1024 | `+0x0000` | 8 bytes: crc, flag |
| F32 | `+0x3A5C` | 384 | `+0x2000` | 12 bytes: crc, flag, float |
| S32 | `+0x3A6C` | 128 | `+0x3200` | 12 bytes: crc, flag, int |
| Str | `+0x3A7C` | 8 | `+0x3800` | 72 bytes: crc, flag, `char[64]` |

- **Keys are hashes.** Entries are found by `string_crc(name)`; the names themselves are
  never stored.
- **`Add*(name, [value,] [flag])`:** inserts, keeping the array sorted (`0x8A7D0`
  searches it). It returns false when the array is full.
- **The flag means "saved".** It defaults to true: absent or non-nil gives 1, nil
  gives 0. Only flagged entries are written to the save; an entry added with a nil
  flag lasts only until the next reset.
- **String values** are copied with `0xD52A0` (a bounded copy that forces a NUL), so
  they are cut to 63 characters.
- **`Find*(name)`:** `FindKey` returns a boolean; the others return the value, or nil.
  `Remove*` deletes.
- **`progress.Reset()`:** frees and re-initialises all four arrays, whatever their
  flags.

**The saved form** is written by `0x8AA70` through a stream writer, `0x8C0D0(buf, n)`.
It has four sections in the order key, F32, S32, Str. Each section is a 4-byte count of
the flagged entries, then per entry:

| section | bytes per entry |
|---|---|
| key | crc (4) |
| F32 | crc (4), float (4) |
| S32 | crc (4), int (4) |
| Str | crc (4), length (1), the characters (no NUL) |

Unflagged entries are skipped.

**Save slots.** There are three. Scripts number them 1 to 3; the engine subtracts 1 and
checks `0 <= slot < 3` (`0x89850`). A table of 16-byte slot records sits at
`[0x249AE0]` (`0x89870`): `{state, a, b, time}`.

| binding | effect |
|---|---|
| `progress.ValidSlot(n)` | whether `n` is 1 to 3 |
| `progress.GetSlotState(n)` | `"empty"` (state 1), `"used"` (2), `"corrupt"` (3), `"unknown"` (anything else); no result for a bad `n` |
| `progress.GetUsedSlotCount()` | how many slots are `used` |
| `progress.GetSlotInfo(n)` | for a used slot: `a`, `b` and `time` as a date string; otherwise no results |
| `progress.GetInfo()` | the same three values for the progress in memory (store `+0x3A40`, `+0x3A44`, `+0x3A48`) |
| `progress.SetInfo(a, b)` | sets the progress's `a` and `b`, with negative values stored as 0 |

So a save's header is two integers the scripts choose plus a timestamp. Dates are
formatted by `0xD8340` (`localtime64`, then `strftime` into 128 bytes). The order is
picked by the console's game region, nonvolatile setting `0x104`
(`XC_FACTORY_GAME_REGION`, read through `ExQueryNonVolatileSetting` by `0x142E32`):

| region value | format |
|---|---|
| 2 | `%Y/%m/%d` |
| 4 | `%d/%m/%Y` |
| anything else (1 is North America) | `%m/%d/%Y` |

In the XDK's numbering 2 is Japan and 4 the rest of the world; only the value 1 is
confirmed by a definition in this project's references.

**The save image** is assembled by `0x89754` in a static buffer at `0x2637C8`:

| offset | size | content |
|---|---:|---|
| 0 | 4 | slot. When the mode is 3, the last slot used (`[0x2637C4]`); nothing is saved if that is negative |
| 4 | 4 | `a` (from `SetInfo`) |
| 8 | 4 | `b` |
| 12 | 4 | time: `0x182BD0`, which calls a CRT routine with 0, presumably `time(NULL)`; it is later shown as a date |
| 16 | ≤ `0x2230` | the progress block above |

The block's stream writer (`0x8C0D0`) refuses a write that would pass `0x2230`
(8,752) bytes and keeps its cursor at `+0x2240`. The image then goes to a device object
(`0x89A10` returns it) through `[vtable + 8](image, mode)`.

**The file.** The device is built in place at `0x265A0C` (constructor `0x89A20`,
vtable `0x22EB5C`). It works asynchronously: slot `+8` (`0x89DA0`) only records the image
and mode, and a state machine at `+8` in the object carries the request out later. Its
strings and code give the location:
- **Save name:** `"Slot %d"` with slot + 1, widened to UTF-16 (`0x89A70`).
- **Save directory:** a routine called as `(root "U:\", name, 3, 0, path buffer)`
  (`0xB24E4`). That is the shape of the XDK's `XCreateSaveGame`, and `U:` is the
  title's save partition.
- **File:** `"%03d-%03d.bin"` formatted with 4 and the slot (`0x89AC0`), so slot 0 is
  `004-000.bin`, inside that directory.
- **Overwrite check:** before overwriting, the file is opened for reading (`0xB200C`
  called with `0x80000000`, 3, `0x80`: the shape of `CreateFile`), and its size, in
  16 KiB blocks, is checked (`0xB1673`).

The name map in `analysis/` does not name these XDK routines; the identifications
above come from their arguments only.

The menu texts the device shows are string IDs in the executable, such as
`#gui.progress.xbox.save.overwrite` and `#gui.progress.xbox.save.freespace` (from
`0x22E998`).

**The file's contents**: 8,804 bytes (`0x2264`). The loader rejects any other size.

| offset | size | content |
|---|---:|---|
| 0 | 12 | `a`, `b`, time: the image header without its slot word |
| 12 | 20 | signature of the 12 bytes before it |
| 32 | 8,752 (`0x2230`) | the progress block. The whole buffer is written, used or not |
| 8,784 | 20 | signature of the block |

Write step (in the state machine, `0x8A020`): create the file (`0x40000000`, disposition
4: write, always create), set its end (`0xB13C8`: `NtQueryInformationFile`,
`NtSetInformationFile`), then `0x89AF0` twice. `0x89AF0(file, data, n)` signs and
writes:
1. `0xB1999(0)` starts a context (it calls `XcSHAInit` and uses `XboxSignatureKey`);
2. `0xB19AD` adds the data (`XcSHAUpdate`);
3. `0xB19FB` finishes the 20-byte result (`XcSHAFinal`, and it uses `XboxHDKey`);
4. it writes the data, then the 20 bytes (`0xB12F2`, `NtWriteFile`).

These are the shapes of the XDK's `XCalculateSignatureBegin/Update/End`, with flags 0.
A mode of 3 ends in state 11 and anything else in 12; a failure ends in 13.

Read step (`0x89F00`, vtable slot `+0xC`): open, check the size is `0x2264`, then read
each chunk with `0x89B80`. That recomputes the signature and compares all 20 bytes
(`repe cmpsd`), so an edited file fails to load (state 19; success is 18). On success
`0x898E0`:
1. resets the store;
2. copies `a`, `b` and time into it;
3. parses the block with `0x8B530` (the format above, read through `0x8C120`). Every
   loaded entry gets flag 1, so it stays saved;
4. records the slot as the last one used (`[0x2637C4]`), which is the slot save mode 3
   reuses.

**Checked against real saves (2026-12-08).** Two saves made by this project's build
(the user's, slots 0 and 1), checked with counts and sizes only:
- **Names:** `004-000.bin` and `004-001.bin`, in `UDATA/54510026/<12 hex digits>/`.
  That is the title ID and an opaque save-directory name, as `XCreateSaveGame` makes
  them.
- **Size:** 8,804 bytes each.
- **Block:** four counts (7 keys, 0 F32, 0 S32, 0 Str) parse in exactly 44 bytes; the
  rest of the 8,752 bytes is zero.
- **Time:** the header's time decodes as Unix seconds to the days those saves were
  made, which supports `time(NULL)`.

Limits: both are early saves. The F32, S32 and Str sections were empty, so only their
counts are confirmed, not their entry layouts. The signatures were not checked.

**For a reimplementation:** loading a real save needs only the layout above, since the
signatures can be skipped. Writing one that a real Xbox accepts needs the console's
keys, which no tool here should hold. A new engine can use its own container.

**Others.**

| binding | effect |
|---|---|
| `gui.display.CallRemote(target, func, ...)` | finds the GUI object named `target` (`0xFBD90`), then runs its `func` as above. Returns that function's results. The most-called binding in the game |
| `gui.display.RegisterKeyTable(kind, name, table)` | `0xFCFF0`: `table` is an array (`lua_getn`). `kind` must hash to `0xB1C041A3` or `0xC908780F`; anything else is ignored |
| `sound.PlayUnattached(name)` | looks the sound up by CRC in the sound manager `[0x24B87C]` (`0xD1870`), resolves it (`0xD17F0`) and starts it with no attachment (`0xD19D0(sound, 0)`). An unknown name does nothing |
| `<object>.Find(name)` | looks `string_crc(name)` up in the registry at `[0x2867EC]` (`0x119EB0`). Returns a handle, or nil |
| `driver.GetPlatform()` | returns the constant `"Xbox"` |
| `<object>.SendWeaponEvent([obj,] event [, i [, x]])` | builds a message from `string_crc(event)`, the integer `i` (default 0) and the number `x` (default 0) with `0x50940`, and posts it to the object's weapon component (`[obj + 0x30] + 0x138`, `[vtable + 8]`). The generated table shows `x` as `... number`, because the walk does not follow the `add ebp, 4` that indexes it |
| `gui.display.GetScreenSize()` | two integers: width and height, read from the global settings at `[0x250E60]` (`+0x228`, `+0x22C`; the same struct as `LodGlobals` in `src/readable/types/globals.h`). The scripts lay the GUI out from these, so a different render resolution must decide what this reports |
| `camera.GetCurrent()` | the camera manager's current camera (`+0x14`), as a handle. The manager arrives as the closure's upvalue, not a CRC |
| `camera.Attach(_, name)` | makes the camera named `name` current: finds `string_crc(name)` in the manager's list at `+0x18` and stores it at `+0x14`. Argument 1 is never read |

**Object properties.**

| binding | effect |
|---|---|
| `<object>.SetDamagableImmunity([obj,] on, kind)` | handled by the component at `0x105DE0`. `kind` is hashed and mapped to a number 0 to 9 by `0x1058E0`; an unknown name maps to 0, the same as kind 0. `0x18FB0(kind, on)` then sets bit `kind` of the object's immunity mask at `+0xD0` when `on` is non-nil (presumably clearing it otherwise). Two of the ten CRCs match strings in the executable: kind 2 is `powerup`, kind 3 is `DEACTIVATED` |
| `<object>.GetID([obj])` | the integer at `+0x2C` of the object |
| `<object>.SetParam(name, value...)` | in every implementation read, a switch on `string_crc(name)`: each case reads one or more numbers (sometimes an integer) and stores them in a tuning field. For the building group (`0x49B60`) it is `0x48FD0`: 25 parameters, written to the **global** destruction settings at `[0x25AB74]` (`+0x10` to `+0x7C`), not to the object. One name is in the executable: `gravity`, three numbers at `+0x18`. The group registered by `0x84BB0` uses `0x82660`, with 86 parameters stored in the object (its compare tree continues at `0x82C66`, which the function list splits off); the group registered by `0x11E400` uses `0x11DFE0`, with 12 (one, `debug`, is named). Unknown names do nothing. The scripts set 23 distinct parameter names; hashed, each matches a case in one of these implementations or in `camera.SetParam` or `environment.SetParam`, so no script sets a parameter the engine lacks. The names themselves come from the scripts and are not listed here |

**Input** (`gui.input`, polled). One 0x248-byte device per port at `[0x258544]`;
`0x0FF520` updates each from its XInput state once a frame.
- **Buttons.** 16, 0x14 bytes each from `+0x0C`: pressed, value, repeat time,
  event-disable time. The table at `0x258478` (8 bytes each: analog?, threshold, mask
  or analog slot) says what each reads: 0-3 A B X Y, 4 START, 5 BACK, 6 Black,
  7 White, 8-11 d-pad up/down/left/right, 12-13 the stick clicks, 14-15 the triggers.
  A digital button's value is 1 while held. An analog one's is byte/255 once the
  byte exceeds 255 / threshold (8 for the face buttons, 2 for the triggers), else 0.
- **Events,** at most 10 a frame: press (2), repeat (3) 500 ms after the press and
  every 100 ms after that, release (4). A d-pad press also posts 5-8. No press or
  repeat while the button's event-disable time (counted down by dt) is above 0.0001.
- **Axes,** 4 from `+0x14C`, 0x0C bytes each: raw / 32767. Inside +/-0.25 it reads
  0; outside, (v -/+ 0.25) x 4/3, clamped to [-1, 1].
- **Bindings,** port 1-based: `GetAxis(port, axis)`, `GetAnalog(port, button)`
  (the value), `GetDigital(port, button)` (pressed), `GetConnected(port)`,
  `SetEventDisableTime(port, button, s)` (`0x0FF220`).

**GUI input objects.** The events go to a tree of input objects built by `gui.Load`
from its first table. An object's handler (its table's `Handler`) is called as
`Handler(gui.input, self, type, index, port + 1)`; `[0x258440]` holds `gui.input`,
and `0x1009A0` adds the 1. A non-nil result marks the event handled. Event types:
- 9 activate and 10 deactivate;
- 11-14 move the focus child: `Set`, `Push`, `Pop`, `PopDispose`;
- 15 PROCESS, 16 READ_BUTTON, 17 READ_AXIS;
- 18 ACTIVATED, 19 DEACTIVATED, 20 TIMER.

`SetTimerEvent(s)` arms a TIMER s x 1000 ms ahead. Each frame the root gets the pads'
events, READ_BUTTON 14 and 15, READ_AXIS 0-3, and PROCESS, after the missions'
process. The full model, with what was read from code and what was traced, is in
`web/headless/src/systems/gui.ts`.

**GUI display objects** (`gui.display`; `web/headless/src/systems/display.ts`). `gui.Load`
(`0x0F85E0`) builds two trees: the display tree from its second table (`0x0FEE40` ->
`0x0F9090`, root at `[0x258470]`; a child is a string key whose table has a `type`), then
the input tree; then it activates the display root (`0x0FEE80`), then runs the input
objects' `Init`. Each display object's `Init(gui.display, self)` runs, parent first,
when the tree is built. Display events (`0x0F93F0`): 0 init, 1 activate (only under an
active parent; lays out, runs the handler with 11, then sends 5 to the children), 2
deactivate (handler 12, then 2 to the children), 3/4 set/clear flag `0x80` ("activate
with the parent"), 5 activate if flag `0x80`, 6 lay out, 7 lay out this and its active
children, 8 per frame (animations; the timer, handler 14; handler 8 if flag `0x100`).
The handler is `Handler(gui.display, self, type)`. A function call (`0x0F8E50`) tries
the class's natives first (base natives `0x0F99F0`: activation, sorting, size,
position and alignment flags, scale, translation, flags, timer, and getters), then the
table's own function with `(gui.display, self, ...)`. Layout is in 640x480 units:
size from `SetSize`, plus the parent's where flagged, times the scale; position is the
parent's plus `SetPos`, aligned in the parent by the flags, plus the translation.

`gui.input.SetAccess` / `GetAccess` / `ClearAccess` (`0x100B80`, `0x100BD0`,
`0x100940`) keep a list from a name's CRC to a pad port at `[0x258474]`; `GetAccess`
answers nil for a name not listed. A level entered without the title screen has no
entry, and the scripts then show the no-controller screen; the headless engine seeds
port 1 under the name the scripts read for the playing pad.

**Cinematics** (`cin`; `web/headless/src/systems/cinematics.ts`). `cin.Load` starts
streaming and answers true, and the scripts then show the cinematic screen and poll
`IsReadyToPlay` from its input object's `Process`: in both traced farm runs it answered
false 98 frames after the load and true 101 frames after it. `Play` follows. A skip is
the scripts' own (a button release, then `cin.Stop`); the engine then calls the
handler table's `Finished(name)` from the cinematic update (`0x111FF5`), the same
frame. Unskipped, the headless engine ends a cinematic at its record's length (the
level data's type `0x1A8F3D2D` record under the name `Load` is given, `+0x30`;
`web/assets/src/cinematic.ts`), or after 30 s when no record is at hand; that the game
calls `Finished` at that length is assumed, not traced. The record also holds the
camera shots, the cuts between them and the other tracks' paths, which the viewer
plays (`web/render/src/main.ts`, stand-in markers for the tracks).

**Safe area.** `gui.display.GetSafeArea` (`0x0FE830`) answers 48 and 36 (the floats at
`0x258468` and `0x25846C`; `GetSafeAreaX` and `Y` one each), and the HUD scripts lay
their objects out inside those margins.

**Built-in objective classes** (`web/headless/src/systems/objectives.ts`): timer
(`0x5AB44811`), tag in region (`0x8AD88446`), tag destroyed (`0x57BEC451`) and player
body (`0x469B47B9`), each a native handler plus a process method (1 keep running,
2 stop TRUE). The tag the engine refills with the player's character is
`0xFFE2D424` (`0x06C6A0`). Regions come from the level's `regions` records
(`web/assets/src/regions.ts`).

**Objectives' per-frame process.** Each frame (`0x06C550` -> `0x070980`), the active
mission's objectives that are ACTIVE and due run their class's process method
(vtable slot 4). "Due" (`0x06DC80`) means game time - last >= interval; last is set
to the game time when it runs. The interval is at `+0x54`, 1 s by default; the native
handler every script object has (`0x06DCB0`) sets it for the name CRC `0xEF56903C`.
Only type `0x05FB83BE` (vtable `0x22B8EC`, `0x06E0A0`) has a scripted process: it
calls the table's `Process` (no arguments, one result), and a non-nil result stops the
objective as TRUE.

**Player focus.** `player.GetFocus` returns `!(focus == ship)` (`0x082550`; the player
object keeps the focused body at `+0x30` and the ship at `+0x34`), so 0 means the
ship and 1 the character. `SetFocusShip` (`0x085280`) and `SetFocusCharacter`
(`0x085410`) move it.

**Radar** (`hud.radar`, the radar object at `[0x25B160]`).

| binding | effect |
|---|---|
| `AddTag(tag, kind [, n [, flag]])` | adds an entry for `string_crc(tag)` with `string_crc(kind)` to a fixed-size list (`+0x24`; count `+0x2C`, capacity `+0x30`, set to 10 for each of the three lists by `0x061820`). Nothing happens if the tag is already listed or the list is full. `n` defaults to `FLT_MAX`, presumably a range; `flag` defaults to true (absent or non-nil). What they control is not traced |
| `AddRegion(...)`, `AddGroup(...)` | the same four arguments, each into a list of its own (groups at `+0x48`) |
| `RemoveTag(tag)`, `RemoveRegion`, `RemoveGroup` | remove the entry with that CRC |

**Script threads** (the group registered by `0x11C6E0` into the global table `task`:
`task.Start`, `Stop`, `Sleep`, `Wake`, `GetTime`, `IsRunning`, all dispatched by
`0x11C4B0`). Lua 4.0 has no
coroutines. A "thread" is a script function the engine keeps a record for, in a list at
`[0x2867F0]` of 0x38-byte records (vtable `0x236A00`):

| field | meaning |
|---|---|
| `+0x10` | state: 0 running, 1 timed (asleep), 2 stopped; stopped records are reused |
| `+0x14` | `lua_ref` to the function |
| `+0x18` | the thread's own clock (`GetTime`) |
| `+0x1C`, `+0x20` | clock at the start of a sleep, and its length |

**Argument 1 of every one of these is the function itself.** `0x11C2A0` finds the
record by comparing each stored function with argument 1 (`lua_equal`), so a thread is
named by its function.

| binding | effect |
|---|---|
| `Start(f [, n, h1, h2, s1, s2])` | creates a record for `f` (or reuses a stopped one), keeping a reference to `f` and storing `h1`, `h2` (handles) and `s1`, `s2` (kept as CRCs). With `n > 0`, `f` first waits `n` (the timed state, set to run when it ends). Then a tick with step 0 is sent at once, so with no delay `f` runs immediately |
| `Stop(f [, t])` | without `t` (or `t <= 0`): a running thread stops and its clock is zeroed; a thread that is asleep stops when its sleep ends. With `t > 0`: it runs on and stops after `t` |
| `Sleep(f, t)` | with `t > 0`: `f` is not called for `t`, then runs again |
| `Wake(f [, rewind])` | a timed thread runs again now. If `rewind` is given and non-nil, its clock goes back to where the sleep began, so the sleep does not count |
| `GetTime(f)` | the thread's clock, or 0 if `f` has no record |
| `IsRunning(f)` | whether `f` has a record that is not stopped |

**How they run.** The per-frame update (`0x104DB0`) sends message `0x6BFC080F`,
carrying the frame time step at `+8`, to the manager (vtable `0x235788`). The manager
passes it on to every record (`0x520C0`), and the record's handler (`0x11C180`,
vtable `0x236A00`, slot 2):
1. adds the step to the thread's clock (`+0x18`);
2. **timed:** once the clock passes the sleep's start plus its length, the state goes
   back to running. If the stop flag (`+0x24`, set by `Stop`) is set, the thread stops
   instead;
3. **running:** calls `f(h1, h2, s1, s2)`, asking for no results. The two strings are
   pushed back from their CRCs by `0x139160`, so the engine can turn a CRC back into
   its string.

So a script thread is a function called once per frame with the same four arguments
until it is stopped. Its timing comes only from the frame steps.

**Sound categories.** `sound.PauseCategory`, `ResumeCategory`, `StopCategory`,
`SetVolumeCategory` and `SetVolumeModifierCategory` take any number of category names
(after a volume, for the `SetVolume*` pair, clamped to 0..1). Each name is hashed and
matched against an eight-entry table, building a bit mask; unknown names add nothing.
The table is at `0x233018`, and an identical copy at `0x22C85C` is used by the
`SetVolume*` pair through `0x7DCD0`. The
engine's own strings give the names; bit = table position:

| bit | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|---|
| category | `Default` | `Cinematics` | `Furoncom` | `Ambience` | `Music` | `vo` | `Effects` | `Exceptions` |

The mask then goes to the sound manager (`[0x24B87C]`; `0xD1C10` for pause).

## What the scripts use

How to read the columns in the tables below:

- **engine reads:** argument positions and types, from *Reading a binding*.
- **returns:** the result count(s) the function returns, with the kinds it pushes;
  `?` when some path's count is not a constant.
- **C function:** `xN` when N bindings share it.
- **calls / scripts:** call sites, and how many scripts contain them. Only these are
  counted:
  - direct calls, `name(...)` or `table.name(...)`;
  - for per-object bindings, `<any object table>.name(...)`, pooled by name across the
    object kinds that share it.

  The "per-object" groups are not per object: each is a fixed, named global table
  (`task`, `actor`, `player`, ...; the list is in `docs/lua-boot-order.md`), and a handle
  passed as the optional first argument picks the instance. The scan does not yet
  resolve those names, hence the pooling.

  Calls made through a local alias (`local g = graphics`) are missed.
- **args seen:** argument counts at those call sites. `n+` means the last argument was
  an open call, so the true count is only known at run time.
- **results used:** how many results the callers take: `0` for a statement, `all` for
  an open call.
- **readable:** the routine's name in `src/readable/`, once it has a shadow-verified
  version.
- **"never called from a script":** many of those are debug and tool bindings. Some
  may be reached through aliases or `dostring`, which this scan cannot see.

**The "globals" that weren't (settled 2026-12-08).** An earlier version of this scan
listed 87 globals that no script used. 86 of them were the scan's mistake: they are
registered with `0x1395F0` (`top[name] = f`) inside a helper whose *caller* opens
the table. `0x73A00` fills `mission` (76) and `0x100C70` fills `gui.input` (10). The scan
now takes the table its callers have open at the call, and the scripts call those
names exactly there: 1,676 call sites. The one real global, `uses` (`0xDABD0`), is not
referenced by any script.

**Constants.** The engine also stores numbers in its tables, through
`0x139890(path, name, int)` and `0x1395C0(name, int)` into the open table. They are
listed after the catalogue. `0x104550` sets 22 of them but has no direct caller (it is
reached through a vtable), so its table is inferred: the scripts read those names only
as `gui.input.*`, 381 times.

## Next

1. Keep writing effects, most-called first. Done so far: everything in *What the
   most-called bindings do*. Next down the list: `camera.Fixed` and
   `camera.Resume`, `<object>.Find`'s registry, `gui.display`. (`camera.SetParam`
   reaches `0x4CA10`: 9 parameters, one of them named in the executable, `SetHeading`.)
2. Smaller gaps left above: the second layer entry class (`0xAB360`), what restarts a
   default behaviour, and the parameter names `SetParam` takes (CRCs only, except
   `gravity` and `debug`).
3. Close the remaining partial reads (the summary's count), mostly arguments read
   through a vtable.

<!-- BEGIN GENERATED: tools/lua_api_scan.py -->

Generated from the XBE and the player's scripts; regenerate with
`tools/lua_api_scan.py --write docs/lua-api.md`.

- registrations in the XBE: 757 (613 distinct names, 254 C functions, 25 tables)
- dispatched by CRC upvalue: 517 (string_crc of the name 472, of table.name 40, other 5)
- registered bindings the 1661 scripts call: 350; never called from a script: 263
- registered into a table named per object at run time: 410 bindings in 27 groups
- call sites to registered bindings: 23948; to Lua's standard library: 3622
- other global call paths (script-defined, not listed): 264 paths, 6623 call sites
- method calls (obj:name()): 0 sites, 0 names (script-side tables, not listed)
- numeric constants the engine sets: 59 (27 read by scripts; 13 computed at run time, 13 of them read from a static table)
- called bindings: 401; arguments accounted for: 381 (60 read nothing and are passed nothing; 7 do nothing); scripts pass more arguments than the reads found (unfollowed code, or ignored by the engine): 20


### Globals

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `uses` | `0x0DDC10` x38 | [component `0x0DABD0`] | 0 |  |  |  |  |  |

### Tables

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `camera.Attach` | `0x113290` | 2 string | 0 | 4 | 3 | 2 | 0 |  |
| `camera.EnableFreeLook` | `0x0C7CA0` x14 | (empty: does nothing) | 0 | 29 | 22 | 2-3 | 0 | const_0 |
| `camera.Fixed` | `0x113100` | 2 number; 3 number; 4 number; 5 number; 6 number; 7 number | 0 | 31 | 30 | 7 | 0 |  |
| `camera.GetCurrent` | `0x112EB0` x2 |  | 1 (userdata) | 178 | 104 | 0 | 1, all |  |
| `camera.GetDebug` | `0x112EB0` x2 |  | 1 (userdata) | 7 | 7 | 0 | all |  |
| `camera.GetFOV` | `0x112F50` | 1 userdata | 1 (number) | 14 | 14 | 0+ | 1 |  |
| `camera.GetPos` | `0x112EE0` | 1 userdata | 3 (number) | 14 | 7 | 0+ | 3 |  |
| `camera.GetTarget` | `0x1130A0` | 1 userdata | 3 (number) | 14 | 7 | 0+ | 3 |  |
| `camera.Reset` | `0x0C7CA0` x14 | (empty: does nothing) | 0 | 7 | 7 | 0+ | 0 | const_0 |
| `camera.Resume` | `0x113260` |  | 0 | 36 | 23 | 0, 0+ | 0 |  |
| `camera.SetFOV` | `0x112FA0` | 1 userdata; 2 number | 0 | 8 | 8 | 2 | 0 |  |
| `camera.SetNearFar` | `0x112FF0` | 1 userdata; 2 number; 3 number | 0 |  |  |  |  |  |
| `camera.SetParam` | `0x113050` | 1 userdata; 2 string; 3 number?; 4 number; 5 number | 0 | 46 | 21 | 3 | 0 |  |
| `camera.Shake` | `0x0C7CA0` x14 | (empty: does nothing) | 0 | 7 | 7 | 0 | 0 | const_0 |
| `cin.IsPlaying` | `0x112AC0` | 1 string | 1 (boolean) |  |  |  |  |  |
| `cin.IsReadyToPlay` | `0x1129F0` | 1 string | 1 (boolean) | 16 | 8 | 1 | 1, all |  |
| `cin.Load` | `0x112C90` | 1 string | 1 (boolean) | 8 | 8 | 2 | 1 |  |
| `cin.Play` | `0x112A60` | 1 string | 0 | 8 | 8 | 2 | 0 |  |
| `cin.Stop` | `0x112B30` | 1 string | 0 | 8 | 8 | 1 | 0 |  |
| `debug.AsyncTexture` | `0x0E4B20` x2 |  | 0 |  |  |  |  |  |
| `debug.DebugString` | `0x0E4AE0` |  | 0 |  |  |  |  |  |
| `debug.DebugVertexLit` | `0x0E4B20` x2 |  | 0 |  |  |  |  |  |
| `debug.Dma` | `0x0E4B10` |  | 0 |  |  |  |  |  |
| `debug.DrawBox` | `0x0E4A00` |  | 0 |  |  |  |  |  |
| `debug.DrawCamera` | `0x0E4A60` |  | 0 |  |  |  |  |  |
| `debug.DrawLight` | `0x0E4A50` |  | 0 |  |  |  |  |  |
| `debug.DrawSphere` | `0x0E49F0` |  | 0 |  |  |  |  |  |
| `debug.Interface` | `0x0E4A80` |  | 0 |  |  |  |  |  |
| `debug.Lod` | `0x0E4AF0` |  | 0 | 7 | 7 | 0 | 0 |  |
| `debug.RenderInfo` | `0x0E4A70` |  | 0 | 7 | 7 | 0 | 0 |  |
| `debug.ScreenShot` | `0x0E4A10` | 1 string | 0 |  |  |  |  |  |
| `debug.ScreenShotHiRes` | `0x0E4A30` | 1 string | 0 |  |  |  |  |  |
| `debug.Sead` | `0x0E4AD0` |  | 0 |  |  |  |  |  |
| `debug.Skel` | `0x0E4AC0` |  | 0 |  |  |  |  |  |
| `debug.Strip` | `0x0E4B00` |  | 0 | 7 | 7 | 0 | 0 |  |
| `debug.WaitRetrace` | `0x0E4A90` | 1 tested: nil | 0 |  |  |  |  |  |
| `driver.BlockDirectory` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (string) |  |  |  |  |  |
| `driver.BlockSize` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (integer) |  |  |  |  |  |
| `driver.CreateMode` | `0x0DDC10` x38 | 1 string [component `0x0DDA20`] | 0 | 10 | 10 | 1 | 0 |  |
| `driver.EndLoadResidentAudio` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (boolean) | 1 | 1 | 0 | 1 |  |
| `driver.FreeMemory` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (integer) | 21 | 21 | 0 | 1 |  |
| `driver.GarbageCollect` | `0x0DDC10` x38 | [component `0x0DCF20`] | 0 |  |  |  |  |  |
| `driver.GetBuildString` | `0x0DDC10` x38 | [component `0x0DDA20`] | 1 (string) |  |  |  |  |  |
| `driver.GetBuildType` | `0x0DDC10` x38 | [component `0x0DDA20`] | 1 (string) | 19 | 19 | 0 | 1 |  |
| `driver.GetDebugFlags` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (integer) |  |  |  |  |  |
| `driver.GetFrameRate` | `0x0DDC10` x38 | [component `0x0DDA20`] | 1 (number) | 14 | 14 | 0 | 1 |  |
| `driver.GetIPAddress` | `0x0DDC10` x38 | [component `0x0DDA20`] | 1 (string) | 7 | 7 | 0 | all |  |
| `driver.GetLanguageName` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (string) | 17 | 17 | 0 | 1, all |  |
| `driver.GetPlatform` | `0x0DDC10` x38 | [component `0x0DDA20`] | 1 (string) | 389 | 261 | 0 | 1 |  |
| `driver.GetRealTime` | `0x0DDC10` x38 | [component `0x0DDA20`] | 1 (number) | 61 | 26 | 0 | 1 |  |
| `driver.GetTerritory` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (integer) | 1 | 1 | 0 | 1 |  |
| `driver.HeapFree` | `0x0DDC10` x38 | [component `0x0DCF20`] | ? |  |  |  |  |  |
| `driver.HeapSize` | `0x0DDC10` x38 | [component `0x0DCF20`] | ? |  |  |  |  |  |
| `driver.IOPMemory` | `0x0DDC10` x38 | [component `0x0DCF20`] | 2 (integer) | 7 | 7 | 0 | 1 |  |
| `driver.LaunchXBE` | `0x0DDC10` x38 | 1 string [component `0x0DDA20`] | 0 |  |  |  |  |  |
| `driver.Load` | `0x0DDC10` x38 | ... integer [component `0x063580`] | 0 | 25 | 14 | 1, 0+ | 0 |  |
| `driver.LoadAudioBlock` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (boolean) | 1 | 1 | 0 | 0 |  |
| `driver.LoadFailed` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (boolean) | 11 | 11 | 0 | 1 |  |
| `driver.ParticleHeapFree` | `0x0DDC10` x38 | [component `0x0DCF20`] | ? |  |  |  |  |  |
| `driver.ParticleHeapSize` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (integer) |  |  |  |  |  |
| `driver.PendingReads` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (integer) |  |  |  |  |  |
| `driver.Prefetch` | `0x0DDC10` x38 | 1 string; 2 string [component `0x0DCF20`] | 1 (boolean) |  |  |  |  |  |
| `driver.Quit` | `0x0DDC10` x38 | [component `0x0DDA20`] | 0 |  |  |  |  |  |
| `driver.ReadyToSwitch` | `0x0DDC10` x38 | [component `0x0DCF20`] | 1 (boolean) | 17 | 14 | 0 | 1 |  |
| `driver.ScriptHeapFree` | `0x0DDC10` x38 | [component `0x0DCF20`] | ? |  |  |  |  |  |
| `driver.ScriptHeapSize` | `0x0DDC10` x38 | [component `0x0DCF20`] | ? |  |  |  |  |  |
| `driver.SetDebugFlags` | `0x0DDC10` x38 | 1 integer [component `0x06A260`] | 0 | 14 | 7 | 1 | 0 |  |
| `driver.SetProcessFunc` | `0x0DDC10` x38 | ... function [component `0x0DCF20`] | 0 | 5 | 4 | 1 | 0 |  |
| `driver.SetReadErrorFunc` | `0x0DDC10` x38 | ... function [component `0x0DCF20`] | 0 | 18 | 9 | 1 | 0 |  |
| `driver.StartLoadResidentAudio` | `0x0DDC10` x38 | [component `0x0DCF20`] | 0 | 1 | 1 | 0 | 0 |  |
| `driver.Switch` | `0x0DDC10` x38 | [component `0x0DAEC0`] | 0 | 13 | 13 | 0 | 0 |  |
| `driver.UserMemory` | `0x0DDC10` x38 | [component `0x0DCF20`] | 2 (integer) |  |  |  |  |  |
| `driver.WarmAssetHeap` | `0x0DDC10` x38 | 1 string [component `0x0DCF20`] | 0 | 2 | 2 | 1 | 0 |  |
| `environment.CreateState` | `0x05A640` | 1 string | 1 (integer/nil) | 1 | 1 | 1 | 1 |  |
| `environment.SetParam` | `0x05A6A0` | 1 integer; 2 string; 3 number? | 0 | 5 | 4 | 3 | 0 |  |
| `game.CrcStr` | `0x114C60` x41 | 1 string | 1 (string) | 59 | 20 | 1 | 1 |  |
| `game.DebugPhysics` | `0x114C60` x41 | 1 tested: nil/present | 1 (boolean) |  |  |  |  |  |
| `game.DisablePhysics` | `0x114C60` x41 | 1 tested: nil/present | 1 (boolean) |  |  |  |  |  |
| `game.GetDebugPhysicsFlag` | `0x114C60` x41 |  | 1 (boolean) |  |  |  |  |  |
| `game.GetDisablePhysicsFlag` | `0x114C60` x41 |  | 1 (boolean) | 7 | 7 | 0 | 1 |  |
| `game.GetFrameTime` | `0x114C60` x41 |  | 1 (number) | 7 | 7 | 0 | all |  |
| `game.GetPauseFlag` | `0x114C60` x41 |  | 1 (boolean) | 14 | 7 | 0 | 1 |  |
| `game.GetPauseStep` | `0x114C60` x41 |  | 1 (integer) | 7 | 7 | 0 | 1 |  |
| `game.GetTime` | `0x114C60` x41 |  | 1 (number) | 43 | 18 | 0 | 1 |  |
| `game.LoadData` | `0x114C60` x41 | (no handler) |  |  |  |  |  |  |
| `game.Pause` | `0x114C60` x41 | 1 tested: nil/present | 1 (boolean) | 16 | 16 | 1 | 0 |  |
| `game.PauseStep` | `0x114C60` x41 | 1 integer | 0 | 7 | 7 | 1 | 0 |  |
| `game.SaveData` | `0x114C60` x41 | (no handler) |  |  |  |  |  |  |
| `game.SetHelpFlag` | `0x114C60` x41 | 1 tested: nil | 0 |  |  |  |  |  |
| `game.SetSimulateRealTime` | `0x114C60` x41 | 1 tested: nil | 0 | 1 | 1 | 1 | 0 |  |
| `game.ShowFPS` | `0x114C60` x41 | 1 tested: nil | 0 | 35 | 14 | 1 | 0 |  |
| `graphics.ClearColorBuffer` | `0x0E44A0` | 1 tested: nil | 0 | 2 | 2 | 1 | 0 |  |
| `graphics.DisableBackBuffer` | `0x0E4490` |  | 0 | 2 | 2 | 0 | 0 |  |
| `graphics.EnableBackBuffer` | `0x0E4480` |  | 0 |  |  |  |  |  |
| `graphics.fog.Restore` | `0x0E3E00` |  | 0 | 7 | 7 | 0 | 0 |  |
| `graphics.fog.Save` | `0x0E3C90` |  | 0 | 1 | 1 | 0 | 0 |  |
| `graphics.fog.SetColor` | `0x0E3CB0` | 1 number; 2 number; 3 number | 0 |  |  |  |  |  |
| `graphics.fog.SetRange` | `0x0E3D00` | 1 number; 2 number | 0 |  |  |  |  |  |
| `graphics.fog.SetRotation` | `0x0E3D70` | 1 number | 0 |  |  |  |  |  |
| `graphics.GetMode` | `0x0E3A20` |  | 1 (string) | 16 | 8 | 0 | 1 |  |
| `graphics.GetRefreshRate` | `0x0E3AB0` |  | 1 (integer) | 16 | 8 | 0 | 1 |  |
| `graphics.GetScreenRatio` | `0x0E3980` |  | 1 (string) | 8 | 2 | 0 | 1 |  |
| `graphics.GetVideoMode` | `0x0E3AF0` |  | 1 (string) | 81 | 25 | 0 | 1 |  |
| `graphics.KeepFrontBuffer` | `0x0E4450` |  | 1 (boolean) |  |  |  |  |  |
| `graphics.light.RestoreDynamic` | `0x0E4200` |  | 0 |  |  |  |  |  |
| `graphics.light.RestoreStatic` | `0x0E4290` |  | 0 |  |  |  |  |  |
| `graphics.light.SaveDynamic` | `0x0E3EA0` |  | 0 |  |  |  |  |  |
| `graphics.light.SaveStatic` | `0x0E3EC0` |  | 0 |  |  |  |  |  |
| `graphics.light.SetAmbientDynamic` | `0x0E3FA0` | 1 number; 2 number; 3 number | 0 |  |  |  |  |  |
| `graphics.light.SetAmbientStatic` | `0x0E4000` | 1 number; 2 number; 3 number | 0 |  |  |  |  |  |
| `graphics.light.SetColorDynamic` | `0x0E3EE0` | 1 number; 2 number; 3 number | 0 |  |  |  |  |  |
| `graphics.light.SetColorStatic` | `0x0E3F40` | 1 number; 2 number; 3 number | 0 |  |  |  |  |  |
| `graphics.light.SetDirectionDynamic` | `0x0E4060` | 1 number; 2 number; 3 number; 4 number | 0 |  |  |  |  |  |
| `graphics.light.SetDirectionStatic` | `0x0E4130` | 1 number; 2 number; 3 number; 4 number | 0 |  |  |  |  |  |
| `graphics.PrintDmaInfo` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `graphics.ReleaseFrontBuffer` | `0x0E4470` |  | 0 | 2 | 2 | 0 | 0 |  |
| `graphics.ResetDmaInfo` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `graphics.SetFilter` | `0x0E3B60` | 1 tested: nil | 0 |  |  |  |  |  |
| `graphics.SetFilterColor` | `0x0E3B80` | 1 number; 2 number; 3 number; 4 number | 0 |  |  |  |  |  |
| `graphics.SetFrame` | `0x0E3BE0` | 1 integer | 0 | 42 | 25 | 1 | 0 |  |
| `graphics.SetGammaRamp` | `0x0E3C00` | 1 number; 2 number; 3 number | 0 | 9 | 9 | 3 | 0 |  |
| `graphics.SetMode` | `0x0E39D0` | 1 string | 0 | 56 | 16 | 1 | 0 |  |
| `graphics.SetRefreshRate` | `0x0E3A60` | 1 integer | 0 | 48 | 16 | 1 | 0 |  |
| `graphics.SetScreenPosition` | `0x0E3B30` | 1 integer; 2 integer | 0 | 32 | 16 | 2, 1+ | 0 |  |
| `graphics.SetScreenRatio` | `0x0E38B0` | 1 string | 0 | 24 | 16 | 1 | 0 |  |
| `graphics.SetTerrainTextureScale` | `0x0E3C40` | 1 number; 2 number | 0 |  |  |  |  |  |
| `graphics.warp.SetMaterialVariant` | `0x0E43F0` | 1 string | 0 |  |  |  |  |  |
| `gui.Clear` | `0x114C60` x41 |  | 0 |  |  |  |  |  |
| `gui.display.Call` | `0x0FE780` | 1 string; 2 string; ... any, passed on | 0? | 170 | 55 | 1-12 | 0 |  |
| `gui.display.CallRemote` | `0x0FE730` | 1 string; 2 string; ... any, passed on | 0? | 5887 | 565 | 2-12, 2+, 3+, 4+ | 0-1 |  |
| `gui.display.GetSafeArea` | `0x0FE830` |  | 2 (number) | 38 | 38 | 0 | 2, all |  |
| `gui.display.GetSafeAreaX` | `0x0FE860` |  | 1 (number) | 9 | 9 | 0 | 1 |  |
| `gui.display.GetSafeAreaY` | `0x0FE880` |  | 1 (number) |  |  |  |  |  |
| `gui.display.GetScreenSize` | `0x0FE7C0` |  | 2 (integer) | 172 | 144 | 0 | 1, all |  |
| `gui.display.GetScreenSizeX` | `0x0FE7F0` |  | 1 (integer) |  |  |  |  |  |
| `gui.display.GetScreenSizeY` | `0x0FE810` |  | 1 (integer) | 18 | 9 | 0 | 1 |  |
| `gui.display.Log` | `0x0FE8C0` | 1 integer; 2 tested: nil/present; 3 string | 0 |  |  |  |  |  |
| `gui.display.RegisterKeyTable` | `0x0FE7B0` | 1 string; 2 string; 3 table | 0 | 305 | 40 | 3 | 0 |  |
| `gui.display.SetDebugMode` | `0x0FE8A0` | 1 tested: nil | 0 |  |  |  |  |  |
| `gui.input.Call` | `0x0FFC30` | 1 string; 2 string; ... any, passed on | 0? | 2 | 1 | 1 | 0 |  |
| `gui.input.CallRemote` | `0x0FFBD0` | 1 string; 2 string; ... any, passed on | 0? | 843 | 254 | 2-6 | 0-1 |  |
| `gui.input.ClearAccess` | `0x100940` | 1 string | 0 | 45 | 9 | 1 | 0 |  |
| `gui.input.DiscardMultipleEvents` | `0x0FFC60` | 1 tested: nil | 0 |  |  |  |  |  |
| `gui.input.GetAccess` | `0x100BD0` | 1 string | 0/1 (integer) | 25 | 16 | 1 | 1 |  |
| `gui.input.GetAnalog` | `0x100A60` | 1 integer; 2 integer | 1 (number) | 7 | 7 | 2 | 1 |  |
| `gui.input.GetAxis` | `0x100AC0` | 1 integer; 2 integer | 1 (number) | 56 | 21 | 2 | 1 |  |
| `gui.input.GetConnected` | `0x1009B0` | 1 integer | 1 (boolean) | 18 | 9 | 1 | 1 |  |
| `gui.input.GetDigital` | `0x100A00` | 1 integer; 2 integer | 1 (boolean) |  |  |  |  |  |
| `gui.input.Log` | `0x0FFC80` |  | 0 |  |  |  |  |  |
| `gui.input.SetAccess` | `0x100B80` | 1 string; 2 integer | 0 |  |  |  |  |  |
| `gui.input.SetEventDisableTime` | `0x100C10` | 1 integer; 2 integer; 3 number | 0 |  |  |  |  |  |
| `gui.input.SetMotor` | `0x100B20` | 1 integer; 2 integer; 3 number | 0 | 42 | 14 | 3 | 0 |  |
| `gui.input.SetVibrate` | `0x100960` | 1 tested: nil | 0 | 24 | 16 | 1 | 0 |  |
| `gui.Load` | `0x0F85E0` | 1 tested: table; 2 tested: table; ... string | 0 | 10 | 10 | 2 | 0 |  |
| `gui.Print` | `0x114C60` x41 | 1 integer; 2 integer; 3 string | 0 | 133 | 7 | 3, 2+ | 0 |  |
| `hud.radar.AddGroup` | `0x061720` | 1 string; 2 string; 3 number; 4 tested: nil/present | 0 | 14 | 7 | 3 | 0 |  |
| `hud.radar.AddRegion` | `0x061500` | 1 string; 2 string; 3 number; 4 tested: nil/present | 0 | 48 | 30 | 2 | 0 |  |
| `hud.radar.AddTag` | `0x061620` | 1 string; 2 string; 3 number; 4 tested: nil/present | 0 | 118 | 37 | 2 | 0 |  |
| `hud.radar.RemoveGroup` | `0x061440` | 1 string | 0 |  |  |  |  |  |
| `hud.radar.RemoveRegion` | `0x061380` | 1 string | 0 | 51 | 31 | 1 | 0 |  |
| `hud.radar.RemoveTag` | `0x0613E0` | 1 string | 0 | 133 | 44 | 1-2 | 0 |  |
| `hud.radar.Reset` | `0x0614A0` |  | 0 | 7 | 7 | 0 | 0 |  |
| `hud.radar.SetNorth` | `0x060670` | 1 number | 0 |  |  |  |  |  |
| `landing.PrepareForLanding` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `landing.RegisterZone` | `0x06AD50` | 1 string; 2 string | 0 | 58 | 26 | 1-2 | 0 |  |
| `landing.SetLanded` | `0x06AC50` | 1 tested: nil | 0 |  |  |  |  |  |
| `landing.SetLock` | `0x06AC10` | 1 string | 0 | 7 | 7 | 1 | 0 |  |
| `landing.SetZoneMarker` | `0x06ABC0` | 1 string | 0 | 7 | 7 | 1 | 0 |  |
| `math.DotVec3` | `0x114C60` x41 | 1 number; 2 number; 3 number; 4 number; 5 number; 6 number | 1 (number) |  |  |  |  |  |
| `math.GetAngle` | `0x114C60` x41 | 1 number; 2 number | 1 (number) |  |  |  |  |  |
| `math.GetDistance` | `0x114C60` x41 | 1 number/userdata; 2 number/userdata; 3 number; 4 number; 5 number; 6 number | 1 (number) |  |  |  |  |  |
| `math.GetMinAngle` | `0x114C60` x41 | 1 number; 2 number | 1 (number) |  |  |  |  |  |
| `math.GetMovedAngle` | `0x114C60` x41 | 1 number; 2 number; 3 number | 1 (number) |  |  |  |  |  |
| `math.GetPolar` | `0x114C60` x41 | 1 number; 2 number | 2 (number) | 32 | 16 | 2 | 2 |  |
| `math.Normalize` | `0x114C60` x41 | 1 number; 2 number; 3 number | 3 (number) |  |  |  |  |  |
| `math.RotateVec2` | `0x114C60` x41 | 1 number; 2 number; 3 number | 2 (number) |  |  |  |  |  |
| `mission.AddIdToTag` | `0x0712F0` | 1 string; 2 userdata | 1 (boolean) | 15 | 9 | 2 | 0 |  |
| `mission.AddRegionMarker` | `0x070F30` | 1 string; 2 string; 3 number | 0 | 46 | 23 | 2-3 | 0 |  |
| `mission.AddTagMarker` | `0x070FB0` | 1 string; 2 string | 0 | 148 | 43 | 2 | 0 |  |
| `mission.ApplyDamage` | `0x073200` | 1 string; 2 number | 0 | 14 | 2 | 2 | 0 |  |
| `mission.AttachWorldObject` | `0x072F30` | 1 string; 2 string; 3 string | 0 |  |  |  |  |  |
| `mission.BlockStimulus` | `0x0714B0` | 1 tested: nil/present | 0 | 54 | 23 | 1 | 0 |  |
| `mission.Call` | `0x06C180` | 1 string; 2 string; ... any, passed on | 0? | 1696 | 132 | 1-3, 1+ | 0 |  |
| `mission.CallRemote` | `0x06C100` | 1 string; 2 string; ... any, passed on | 0? |  |  |  |  |  |
| `mission.CallTagEffect` | `0x072530` | 1 string; 2 string | 1 (boolean) | 116 | 41 | 2 | 0 |  |
| `mission.ClearLastTagThought` | `0x0739C0` |  | 0 | 5 | 3 | 0 | 0 |  |
| `mission.ClearLastTypeThought` | `0x0739E0` |  | 0 | 5 | 3 | 0 | 0 |  |
| `mission.CopyTag` | `0x072480` | 1 string; 2 string | 0 | 5 | 3 | 2 | 0 |  |
| `mission.CreateIdFromNumber` | `0x071010` | 1 integer | 1 (userdata) |  |  |  |  |  |
| `mission.CreateNumberFromId` | `0x071030` | 1 userdata | 1 (integer) |  |  |  |  |  |
| `mission.DeleteDynamicTags` | `0x073890` |  | 0 | 7 | 7 | 0 | 0 |  |
| `mission.DeleteHypnoCommand` | `0x06BCA0` | 1 string | 0 | 24 | 10 | 1 | 0 |  |
| `mission.DeleteTag` | `0x0C7CA0` x14 | (empty: does nothing) | 0 | 1 | 1 | 2 | 0 | const_0 |
| `mission.DoesTagExist` | `0x071170` | 1 string | 1 (boolean) | 2 | 1 | 1 | 1 |  |
| `mission.EnumerateAnimationPrograms` | `0x072B30` | 1 string | 0 |  |  |  |  |  |
| `mission.EnumerateBehaviors` | `0x072AB0` | 1 string | 0 |  |  |  |  |  |
| `mission.FireOneShotStimulus` | `0x071C10` | 1 string; 2 string | 0/1? (boolean) | 1 | 1 | 2 | 0 |  |
| `mission.GetActive` | `0x06BD50` |  | 2 (nil/string) | 195 | 88 | 0 | 1-2, all |  |
| `mission.GetActiveZone` | `0x06BDA0` |  | 2 (nil/string) | 35 | 21 | 0 | 1-2 |  |
| `mission.GetAngleFromCameraToRegion` | `0x0710B0` | 1 string | 0/1 (nil/number) | 7 | 7 | 1 | 1 |  |
| `mission.GetBehaviorName` | `0x073450` | 1 string | 0/1 (string) | 42 | 15 | 1, 0+ | 1 |  |
| `mission.GetBehaviorPriority` | `0x073330` | 1 string | 1 (integer/nil) | 3 | 2 | 1 | 1 |  |
| `mission.GetBehaviorTypeName` | `0x0733C0` | 1 string | 1 (nil/string) |  |  |  |  |  |
| `mission.GetIdTypeName` | `0x071450` | 1 userdata | 1 (string) | 7 | 7 | 1 | 1 |  |
| `mission.GetLastTagThought` | `0x073920` |  | 1 (string) | 21 | 10 | 0 | 1 |  |
| `mission.GetLastTagThoughtDuration` | `0x073950` |  | 1 (number) | 4 | 1 | 0 | 1 |  |
| `mission.GetLastTypeThought` | `0x073990` |  | 1 (string) | 2 | 2 | 0 | 1 |  |
| `mission.GetObjectiveStatus` | `0x06C080` | 1 string | 1 (integer/nil) | 23 | 6 | 1 | 1 |  |
| `mission.GetTagHealth` | `0x072210` | 1 string | 1 (number) | 45 | 19 | 1 | 1, all |  |
| `mission.GetTagObject` | `0x072EA0` | 1 string; 2 integer | 1 (userdata) |  |  |  |  |  |
| `mission.GetTagSize` | `0x072190` | 1 string | 1 (integer/nil) | 2 | 1 | 1 | 1 |  |
| `mission.ImplantHypnoCommand` | `0x06BC50` | 1 string; 2 string | 0 | 25 | 11 | 2 | 0 |  |
| `mission.IsIdInGroup` | `0x0713D0` | 1 userdata; 2 string | 1 (boolean) | 98 | 14 | 2 | 1 |  |
| `mission.IsIdInTag` | `0x073000` | 1 userdata; 2 string | 1 (boolean) | 5 | 3 | 2 | 1 |  |
| `mission.IsStimulusBlocked` | `0x071500` |  | 1 (boolean) |  |  |  |  |  |
| `mission.IsTagDestroyed` | `0x071D00` | 1 string | 1? (boolean) | 2 | 2 | 1 | 1 |  |
| `mission.IsTagHypnotized` | `0x071DA0` | 1 string | 0/1 (boolean) | 1 | 1 | 1 | 1 |  |
| `mission.IsTagInAbductoBeam` | `0x071E70` | 1 string | 0/1 (boolean) | 1 | 1 | 1 | 1 |  |
| `mission.IsTagInMagGroup` | `0x071F40` | 1 string; 2 string | 0/1 (boolean) | 2 | 2 | 2 | 1 |  |
| `mission.IsTagInRegion` | `0x072020` | 1 string; 2 string | 0/1? (boolean) | 17 | 4 | 2 | 1 |  |
| `mission.IsTagInstantiated` | `0x072110` | 1 string | 1 (boolean) | 1 | 1 | 1 | 1 |  |
| `mission.LogMissions` | `0x06BE40` |  | 0 |  |  |  |  |  |
| `mission.LogObjectives` | `0x06C1C0` | 1 string | 0 |  |  |  |  |  |
| `mission.MakeTagExplode` | `0x0715A0` | 1 string | 0 |  |  |  |  |  |
| `mission.ObjectivePerfstats` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `mission.ObjectivePerfstatsReset` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `mission.RandomIdFromTag` | `0x073090` | 1 string | 0/1 (userdata) |  |  |  |  |  |
| `mission.ReanimateTag` | `0x071530` | 1 string | 0 |  |  |  |  |  |
| `mission.RegionPosition` | `0x071050` | 1 string | 1/2 (nil/number) | 9 | 7 | 1 | 2-3 |  |
| `mission.RegisterMission` | `0x06C350` | 1 string; 3 string; 4 string; ... any, passed on/string | 0 | 8 | 8 | 2-4 | 0 |  |
| `mission.RegisterType` | `0x06C290` | 1 string; ... string | 0 | 21 | 7 | 3 | 0 |  |
| `mission.RemoveAllActiveOrdnance` | `0x071520` |  | 0 | 8 | 8 | 0 | 0 |  |
| `mission.RemoveIdFromTag` | `0x071360` | 1 string; 2 userdata | 1 (boolean) | 6 | 4 | 2 | 0 |  |
| `mission.RemoveRegionMarker` | `0x070F90` | 1 string | 0 | 40 | 23 | 1-2 | 0 |  |
| `mission.RemoveTagMarker` | `0x070FE0` | 1 string | 0 | 158 | 43 | 1-2 | 0 |  |
| `mission.ResetMarkers` | `0x071000` |  | 0 | 7 | 7 | 0 | 0 |  |
| `mission.RestartLayer` | `0x071250` | 1 string; 2 number | 0 |  |  |  |  |  |
| `mission.SetAdditionalVOTag` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `mission.SetAnimationProgram` | `0x0729E0` | 1 string; 2 string | 1 (boolean) | 53 | 19 | 2 | 0 |  |
| `mission.SetAnimationTag` | `0x0716C0` | 1 string; 2 string; 3 integer; 4 number; 5 number | 0 | 30 | 18 | 2 | 0 |  |
| `mission.SetBehavior` | `0x070DE0` | 1 string; 2 string; 3 string; ... number/string | 0 | 138 | 32 | 2-4, 3+ | 0 |  |
| `mission.SetBehaviorCompleteOnVO` | `0x071B50` | 1 string; 2 integer | 0 |  |  |  |  |  |
| `mission.SetBehaviorSequence` | `0x070EA0` | 1 string; 2 string | 0 |  |  |  |  |  |
| `mission.SetDefaultBehavior` | `0x070E40` | 1 string; 2 string; 3 string; ... number/string | 0 | 180 | 35 | 2-6, 3+ | 0 |  |
| `mission.SetInstanceDebugFlags` | `0x0712B0` | 1 integer | 0 |  |  |  |  |  |
| `mission.SetInstanceDebugRange` | `0x0712D0` | 1 number | 0 |  |  |  |  |  |
| `mission.SetPersistent` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `mission.SetPhysicsEnableBody` | `0x0717D0` | 1 string; 2 tested: nil; 3 string | 0 | 24 | 5 | 2 | 0 |  |
| `mission.SetTagAddColor` | `0x072C80` | 1 string; 2 number; 3 number; 4 number | 0 |  |  |  |  |  |
| `mission.SetTagAlienAbilityEnable` | `0x072D40` | 1 string; 2 string; 3 tested: nil | 0 |  |  |  |  |  |
| `mission.SetTagColor` | `0x072BC0` | 1 string; 2 number; 3 number; 4 number | 0 |  |  |  |  |  |
| `mission.SetTagDamageableImmunity` | `0x0730F0` | 1 string; 2 string; 3 tested: nil/present | 1 (boolean) |  |  |  |  |  |
| `mission.SetTagEffectAddColor` | `0x072800` | 1 string; 2 string; 3 number; 4 number; 5 number | 1 (boolean) |  |  |  |  |  |
| `mission.SetTagEffectColor` | `0x0726E0` | 1 string; 2 string; 3 number; 4 number; 5 number; 6 number | 1 (boolean) |  |  |  |  |  |
| `mission.SetTagEffectOpacity` | `0x072600` | 1 string; 2 string; 3 number | 1 (boolean) |  |  |  |  |  |
| `mission.SetTagEffectScale` | `0x072900` | 1 string; 2 string; 3 number | 1 (boolean) |  |  |  |  |  |
| `mission.SetTagMaxHealth` | `0x072370` | 1 string; 2 number; 3 tested: nil/present | 0/1 (nil) | 11 | 8 | 2 | 0 |  |
| `mission.SetTagProbePoint` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `mission.SetVOTag` | `0x071940` | 1 string; 2 string; 3 integer; 4 number; 5 number; 6 integer; 7 integer; 8 integer | 0 | 54 | 23 | 2-7 | 0 |  |
| `mission.SetZonesActive` | `0x06BDF0` | 1 tested: nil | 0 | 23 | 16 | 1 | 0 |  |
| `mission.Spawn` | `0x0C7CA0` x14 | (empty: does nothing) | 0 |  |  |  |  | const_0 |
| `mission.Start` | `0x06BEC0` | 1 string | 0 | 72 | 59 | 1 | 0 |  |
| `mission.StartLayer` | `0x0711C0` | 1 string; 2 number | 0 | 1 | 1 | 1 | 0 |  |
| `mission.StartObjective` | `0x06BF60` | 1 string | 0 | 1047 | 234 | 1-2, 0+ | 0 |  |
| `mission.Stop` | `0x06BC20` |  | 0 | 14 | 14 | 0 | 0 |  |
| `mission.StopLayer` | `0x071220` | 1 string | 0 |  |  |  |  |  |
| `mission.StopObjective` | `0x06BFD0` | 1 string; 2 tested: nil/present | 0 | 368 | 108 | 1-3 | 0 |  |
| `mission.TagDistance` | `0x0734D0` | 1 string; 2 string | 1 (nil/number) | 29 | 24 | 2 | 1 |  |
| `mission.TagPosition` | `0x0735B0` | 1 string; 2 tested: nil/present | 1/3 (nil/number) | 30 | 15 | 1 | 1-3, all |  |
| `mission.TagVisible` | `0x073670` | 1 string; 2 number | 0/3 (boolean/number) | 2 | 2 | 2 | 1 |  |
| `mission.UnregisterMission` | `0x06C480` | 1 string | 0 |  |  |  |  |  |
| `movie.FullScreen` | `0x122AB0` | 1 string | 1 (boolean) | 13 | 12 | 1 | 0-1, all |  |
| `movie.GamePause` | `0x122B30` |  | 0 | 1 | 1 | 0 | 0 |  |
| `movie.GameResume` | `0x122B40` |  | 0 | 1 | 1 | 0 | 0 |  |
| `movie.IsPlaying` | `0x122910` |  | 1 (boolean) | 14 | 13 | 0 | 1 |  |
| `movie.IsRendering` | `0x122930` |  | 1 (boolean) | 2 | 1 | 0 | 1 |  |
| `movie.Pause` | `0x122B10` |  | 0 |  |  |  |  |  |
| `movie.Resume` | `0x122B20` |  | 0 |  |  |  |  |  |
| `movie.SetVolume` | `0x122950` | 1 number | 0 | 16 | 16 | 1, 0+ | 0 |  |
| `movie.Start` | `0x122980` | 1 string; 2 string; 3 integer; 4 integer; 5 string; 6 number; 7 number; 8 number | 1 (boolean) | 2 | 1 | 8 | 0 |  |
| `movie.Stop` | `0x122B00` |  | 0 | 26 | 21 | 0 | 0 |  |
| `perfstats.SetBasisTime` | `0x0C7CA0` x14 | (empty: does nothing) | 0 | 14 | 7 | 1 | 0 | const_0 |
| `progress.AddF32` | `0x08B9E0` | 1 string; 2 number; 3 tested: nil/present | 1 (boolean) | 226 | 58 | 2 | 0 |  |
| `progress.AddKey` | `0x08B900` | 1 string; 2 tested: nil/present | 1 (boolean) | 409 | 171 | 1-2, 0+ | 0 |  |
| `progress.AddS32` | `0x08BAE0` | 1 string; 2 integer; 3 tested: nil/present | 1 (boolean) |  |  |  |  |  |
| `progress.AddStr` | `0x08BE90` | 1 string; 2 string; 3 tested: nil/present | 1 (boolean) | 34 | 25 | 2-3 | 0 |  |
| `progress.FindF32` | `0x08BA90` | 1 string | 1 (nil/number) | 233 | 49 | 1 | 1, all |  |
| `progress.FindKey` | `0x08B9A0` | 1 string | 1 (boolean) | 812 | 308 | 1, 0+ | 1, all |  |
| `progress.FindS32` | `0x08BB90` | 1 string | 1 (integer/nil) |  |  |  |  |  |
| `progress.FindStr` | `0x08BDF0` | 1 string | 1 (nil/string) | 40 | 22 | 1 | 1 |  |
| `progress.GetInfo` | `0x08BC90` |  | 3 (integer/string) |  |  |  |  |  |
| `progress.GetSlotInfo` | `0x08BD70` | 1 integer | 0? | 16 | 8 | 1 | 3 |  |
| `progress.GetSlotState` | `0x08BCF0` | 1 integer | 0/1 (string) | 32 | 8 | 1 | 1 |  |
| `progress.GetUsedSlotCount` | `0x08BDB0` |  | 1 (integer) | 1 | 1 | 0 | 1 |  |
| `progress.RemoveF32` | `0x08BA70` | 1 string | 0 |  |  |  |  |  |
| `progress.RemoveKey` | `0x08B980` | 1 string | 0 | 244 | 79 | 1-2, 0+ | 0 |  |
| `progress.RemoveS32` | `0x08BB70` | 1 string | 0 |  |  |  |  |  |
| `progress.RemoveStr` | `0x08BBE0` | 1 string | 0 | 17 | 15 | 1 | 0 |  |
| `progress.Reset` | `0x08BC00` |  | 0 | 8 | 8 | 0 | 0 |  |
| `progress.SetInfo` | `0x08BE40` | 1 integer; 2 integer | 0 | 17 | 9 | 2, 1+ | 0 |  |
| `progress.ValidSlot` | `0x08BC10` | 1 integer | 1 (boolean) |  |  |  |  |  |
| `random.GetFloat` | `0x114C60` x41 |  | 1 (number) | 7 | 7 | 0 | 1 |  |
| `random.GetInteger` | `0x114C60` x41 | 1 integer | 1 (integer) | 23 | 16 | 1, 0+ | 1 |  |
| `random.SetSeed` | `0x114C60` x41 | 1 integer? | 0 | 7 | 7 | 0 | 0 |  |
| `region.Draw` | `0x114C60` x41 | (no handler) |  |  |  |  |  |  |
| `sound.AddAmbient` | `0x0D0AB0` x27 | 1 string; 2 number; 3 number; 4 number; 5 number; 6 number; 7 number; 8 number | 0 | 27 | 5 | 6-8 | 0 |  |
| `sound.AddAmbientVolume` | `0x0D0AB0` x27 | 1 string; 2 number; 3 number; 4 number; 5 number; 6 number; 7 number; 8 number; 9 tested: number; 10 number; 11 number; 12 number; 13 number | 0 |  |  |  |  |  |
| `sound.AddNonPositionalAmbient` | `0x0D0AB0` x27 | 1 string; 2 number; 3 number | 0 | 6 | 6 | 1 | 0 |  |
| `sound.AddTriggerVolume` | `0x0D0AB0` x27 | 1 number; 2 number; 3 number; 4 number; 5 number; 6 number; 7 number; 8 number; 9 number; 10 number; 11 number; 12 string | 0 |  |  |  |  |  |
| `sound.GetAttenuation` | `0x0D0AB0` x27 | (no handler) |  |  |  |  |  |  |
| `sound.GetDuration` | `0x0D0AB0` x27 | 1 integer | 1 (nil/number) | 38 | 31 | 1 | 1, all |  |
| `sound.GetMaxDistance` | `0x0D0AB0` x27 | (no handler) |  |  |  |  |  |  |
| `sound.GetMinDistance` | `0x0D0AB0` x27 | (no handler) |  |  |  |  |  |  |
| `sound.IsPlaying` | `0x0D0AB0` x27 | 1 integer | 1 (boolean) | 37 | 30 | 1 | 1 |  |
| `sound.LoadBank` | `0x0D0AB0` x27 | 1 string | 0 | 1 | 1 | 1 | 0 |  |
| `sound.LogVoices` | `0x0D0AB0` x27 |  | 0 |  |  |  |  |  |
| `sound.PauseCategory` | `0x0D0AB0` x27 | 1 string; ... string | 0 | 70 | 70 | 1-8 | 0 |  |
| `sound.Play` | `0x0D0AB0` x27 | 1 string; 3 integer; ... function | 0/1 (integer) | 91 | 69 | 1-2, 0+ | 0-1 |  |
| `sound.PlayUnattached` | `0x0D0AB0` x27 | 1 string | 0 | 836 | 330 | 1 | 0 |  |
| `sound.PreLoad` | `0x0D0AB0` x27 | 1 string | 0/1 (integer) |  |  |  |  |  |
| `sound.ResumeCategory` | `0x0D0AB0` x27 | 1 string; ... string | 0 | 77 | 70 | 1-8 | 0 |  |
| `sound.SetAttenuation` | `0x0D0AB0` x27 | (no handler) |  |  |  |  |  |  |
| `sound.SetEnvironment` | `0x0D0AB0` x27 | 1 string | 0 | 7 | 7 | 1 | 0 |  |
| `sound.SetMaxDistance` | `0x0D0AB0` x27 | (no handler) |  |  |  |  |  |  |
| `sound.SetMinDistance` | `0x0D0AB0` x27 | (no handler) |  |  |  |  |  |  |
| `sound.SetMode` | `0x0D0AB0` x27 | 1 string | 0 | 48 | 16 | 1 | 0 |  |
| `sound.SetPitch` | `0x0D0AB0` x27 | 1 integer; 2 number | 0 |  |  |  |  |  |
| `sound.SetVolume` | `0x0D0AB0` x27 | 1 integer; 2 number; 3 number; 4 integer | 0 |  |  |  |  |  |
| `sound.SetVolumeCategory` | `0x0D0AB0` x27 | 1 number; 2 string; ... string | 0 | 165 | 47 | 2-5 | 0 |  |
| `sound.SetVolumeModifierCategory` | `0x0D0AB0` x27 | 1 number; 2 number/string; ... number/string | 0 | 48 | 16 | 2-4 | 0 |  |
| `sound.Stop` | `0x0D0AB0` x27 | 1 integer; 2 number | 0 | 126 | 71 | 1-2 | 0 |  |
| `sound.StopCategory` | `0x0D0AB0` x27 | 1 string; ... string | 0 | 16 | 16 | 3-8 | 0 |  |
| `spawn.SetSpawnTable` | `0x0921A0` | 1 string | 0 | 2 | 1 | 1 | 0 |  |
| `spawn.SpawnFormationAt_V1` | `0x0921E0` | 1 string; 3 number?; 4 number?; ... string | 0 |  |  |  |  |  |
| `spawn.SpawnFormationIntersection_V1` | `0x0922A0` | 1 string | 0 |  |  |  |  |  |
| `world.ActivateSubWorld` | `0x114C60` x41 | 1 string | 0 |  |  |  |  |  |
| `world.DumpNodes` | `0x114C60` x41 |  | 0 |  |  |  |  |  |
| `world.GetGlobalSoundDuration` | `0x114C60` x41 |  | 1 (nil/number) | 1 | 1 | 0 | 1 |  |
| `world.GetWaterHeight` | `0x114C60` x41 |  | 1 (number) | 7 | 7 | 0 | 1 |  |
| `world.IsNodeAnimPlaying` | `0x114C60` x41 | 1 string | 1 (boolean) | 2 | 2 | 1 | 1 |  |
| `world.Load` | `0x114C60` x41 | 1 string | 0 | 10 | 10 | 1 | 0 |  |
| `world.SetGravity` | `0x114C60` x41 | 1 number; 2 number; 3 number | 0 | 9 | 9 | 3 | 0 |  |
| `world.SetWaterHeight` | `0x114C60` x41 | (no handler) |  |  |  |  |  |  |
| `world.SetWaterRegion` | `0x114C60` x41 | 1 string | 0 | 5 | 5 | 1 | 0 |  |
| `world.StartNodeAnim` | `0x114C60` x41 | 1 string; 2 string | 0 | 3 | 2 | 1-2 | 0 |  |
| `world.StopNodeAnim` | `0x114C60` x41 | 1 string | 0 |  |  |  |  |  |

### Object tables registered by `0x031330`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.CallEventFunc` | `0x030AB0` x21 | 1 string | 0 |  |  |  |  |  |
| `<object>.CountActorsByBehaviorName` | `0x030AB0` x21 | 1 number; 2 number; 3 number; 4 number; 5 string | 2 (integer) | 8 | 8 | 5 | 1 |  |
| `<object>.CountActorsByBehaviorPedestrianEngage` | `0x030AB0` x21 | 1 number; 2 number; 3 number; 4 number | 2 (integer) |  |  |  |  |  |
| `<object>.CountActorsByBehaviorPriority` | `0x030AB0` x21 | 1 number; 2 number; 3 number; 4 number; 5 integer; 6 integer | 2 (integer) | 1 | 1 | 6 | 1 |  |
| `<object>.CountActorsByBehaviorType` | `0x030AB0` x21 | 1 number; 2 number; 3 number; 4 number; 5 string | 2 (integer) | 31 | 16 | 5 | 1-2 |  |
| `<object>.Enable` | `0x030AB0` x21 | 1 tested: nil/present | 0 | 24 | 15 | 0 | 0 |  |
| `<object>.EnumerateBehaviors` | `0x030AB0` x21 | 1 string | 0 |  |  |  |  |  |
| `<object>.SetActorDebug` | `0x030AB0` x21 | 1 integer? | 1 (integer) | 14 | 7 | 1 | 0 |  |
| `<object>.SetActorDebugDistance` | `0x030AB0` x21 | 1 number? | 1 (number) | 14 | 7 | 1 | 0 |  |
| `<object>.SetActorDebugFlags` | `0x030AB0` x21 | 1 integer? | 1 (integer) | 7 | 7 | 1 | 0 |  |
| `<object>.SetBehaviorChangeFunc` | `0x030AB0` x21 | 1 function; 2 string | 0 | 17 | 9 | 2 | 0 |  |
| `<object>.SetBehaviorCompleteFunc` | `0x030AB0` x21 | 1 function; 2 string | 0 | 15 | 6 | 2 | 0 |  |
| `<object>.SetCarUnload` | `0x030AB0` x21 | 1 string; 2 tested: nil | 0 | 7 | 3 | 2 | 0 |  |
| `<object>.SetEventFunc` | `0x030AB0` x21 | ... function | 0 | 14 | 14 | 1 | 0 |  |
| `<object>.SetPassengerEgressFunc` | `0x030AB0` x21 | 1 function; 2 string | 0 | 9 | 4 | 2 | 0 |  |
| `<object>.SetRoadDebug` | `0x030AB0` x21 | 1 integer? | 1 (integer) | 14 | 7 | 1 | 0 |  |
| `<object>.SetRoadDebugFlags` | `0x030AB0` x21 | 1 integer? | 1 (integer) | 7 | 7 | 1 | 0 |  |
| `<object>.UnsetBehaviorChangeFunc` | `0x030AB0` x21 | 1 string | 0 | 6 | 5 | 1 | 0 |  |
| `<object>.UnsetBehaviorCompleteFunc` | `0x030AB0` x21 | 1 string | 0 | 14 | 5 | 1 | 0 |  |
| `<object>.UnsetFuncs` | `0x030AB0` x21 |  | 0 |  |  |  |  |  |
| `<object>.UnsetPassengerEgressFunc` | `0x030AB0` x21 | 1 string | 0 | 10 | 3 | 1 | 0 |  |

### Object tables registered by `0x049B60`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Activate` | `0x0496B0` x23 | 1 userdata | 0 |  |  |  |  |  |
| `<object>.ActivateAll` | `0x0496B0` x23 |  | 0 |  |  |  |  |  |
| `<object>.CallEventFunc` (again) | `0x0496B0` x23 | 1 string | 0 |  |  |  |  |  |
| `<object>.Disable` | `0x0496B0` x23 | 1 tested: nil/present | 1 (boolean) | 18 | 16 | 0 | 0 |  |
| `<object>.GetActiveBlocks` | `0x0496B0` x23 |  | 1 (integer) | 7 | 7 | 0 | all |  |
| `<object>.GetBurnDamage` | `0x0496B0` x23 | 1 userdata | 1 (number) | 7 | 7 | 1 | all |  |
| `<object>.GetDamaged` | `0x0496B0` x23 |  | 1 (integer) | 7 | 7 | 0 | 1 |  |
| `<object>.GetDestroyed` | `0x0496B0` x23 |  | 1 (integer) | 7 | 7 | 0 | all |  |
| `<object>.GetDisableFlag` | `0x0496B0` x23 |  | 1 (boolean) |  |  |  |  |  |
| `<object>.GetHealth` | `0x0496B0` x23 | 1 userdata | 1 (number) | 28 | 7 | 1, 0+ | 1, all |  |
| `<object>.GetLightEnable` | `0x0496B0` x23 |  | 1 (boolean) |  |  |  |  |  |
| `<object>.GetNearest` | `0x0496B0` x23 | 1 number; 2 number | 1 (userdata) |  |  |  |  |  |
| `<object>.GetNum` | `0x0496B0` x23 |  | 1 (integer) | 7 | 7 | 0 | all |  |
| `<object>.GetVisible` | `0x0496B0` x23 |  | 1 (integer) | 7 | 7 | 0 | 1 |  |
| `<object>.GetVisiblePieces` | `0x0496B0` x23 |  | 1 (integer) | 7 | 7 | 0 | 1 |  |
| `<object>.Hide` | `0x0496B0` x23 |  | 0 |  |  |  |  |  |
| `<object>.IsBuilding` | `0x0496B0` x23 | 1 userdata? | 1 (boolean) | 7 | 7 | 1 | 1 |  |
| `<object>.Reset` | `0x0496B0` x23 | 1 userdata | 0 | 1 | 1 | 0 | 0 |  |
| `<object>.ResetAll` | `0x0496B0` x23 |  | 0 |  |  |  |  |  |
| `<object>.SetEventFunc` (again) | `0x0496B0` x23 | ... function | 0 | 14 | 14 | 1 | 0 |  |
| `<object>.SetLightEnable` | `0x0496B0` x23 | 1 tested: nil/present | 1 (boolean) | 2 | 2 | 1 | 0 |  |
| `<object>.SetParam` | `0x0496B0` x23 | 1 string; 2 integer/number?; 3 number; 4 number | 0 | 175 | 35 | 1-5 | 0 |  |
| `<object>.Show` | `0x0496B0` x23 |  | 0 |  |  |  |  |  |

### Object tables registered by `0x052940`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Get3DSpeed` | `0x0801C0` x84 | [obj] [component `0x052630`] | 1 (number) |  |  |  |  |  |
| `<object>.GetBodyTwist` | `0x0801C0` x84 | [obj] [component `0x052630`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetDistAbove` | `0x0801C0` x84 | [obj] [component `0x052630`] | 1 (number) |  |  |  |  |  |
| `<object>.GetHeading` | `0x0801C0` x84 | [obj] [component `0x052630`] | 1 (number) | 16 | 16 | 0 | 1 |  |
| `<object>.GetMoveState` | `0x0801C0` x84 | [obj] [component `0x052630`] | 1 (integer) |  |  |  |  |  |
| `<object>.GetSpeed` | `0x0801C0` x84 | [obj] [component `0x052630`] | 1 (number) | 7 | 7 | 1 | 1 |  |
| `<object>.GetVelocity` | `0x0801C0` x84 | [obj] [component `0x052630`] | 3 (number) |  |  |  |  |  |
| `<object>.SetBodyTwist` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x052630`] | 0 |  |  |  |  |  |
| `<object>.SetHeading` | `0x0801C0` x84 | [obj] 3 number [component `0x04CA10`] | ? | 57 | 39 | 1-2 | 0 |  |
| `<object>.SetJetPack` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x052630`] | 0 |  |  |  |  |  |
| `<object>.SetMoveState` | `0x0801C0` x84 | [obj] 1 integer; 2 function [component `0x052630`] | 1 (boolean) | 21 | 7 | 2 | 0 |  |
| `<object>.SetPos` | `0x0801C0` x84 | [obj] 1 number; 2 number; 3 number; 4 tested: nil/present [component `0x052630`] | 0 | 87 | 45 | 3-4 | 0 |  |

### Object tables registered by `0x05A1E0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Accumulate` | `0x059F50` x10 | 1 string; 2 integer | 0 |  |  |  |  |  |
| `<object>.AddDenomination` | `0x059F50` x10 | 1 string; 2 integer | 0 | 7 | 7 | 2 | 0 |  |
| `<object>.Bank` | `0x059F50` x10 | 1 string; 2 integer | 1 (integer) |  |  |  |  |  |
| `<object>.GetAccumulated` | `0x059F50` x10 | 1 string | 1 (integer) | 9 | 9 | 1 | all |  |
| `<object>.GetAccumulatedValue` | `0x059F50` x10 |  | 1 (integer) |  |  |  |  |  |
| `<object>.GetBankBalance` | `0x059F50` x10 |  | 1 (integer) | 8 | 8 | 0 | 1 |  |
| `<object>.GetDenominations` | `0x059F50` x10 |  | 1 (integer/nil/string/table) |  |  |  |  |  |
| `<object>.SetBalanceLimit` | `0x059F50` x10 | 1 integer | 1 (integer) |  |  |  |  |  |
| `<object>.SetBankBalance` | `0x059F50` x10 | 1 integer | 0 | 8 | 8 | 1 | 0 |  |
| `<object>.Spend` | `0x059F50` x10 | 1 integer | 1 (boolean) |  |  |  |  |  |

### Object tables registered by `0x05BC20`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.AddFearLevel` | `0x05BA00` x11 | 1 integer; 2 number | 0 | 28 | 7 | 2 | 0 |  |
| `<object>.GetAwarenessCount` | `0x05BA00` x11 |  | 1 (integer) | 7 | 7 | 0 | all |  |
| `<object>.GetFearLevel` | `0x05BA00` x11 |  | 1 (integer) | 43 | 33 | 0 | 1, all |  |
| `<object>.GetFearLevelCount` | `0x05BA00` x11 |  | 1 (integer) | 7 | 7 | 0 | 1 |  |
| `<object>.GetPendingAwarenessCount` | `0x05BA00` x11 |  | 1 (integer) | 1 | 1 | 0 | 1 |  |
| `<object>.SetEffectPeriod` | `0x05BA00` x11 | 1 number | 0 |  |  |  |  |  |
| `<object>.SetEffectRampingScale` | `0x05BA00` x11 | 1 number | 0 |  |  |  |  |  |
| `<object>.SetFearInactiveTime` | `0x05BA00` x11 | 1 number | 0 | 7 | 7 | 1 | 0 |  |
| `<object>.SetFearLevel` | `0x05BA00` x11 | 1 integer | 0 | 57 | 22 | 1 | 0 |  |
| `<object>.SetFearLevelRange` | `0x05BA00` x11 | 1 integer; 2 integer | 0 | 45 | 21 | 2 | 0 |  |
| `<object>.SetFearRemovalTime` | `0x05BA00` x11 | 1 number | 0 | 7 | 7 | 1 | 0 |  |

### Object tables registered by `0x06ABA0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.CreateObject` | `0x06A260` x26 | 1 string; 3 string; 4 number; 5 number; 6 number; 7 string; 8 integer; 9 number; ... string | 0 | 71 | 18 | 2-9 | 0 |  |
| `<object>.CullAllDirectedSpawns` | `0x06A260` x26 | 1 tested: nil/present | 0 | 4 | 3 | 1 | 0 |  |
| `<object>.CullLayer` | `0x06A260` x26 | 1 string | 0 | 124 | 31 | 1-2 | 0 |  |
| `<object>.DestroyTag` | `0x06A260` x26 | 1 string | 0 | 52 | 16 | 1 | 0 |  |
| `<object>.GetActiveLayerCrcs` | `0x06A260` x26 |  | 0/1 (nil/string) |  |  |  |  |  |
| `<object>.RemoveAllDeadObjects` | `0x06A260` x26 | 1 tested: nil/present | 0 | 9 | 9 | 1 | 0 |  |
| `<object>.ResetTag` | `0x06A260` x26 | 1 string | 0 | 4 | 3 | 1-2 | 0 |  |
| `<object>.RestartLayer` | `0x06A260` x26 | 1 string; 2 number | 0 | 34 | 17 | 1-2 | 0 |  |
| `<object>.SetCreateFunc` | `0x06A260` x26 | 1 function; 2 string | 0 | 8 | 4 | 2 | 0 |  |
| `<object>.SetCullFunc` | `0x06A260` x26 | 1 function; 2 string | 0 |  |  |  |  |  |
| `<object>.SetDebugFadeDeadObjects` | `0x06A260` x26 | (no handler) |  | 8 | 8 | 1 | 0 |  |
| `<object>.SetDebugFlags` | `0x06A260` x26 | 1 integer | 0 | 21 | 7 | 1 | 0 |  |
| `<object>.SetDebugRange` | `0x06A260` x26 | 1 number | 0 | 7 | 7 | 1 | 0 |  |
| `<object>.SetDestroyFunc` | `0x06A260` x26 | 1 function; 2 string | 0 | 72 | 31 | 1-2 | 0 |  |
| `<object>.SetDirectedSpawnLevel` | `0x06A260` x26 | 1 integer; 2 tested: table; ... table | 0 | 125 | 29 | 2 | 0 |  |
| `<object>.SetDirectedSpawnOneShot` | `0x06A260` x26 | 1 tested: table; ... table | 0 | 8 | 3 | 1 | 0 |  |
| `<object>.SetFlag` | `0x06A260` x26 | 1 string; 2 string | 0 | 94 | 19 | 2 | 0 |  |
| `<object>.SetMaxManagedObjects` | `0x06A260` x26 | 1 integer | 0 | 3 | 2 | 1 | 0 |  |
| `<object>.SetNoSpawnRadiusMod` | `0x06A260` x26 | 1 number | 0 | 7 | 7 | 1 | 0 |  |
| `<object>.SetRespawnCount` | `0x06A260` x26 | 1 string; 2 integer | 0 |  |  |  |  |  |
| `<object>.StartLayer` | `0x06A260` x26 | 1 string; 2 number | 0 | 188 | 49 | 1-2 | 0 |  |
| `<object>.StopLayer` | `0x06A260` x26 | 1 string | 0 | 96 | 25 | 1-2 | 0 |  |
| `<object>.UnsetCreateFunc` | `0x06A260` x26 | 1 string | 0 |  |  |  |  |  |
| `<object>.UnsetCullFunc` | `0x06A260` x26 | 1 string | 0 |  |  |  |  |  |
| `<object>.UnsetDestroyFunc` | `0x06A260` x26 | 1 string | 0 | 21 | 5 | 1 | 0 |  |
| `<object>.UnsetFuncs` (again) | `0x06A260` x26 |  | 0 |  |  |  |  |  |

### Object tables registered by `0x06B640`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.AppendRule` | `0x06B4A0` x4 | 1 string; 2 string; 3 string; 4 string; 5 string | 0 | 98 | 7 | 4 | 0 |  |
| `<object>.List` | `0x06B4A0` x4 |  | 0 |  |  |  |  |  |
| `<object>.Load` | `0x06B4A0` x4 | ... integer [component `0x063580`] | 0 | 14 | 14 | 1 | 0 |  |
| `<object>.PrependRule` | `0x06B4A0` x4 | 1 string; 2 string; 3 string; 4 string; 5 string | 0 |  |  |  |  |  |

### Object tables registered by `0x07B600`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.GetPickupCount` | `0x07B5F0` x4 | 1 string [component `0x07B4A0`] | 2 (integer/nil) | 48 | 16 | 1 | 2 |  |
| `<object>.LoadSite` | `0x07B5F0` x4 | [component `0x07B4A0`] | 1 (integer/nil) | 8 | 8 | 0 | 0 |  |
| `<object>.SaveSite` | `0x07B5F0` x4 | [component `0x07B4A0`] | 0 | 7 | 7 | 0 | 0 |  |
| `<object>.SetProfileKeyPrefix` | `0x07B5F0` x4 | 1 string [component `0x07B4A0`] | 0 | 7 | 7 | 1 | 0 |  |

### Object tables registered by `0x080490`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.AddVOEffect` | `0x0801C0` x84 | [obj] 1 string/string, hashed; 2 boolean, optional; 3 number; 4 boolean, optional [component `0x083A50`] | 0 | 91 | 7 | 4 | 0 |  |
| `<object>.AlignCamera` | `0x0801C0` x84 | [obj] | 0 |  |  |  |  |  |
| `<object>.CallEffectEvent` | `0x0801C0` x84 | [obj] 1 string/string, hashed; 2 number; 3 number; ... number [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.CallVOEffect` | `0x0801C0` x84 | [obj] 1 string/string, hashed [component `0x083A50`] | 0 |  |  |  |  |  |
| `<object>.CanFireWeapon` | `0x0801C0` x84 | [obj] 1 integer [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.CanSetWeapon` | `0x0801C0` x84 | [obj] 1 integer, optional [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.ClearVOEffects` | `0x0801C0` x84 | (no handler) |  |  |  |  |  |  |
| `<object>.DeregisterVolumeObject` | `0x0801C0` x84 | [obj] 1 string | 0 | 14 | 14 | 1 | 0 |  |
| `<object>.DetachWeapon` | `0x0801C0` x84 | [obj] 1 integer, optional [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.FireWeapon` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.GetAnimNameCrc` | `0x0801C0` x84 | [obj] 1 integer [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetAnimProgress` | `0x0801C0` x84 | [obj] 1 integer [component `0x10A3E0`] | 1 (number) | 1 | 1 | 2 | 1 |  |
| `<object>.GetAnims` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 1 (integer/nil/string/table) |  |  |  |  |  |
| `<object>.GetAnimSpeed` | `0x0801C0` x84 | [obj] 1 integer [component `0x10A3E0`] | 1 (number) |  |  |  |  |  |
| `<object>.GetDrawFlag` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetForceHide` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetFront` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetHealth` (again) | `0x0801C0` x84 | [obj] 1 userdata [component `0x0496B0`] | 1 (number) | 28 | 7 | 1, 0+ | 1, all |  |
| `<object>.GetHealthFrac` | `0x0801C0` x84 | [obj] [component `0x105DE0`] | 1 (number) | 14 | 7 | 0+ | 1 |  |
| `<object>.GetHeightAboveWater` | `0x0801C0` x84 | [obj] | 1 (number) |  |  |  |  |  |
| `<object>.GetHolobobActorType` | `0x0801C0` x84 | [obj] | 1 (string) | 5 | 3 | 0 | 1 |  |
| `<object>.GetInfiniteWeaponAmmo` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetName` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetNameCrc` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetPlayerID` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 1 (integer) |  |  |  |  |  |
| `<object>.GetPlayerObject` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 1 (userdata) |  |  |  |  |  |
| `<object>.GetPos` | `0x0801C0` x84 | [obj] [component `0x083A50`] | 3 (number) | 73 | 59 | 0-1, 0+ | 3 |  |
| `<object>.GetRight` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetRot` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 4 (number) |  |  |  |  |  |
| `<object>.GetScale` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 1 (number) |  |  |  |  |  |
| `<object>.GetShadowFlag` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetUp` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetWeapon` | `0x0801C0` x84 | [obj] 1 string [component `0x081CC0`] | 1 (userdata) | 14 | 8 | 1 | 1, all |  |
| `<object>.GetWireFlag` | `0x0801C0` x84 | (no handler) |  |  |  |  |  |  |
| `<object>.IsActor` | `0x0801C0` x84 | [obj] ... userdata [component `0x105DE0`] | 1 (boolean) | 7 | 7 | 1 | 1 |  |
| `<object>.IsAlive` | `0x0801C0` x84 | [obj] [component `0x10B5E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.IsInvulnerable` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.KillHoloBob` | `0x0801C0` x84 | [obj] | 0 | 1 | 1 | 0 | 0 |  |
| `<object>.LoadModel` | `0x0801C0` x84 | [obj] 1 string [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.RegisterVolumeObject` | `0x0801C0` x84 | [obj] 1 string | 0 | 14 | 14 | 1 | 0 |  |
| `<object>.ReleaseEffects` | `0x0801C0` x84 | [obj] [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.ReloadWeaponAmmo` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 0 | 14 | 7 | 0+ | 0 |  |
| `<object>.SetAnim` | `0x0801C0` x84 | [obj] 1 string/string, hashed; 2 integer; 3 number; 4 number | 0 | 24 | 4 | 2-4 | 0 |  |
| `<object>.SetAnim` (again) | `0x0801C0` x84 | [obj] 1 string/string, hashed; 2 integer; 3 number; 4 number | 0 | 24 | 4 | 2-4 | 0 |  |
| `<object>.SetAnimProgress` | `0x0801C0` x84 | [obj] 1 number; 2 integer | 0 |  |  |  |  |  |
| `<object>.SetAnimProgress` (again) | `0x0801C0` x84 | [obj] 1 number; 2 integer | 0 |  |  |  |  |  |
| `<object>.SetAnimSpeed` | `0x0801C0` x84 | [obj] 1 number; 2 integer | 0 |  |  |  |  |  |
| `<object>.SetAnimSpeed` (again) | `0x0801C0` x84 | [obj] 1 number; 2 integer | 0 |  |  |  |  |  |
| `<object>.SetDamagableImmunity` | `0x0801C0` x84 | [obj] 1 tested: nil; 2 string [component `0x105DE0`] | 0 | 244 | 59 | 3 | 0 |  |
| `<object>.SetDrawFlag` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetE3RoadOffset` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetForceHide` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetFrictionRequest` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetHealth` | `0x0801C0` x84 | [obj] 1 number [component `0x105DE0`] | 0 | 7 | 7 | 2 | 0 |  |
| `<object>.SetInfiniteWeaponAmmo` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x081CC0`] | 0 | 28 | 14 | 1 | 0 |  |
| `<object>.SetInvulnerable` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetPhysicsRequest` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x081CC0`] | 0 | 1 | 1 | 2 | 0 |  |
| `<object>.SetPos` (again) | `0x0801C0` x84 | [obj] 1 number; 2 number; 3 number; 4 tested: nil/present [component `0x052630`] | 0 | 87 | 45 | 3-4 | 0 |  |
| `<object>.SetPos` (again) | `0x0801C0` x84 | [obj] 1 number; 2 number; 3 number; 4 tested: nil/present [component `0x052630`] | 0 | 87 | 45 | 3-4 | 0 |  |
| `<object>.SetRot` | `0x0801C0` x84 | [obj] 1 number; 2 number; 3 number; ... number [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetScale` | `0x0801C0` x84 | [obj] ... number [component `0x0FB1F0`] | 0 |  |  |  |  |  |
| `<object>.SetShadowFlag` | `0x0801C0` x84 | [obj] 1 tested: nil [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetSound` | `0x0801C0` x84 | [obj] 1 string [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetSoundCrc` | `0x0801C0` x84 | [obj] 1 string, hashed [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetTargetableImmunity` | `0x0801C0` x84 | [obj] 1 tested: nil; 2 string [component `0x105DE0`] | 0 | 216 | 45 | 3 | 0 |  |
| `<object>.SetTrigger` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetTriggerMask` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetTriggerMode` | `0x0801C0` x84 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetWeapon` | `0x0801C0` x84 | [obj] 1 string, optional; 2 integer, optional; 3 boolean, optional [component `0x081CC0`] | 1 (boolean) | 48 | 13 | 1-3 | 0, all |  |
| `<object>.SetWeaponAmmo` | `0x0801C0` x84 | [obj] 1 string; 2 integer [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetWeaponAmmo` (again) | `0x0801C0` x84 | [obj] 1 string; 2 integer [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetWireFlag` | `0x0801C0` x84 | (no handler) |  |  |  |  |  |  |

### Object tables registered by `0x0810E0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Add` | `0x081010` x6 |  | 1 (userdata) |  |  |  |  |  |
| `<object>.GetPlayer` | `0x081010` x6 |  | 1 (userdata) | 7 | 7 | 0 | 1 |  |
| `<object>.SetCurrentPlayerID` | `0x081010` x6 |  | 0 |  |  |  |  |  |
| `<object>.SetDeathFunc` | `0x081010` x6 | 1 function | 0 | 7 | 7 | 1 | 0 |  |
| `<object>.SetFlashBarFunc` | `0x081010` x6 | 1 function | 0 | 7 | 7 | 1 | 0 |  |
| `<object>.SetHitFunc` | `0x081010` x6 | 1 function | 0 | 7 | 7 | 1 | 0 |  |

### Object tables registered by `0x084BB0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.AbductoBeam` | `0x083A50` x65 | (no handler) |  |  |  |  |  |  |
| `<object>.ActivateCamera` | `0x083A50` x65 | [obj] | 0 | 8 | 8 | 0+ | 0 |  |
| `<object>.AddVOEffect` (again) | `0x083A50` x65 | [obj] 1 string/string, hashed; 2 boolean, optional; 3 number; 4 boolean, optional | 0 | 91 | 7 | 4 | 0 |  |
| `<object>.CallVOEffect` (again) | `0x083A50` x65 | [obj] 1 string/string, hashed | 0 |  |  |  |  |  |
| `<object>.CanFireWeapon` (again) | `0x083A50` x65 | [obj] 1 integer, optional | 1 (boolean) |  |  |  |  |  |
| `<object>.CanSetWeapon` (again) | `0x083A50` x65 | [obj] 1 integer, optional | 1 (boolean) |  |  |  |  |  |
| `<object>.DetachWeapon` (again) | `0x083A50` x65 | [obj] 1 integer, optional | 1 (boolean) |  |  |  |  |  |
| `<object>.FireWeapon` (again) | `0x083A50` x65 | [obj] | 0 |  |  |  |  |  |
| `<object>.FreezeConcentration` | `0x083A50` x65 | [obj] 1 tested: nil | 0 | 71 | 46 | 1 | 0 |  |
| `<object>.Get3DSpeed` (again) | `0x083A50` x65 | [obj] | 1 (number) |  |  |  |  |  |
| `<object>.GetCameraUpdateEnable` | `0x083A50` x65 | [obj] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetCharacter` | `0x083A50` x65 | [obj] | 1 (userdata) | 7 | 7 | 1 | 1 |  |
| `<object>.GetCharacterMoveState` | `0x083A50` x65 | [obj] | 1 (integer) | 21 | 14 | 0 | 1 |  |
| `<object>.GetConcentration` | `0x083A50` x65 | [obj] | 1 (number) | 1 | 1 | 0 | 1 |  |
| `<object>.GetFirstPerson` | `0x083A50` x65 | [obj] | 1 (boolean) | 9 | 9 | 0+ | 1 |  |
| `<object>.GetFocus` | `0x083A50` x65 | [obj] | 1 (integer) | 111 | 55 | 0+ | 1 |  |
| `<object>.GetGroundHeight` | `0x083A50` x65 | [obj] | 1 (number) |  |  |  |  |  |
| `<object>.GetHoloBobEnable` | `0x083A50` x65 | [obj] | 1 (boolean) | 47 | 44 | 0, 0+ | 1, all |  |
| `<object>.GetHoloModelEnable` | `0x083A50` x65 | [obj] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetID` | `0x083A50` x65 | [obj] | 1 (integer) | 198 | 50 | 0 | 1, all |  |
| `<object>.GetJetPackEnable` | `0x083A50` x65 | [obj] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetMoveState` (again) | `0x083A50` x65 | [obj] | 1 (integer) |  |  |  |  |  |
| `<object>.GetPos` (again) | `0x083A50` x65 | [obj] | 3 (number) | 73 | 59 | 0-1, 0+ | 3 |  |
| `<object>.GetShip` | `0x083A50` x65 | [obj] | 1 (userdata) | 7 | 7 | 1 | 1 |  |
| `<object>.GetShipMoveState` | `0x083A50` x65 | [obj] | 1 (integer) |  |  |  |  |  |
| `<object>.GetSpeed` (again) | `0x083A50` x65 | [obj] | 1 (number) | 7 | 7 | 1 | 1 |  |
| `<object>.GetTarget` | `0x083A50` x65 | [obj] | 1 (userdata) | 7 | 7 | 0+ | 1 |  |
| `<object>.GetVel` | `0x083A50` x65 | [obj] | 3 (number) | 7 | 7 | 1 | 3 |  |
| `<object>.GetWeapon` (again) | `0x083A50` x65 | [obj] 1 string | 1 (userdata) | 14 | 8 | 1 | 1, all |  |
| `<object>.GetWeaponTargetActorHealthFrac` | `0x083A50` x65 | [obj] | 1 (nil/number) | 7 | 7 | 0 | 1 |  |
| `<object>.HasManualLock` | `0x083A50` x65 | [obj] | 1 (boolean) |  |  |  |  |  |
| `<object>.IsProbeActive` | `0x083A50` x65 | [obj] | 0 |  |  |  |  |  |
| `<object>.IsWeaponLockActive` | `0x083A50` x65 | [obj] | 1 (boolean) |  |  |  |  |  |
| `<object>.IsWeaponLockVisible` | `0x083A50` x65 | [obj] | 1 (boolean) |  |  |  |  |  |
| `<object>.Move` | `0x083A50` x65 | [obj] 1 number; 2 number; 3 number; 4 number | 0 | 21 | 7 | 7 | 0 |  |
| `<object>.MoveCamera` | `0x083A50` x65 | [obj] 1 number; 2 number; 3 number; 4 number; 5 number; 6 number | 0 |  |  |  |  |  |
| `<object>.SendWeaponEvent` | `0x083A50` x65 | [obj] 1 string; 2 integer; 3 number | 0 | 339 | 73 | 1-4 | 0 |  |
| `<object>.SetBehavior` | `0x083A50` x65 | [obj] 1 string | 0/1 |  |  |  |  |  |
| `<object>.SetCameraParams` | `0x083A50` x65 | (no handler) |  |  |  |  |  |  |
| `<object>.SetCameraPitchInvert` | `0x083A50` x65 | [obj] 1 tested: nil | 0 | 31 | 23 | 1-2, 0+ | 0 |  |
| `<object>.SetCameraPitchSensitivity` | `0x083A50` x65 | [obj] 1 number | 0 |  |  |  |  |  |
| `<object>.SetCameraSingleStick` | `0x083A50` x65 | (no handler) |  | 16 | 8 | 2 | 0 |  |
| `<object>.SetCameraUpdateEnable` | `0x083A50` x65 | [obj] 1 tested: nil | 0 |  |  |  |  |  |
| `<object>.SetCameraYawInvert` | `0x083A50` x65 | [obj] 1 tested: nil | 0 | 31 | 23 | 1-2, 0+ | 0 |  |
| `<object>.SetCameraYawSensitivity` | `0x083A50` x65 | [obj] 1 number | 0 |  |  |  |  |  |
| `<object>.SetCharacterMoveState` | `0x083A50` x65 | [obj] 1 integer | 0 |  |  |  |  |  |
| `<object>.SetConcentration` | `0x083A50` x65 | [obj] 1 number | 0 | 3 | 1 | 1 | 0 |  |
| `<object>.SetConcentrationMax` | `0x083A50` x65 | [obj] 1 number | 0 | 18 | 9 | 1 | 0 |  |
| `<object>.SetE3RoadOffset` (again) | `0x083A50` x65 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetFirstPerson` | `0x083A50` x65 | [obj] 1 tested: nil | 0 | 9 | 9 | 2 | 0 |  |
| `<object>.SetFocusCharacter` | `0x083A50` x65 | [obj] 1 tested: nil; 2 tested: nil | 0 | 29 | 22 | 3 | 0 |  |
| `<object>.SetFocusShip` | `0x083A50` x65 | [obj] 1 tested: nil | 0 | 28 | 21 | 2, 0+ | 0 |  |
| `<object>.SetJetPackEnable` | `0x083A50` x65 | [obj] 1 tested: nil | 0 | 14 | 7 | 2 | 0 |  |
| `<object>.SetMoveState` (again) | `0x083A50` x65 | [obj] 1 integer | 0 | 21 | 7 | 2 | 0 |  |
| `<object>.SetParam` (again) | `0x083A50` x65 | [obj] 1 string; ... number | 0 | 175 | 35 | 1-5 | 0 |  |
| `<object>.SetPFXTest` | `0x083A50` x65 | (no handler) |  |  |  |  |  |  |
| `<object>.SetPos` (again) | `0x083A50` x65 | [obj] 1 number; 2 number; 3 number; 4 tested: nil/present | 0 | 87 | 45 | 3-4 | 0 |  |
| `<object>.SetShipMoveState` | `0x083A50` x65 | [obj] 1 integer | 0 | 1 | 1 | 2 | 0 |  |
| `<object>.SetStartPoint` | `0x083A50` x65 | [obj] 1 number; 2 number; 3 number; 4 number; 5 number; 6 number; 7 number | 0 | 7 | 7 | 4 | 0 |  |
| `<object>.SetVel` | `0x083A50` x65 | [obj] 1 number; 2 number; 3 number | 0 | 15 | 15 | 4 | 0 |  |
| `<object>.SetVOVocalizationFlag` | `0x083A50` x65 | [obj] 1 string/string, hashed | 0 | 14 | 7 | 1 | 0 |  |
| `<object>.SetVOVocalizationsDelay` | `0x083A50` x65 | [obj] 1 number | 0 | 7 | 7 | 1 | 0 |  |
| `<object>.SetWeapon` (again) | `0x083A50` x65 | [obj] 1 string; 2 integer, optional; 3 boolean, optional | 1 (boolean) | 48 | 13 | 1-3 | 0, all |  |
| `<object>.ToggleFirstPerson` | `0x083A50` x65 | [obj] | 0 |  |  |  |  |  |
| `<object>.ToggleIgnoreStimulus` | `0x083A50` x65 | [obj] | 0 |  |  |  |  |  |

### Object tables registered by `0x086BA0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.AbductoBeam` (again) | `0x086AC0` x75 | (no handler) |  |  |  |  |  |  |
| `<object>.CallEffectEvent` (again) | `0x086AC0` x75 | [obj] 1 string/string, hashed; 2 number; 3 number; ... number [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.CanFireWeapon` (again) | `0x086AC0` x75 | [obj] 1 integer [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.CanSetWeapon` (again) | `0x086AC0` x75 | [obj] 1 integer, optional [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.DetachWeapon` (again) | `0x086AC0` x75 | [obj] 1 integer, optional [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.FireWeapon` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.GetAbductoBeamWeapon` | `0x086AC0` x75 | (no handler) |  |  |  |  |  |  |
| `<object>.GetAnimNameCrc` (again) | `0x086AC0` x75 | [obj] 1 integer [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetAnimProgress` (again) | `0x086AC0` x75 | [obj] 1 integer [component `0x10A3E0`] | 1 (number) | 1 | 1 | 2 | 1 |  |
| `<object>.GetAnims` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 1 (integer/nil/string/table) |  |  |  |  |  |
| `<object>.GetAnimSpeed` (again) | `0x086AC0` x75 | [obj] 1 integer [component `0x10A3E0`] | 1 (number) |  |  |  |  |  |
| `<object>.GetDrawFlag` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetForceHide` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetFront` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetHealth` (again) | `0x086AC0` x75 | [obj] 1 userdata [component `0x0496B0`] | 1 (number) | 28 | 7 | 1, 0+ | 1, all |  |
| `<object>.GetHealthFrac` (again) | `0x086AC0` x75 | [obj] [component `0x105DE0`] | 1 (number) | 14 | 7 | 0+ | 1 |  |
| `<object>.GetInfiniteWeaponAmmo` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetLandingBeamDown` | `0x086AC0` x75 | [obj] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetName` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetNameCrc` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetPlayerID` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 1 (integer) |  |  |  |  |  |
| `<object>.GetPlayerObject` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 1 (userdata) |  |  |  |  |  |
| `<object>.GetPos` (again) | `0x086AC0` x75 | [obj] [component `0x083A50`] | 3 (number) | 73 | 59 | 0-1, 0+ | 3 |  |
| `<object>.GetRight` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetRot` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 4 (number) |  |  |  |  |  |
| `<object>.GetScale` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 1 (number) |  |  |  |  |  |
| `<object>.GetShadowFlag` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetShowEntryBeam` | `0x086AC0` x75 | [obj] | 0 |  |  |  |  |  |
| `<object>.GetUp` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetWeapon` (again) | `0x086AC0` x75 | [obj] 1 string [component `0x081CC0`] | 1 (userdata) | 14 | 8 | 1 | 1, all |  |
| `<object>.GetWireFlag` (again) | `0x086AC0` x75 | (no handler) |  |  |  |  |  |  |
| `<object>.IsActor` (again) | `0x086AC0` x75 | [obj] ... userdata [component `0x105DE0`] | 1 (boolean) | 7 | 7 | 1 | 1 |  |
| `<object>.IsAlive` (again) | `0x086AC0` x75 | [obj] [component `0x10B5E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.IsInvulnerable` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.LoadModel` (again) | `0x086AC0` x75 | [obj] 1 string [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.ReleaseEffects` (again) | `0x086AC0` x75 | [obj] [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.ReloadWeaponAmmo` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 0 | 14 | 7 | 0+ | 0 |  |
| `<object>.SetAnim` (again) | `0x086AC0` x75 | [obj] 1 string/string, hashed; 2 integer; 3 number; 4 number [component `0x0801C0`] | 0 | 24 | 4 | 2-4 | 0 |  |
| `<object>.SetAnimProgress` (again) | `0x086AC0` x75 | [obj] 1 number; 2 integer [component `0x0801C0`] | 0 |  |  |  |  |  |
| `<object>.SetAnimSpeed` (again) | `0x086AC0` x75 | [obj] 1 number; 2 integer [component `0x0801C0`] | 0 |  |  |  |  |  |
| `<object>.SetDamagableImmunity` (again) | `0x086AC0` x75 | [obj] 1 tested: nil; 2 string [component `0x105DE0`] | 0 | 244 | 59 | 3 | 0 |  |
| `<object>.SetDrawFlag` (again) | `0x086AC0` x75 | [obj] 1 tested: nil [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetE3RoadOffset` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetForceHide` (again) | `0x086AC0` x75 | [obj] 1 tested: nil [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetFrictionRequest` (again) | `0x086AC0` x75 | [obj] 1 tested: nil [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetHealth` (again) | `0x086AC0` x75 | [obj] 1 number [component `0x105DE0`] | 0 | 7 | 7 | 2 | 0 |  |
| `<object>.SetInfiniteWeaponAmmo` (again) | `0x086AC0` x75 | [obj] 1 tested: nil [component `0x081CC0`] | 0 | 28 | 14 | 1 | 0 |  |
| `<object>.SetInvulnerable` (again) | `0x086AC0` x75 | [obj] 1 tested: nil [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetLandingBeamDown` | `0x086AC0` x75 | [obj] 1 tested: nil | 0 |  |  |  |  |  |
| `<object>.SetPhysicsRequest` (again) | `0x086AC0` x75 | [obj] 1 tested: nil [component `0x081CC0`] | 0 | 1 | 1 | 2 | 0 |  |
| `<object>.SetPos` (again) | `0x086AC0` x75 | [obj] 1 number; 2 number; 3 number; 4 tested: nil/present [component `0x052630`] | 0 | 87 | 45 | 3-4 | 0 |  |
| `<object>.SetPos` (again) | `0x086AC0` x75 | [obj] 1 number; 2 number; 3 number; 4 tested: nil/present [component `0x052630`] | 0 | 87 | 45 | 3-4 | 0 |  |
| `<object>.SetRot` (again) | `0x086AC0` x75 | [obj] 1 number; 2 number; 3 number; ... number [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetScale` (again) | `0x086AC0` x75 | [obj] ... number [component `0x0FB1F0`] | 0 |  |  |  |  |  |
| `<object>.SetShadowFlag` (again) | `0x086AC0` x75 | [obj] 1 tested: nil [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetShowEntryBeam` | `0x086AC0` x75 | [obj] | 0 |  |  |  |  |  |
| `<object>.SetSound` (again) | `0x086AC0` x75 | [obj] 1 string [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetSoundCrc` (again) | `0x086AC0` x75 | [obj] 1 string, hashed [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetTargetableImmunity` (again) | `0x086AC0` x75 | [obj] 1 tested: nil; 2 string [component `0x105DE0`] | 0 | 216 | 45 | 3 | 0 |  |
| `<object>.SetTrigger` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetTriggerMask` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetTriggerMode` (again) | `0x086AC0` x75 | [obj] [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetWeapon` (again) | `0x086AC0` x75 | [obj] 1 string, optional; 2 integer, optional; 3 boolean, optional [component `0x081CC0`] | 1 (boolean) | 48 | 13 | 1-3 | 0, all |  |
| `<object>.SetWeaponAmmo` (again) | `0x086AC0` x75 | [obj] 1 string; 2 integer [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetWeaponAmmo` (again) | `0x086AC0` x75 | [obj] 1 string; 2 integer [component `0x081CC0`] | 0 |  |  |  |  |  |
| `<object>.SetWireFlag` (again) | `0x086AC0` x75 | (no handler) |  |  |  |  |  |  |

### Object tables registered by `0x089430`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Add` (again) | `0x089360` x4 | 1 string; 2 number; 3 number; 4 number | 0 |  |  |  |  |  |
| `<object>.GetNum` (again) | `0x089360` x4 |  | 1 (integer) | 7 | 7 | 0 | all |  |
| `<object>.RemoveAll` | `0x089360` x4 |  | 0 | 14 | 7 | 0 | 0 |  |
| `<object>.SetPowerupEventFunc` | `0x089360` x4 | ... function | 0 | 7 | 7 | 1 | 0 |  |

### Object tables registered by `0x08DEE0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Get3DSpeed` (again) | `0x086AC0` x75 | [obj] [component `0x052630`] | 1 (number) |  |  |  |  |  |
| `<object>.GetDistAbove` (again) | `0x086AC0` x75 | [obj] [component `0x052630`] | 1 (number) |  |  |  |  |  |
| `<object>.GetHeading` (again) | `0x086AC0` x75 | [obj] [component `0x052630`] | 1 (number) | 16 | 16 | 0 | 1 |  |
| `<object>.GetMoveState` (again) | `0x086AC0` x75 | [obj] [component `0x052630`] | 1 (integer) |  |  |  |  |  |
| `<object>.GetSpeed` (again) | `0x086AC0` x75 | [obj] [component `0x052630`] | 1 (number) | 7 | 7 | 1 | 1 |  |
| `<object>.GetVelocity` (again) | `0x086AC0` x75 | [obj] [component `0x052630`] | 3 (number) |  |  |  |  |  |
| `<object>.SetHeading` (again) | `0x086AC0` x75 | [obj] 3 number [component `0x04CA10`] | ? | 57 | 39 | 1-2 | 0 |  |
| `<object>.SetMoveState` (again) | `0x086AC0` x75 | [obj] 1 integer; 2 function [component `0x052630`] | 1 (boolean) | 21 | 7 | 2 | 0 |  |
| `<object>.ToggleHeight` | `0x086AC0` x75 | [obj] [component `0x08DCD0`] | 0 | 7 | 7 | 0+ | 0 |  |

### Object tables registered by `0x095630`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.SetStimulusDebug` | `0x0955B0` | 1 integer? | 1 (integer) | 14 | 7 | 1 | 0 |  |

### Object tables registered by `0x097560`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.GetTagThought` | `0x097400` x3 | 1 string; 2 number | 0/2 (string) |  |  |  |  |  |
| `<object>.GetTypeThought` | `0x097400` x3 | 1 string; 2 number | 0/2 (string) |  |  |  |  |  |
| `<object>.Load` (again) | `0x097400` x3 | 1 string | 0 | 14 | 14 | 1 | 0 |  |

### Object tables registered by `0x1063E0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.GetHealth` (again) | `0x1063B0` x6 | 1 userdata [component `0x0496B0`] | 1 (number) | 28 | 7 | 1, 0+ | 1, all |  |
| `<object>.GetHealthFrac` (again) | `0x1063B0` x6 | [component `0x105DE0`] | 1 (number) | 14 | 7 | 0+ | 1 |  |
| `<object>.IsActor` (again) | `0x1063B0` x6 | ... userdata [component `0x105DE0`] | 1 (boolean) | 7 | 7 | 1 | 1 |  |
| `<object>.SetDamagableImmunity` (again) | `0x1063B0` x6 | 1 tested: nil; 2 string [component `0x105DE0`] | 0 | 244 | 59 | 3 | 0 |  |
| `<object>.SetHealth` (again) | `0x1063B0` x6 | 1 number [component `0x105DE0`] | 0 | 7 | 7 | 2 | 0 |  |
| `<object>.SetTargetableImmunity` (again) | `0x1063B0` x6 | 1 tested: nil; 2 string [component `0x105DE0`] | 0 | 216 | 45 | 3 | 0 |  |

### Object tables registered by `0x10B660`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.CallEffectEvent` (again) | `0x10B5E0` x30 | 1 string/string, hashed; 2 number; 3 number; ... number [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetAnimNameCrc` (again) | `0x10B5E0` x30 | 1 integer [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetAnimProgress` (again) | `0x10B5E0` x30 | 1 integer [component `0x10A3E0`] | 1 (number) | 1 | 1 | 2 | 1 |  |
| `<object>.GetAnims` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 1 (integer/nil/string/table) |  |  |  |  |  |
| `<object>.GetAnimSpeed` (again) | `0x10B5E0` x30 | 1 integer [component `0x10A3E0`] | 1 (number) |  |  |  |  |  |
| `<object>.GetDrawFlag` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetFront` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetName` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetNameCrc` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 1 (string) |  |  |  |  |  |
| `<object>.GetPos` (again) | `0x10B5E0` x30 | [obj] [component `0x083A50`] | 3 (number) | 73 | 59 | 0-1, 0+ | 3 |  |
| `<object>.GetRight` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetRot` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 4 (number) |  |  |  |  |  |
| `<object>.GetScale` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 1 (number) |  |  |  |  |  |
| `<object>.GetShadowFlag` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 1 (boolean) |  |  |  |  |  |
| `<object>.GetUp` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 3 (number) |  |  |  |  |  |
| `<object>.GetWireFlag` (again) | `0x10B5E0` x30 | (no handler) |  |  |  |  |  |  |
| `<object>.IsAlive` (again) | `0x10B5E0` x30 |  | 1 (boolean) |  |  |  |  |  |
| `<object>.LoadModel` (again) | `0x10B5E0` x30 | 1 string [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.ReleaseEffects` (again) | `0x10B5E0` x30 | [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetAnim` (again) | `0x10B5E0` x30 | [obj] 1 string/string, hashed; 2 integer; 3 number; 4 number [component `0x0801C0`] | 0 | 24 | 4 | 2-4 | 0 |  |
| `<object>.SetAnimProgress` (again) | `0x10B5E0` x30 | [obj] 1 number; 2 integer [component `0x0801C0`] | 0 |  |  |  |  |  |
| `<object>.SetAnimSpeed` (again) | `0x10B5E0` x30 | [obj] 1 number; 2 integer [component `0x0801C0`] | 0 |  |  |  |  |  |
| `<object>.SetDrawFlag` (again) | `0x10B5E0` x30 | 1 tested: nil [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetPos` (again) | `0x10B5E0` x30 | [obj] 1 number; 2 number; 3 number; 4 tested: nil/present [component `0x052630`] | 0 | 87 | 45 | 3-4 | 0 |  |
| `<object>.SetRot` (again) | `0x10B5E0` x30 | 1 number; 2 number; 3 number; ... number [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetScale` (again) | `0x10B5E0` x30 | ... number [component `0x0FB1F0`] | 0 |  |  |  |  |  |
| `<object>.SetShadowFlag` (again) | `0x10B5E0` x30 | 1 tested: nil [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetSound` (again) | `0x10B5E0` x30 | 1 string [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetSoundCrc` (again) | `0x10B5E0` x30 | 1 string, hashed [component `0x10A3E0`] | 0 |  |  |  |  |  |
| `<object>.SetWireFlag` (again) | `0x10B5E0` x30 | (no handler) |  |  |  |  |  |  |

### Object tables registered by `0x114520`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Init` | `0x114510` x6 | 1 function/string; 2 number/string; 3 number; 4 number; 5 number; 6 number | ? | 85 | 15 | 0-1 | 0 |  |
| `<object>.PlayOneShot` | `0x114510` x6 | 1 string; 2 number [component `0x114340`] | 0 | 32 | 32 | 2 | 0 |  |
| `<object>.PrintDebugInfo` | `0x114510` x6 | [component `0x114340`] | 0 |  |  |  |  |  |
| `<object>.SetCallback` | `0x114510` x6 | 1 function [component `0x114340`] | 0 | 8 | 8 | 1 | 0 |  |
| `<object>.SetStateSoundtable` | `0x114510` x6 | 1 string; 2 string; 3 number; 4 number; 5 number; 6 number [component `0x114340`] | 0 | 16 | 8 | 6 | 0 |  |
| `<object>.StopOneShot` | `0x114510` x6 | [component `0x114340`] | 0 | 38 | 20 | 0-1 | 0 |  |

### Object tables registered by `0x1146B0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.SetOrdnanceEventFunc` | `0x114630` x2 | 1 function | 0 | 7 | 7 | 1 | 0 |  |
| `<object>.SetWeaponEventFunc` | `0x114630` x2 | 1 function | 0 | 7 | 7 | 1 | 0 |  |

### Object tables registered by `0x114A80`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Spawn` | `0x114980` x2 | 1 string; 2 string | 0 | 4 | 1 | 2 | 0 |  |
| `<object>.SpawnType` | `0x114980` x2 | 1 string; 2 string; 3 string | 0 |  |  |  |  |  |

### Object tables registered by `0x114C50`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.GetAmmo` | `0x114B60` x3 |  | 1 (integer) | 4 | 1 | 0+ | 1 |  |
| `<object>.GetPower` | `0x114B60` x3 |  | 1 (number) |  |  |  |  |  |
| `<object>.SetAmmo` | `0x114B60` x3 | 2 number | 1 (number) | 8 | 7 | 2 | 0 |  |

### Object tables registered by `0x11A040`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Find` | `0x119F20` x3 | 1 string | 1 (userdata) | 412 | 48 | 1 | 1, all |  |
| `<object>.SetAnim` (again) | `0x119F20` x3 | 1 userdata; 2 string/string, hashed; 4 integer; 5 number; 6 number | 0 | 24 | 4 | 2-4 | 0 |  |
| `<object>.SetAnimCrc` | `0x119F20` x3 | 1 userdata; 2 string/string, hashed; 4 integer; 5 number; 6 number | 0 |  |  |  |  |  |

### Object tables registered by `0x11B500`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.GetPos` (again) | `0x11B310` x4 |  | 3 (number) | 73 | 59 | 0-1, 0+ | 3 |  |
| `<object>.GetRot` (again) | `0x11B310` x4 |  | 4 (number) |  |  |  |  |  |
| `<object>.SetPos` (again) | `0x11B310` x4 | 2 number; 3 number; 4 number | 0 | 87 | 45 | 3-4 | 0 |  |
| `<object>.SetRot` (again) | `0x11B310` x4 | 2 number; 3 number; 4 number; 5 number | 0 |  |  |  |  |  |

### Object tables registered by `0x11C6E0`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.GetTime` | `0x11C4B0` x6 | 1 function (finds the script thread running it) | 1 (number) | 34 | 17 | 1 | 1, all |  |
| `<object>.IsRunning` | `0x11C4B0` x6 | 1 function (finds the script thread running it) | 1 (boolean) | 9 | 9 | 1 | 1 |  |
| `<object>.Sleep` | `0x11C4B0` x6 | 1 function (finds the script thread running it); 2 number | 0 | 7 | 7 | 2 | 0 |  |
| `<object>.Start` | `0x11C4B0` x6 | 1 function/function (finds the script thread running it); 2 number; 3 userdata; 4 userdata; 5 string, hashed; 6 string, hashed; ... function | 0 | 193 | 142 | 0-2 | 0 |  |
| `<object>.Stop` | `0x11C4B0` x6 | 1 function (finds the script thread running it); 2 number | 0 | 267 | 127 | 0-1 | 0 |  |
| `<object>.Wake` | `0x11C4B0` x6 | 1 function (finds the script thread running it); 2 tested: nil/present | 0 |  |  |  |  |  |

### Object tables registered by `0x11E400`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.Add` (again) | `0x11E100` x9 | 1 string | 1 (nil/userdata) |  |  |  |  |  |
| `<object>.ClearStats` | `0x11E100` x9 |  | 0 |  |  |  |  |  |
| `<object>.Disable` (again) | `0x11E100` x9 | 1 tested: nil/present | 1 (boolean) | 18 | 16 | 0 | 0 |  |
| `<object>.Emit` | `0x11E100` x9 | 1 userdata; 2 string; 3 integer | 0 |  |  |  |  |  |
| `<object>.GetDisableFlag` (again) | `0x11E100` x9 |  | 1 (boolean) |  |  |  |  |  |
| `<object>.SetDebugName` | `0x11E100` x9 | 1 string? | 0 |  |  |  |  |  |
| `<object>.SetFlag` (again) | `0x11E100` x9 | 1 userdata; 2 string; 3 tested: nil | 0 | 94 | 19 | 2 | 0 |  |
| `<object>.SetParam` (again) | `0x11E100` x9 | 1 string; 2 number? | 0 | 175 | 35 | 1-5 | 0 |  |
| `<object>.SetTarget` | `0x11E100` x9 | 1 userdata; 2 userdata; 3 integer | 0 | 1 | 1 | 2 | 0 |  |

### Object tables registered by `0x125A60`

| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |
|---|---|---|---|---:|---:|---|---|---|
| `<object>.SetGenericPoolSizes` | `0x1259D0` x2 | 1 integer; 2 integer? | 0 |  |  |  |  |  |
| `<object>.SetPoolSizes` | `0x1259D0` x2 | 1 integer; 2 integer? | 0 |  |  |  |  |  |

### Constants

Numbers the engine stores in its tables (`0x139890` with a path, `0x1395C0` into the open table). *computed*: the value comes from a call at run time; *static N*: that call reads N from an initialised table nothing writes.

| constant | value | set in | script references |
|---|---:|---|---:|
| `gui.display.ACTIVATED` | 11 | `0x0FE970` |  |
| `gui.display.DEACTIVATED` | 12 | `0x0FE970` |  |
| `gui.display.PROCESS` | 8 | `0x0FE970` |  |
| `gui.display.TIMER` | 14 | `0x0FE970` |  |
| `gui.input.ACTIVATED` | 18 | `0x0FFCA0` | 9 |
| `gui.input.AXIS_LEFT_X` | 0 | `0x104550` (table inferred) | 14 |
| `gui.input.AXIS_LEFT_Y` | 1 | `0x104550` (table inferred) | 14 |
| `gui.input.AXIS_RIGHT_X` | 2 | `0x104550` (table inferred) | 7 |
| `gui.input.AXIS_RIGHT_Y` | 3 | `0x104550` (table inferred) |  |
| `gui.input.BUTTON_PRESS` | 2 | `0x100C70` | 1 |
| `gui.input.BUTTON_RELEASE` | 4 | `0x100C70` |  |
| `gui.input.BUTTON_REPEAT` | 3 | `0x100C70` |  |
| `gui.input.DEACTIVATED` | 19 | `0x0FFCA0` |  |
| `gui.input.DEVICE_CONNECT` | 0 | `0x100C70` |  |
| `gui.input.DEVICE_DISCONNECT` | 1 | `0x100C70` |  |
| `gui.input.GENERIC_AL` | *static 12* | `0x100C70` |  |
| `gui.input.GENERIC_AR` | *static 13* | `0x100C70` |  |
| `gui.input.GENERIC_DOWN` | *static 9* | `0x100C70` |  |
| `gui.input.GENERIC_LEFT` | *static 10* | `0x100C70` | 8 |
| `gui.input.GENERIC_P1` | *static 0* | `0x100C70` | 1 |
| `gui.input.GENERIC_P2` | *static 1* | `0x100C70` |  |
| `gui.input.GENERIC_P3` | *static 2* | `0x100C70` | 16 |
| `gui.input.GENERIC_P4` | *static 3* | `0x100C70` | 8 |
| `gui.input.GENERIC_RIGHT` | *static 11* | `0x100C70` | 8 |
| `gui.input.GENERIC_SL` | *static 14* | `0x100C70` |  |
| `gui.input.GENERIC_SR` | *static 15* | `0x100C70` |  |
| `gui.input.GENERIC_START` | *static 4* | `0x100C70` |  |
| `gui.input.GENERIC_UP` | *static 8* | `0x100C70` |  |
| `gui.input.MAX_PORTS` | 4 | `0x100C70` |  |
| `gui.input.MOTOR_LEFT` | 0 | `0x104550` (table inferred) | 21 |
| `gui.input.MOTOR_RIGHT` | 1 | `0x104550` (table inferred) | 21 |
| `gui.input.MOVE_DOWN` | 6 | `0x100C70` | 43 |
| `gui.input.MOVE_LEFT` | 7 | `0x100C70` | 7 |
| `gui.input.MOVE_RIGHT` | 8 | `0x100C70` | 7 |
| `gui.input.MOVE_UP` | 5 | `0x100C70` | 43 |
| `gui.input.PROCESS` | 15 | `0x0FFCA0` |  |
| `gui.input.READ_AXIS` | 17 | `0x0FFCA0` |  |
| `gui.input.READ_BUTTON` | 16 | `0x0FFCA0` |  |
| `gui.input.TIMER` | 20 | `0x0FFCA0` |  |
| `gui.input.XBOX_A` | 0 | `0x104550` (table inferred) | 54 |
| `gui.input.XBOX_B` | 1 | `0x104550` (table inferred) | 36 |
| `gui.input.XBOX_BACK` | 5 | `0x104550` (table inferred) | 36 |
| `gui.input.XBOX_BLACK` | 6 | `0x104550` (table inferred) | 17 |
| `gui.input.XBOX_DOWN` | 9 | `0x104550` (table inferred) |  |
| `gui.input.XBOX_LEFT` | 10 | `0x104550` (table inferred) |  |
| `gui.input.XBOX_LEFT_THUMB` | 12 | `0x104550` (table inferred) |  |
| `gui.input.XBOX_LEFT_TRIGGER` | 14 | `0x104550` (table inferred) | 18 |
| `gui.input.XBOX_RIGHT` | 11 | `0x104550` (table inferred) |  |
| `gui.input.XBOX_RIGHT_THUMB` | 13 | `0x104550` (table inferred) | 9 |
| `gui.input.XBOX_RIGHT_TRIGGER` | 15 | `0x104550` (table inferred) | 18 |
| `gui.input.XBOX_START` | 4 | `0x104550` (table inferred) | 18 |
| `gui.input.XBOX_UP` | 8 | `0x104550` (table inferred) |  |
| `gui.input.XBOX_WHITE` | 7 | `0x104550` (table inferred) | 8 |
| `gui.input.XBOX_X` | 2 | `0x104550` (table inferred) | 54 |
| `gui.input.XBOX_Y` | 3 | `0x104550` (table inferred) | 36 |
| `mission.OBJECIVE_ACTIVE` | 1 | `0x06C8F0` |  |
| `mission.OBJECIVE_FALSE` | 3 | `0x06C8F0` |  |
| `mission.OBJECIVE_IDLE` | 0 | `0x06C8F0` |  |
| `mission.OBJECIVE_TRUE` | 2 | `0x06C8F0` |  |

<!-- END GENERATED -->
