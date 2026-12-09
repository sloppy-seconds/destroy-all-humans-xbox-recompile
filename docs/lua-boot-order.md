# Lua boot order: what the engine runs, and when

How the retail executable creates its Lua states, which bindings each one gets, and
which scripts it runs, read from the code (`src/recomp/gen`, disassembly through
`tools/lua_api_scan.py`'s `Code`). Addresses are retail XBE addresses. The headless
engine (`web/headless/src/engine.ts`) follows this sequence.

Scripts are referred to by role and counts only. The one script name below,
`ignition`, is a string in the executable.

State on 2026-12-09.

## Summary

- **Groups.** The game runs one *group* at a time: `startup`, `audio`, `shell/intro`,
  `shell/main`, `system/transitn`, or a level under `sites/`. A group is the unit of
  loading (`docs/formats/pkg.md`).
- **A fresh Lua state per group.** Every time a group becomes current, the engine
  closes the previous Lua state and opens a new one. Nothing a script defines survives
  a switch. Only engine-side state carries over, such as the progress store.
- **Each group's entry point is its script `ignition`.** The engine runs it once,
  right after creating the state. Every other script is loaded by Lua's own `dofile`,
  from inside the ignition, by name.
- **Two sets of bindings:**
  - **On every new state:** `uses`, `driver.*`, `perfstats.*`, and `graphics.*`
    (with `graphics.fog`, `graphics.light`, `graphics.warp`). That is 75 of the 757
    registrations.
  - **When a script calls `driver.CreateMode` with the game mode's name:** everything
    else (682), including `mission`, `gui`, `task`, `progress`, `sound`, and the
    object tables.

## Start-up

1. **Hooks.** The title's main routine (`0x06B790`, no direct caller) calls `0x0DAA90`
   on the app object at `0x25B1D0`. That routine:
   - installs the `lua_dofile` hooks: open `[0x286890]` = `0x0DAA50`, close
     `[0x286894]` = `0x0DAA70`;
   - points the Lua error output at the no-op `0x029B30` (`0x138D50`).
2. **The app's run method.** `0x0DAAE0` calls app vtable `+0x40` = `0x0DB610`, which:
   - starts loading slot 0 (`app + 0x1A18`) with the path from vtable `+0x64`
     (`0x0DB540`): `"blocks\startup\%c"`, where `%c` is the first letter of the
     language's name;
   - enters the main loop (vtable `+0x44`).
3. **The language.** The language's name comes from a table of nine engine strings
   at `0x250B2C` (`English`, `Japanese`, `German`, `French`, `Spanish`, `Italian`,
   `Korean`, `Chinese`, `Portuguese`). `driver.GetLanguageName` returns it.

**The app object** (vtable `0x22B510`; the base class's is `0x233B18`, constructor
`0x0DB2D0`) has four group slots of `0xC04` bytes each:

| slot | offset | holds |
|---|---|---|
| 0 | `+0x1A18` | `startup` |
| 1 | `+0x261C` | `audio` |
| 2 | `+0x3220` | alternate with slot 3 for the groups `driver.Load` names |
| 3 | `+0x3E24` | alternate with slot 2 |

Other app fields:
- `+0x4A28`: the current group;
- `+0x4A2C`: the pending group;
- `+0x4A30`: flags (bit 1: a switch was requested);
- `+0x18`: the game object.

**Not traced:** what makes the first switch to slot 0 happen inside the main loop. The
sequence below is the same for every switch.

## Entering a group: `0x0DC160`

`0x0DC160` runs on every switch (`0x0DAEC0`, message `0x4BED1273`, which is
`string_crc("Switch")`), the first one included. With `ecx` = the group and the
argument = the app, it does this:

1. **Packages.** Settles the group's packages (`+0x30`, `+0x40`, `+0x50`).
2. **Script heap.** Sizes and builds the script heap at `+0x354` from a config record
   (`[app vtable + 0x10](0x621DF124, 0x5071F52C)`, where the second value is
   `string_crc("driver")`). Three sizes in KiB, with defaults of 6 MiB, `0x159000`
   and 1 MiB.
3. **A new Lua state:** `0x139690(0x400)` (below). It is stored at `+0xBF8`, and the
   heap is bound to it (`0x139960`).
4. **The state bindings.** It sends the app message `0x149B61E5` (app vtable `+0x38`):
   - `0x05A3C0` handles it by calling `0x0E4540(state)`: `graphics`, `graphics.fog`
     (`0x0E3E20`), `graphics.light` (`0x0E4320`), `0x0E44C0`, `graphics.warp`.
   - It then passes the message to the base handler `0x0DAEC0`, which calls:
     - `0x0DABD0`: the global `uses`, and through `0x0DDA00` part of `driver` and
       `perfstats` (`0x0DF0C0`);
     - `0x0DCF00`: `driver`, 28 entries from `0x233BF8`.
5. **The ignition.** It fetches the script `ignition` (app vtable `+0x48` = `0x0DB220`,
   below) and runs it with `0x139250`, which is `lua_dobuffer(state, buf, size,
   "ignition")`.
6. **Releasing the scripts.** It releases the discard package (`+0x50`:
   `0x19EB90`, then vtable `+4`). That package holds all of the group's scripts, so
   from here on `dofile` finds nothing in this group.
7. **Heap.** Finishes with the heap (`0x139A70`).

**Leaving a group** (`0x0DC510`, from the switch handler `0x0DB065`):
1. calls the game object's vtable `+0x2C`;
2. closes the Lua state: `0x139090` → `0x1923E0` (`lua_close`);
3. frees the heaps.

When the switch leaves a slot whose flag byte `+0x19` has bit 1 set (slots 0 and 1),
it skips that slot's teardown (`0x0DBEE0` and vtable `+8`). Presumably those slots
keep their packages loaded.

### The new state: `0x139690`

In order:

1. `lua_open(0x400)` (`0x192480`). 1024 is also Lua 4.0's default stack size.
2. The libraries: `lua_baselibopen` (`0x195B60`), `lua_strlibopen` (`0x194770`),
   `lua_mathlibopen` (`0x1932A0`). The math library lacks `random` and `randomseed`.
3. `lua_dostring` of a built-in chunk, the string at `[0x259788]` (`0x238488`). It
   defines one global function, `CopyTable(table)`, which returns a deep copy: table
   values are copied recursively, everything else by value. The headless engine uses
   its own wording of the same function.
4. The globals `LOG`, `LOG_INFO`, `LOG_WARN`, `LOG_ERR` and `PrintAsWarning`, each set
   to `0x0C7CA0`, a C function that does nothing.
5. `_ERRORMESSAGE`, set to `0x138D60`, the engine's error reporter. This replaces the
   base library's own.
6. `false` set to **nil** and `true` set to **1**. Lua 4.0 has no boolean type, so a
   script's `x = false` stores nil.

### How a script finds another: `dofile`

The engine has no loader of its own for scripts. Scripts call Lua's `dofile(name)`.
That reaches the game's `lua_dofile` (`0x192B90`), which:
1. calls the open hook `0x0DAA50`;
2. which calls app vtable `+0x48` = `0x0DB220(name, &size)`: it looks up an asset of
   type `string_crc("lua")` = `0x42EF1FD7`, keyed by `string_crc(name)`, in the
   current group's package (`0x19E7F0`). It returns the buffer and its size;
3. parses the buffer (`0x192AC0`), then calls the close hook (`0x0DAA70` → vtable
   `+0x4C` = `0x09F2F0`, which does nothing);
4. runs the chunk.

`dofile` is protected: an error inside the loaded script goes to `_ERRORMESSAGE` and
`dofile` returns. It does not propagate to the caller.

**What the scripts do with it** (counts from the player's 1,661 chunks):
- every group has exactly one chunk whose file name is `ignition`;
- within a group, chunk file names are unique;
- 1,688 `dofile` call sites, in 261 scripts, all 12 ignitions among them;
- every one passes a plain string literal without extension;
- every one names a chunk file in the same group.

So the asset name is the chunk's file name without its extension. Scripts never load
another group's script.

Other callers of `lua_dobuffer`:
- **Message `string_crc("script")`** = `0x8810AE3C` (`0x112050`, the cinematic
  object's message handler): runs a buffer that the cinematic data carries, named
  after it.
- **Never called from a script:**
  - `lua_dostring` (`0x192C40`) through `0x139230`;
  - the global `uses`, which sends `0x1D7F02C9` (`string_crc("uses")`) with
    `string_crc(name)` to the app.
- **Debug only:** `0x0E4B30`, called with no state, opens a state of its own and
  installs different hooks (`0x0E4970` / `0x0E49E0`). The retail flow always passes a
  state.

## The game mode: `driver.CreateMode`

`driver.CreateMode(name)` (component `0x0DDA20`, selector `0xD656A60D`):
1. calls app vtable `+0x28` = `0x05A2A0`. That builds the game object (`0x05CB60`,
   `0x14` bytes, vtable `0x22A7BC`) only when `string_crc(name)` is `0x23B429B1`.
   Any other name gives nothing: the base class's `0x0E19B0` returns 0;
2. stores the object at `app + 0x18` (`0x0DABA0`).

**What `0x05CB60` registers into the current state.** It creates the game's
subsystems and registers every gameplay binding. In call order:

| step | registers |
|---|---|
| 1 | `debug` (`0x0E4B30`), `sound` (`0x0D1770`), `movie` (`0x122B50`) |
| 2 | `gui` (`0x0F8630`), which registers `gui.display` (`0x0FE970`, through `0x0FEDC0`) and `gui.input` (`0x0FFCA0` → `0x100C70` → `0x104550`, through `0x0FFD70`) |
| 3 | the world's tables (`0x1157A0`): `game`, `gui`, `math`, `random`, `region`, `world`, `camera` (`0x113450`) and the object tables `object`, `actor`, `mesh`, `task`, `particle` |
| 4 | `mission` (`0x06C8F0`, with `0x073A00`), `landing`, `environment`, `progress`, `spawn`, `cin`, `hud.radar` (`0x061820`, through `0x05E620` → `0x05EA60`) |
| 5 | the remaining object tables |

The scripts call `CreateMode` from 10 scripts, 3 of them ignitions. A group whose
scripts don't call it runs with the state bindings only.

## The object tables are named

The catalogue's 27 per-object groups (`docs/lua-api.md`, "Object tables registered
by ...") do **not** register into tables named at run time. Each group routine passes
its table name straight to `0x1393B0`. The caller supplies that name as an immediate
string in the executable, or through a global string pointer. `tools/lua_api_scan.py
--json` resolves them (`groups[].tables`).

| group | table | | group | table |
|---|---|---|---|---|
| `0x031330` | `traffic` | | `0x089430` | `powerup` |
| `0x049B60` | `building` | | `0x08DEE0` | `playerShip` |
| `0x052940` | `playerCharacter` | | `0x095630` | `stimulus` |
| `0x05A1E0` | `currency` | | `0x097560` | `thoughts` |
| `0x05BC20` | `fear` | | `0x1063E0` | `actor` |
| `0x06ABA0` | `instance` | | `0x10B660` | `object` and `actor` |
| `0x06B640` | `mag` | | `0x114520` | `dynamicMusic` |
| `0x07B600` | `probeManager` | | `0x1146B0` | `weapon` |
| `0x080490` | `playerCharacter` | | `0x114A80` | `spawnsite` (`[0x258C94]`) |
| `0x0810E0` | `player` | | `0x114C50` | `weapon` |
| `0x084BB0` | `player` | | `0x11A040` | `mesh` |
| `0x086BA0` | `playerShip` | | `0x11B500` | `particle` (`[0x258D1C]`, a tail jump from `0x11E400`) |
| `0x11C6E0` | `task` | | `0x11E400` | `particle` |
| `0x125A60` | `Ragdoll` (stub `0x131B50`) | | | |

So the script threads of `docs/lua-api.md` are `task.Start`, `task.Stop`, and so on.
The `[obj]` handle that many of these accept as an optional first argument picks the
instance. The table is the class.

## Each frame: `0x0DB450`

The app's update (through `[app + 0x1C]` = `0x0DB5E0`) does one of two things.

**If a switch was requested** (flag bit 1, set by `driver.Switch` once the pending
group's slot reports loaded, state `0x16`):
1. once, it sends `0xA4FF6B0C` (`0x05A3C0` uses it to stop sound and video);
2. it waits for app vtable `+0x60`;
3. it sends `0x4BED1273`, and the switch runs `0x0DC160` on the pending group.

**Otherwise:**
1. **The process function.** It calls the current group's process function
   (`0x0DB9C0`). That is the function the scripts gave to `driver.SetProcessFunc`
   (a `lua_ref` at `+0xBFC`, `0x0DB980`), called with no arguments and no results.
2. **The game frame.** It calls the game object's frame, vtable `+4` = `0x05C930`.
   That updates the world (`[0x286768]`) and then ticks the script threads with the
   world's time step (`0x104DB0`, message `0x6BFC080F`). Then it runs the other
   managers. Depending on a world flag (`+0x303C`), it either sends message
   `0xD2EB1B81` to the layer manager (`[0x25B164]`) or updates a list of managers
   directly. Which managers those are was not traced.

## The group-loading bindings

From the `driver` component `0x0DCF20`:

| binding | effect |
|---|---|
| `Load(name)` (`0xCCB3995F`) | only when nothing is pending: picks slot 2 or 3 (whichever is not current, `0x0DB0F0`) and starts loading the group's packages (`0x0DBF40`). Returns true; returns nil if a group is already pending |
| `LoadAudioBlock()` (`0xD4F158F4`) | the same for slot 1 with `"blocks\audio\%c"` (`0x0DB3F0`, `0x0DB3C0`) |
| `ReadyToSwitch()` (`0x0E6D3229`) | whether the pending slot's state is `0x16` |
| `Switch()` (`0x4BED1273`) | sets the switch flag if the pending slot is loaded |
| `SetProcessFunc(f)` (`0x4AD37271`) | replaces the current group's process function, releasing the old reference |

## What the start-up groups do

Run headless on the real Lua 4.0 VM, with group switches carried out as above
(`web/headless`, `npm run verify`, 1,800 frames, 2026-12-09). Script-side detail is
left out on purpose:

1. **`startup`**: its ignition sets a process function and calls `LoadAudioBlock`.
   The process function switches when the audio group is ready.
2. **`audio`**: starts and waits for the resident audio
   (`StartLoadResidentAudio` / `EndLoadResidentAudio`), then `Load`s the intro and
   switches.
3. **`shell/intro`**: calls `CreateMode` with the game mode's name, loads its world
   and GUI, registers and starts a mission, and `Load`s the next group. It switches
   later, presumably on a condition from the GUI and movie side, which the headless
   engine stubs. The boot run stays in `shell/intro` (1,800 frames).

**What a level load runs.** A level is entered like any group. `driver.Load` names
it, `driver.Switch` moves to it, and on the next frame `0x0DC160` creates the new
state, registers the state bindings and runs the level's `ignition`. That ignition
(through the scripts it `dofile`s):
- calls `CreateMode`;
- registers its missions with `mission.RegisterMission`;
- starts one with `mission.Start`.

Each level group then runs its objectives and script threads from the process
function and the game frame.

## Missions (engine side)

| binding | effect |
|---|---|
| `mission.RegisterType(name)` (`0x06C290`) | adds a record keyed by the name's CRC (`0x073F10`) to the type list (`[0x24883C] + 0x10`). It reads a second name and resolves it as an asset (type `0x1D9D48EC`) |
| `mission.RegisterMission(name, tbl, ...)` (`0x06C350` → `0x070A40`) | builds the mission object (below) and appends it to the mission list (`+0x20`) |
| `mission.Start(name)` (`0x06BEC0`) | stops the active mission, then makes the named one active (`+0x34`). Through `0x070880`: calls every objective's `Init`, then the mission table's `Start` (`0x070750`, called with the table) |
| `mission.Stop()` (`0x06BC20`) | stops each ACTIVE objective as FALSE, then calls the mission's `Stop` |

**What `RegisterMission` builds:**
- **The script table.** It keeps a reference to `tbl` (`+0x5C`).
- **The lock.** It reads `tbl.lock` (a string) into a CRC at `+0x54`, and
  `string_crc("<lock>.completed")` at `+0x58`.
- **The objectives.** It walks `tbl` with `lua_next`. Every entry `key = {type =
  "..."}` whose `type` hashes to one of the 21 objective classes in `0x06CAC0`'s
  compare tree becomes an objective, in `lua_next` order (list `+0x60`). The
  objective's name is the key, and its script table is the entry.

`RegisterMission`'s arguments 3 and 4 (strings) choose a registered type and a value
from another registry (`0x110570`). Their effect is not traced.

**Correction to `docs/lua-api.md` ("Objectives").** The objective handlers do not get
a code argument. `0x06DF10` and `0x06DF50` take the **first stack index to forward**:
`0x06DD60` pushes the call's arguments from that index to the top after the
objective's table. StartObjective passes 2. StopObjective passes 2 without `ok` and 3
with it. So `Start`, `Stop`, `StopTrue` and `StopFalse` receive the objective's table,
then whatever the script passed after the name (and after `ok`). Usually that is
nothing.

**`mission.Call` (`0x06C180`) has two forms:**
- **Inside an object's handler** (the current-object stack at `0x24888C` is not
  empty): `Call(func, ...)` runs `func` on that object.
- **Otherwise** (`0x06C100`): `Call(objective, func, ...)` runs it on the active
  mission's objective.

Either way it returns the function's results.

## Smaller findings

- **`gui.input` numeric constants.** `0x104550` is reached by a tail jump from
  `0x100C70`, so its constants go into the table `0x100C70` has open, `gui.input`.
  The scan's "table inferred" is right. The scan could derive it by following tail
  jumps instead of the hint (`INHERIT_HINT`).
- **`gui.input.GENERIC_*`.** These "computed" constants come from `0x0FF270`, which
  returns `[0x2584F8 + 4·k]`, an initialised table that nothing writes. The values:
  `P1` 0, `P2` 1, `P3` 2, `P4` 3, `LEFT` 10, `RIGHT` 11, `UP` 8, `DOWN` 9, `SL` 14,
  `SR` 15, `AL` 12, `AR` 13, `START` 4. These are the matching `XBOX_*` buttons.
  `--json` reports them as `static_value`.
- **The radar's three lists** are each built with capacity 10 (`0x061820`).
- **The progress block fits exactly.** With every array full and every string 63
  characters long, the block is exactly 8,752 bytes, `0x2230`, the stream writer's
  limit.

## Open

- What triggers the first switch to slot 0 inside the main loop (vtable `+0x44`).
- What the native objective classes (`0x06CAC0`) do when they handle a function
  before the script does (`0x06DD60`, vtable slot 0).
- The registration order inside `0x05CB60` for tables that two groups both fill
  (`playerCharacter`, `player`, `playerShip`, `weapon`, `particle`): a name that both
  register takes the later registration.
