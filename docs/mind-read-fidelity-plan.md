# The mind read with no made-up inputs: the plan

**Rule.** Every value the targeting and the abilities consume comes from the original
game's behaviour, translated to readable C (verified against the original) and then to
TS from the C, or is read from the disc the way the game reads it. No defaults, no
approximations, no input routing inferred from a probe. Where the producer is not ported
yet, the feature does not run on guesses: it waits for this plan.

**Legitimate today:** the ported update (`web/headless/src/targeting.ts`) and abilities
(`powers.ts`) checked by replaying the game's own recorded inputs
(`tools/lockon-replay.ts`, `test/powers.test.ts`). **Not legitimate:** the page
(`web/render/src/lock.ts`) and the parts of `powers.ts` listed below, which feed those
ports invented values.

## The invented inputs, and what really produces them

| # | Input | Invented now (where) | The game's producer | Data needed |
|---|---|---|---|---|
| 1 | per-object flags (vtable `+0x38`, picks filter set B) | `0` (`lock.ts` object()) | each class's `+0x38` | object classes |
| 2 | kind test | `true` (`lock.ts`) | `0x4A350` on vtable `+0x10`, then `0x8C190` | type records |
| 3 | owner accept (owner vtable `+0x78`) | `true` (`lock.ts`) | lock `0x9A420`: each slot's vtable `+0x94` | slot abilities |
| 4 | scan target is a creature / refuses | `true` / `false` (`lock.ts`, `powers.ts`) | kind `0x54473A6E` (vtable `+0x1C`); `+0xBC` vtable `+0x48` | object classes |
| 5 | energy meter | `1` (`powers.ts`) | character `+0x368` object, `0x59560`, `0x59510`; gates `+0x378`, `[0x2867AC]` | character |
| 6 | how LT / A / Y reach the abilities | edge detection + "LT release ends the owner", "+0x9C = LT held" (`powers.ts`) | input handler `0x9ECF0`, lock messages (`0x9A4A0`), `+0x9C` | none |
| 7 | A on a target that is not a creature | "keep the lock" (`powers.ts`) | `0x9A380` then scan vtable `+0x90` (`0x98F30`) failing; what follows | none |
| 8 | the order things run in a frame | inferred from the probe (`powers.ts` frame()) | the game's update loop: who calls `0x9A4A0`, `0xA1510`, `0xA0AB0`, `0x99C90` | none |
| 9 | dt | page clock, clamped to 0.1 (`lock.ts`) | the game clock (`[0x286768]`) and its step | none |
| 10 | the flick | stub (`targeting.ts` notify.flick) | `0xA0800` | a route where a flick switches |
| 11 | object radius `+0x6C` | half the model box diagonal (`lock.ts`) | its writer at spawn (not found yet) | spawn path |
| 12 | line of sight | always in sight (`lock.ts`) | `0xA77F0`, the cast `0x1242E0` | the disc's collision data |
| 13 | movement state | `0` | `0x817C0` on the character | character state machine |
| 14 | pose test | `false` | `0x82550` (component `+0x38`) | animation |
| 15 | camera (back axis, position, flags, viewport) | the page's camera, converted | the game's camera and viewport (`[0x250E60]`) | camera system |
| 16 | player position, facing, height over ground | the page's stand-in | the character's movement | character, collision |
| 17 | which objects exist, and the query's order | the disc's placed objects; page order | live objects (spawners), `0x1104A0` | spawning, world grid |
| 18 | the thought's random pick | `GameRng` in TS: not yet checked against the game's sequence | `0x96CF0`, the game's RNG state | RNG state |
| 19 | whether A jumps | the page passes the pad's A straight to the jump (`render/src/main.ts`), so A jumps during LT+A and in menus | the game turns the pad into input messages (`0x1E8B523C`, sub-id `0x998414B8` with a button index reaches the lock); who decides jump vs ability vs GUI is not read yet | none |
| 20 | the player's motion itself | `headless/src/body.ts` is a model fitted to measurements, not the game's code | the character's movement code | character |

## Phase A, what the code says (read 2026-12-13)

Read from the XBE and confirmed on `farm_jetpack` / `farm_scan_cows` runs with temporary
wrapper probes (not committed). Each line is a fact found, not yet a port.

**The frame (rows 8, 9).** The frame tick `0x5C930` (vtable `0x22A7C0`) takes the clock's
dt from `[0x286768]+0x10` and calls the world update `0x104DB0`, unless the world's
`+0x303C` byte is set. That update sends, in order:
1. `FAA22138` (pre-update) to the object list at world `+0x30D8`;
2. it delivers the queued messages (`0x104C20`; queues at world `+0x14` (0x2000 bytes)
   and `+0x2028` (0x1000 bytes), allocated by `0x111470` / `0x1114D0`);
3. `6BFC080F` to `[0x2867F0]`;
4. `D2EB1B81` (update, carrying dt) to the object list;
5. `0x1320A0`;
6. it delivers the queues again;
7. `[0x286888]` vtable `+0xC`.

The tick then runs several systems with dt (`0x3C2F0`, `0x5C620`, `0x97730` on
`[0x265CB8]`, `0x114270`, `0x1146D0`, the last being rumble). `D2EB1B81` is the update,
not the jump. The character's handler `0x51680` runs movement (`0x51270`, which reads
the jump speed at type `+0x1D4`) on it.

**The pad (row 19).**
- `0xFFB50` reads the four pads (`[0x258544]`, stride `0x248`) through `0xFF520`
  (`XInputGetState`). A button table at `0x258478` (8-byte rows) turns them into
  press / repeat / release events (repeat after 500 ms, then every 100 ms), queued
  per pad (up to 10, count at `+0x17C`, via `0xFF340`).
- `0xFFE50` hands each event to the receiver on top of the stack at `[0x258548]`
  through the event bus `0xFDE20` (`[0x285DC8]`). The GUI's dispatcher (`0xFE340`,
  shared by several GUI vtables) is one such receiver.
- `0xFEF00` maps a player's name CRC to its pad. `0x100A00` / `0x100A60` are Lua
  bindings (a button held, an axis), not the game's own path.

**The jump (row 19).** It is a message, not a pad read:
- The movement object (the character's `+0x88`, vtable `0x229A50`, handler
  `0x4F800`) takes type `0x96AE7AC4`. Sub-id `0x9894BB9B` sets "jump held" (`+0x10C` =
  1) and `0xE1B15FBA` clears it, both unless `+0x10E` (disabled) is set.
- Its states' updates (`0x50120`, `0x50300`) start the flight states `65E86346` /
  `0CFD2AF7` from `+0x10C`, `+0x10D`, `+0xE4`.
  **Corrected later, and the labels in this paragraph are the wrong ones.** The state
  crcs have names: the disc stores them as crcs with no reverse table, so they were
  recovered by running the game's own `string_crc` over the Lua scripts, the system
  dictionary and every identifier-shaped string in the image. `65E86346` is
  **Active**, `0CFD2AF7` is **Sputter**, `279E961B` is **Opening**, `F1BE7E52` is
  **Closed**, `D08C8E0B` is **Inactive**, `C164E438` is **Hit**, `130F6F1E` is
  **closing**; the messages are **Enter** `9E7EDF34`, **Process** `BDF7C019`, **Exit**
  `37EC8C25`, **Simulate** `D2EB1B81`, **Recharge** `CFB61F0B`, **Animate** `FAA22138`.
  So this is the jetpack's lifecycle with a damage reaction in it, not a
  ground/jump/flight/hover/swim machine, and `0x50300` is Sputter's handler (measured,
  not guessed: it is only ever addressed while the current state is `0CFD2AF7`).
  `src/readable/movement_states.c` has the detail.
- `C164E438` is the hit reaction: the damage handler `0x7E8B0` writes the type's
  `+0x268` to `+0xE8` through `0x4F7A0`.
- The jump message is posted (`0x108B90` → `0x111470` → `0x107790`) by the movement
  object's own **graph**. A message `0x4F800` does not handle falls to `0x10B4C0`,
  which evaluates graph nodes (`0x1160E` → `0xCCDAE` → `0xCCC7F` → `0xCBC6C`). On the
  press frame this happened during the pre-update `FAA22138` pass, reached from the
  character (`0x520DA` → `0x8136F` → `0x801B0` → `0x10E137`). So a graph condition
  polls the input every pre-update.

**Correction (read after the above, same day): probably not a "graph", an animation
event.** `0x115F0` (on the object's `+0x28`) calls `0xCCD90`, which runs `0xCC970` for
each of 4 layers (stride `0x70`, active when the layer's first word is non-zero).
`0xCC970` reads as an animation layer update:
- time `+8` += rate `+0x10` × dt, clamped to `+0x48` when flag 8 of `+0x14` is set;
- for each track of the clip, the clip set at `+0x1C0` is searched by name (`0xE17E0`,
  records `0xF0` bytes at `+0x4C`, count `+0x48`), sampled (`0xCF390`) and its events
  (`0xCED40`) are written to the event buffer `[0x2745B4]+0x2C00` (records `0x2C`);
- the callback `+0x1C8` (context `+0x1CC`) is called per event.

`0xCBB30`, which posts the jump message, sits under it. So on the press frame
the jump message `0x96AE7AC4` / `0x9894BB9B` is most likely an **event key on an
animation clip**, and A is read upstream, by whatever started that clip on that layer.
This is a reading of the code, not yet confirmed by a probe. Confirm it first.

The scripts' input messages (`0x1E8B523C`, from the Lua binding dispatcher `0x83A50` at
`0x84856`, e.g. the per-frame `2FC1CD5D` / `2B00D0EA`) reach the controller `0x9ECF0`
(vtable `0x22F7D8`), which forwards every message to the active slot ability, then the
other slots (`0x9F1CC`). They were not seen to carry a jump.

**Steps 1 and 2, answered (read 2026-12-13, wrapper probes + `DAH_LUA_TRACE`).**

*Nothing in the movement code reads the pad.* A becomes a GUI input event and a Lua
script decides what it means. The whole chain, on `farm_jetpack` (press at loop 3006):

1. `0xFF340` queues the press (code 2) for pad 0.
2. The bus pump `0xFDAC0` hands it to the GUI dispatcher `0xFE340` (message `0xCE90E478`).
3. The GUI input tree is asked in order and the first handler returning true consumes
   it: `main.alien.abilityselector`, `main.alien`, `main`, root. `DAH_LUA_TRACE`'s `U`
   line is this step: `U 3777 0x062FF2 82F44DD0 alien 1 2 0 0 1` (type 2 = BUTTON_PRESS,
   button 0 = A, handled 1).
4. `gui.i.main.alien`'s `Handler` matches `event == BUTTON_PRESS and id == cfgInput.jump`
   (`cfgInput.jump = gui.input.XBOX_A`) and calls `siteMovement.Jump()`, which is
   `player.SetMoveState(ref, MoveState.TAKEOFF)` — `150`.
5. The binding: `0x83A50` on crc `0x379016DA` (`C 3777 0x083A50 0x379016DA 2`) → `0x817E0`
   → the controller's vtable `+0x4C` (`0x82360`, `a0 = 150`, `a1 = -2`) → `0x74A00` →
   `0x74530` → `0x74130` → the movement controller's `0x549A0` with message type
   `0x9E7EDF34` → its vtable `+0x9C`, `0x4F9E0`.
6. `0x4F9E0` asks the state machine for `0x279E961B`; that state's enter (`0x5000A`) plays
   the takeoff clip `0xD02E3793` (`0x108EA0`, loop 3007), and the airborne clip
   `0x023642AA` with flags 3.
7. Partway through the takeoff clip an **event key** fires: the animation layer pass
   (`0x115F0` → `0xCCD90` → `0xCC970` → `0xCBB30`) posts `0x96AE7AC4` / `0x9894BB9B`
   (loop 3046), which `0x4F800` turns into "jump held" (`+0x10C` = 1). So the earlier
   guess was half right: the clip event is what sets `+0x10C`, but the clip is started
   by the move-state request, not by the pad.

*Why LT+A does not jump.* With LT held the alien ability selector is the active input
mode, and its `Handler` (`gui_site_input_main_alien_abilityselector.lua`) runs first. Its
`BUTTON_PRESS` branch tests the ability buttons and ends in `else return true`: every
other button, A included, is consumed there. A is also `cfgInput.fireAbilityCortex`, so
under LT it fires the selected ability instead. Confirmed on `farm_scan_cows` at the press
(frame 4185): the `U` line shows `abilityselector` handling the A press, no `0x379016DA`
call appears in the whole trace for that press, and the wrappers on `0x4F9E0`, `0x549A0`
and `0x108EA0` never fire in that window. The movement object's `+0x10E` (jump disabled)
is not involved.

*Why a menu blocks it:* same mechanism, the active GUI input object consuming the press.
**Not probed** — no menu route has been run with the probes yet.

**Step 3, readable C** (`src/readable/movement.c`, registered for `0x0004F800` and
`0x0004F9E0`). Both routines call into unported code (state enter functions, the type
record's getters, the unhandled-message path), so both decline the shadow write
comparison: they are checked by running the game on them, not by comparing writes.
`0x0004F800` is ported whole (all four message types), not only its jump branch.

Gotcha worth keeping: `0x0004F9E0` ends in a plain `ret`, so its glue must `guest_return(0)`;
`0x0004F800` ends in `ret 4`. Getting this wrong pops four bytes too many off the caller's
stack, and the damage surfaces much later as a wild vtable load (`call [esi+0x60]` to
`0x00000003`), not as an obvious failure in the routine itself.

Still to do from the original four steps:
   - In a menu, see which receiver holds the top of `[0x258548]`, and which input object
     consumes the press there.

**Step 4, the page rewired (2026-12-13).** The page no longer passes the pad's A to the
stand-in. `web/headless/src/systems/player.ts` now implements `player.SetMoveState`,
`player.GetMoveState` and `player.Move`; `Player.move` is the scripts' per-frame request
(`System.beginFrame`, called by `Engine.step` before the process function, clears it so a
frame without one means no control) and `Player.jumpRequests` counts the
`SetMoveState(TAKEOFF)` requests. `web/render/src/main.ts` drives the stand-in from those:
`move.turn/forward/strafe` for the ground motion, `move.up > 0` for the held button,
`jumpRequests > 0` to start a jump. The camera stays on the pad's right stick: it is the
page's rig, not the game's camera.

Proved end to end on the real disc scripts and the real Lua VM
(`tools/verify.ts --group sites/farm --route <press A after the intro>`): the press reaches
the scripts as `gui.input.GetAnalog(port, cfgInput.jump)` → `player.Move(ref,0,0,0,1,0,0)`,
and the `gui.i.main.alien` handler's `siteMovement.Jump()` arrives as
`player.SetJetPackEnable(ref,1)` then `player.SetMoveState(ref,150)` at frame 244. Before
the scripts take `Game` access the request is all zeros, so the stand-in cannot move or
jump there either — the menu case falls out of the same gate.

**The LT+A gap, and how it is closed.** With `LT+A` the headless engine used to jump, because
nothing in it ever changed an input object's **focus**, and focus is what decides who sees a
pad event first. Found in the game, with the addresses:

* `0x062F60` is the `HUD::MainModeAlien` wrapper every dispatch to `main.alien` passes
  through (the `U … 0x062FF2` lines). Before dispatching it asks the C++ object for its
  focus child, `call [obj]+0x14` at `0x062F98`; vtable `0x22ACD0` gives `0x063090`, whose
  base `0x063000` reads `[[player+0x30]+0x138]+0x58` — the input object of the ability the
  weapon controller holds up — and returns the child with that name. If the answer changed
  it queues `SET_FOCUS` (`0x0FDF40`), then dispatches.
* Dispatcher type 11 (`0x0FE08D`) resolves the child by name CRC (`0x0FBD60`) and `0x0FDEC0`
  sets it, queueing `DEACTIVATE` on the old focus and `ACTIVATE` on the new; `0x0FDAC0`
  drains that queue — those are the `U … 0x0FDB2C` lines.
* Pad events go focus-first (`0x0FDFD0`, types 0-8, 10, 15-17) and stop there when the child
  handled the event. The trace proves the stop: for the A press, `U abilityselector 1 2`
  is followed straight by `U alien 1 2` with **no `E` line between them**, so `main.alien`'s
  Lua never ran. For the reads, which return false, the `E` lines do appear.

And the reason A specifically: `cfgInput.jump` and `cfgInput.fireAbilityCortex` are **the
same button** (`site_globalsettings.lua`, both `XBOX_A`). So it is not that the selector
swallows an unrelated button — with the selector up, A is the cortex fire and never reaches
`main.alien`'s `jump` branch at all.

The engine now carries the same three pieces: `Player.raisedAbility` (`Slot1FirePress` /
`Slot1FireRelease` / `firePressAbility index`, `systems/player.ts`), `GuiInput.focusSource`
+ `syncFocus` polled on every dispatch of a `HUD::MainModeAlien` (`systems/gui.ts`), and the
queue drained at the end of the frame so the next frame's events see the change — which is
what the game does too: at frame 4185 the A press still went to `abilityselector` and the
focus only moved to `cortex` later in that frame.

Verified both ways on the real scripts (`tools/verify.ts --group sites/farm`):

| route | result |
|---|---|
| A alone | `player.SetJetPackEnable(1)`, `player.SetMoveState(150)` — the jump, as before |
| LT held, then A | `Slot1FirePress`, `firePressAbility 0`, `fireReleaseAbility 0`, `Slot1FireRelease`, **no `SetMoveState`** |

The second row is the game's own frame 4185 sequence. One caveat kept honest:
`ABILITY_BY_INDEX` maps `firePressAbility`'s index to a child name; index 0 → `cortex` is
traced, indices 1-3 follow the scripts' own names (`fireAbilityBrain` is
`gui_site_input_main_alien_brainextractor.lua`) and are not separately traced.

The route matters: LT and A in the *same* frame still jumps, in the engine and in the game,
because the focus change lands a frame later. That is the game's timing, not a workaround.
   - The animation layer update and event emission (`0xCC970`, `0xCCD90`, `0xCBB30`): a
     sizeable system (clip format, sampling), its own plan once its size is known.
     Shared with `docs/engine-systems-plan.md` section 1 (the character).
4. **TS from the C.** Route A through the ported path. Remove the direct jump in
   `web/render/src/main.ts` (`pad.buttons[0].value > 0` passed to the stand-in), and
   replace `powers.ts`'s LT/A assumptions (row 6).

Probe sources used for the findings above (temporary, never committed) are in the
session scratchpad, which may be gone. The technique is in "How to probe" below.

**How to probe** (what worked; `RECOMP_WATCH` does not see these heap writes):
- Write a temporary `src/readable/zz_probe.c` with a wrapper
  `void zq_<VA>(void){ ...log...; sub_<VA>(); }` per routine. Read the message with
  `guest_arg(0)`, the object with `g_ecx`, and walk the stack with
  `GUEST_U32(g_esp + i)`, printing words in `0x10000..0x1E0000` as return addresses.
- Register each wrapper in `src/readable/registry.c` as
  `{ 0x<VA>u, "zq_x", sub_<VA>, zq_<VA>, RET_INT, zq_decline }` with
  `zq_decline` returning -1, and add the file to `CMakeLists.txt`.
- Run with `DAH_READABLE=on DAH_READABLE_ONLY=0x<VA>,...`. Use `dah_route_loop()`
  for the loop number.
- **Revert registry.c and CMakeLists.txt, and delete the probe, before any
  commit.**
- Farm runs need the scratch saves (`DAH_SAVE_DIR`) and the eval chunks from
  `/var/tmp/dah-eval/`; see the run command in `docs/HANDOFF.md`.
- To find what only a button causes, run the route with and without the press
  under `DAH_COVERAGE=<file>` and diff the two files. That diff found the movement
  states here.

## The movement state machine, closed (read 2026-12-14)

All seven state handlers are ported: Closed `0x4F7D0`, Opening `0x4FFD0`, Active
`0x50120`, Sputter `0x50300`, Hit `0x503D0`, Inactive `0x504E0`, closing `0x505E0`.
Also ported are the two small movement vtable slots, `+0xA0` `0x4FB50`
(`movement_put_away`) and `+0xA4` `0x4FBA0` (`movement_shutdown`).

Three things the tail of this path turned out to be, none of which the earlier
reading had:

**`0x0004F5C0` is the thrust band updater, not a generic tail.** Four handlers end
in a tail call to it and it was named `state_tail` on that assumption. It sorts the
supply at `+0xE4` into four bands at 0.25, 0.5 and 0.75 and, when the band differs
from the one remembered at `+0x110`, starts a different clip on animation **channel
3** per band: `1797E7E6`, `86CDA2DA`, `57341AE9`, `023642AA`. Band 3 replays every
time rather than only on change. So that is the jetpack flame, chosen by the same
three thresholds the handlers use for Sputter and Inactive - and a fourth animation
channel the clip work had not accounted for, since the player's clips otherwise
start in pairs on channels 0 and 1.

**`0x000585E0`, the tail of `movement_shutdown`, calls movement vtable `+0xA0`.** So
shutdown is "go to Closed, then put the jetpack away", which is what makes its
meaning more than its shape.

**`0x00050690` is the movement object's constructor**, and it independently confirms
the layout the handlers depend on: `fsm.states` = the static table, `fsm.count` = 7
(the state table has exactly seven records), `fsm.current` at `+0xD8`, `fsm.pending`
at `+0xDC`, a byte at `+0xE0`, and the thrust supply initialised to 1.0 at `+0xE4`.
It also sets the vtable to `0x00229A50` and sub-object vtables at `+0x10`, `+0x14`
and `+0x18`. It follows that the fsm is 0x18 bytes and the next real field is at
`+0xE4` - which corrects a comment of mine claiming the field after the fsm was at
`+0xDC`. The code was already reading `fsm.current` and so was unaffected; the
comment was confidently wrong and would have sent the next person to the wrong
address. The constructor itself is not ported: it runs once per object, so the page
needs nothing from it, and its tail marshals a 0x1C-byte struct through `0x0006B6F0`
and `0x0006EA40`, which is hand-derived stack slots again.

`0x0004F6B0` was re-read and is exactly the model the port assumes: a linear scan over
`count` records of stride 0x10 comparing the first dword, on a match storing the
record at `fsm+0x10` and returning 1 in `al`, `ret 4`.

How the two new handlers were caught being wrong is worth keeping. Both, alone,
ended the run at loop 2210 with one extra CRASH line and **zero warnings** - and
identically for either one, which is what pointed at their shared helper rather
than at either branch. `sub14_set` was passing the vtable pointer where
`guest_thiscall` wants the function at a slot, so it called a table of pointers as
code. Nothing in the log said so. The counters against control are what found it,
which is the same lesson as the `+0xDC` bug in a different guise: a clean warning
count is not evidence of correctness, and the comparison that matters is against
the control run's loop count and crash count.

The state table is static, which is worth saying because three different ways of
finding it were needed to agree on it. Records of `{ name crc, 0, handler, 0 }`, 16
bytes at `0x00247598`, stride `0x10`; a block at `0x001AE4B0` stores the handler
pointers into them at startup, so the pairing is in the image and not inferred. The
state pointer the movement object holds addresses the crc dword itself, so the
handler is at `[state + 8]`.

| state | crc | handler | measured how |
|---|---|---|---|
| Closed | `F1BE7E52` | `0x0004F7D0` | not ported |
| Opening | `279E961B` | `0x0004FFD0` | not ported |
| Active | `65E86346` | `0x00050120` | static only |
| Sputter | `0CFD2AF7` | `0x00050300` | run: addressed only under Sputter |
| Hit | `C164E438` | `0x000503D0` | static; no route damages the player |
| Inactive | `D08C8E0B` | `0x000504E0` | run |
| closing | `130F6F1E` | `0x000505E0` | run |

The state and message names came out of the game's own `string_crc` run over the Lua
scripts, the system dictionary and every identifier-shaped string in the image, and
the check that the list is findings rather than collisions is that the jump path's two
unnamed sounds reverse to `crypto_fulljetpack` and `crypto_nojetpack`. So this is the
jetpack's lifecycle with a damage reaction in it - `0CFD2AF7` is Sputter, thrust
spent, not "hover" - and `CFB61F0B` is Recharge, not a generic per-frame timer.

## A second state machine: animation (read 2026-12-14)

The state machine closed above is the **jetpack's**. It is not what chooses the
character's animations. A separate set of handlers at `0x000536B0`–`0x00054E00` does that,
and the page currently has no model of it: it infers `air` / `thrust` / `ground` from
fitted phase transitions, while the game has named handlers that ask for a clip pair by
name.

The chain, from caller fields added to the scene trace for the purpose:

```
27 state handlers  ->  sub_00057C10  ->  sub_0007DDE0 x2  ->  sub_00108EA0
                        starts a pair     one per channel      the clip start
```

`sub_00057C10` takes **two** clip names and starts both channels back to back, so the
two-channel pairing `web/render/src/skinanim.ts` implements is the game's structure and
not an invention — that assumption is now evidence.

Observed mapping, one farm-walk run: `sub_000536B0`+0x11F → the land pair (×69),
`sub_00054B20`+0xA6 → jump (×18), `sub_00054E00`+0x10C → press (×1). A specific handler
asks for a specific pair.

Three things this does **not** yet establish, all open in issue 007: which pair is walk
and which is run; whether the pair labelled `land` is landing at all (it was the pair
requested during the walking windows); and whether clips carry root motion. The blocker
on the first two is issue 039 — route-boundary markers in the trace — because the route's
loop counter and the trace's flip counter drift ~1,600 loops apart over a long run, so
window assignment by offset is invalid.

## `0x00051270`, mapped but not ported

The per-frame movement update, and the one that would replace `body.ts`'s fitted
constants. 554 bytes, 6 distinct indirect calls, 9 callees. It is not the movement
object's routine: it runs one level up, on the object that *owns* the movement
controller. Measured on a run:

```
vt = 0x00229C48   +0x6C = the character   +0x88 = the movement object (vt 0x00229A50)
+0x48 = 0x14      +0x4C -> a static table at 0x00247710      +0x1BC = 1000
early-out on byte [[0x00286768] + 0x303C], which reads 0 in play
```

Its own vtable's slots, all four used here, and the two movement slots:

| call | target | what it is |
|---|---|---|
| `[vt+0x00]` | `0x00052010` | already ported: id in {`0xF149B6B8`, `0x55546BF7`} |
| `[vt+0x1C]` | `0x00082250` | tail-jump to `[[obj+8]+0xC0]`'s vtable `+0x8C`: fills a vec3 out-param with the velocity; pops its arg |
| `[vt+0x20]` | `0x00052070` | refetch the velocity and store `sqrt(c0^2 + c1^2)` at `obj+0x10` - the horizontal speed |
| `[vt+0x40]` | `0x00051BE0` | 866 B, **`ret 0xc`** (callee pops 3). Third arg is a `vec3*`. Queries the character's position through `[[obj+0x6C] vt +0x100]`, vector math via `0x111A80`/`0x111AF0`/`0x1119F0`, and writes a height at `obj+0x78` - or `FLT_MAX` when there is nothing to measure against |
| `[vt+0x44]` | `0x00050F30` | 131 B, plain `ret`. Resets the smoothing-channel bank and the state marker: channels back to the value at `obj+0x18`, `+0x78 = FLT_MAX`, `+0x7c = 0x9A3F1252` |
| `[mv+0x94]` | `0x0004F6F0` | al = current state is not Closed |
| `[mv+0x98]` | `0x0004F710` | al = current state is Opening or Active |

### What the owner object actually is

Reading the four routines that touch it (`0x51BE0`, `0x52950`, `0x50F30`, `0x57F90`)
changed the picture: the owner is not a thin dispatcher, it carries a **bank of five
spring-damper smoothing channels** at stride `0x18` - `+0x1E4`, `+0x1FC`, `+0x214`,
`+0x22C`, `+0x244` - each `{cur, target, vel, accel, rate, smoothTime}`.

Three are angle channels and two are linear, which is visible in which integrator they
use: `0x0005BF00` is the **angle** spring-damper (`ret 0xc`; it normalises through
`0xD41B0` with `0x40C90FDB` = 2pi, so it wraps), `0x0005BEB0` the **linear** one
(`ret 8`). `0x0010EE10` (`ret 8`) is a shortest-arc angle delta, same 2pi normalisation.
`0x0007E0D0` is not a query at all - it returns the global float at `0x0022C87C`.

Alongside the channels: `+0x78` is a measured height, `FLT_MAX` meaning *unset*, and
`+0x7C` is a **state id**, one of `0x9A3F1252`, `0xF5BBA0A3`, `0x49A6B176`, `0x15F65338`.
None of the four is the CRC of any identifier-shaped string in the image (10,792 scanned),
so they are enum-like markers, not names.

`0x00052950` (938 B, plain `ret`) is what maintains that id: it classifies `+0x78` against
thresholds read from the type record (`+0x234`, `+0x238`), and **only when the id changes**
sends message `0x1F8CFDFF` through `[[obj+0x6C] vt +0x7C]`. So the owner has its own
edge-triggered state, separate from the jetpack FSM at `+0xCC`.

The plain callees are mostly small and now known: `0x000D4160` is `sqrtf`, `0x000D4E40`
is a vec3 length, `0x000D4A10` scales a vec3 in place, and `0x00028220` is clip
progress - `[channel+8] / [[channel]+0x30]`, returning 1.0 when there is no clip, which
is what makes the closing state's wait read as "wait for the animation to finish".

The remaining ones, with return conventions, since those are the part that corrupts a
caller when guessed:

| routine | size | returns | what it does |
|---|---|---|---|
| `0x00057F90` | 1542 B | **`ret 4`** - one arg, the dt | ticks the five smoothing channels: sets each target from the frame's inputs and integrates it with `0x5BF00` (angle) or `0x5BEB0` (linear) |
| `0x00052950` | 938 B | plain `ret` | the state-id classifier above |
| `0x00051BE0` | 866 B | **`ret 0xc`** | the height/target writer above |
| `0x00050F30` | 131 B | plain `ret` | the channel-bank reset above |
| `0x00050B80` | 197 B | plain `ret`, no float | reads a global table at `0x286768`, a byte guard at `+0x2D`, calls through `[eax+0xDC]` |
| `0x00052D00` | 205 B | plain `ret`, **no float** - it ends `fstp st(0)`, which *discards* a float rather than returning one | two exits, both plain `ret` |
| `0x00058ED0` | 119 B | plain `ret`, no x87 | **on the character, not the owner** (`ecx = [owner+0x6C]`): enable - bails if byte `+0x70` set, walks `[+0x18]` children from the `[+0x20]` array setting bit `0x20` in each child's `+0x2C`, notifies `[+8]` and `[+C]` if present, then `+0x70 = 1` |
| `0x00058F50` | 117 B | plain `ret`, no x87 | the counterpart: same shape, ends `+0x70 = 0` |

`0x58ED0`/`0x58F50` are a pair of enable/disable methods **on the character object**, and
that is worth stating because an earlier draft of this section claimed the opposite. The
evidence for the correction is the call site, which was in hand the whole time:

```
000513F6  mov ecx, [esi + 0x6c]   ; the character
000513FF  call 0x58ed0
00051406  mov ecx, [esi + 0x6c]   ; the character again
0005140F  call 0x58f50
```

The apparent contradiction was that `+0x70` is a byte guard here but a dword pointer in
`0x51BE0`. There is no contradiction: the byte is `character+0x70` and the pointer is
`owner+0x70`. The mistake was inferring "same object" from similar offsets instead of
reading the call site, and then writing the invented conflict up as a finding - the same
failure shape as everything else in this plan, a plausible reading that never got checked.
Their shape (a child array plus two optional listener slots, `0x104710` being "call
`0x11BAD0` if the pointer is non-null") is a notify/subscribe pattern on the character.

The first block, once mapped, reads plainly: fetch the velocity; if its length is not
above the limit from the type record (`+0x1D4` or `+0x250`, chosen by a bit test on
`[obj+0x4C]->+8`, times the constant at `0x00226304`) then normalise it and scale it to
that limit - so the speed is *set* to the limit, not clamped to it - then recompute the
horizontal speed. Note there is no zero-length guard: a still object divides by zero and
the original allows that, so the port has to as well.

Why it is not ported yet: every stack slot in it has to be derived by hand, because the
routine reuses `esp`-relative slots across calls whose pop conventions differ. That is
exactly the class of error that produced the `+0xDC` bug below - a translation that is
plausible, passes the run, and is wrong - and a per-frame integrator is the worst place
in this path to be quietly wrong about. It needs a session of its own, not the tail of
one.

## Order

Pure code with no new data first, then disc data, then whole systems.

1. **Phase A, the abilities' own wiring (6, 7, 8, 9, 19):** read and port `0x9ECF0`, the
   lock's and scan's message paths, the update order, and the clock. This removes every
   assumption in `powers.ts`. For 19: find where the pad becomes input messages, and
   what routes A to the jump, to a slot ability, or to the GUI; probe it on
   `farm_scan_cows` (A held under LT: the game does not jump) and in a menu. Verify: on-run comparison of `DAH_POWERS_LOG` plus a
   predict check of the input handler, on `farm_scan_cows` and `farm_pk_cows`.
2. **Phase B, per-object answers (1-4):** port the class methods for the farm's target
   classes (cow vtables `0x226BE8`, `0x22EC78`, `0x225FE0`, and the others in the trace),
   `0x4A350` / `0x8C190`, `0x9A420`. Verify: shadow where side-effect-free; the trace's
   `flags` / `kind` / `accept` fields as the expected values.
3. **Phase C, the flick (10):** a route that switches targets, then the readable C and TS.
4. **Phase D, RNG (18):** check `GameRng` against the game's sequence on a trace.
5. **Phase E, disc data (11, 12):** find the radius writer; parse the collision data and
   port the cast. Verify against the trace's `r28` and `los` fields.
6. **Phase F, systems (5, 13-17, 20):** the character (movement, state machine, energy),
   the camera, spawning and the world grid. These are the engine itself and belong with
   `docs/lua-engine-plan.md` and the reimplementation work; each is its own plan.

## Until then

The page cannot run the mind read faithfully before phase F, because its camera,
character and objects are stand-ins. Options for the page meanwhile, for the user to
choose: take the lock and the mind read off it; or drive it only from a recorded game
trace (the game's own inputs, as the replay tool does), not from the page's world.


## 0x00051270 and the steering: verified, and where the position is (2026-12-17)

`0x51270` is verified by `DAH_READABLE=trace`, which replays recorded callee answers and
so is immune to the nondeterminism that defeated shadow and shadow-all (issue 001,
closed). With it, the owner's steering is readable C and TS: `0x54060` (the stick as a
direction and a speed limit), `0x54200` (turn toward it, ease the velocity),
`0x54590` (the jetpack's lift as it comes out), `0x50FC0` (horizontal speed), on
`farm_jetpack_steer`, 540 s, 0 mismatches each. Unexercised: `0x54200`'s facing flip.

These routines output a **velocity** into a physics body (owner vt+0x20). The position
is the physics library's: `0x58A80` copies the body's position into the character's
transform, less `[0x247E74]` in z. The integration itself is issue 042.
