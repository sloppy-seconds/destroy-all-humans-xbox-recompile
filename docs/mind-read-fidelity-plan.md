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

**Next, in order** (the user asked for these four steps; none is started beyond the
reading above):
1. **Find what reads A.**
   - Confirm `0xCC970` is the animation layer update: log a layer's time, rate and
     clip id per frame around loop 3046 on `farm_jetpack`, and the event that
     `0xCBB30` turns into the post.
   - Then find who **starts** the clip on that layer: wrap the writers of the
     layer's first word / clip id, and stack-walk on the press frame. Their caller
     chain up from the pad is the routing.
   - Expect a mapping from a button to an action somewhere between the pad layer
     (`0xFFE50`, the receiver stack at `[0x258548]`) and the clip start.
2. **Find why LT+A and menus should block it.**
   - On `farm_scan_cows` (A held under LT: the game does not jump), see whether
     the clip never starts, or the message is posted and refused (`+0x10E`).
   - In a menu, see which receiver holds the top of `[0x258548]`.
3. **Readable C, verified:**
   - `0x4F800`'s jump branch (small; shadow on `farm_jetpack`);
   - whatever step 1 shows starts the clip;
   - then the animation layer update and event emission (`0xCC970`, `0xCCD90`,
     `0xCBB30`). That is likely a sizeable system (the clip format, sampling): give
     it its own plan once its size is known. Shared with `docs/engine-systems-plan.md`
     section 1 (the character).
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
