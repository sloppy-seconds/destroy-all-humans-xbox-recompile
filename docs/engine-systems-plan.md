# Engine systems plan: character, camera, spawning, cinematic player, audio

Written 2026-12-13. Status: **not started** (each section's facts are what has been
read so far). These five are the systems the guess audit (`docs/guess-audit.md`) lists
as whole stand-ins in the page and the headless engine. Rule 13 applies: nothing here
ships until its producer is ported as verified readable C and then TS. Until it is,
the stand-in stays listed in the audit as invented.

Each system follows the readable-C procedure (`docs/routines/README.md`). Work goes
leaf-first: data formats and leaf routines before the update loops that call them.
Every section ends with how to verify it and what data it needs.

The order, and why:
1. **Character.** The mind read, the jump bug and the guess audit's largest row
   (`body.ts`, all fitted) all wait on it.
2. **Camera.** The targeting consumes it (fidelity plan row 15).
3. **Spawning.** Which objects exist; the targeting's row 17.
4. **Cinematic player.** It is self-contained, and its data is already parsed.
5. **Audio.** The page's cues work; what's missing is fidelity, not inputs.

## 1. The character

**Now:**
- `headless/src/body.ts` is a model fitted to five runs: run, jump, jetpack, coast,
  fall, air control.
- The page draws a capsule.
- Health and fall damage are ported and read from the record (`health.ts`).

**Known in the code:**
- The player's character is built by `0x083910` from the type record
  `0xADAE0249` (type `0x1D9D48EC`), with the constructor `0x07F490` and the base
  `0x081510` → `0x107480`.
- Type record fields:

  | Offset | Value |
  |---|---|
  | `+0x1CC` | gravity |
  | `+0x1D4` | jump speed |
  | `+0x1D8` | used by `0x51680` on update |
  | `+0x250` | jump speed, alternate (flag-selected in `0x51270`) |
  | `+0x268` | hit reaction |
  | `+0x26C`, `+0x270`, `+0x274` | flight values |
  | `+0x2A0`–`+0x2AC` | fall damage |

- The character's handler is `0x51680` (vtable `0x229C48` for its message part).
  On the update `D2EB1B81` it runs `0x5BC30` on `+0x2A0`, then `0x74840` (the state
  machine at `+0x30`), then `0x51270` (movement).
- The movement object is the character's `+0x88` (vtable `0x229A50`, handler
  `0x4F800`):
  - state machine at `+0xCC` (the same FSM routines as the abilities, `0x4F6B0` /
    `0x991A0`, readable C in `powers.c`);
  - states `D08C8E0B` (idle), `C164E438` (hit reaction), `130F6F1E`, `F1BE7E52`,
    `279E961B`, `65E86346`, `0CFD2AF7` (the flight pair);
  - its graph (`0x10B4C0`) posts the jump message. See
    `docs/mind-read-fidelity-plan.md`, "Phase A, what the code says".
- Energy: the `+0x368` object, `0x59560`, `0x59510` (fidelity plan row 5).

**Plan:**
1. The graph interpreter and its disc format first (phase A step 1). Movement, the
   jump and the flight are driven by it.
2. Then the movement states' handlers (`0x50120`, `0x50300`, `0x504E0`, `0x4F9E0`,
   `0x4FB50`, `0x4FBA0`, `0x4FC30`, `0x50690`) and `0x51270`, each shadow-verified
   on `farm_jetpack`.
3. Then the TS from them, replacing `body.ts`. Its fitted constants go one by one,
   each with the routine that replaces it.

**Verify:** shadow per routine. Then the TS's frame-by-frame position against a
trace of the character's position on `farm_jetpack` (the trace stays out of the
repo).

**Data needed:** the graph records; the collision data for the ground (shared with
spawning's world grid and the targeting's line of sight).

## 2. The camera

**Now:** a third-person rig of our own in `render/src/player.ts`. Only its start
offset is the game's.

**Known in the code:** the viewport at `[0x250E60]`; the targeting reads its back
axis, position, flags and viewport (fidelity plan row 15). Nothing else is read yet.

**Plan:**
1. Find the camera object. It is the writer of `[0x250E60]`'s matrix, found with a
   wrapper sweep over the writers of that block (`RECOMP_WATCH` does not see heap
   writes, see `docs/targeting-plan.md`). Then find its update in the frame (the
   world update's order is in the fidelity plan).
2. Read its inputs: the right stick (from the pad layer `0xFF520`, through the
   receiver path), and the character's position and facing.
3. Port leaf-first; verify by shadow, then the matrix against a trace.

**Data needed:** probably camera parameters in a type record (not yet looked for).

## 3. Spawning and the world grid

**Now:**
- The page shows the disc's placed objects in its own order.
- `layers.ts` is bookkeeping only: nothing spawns.
- An object's radius `+0x6C` is half its model box's diagonal, which is invented.

**Known in the code:**
- The targeting's query walks live objects through `0x1104A0` (fidelity plan
  row 17).
- Object `+0x1C` is the type record and `+0x6C` the radius; the radius's writer at
  spawn is not found.
- The world object `[0x286768]` holds the object list at `+0x30D8` and the message
  queues at `+0x14` / `+0x2028`.

**Plan:**
1. Find the spawn path: what a layer's start (`layers.ts`'s binding) calls in the
   game, down to the object constructors (the character's, `0x07F490`, is one known
   case).
2. Find the radius writer on that path.
3. Read the world grid that `0x1104A0` walks.
4. Port the spawn of one class (the cows the targeting uses) end to end before
   widening.

**Verify:**
- The live object list against a trace at a fixed loop on `farm_scan_cows`.
- `+0x6C` against the lock trace's `r28`.

**Data needed:** the level's placed-object records (already parsed, `web/assets`);
the per-class spawn data.

## 4. The cinematic player

**Now:**
- `headless/src/systems/cinematics.ts` keeps the state the scripts read and plays
  nothing.
- Readiness comes 100 frames after Load (measured, 98 / 101).
- Finished comes at the record's length (+0x30), and that is assumed, not traced.
- When the length is unknown, it ends after 30 s (`FALLBACK_SECONDS`).
- `assets/src/cinematic.ts` interpolates the float keys as Hermite (assumed).

**Known in the code:**
- The bindings are Load `0x112C90`, IsReadyToPlay `0x1129F0`, Play `0x112A60`,
  IsPlaying `0x112AC0` and Stop `0x112B30`.
- Finished comes from the cinematic update at `0x111FF5`, after the input objects.

**Plan:**
1. Read the update around `0x111FF5`: when it calls Finished, and what decides
   readiness. The readiness is a streaming condition, so it may depend on the disc
   reader. If it does, the port has to model the read, not a frame count.
2. Read the key evaluation (the clip sampler) to replace the Hermite assumption.
3. Port the update and the sampler; drop `FALLBACK_SECONDS` and the 100-frame rule.

**Verify:**
- Shadow the sampler.
- Compare the update's Finished frame against `farm_from_title` (the opening
  cinematic, skipped and unskipped).

**Data needed:** the cinematic records (parsed), and the streaming reads' sizes.

## 5. Audio

**Now:**
- `render/src/audio.ts` plays the scripts' cues with the game's pick (`cuePick`,
  readable C `sounds.c`).
- It has no 3D positions, no category pause or volume masks, and no music state
  machine.
- The audio components' End (the `0x0DCF20` cases) is not read (`driver.ts`).

**Known:** the cue pick and its RNG (verified). On the recompiled side, the APU's
state is in `docs/audio-improvement-plan.md`, which covers the emulator's mixing, not
the page.

**Plan:**
1. Read the `0x0DCF20` cases (the audio components' End) first: the driver's
   loading waits on them.
2. Then the category masks (pause, volume) that the bindings set.
3. Then the 3D placement: the listener is the camera (section 2), so this waits on
   it.
4. The music state machine last; find its update from its bindings.

**Verify:** shadow per routine. Then the cue log (the page's `onCall`) against the
binding log of a recorded run.

**Data needed:** the sound banks' headers (cue to sample, categories), from the
player's disc.
