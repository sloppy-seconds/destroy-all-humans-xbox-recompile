# Where the TS engine and the page guess instead of doing what the game does

An audit against AGENTS.md rule 13 (2026-12-13), from every source file's own header and
its "assumed / not read / measured / here / stand-in" lines under `web/headless/src`,
`web/render/src`, `web/assets/src`, and `src/readable`. Four kinds, worst first:

- **Invented:** no game basis at all.
- **Assumed:** the game's code exists and was not read; a behaviour was taken instead.
- **Measured:** the result was observed in the running game and reproduced, but the
  rule producing it was not read, so it holds only for the cases measured.
- **Omitted:** the game does something here and the engine does nothing. That changes
  what the scripts see.

Sound and not listed: the readable C (every routine is from the disassembly, verified),
the TS ported from it (targeting, fastmath, pick, powers' verified core, psychokinesis
steering, the clamps in health and weapon), the asset parsers' "not read" fields
(unparsed bytes, not behaviour), and Lua-side systems whose headers cite the code read
(display, progress, missions, threads, sound, radar's Add/Remove, driver's slots,
storage's records).

## Invented

| Where | What | The game's source to port instead |
|---|---|---|
| `render/src/lock.ts` | the targeting's inputs: line of sight always, radius = half the box diagonal, flags 0, kind and accept always yes, scan target always a creature that does not refuse, meter full, camera flags 0, movement state 0, pose false, dt clamped to 0.1 | `docs/mind-read-fidelity-plan.md` rows 1-18 |
| `headless/src/powers.ts` | button edges as the abilities' input, "LT's release ends the owner", "+0x9C = LT held", "A on a non-creature keeps the lock", the frame order | `0x9ECF0`, `0x9A4A0`, `0xA1510`, `0x9A380`/`0x98F30`, the game's update loop |
| `render/src/main.ts:178` | A goes straight to the jump, so A jumps under LT+A and in menus | the pad-to-input-message routing (plan row 19) |
| `render/src/player.ts` | the camera: a third-person rig of our own (only its start offset is the game's) | the game's camera |
| `render/src/player.ts`, `main.ts` | the player: a capsule marker; the player's skin is never drawn, and cinematics show the stand-in for it | the character's model and animation |
| `render/src/main.ts:571,636` | objects whose animation is unknown get a clip "picked by the viewer" | the object's own animation state |
| `headless/src/systems/cinematics.ts:24` | a cinematic of unknown length ends after 30 s (`FALLBACK_SECONDS`) | the cinematic player's end |
| `headless/src/systems/input.ts:29` | entering a level directly seeds the playing pad as port 1 | (the title screen's choice; only matters off the normal boot path) |
| `headless/src/systems/player.ts` | focus answers 0 until a script sets it; GetPos is whatever the page sets | the player object's bodies |

## Assumed (code exists, not read)

| Where | What |
|---|---|
| `headless/src/systems/cinematics.ts:16` | the game calls Finished at the record's length when unskipped |
| `assets/src/cinematic.ts:36` | the float keys interpolate as the clips' Hermite |
| `headless/src/systems/layers.ts:52` | RestartLayer = stop, then start |
| `headless/src/systems/radar.ts:44` | Reset (`0x0614A0`) empties all three lists |
| `headless/src/systems/driver.ts:6,62` | loading is instant; the audio components' End (`0x0DCF20` cases) not read |
| `render/src/hud.ts:15-16` | text's vertical alignment by SetPos's names; TextWrap wraps greedily at word breaks |
| `render/src/main.ts:307` | a shot's field of view taken as vertical |
| `headless/src/weapon.ts:46` | the damage tick stands in for `0x0A8E80` |

## Measured, rule not read

| Where | What |
|---|---|
| `headless/src/body.ts` | all of the player's motion: run, jump, jetpack thrust, coast, fall, air control, fitted to five runs |
| `headless/src/systems/cinematics.ts:9` | ready 100 frames after Load (98 / 101 in two runs) |
| `headless/src/systems/movies.ts:11` | a movie plays for its frame count in engine frames |
| `headless/src/systems/gui.ts:36` | the per-frame READ_BUTTON / READ_AXIS / PROCESS order, HUD::Main's handler rules, the "alien" / "ufo" focus |
| `render/src/hud3d.ts:21-36` | the HUD models' scale (48 units), the 0.56 vertical floor (the rule as read gives 0.05, so the read is wrong or incomplete), the bar attach-point centring |
| `assets/src/material.ts:120` | flag 0x100 drawn ONE/ONE, from comparing the game's draws |
| `headless/src/health.ts` | **done (step 1):** the pool and the fall numbers come from the player character record (0x083910 names it; 0x107480 -> 0x10E9E0, readable C `pool_from_range`, shadow-verified). Left: the generator's seed (`GameRng` seeds from the clock; the game seeds through 0x0D4260, caller not read); the fall damage's spread draw (throws when non-zero); when the character is built (on group entry here); regeneration 0x085A60 has no readable C yet |
| `headless/src/weapon.ts` | **done (step 1):** drain, recharge and start threshold are read from the weapon record (`readWeaponType`, +0x40/+0x44/+0x48; fixture checked against the disc). Left: which record a weapon uses (the page has no weapon yet); `START_FRAMES` 5 may be the record's +0x6C (also 5), not read |
| `headless/src/powers.ts` | the frame order (abilities, then input, then targeting), from the probe |

## Omitted (the game acts; here nothing happens)

| Where | What |
|---|---|
| `headless/src/systems/cinematics.ts` | the engine plays nothing; only the state the scripts read |
| `headless/src/systems/tags.ts` | behaviours are recorded, never installed; most tags come from level data the engine does not load |
| `headless/src/systems/objectives.ts` | only four native objective classes; the rest never finish; nothing is ever destroyed |
| `headless/src/systems/missions.ts` | no native objective handlers |
| `headless/src/systems/layers.ts` | layers are bookkeeping; nothing spawns |
| `render/src/audio.ts` | no 3D positions, no category pause / volume masks, no music state machine |
| `render/src/hud3d.ts` | skin and lod HUD models are not drawn (outlines) |
| `src/readable/x87.c:29` | `rsqrtss` uses the host CPU's approximation, which may differ from the Pentium III's in the last bits |

## What to do with it

Each row becomes one of: port the producer (readable C verified, then TS), read the
value from the disc where its offset is known (health, weapon: cheap), or a plan of its
own where it is a whole system (character, camera, spawning, the cinematic player,
audio: `docs/engine-systems-plan.md`). `docs/mind-read-fidelity-plan.md` already covers
the targeting rows.
