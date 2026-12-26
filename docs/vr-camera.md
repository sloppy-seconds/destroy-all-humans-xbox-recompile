# The third-person camera: which code moves it

Read from the disassembly, 2026-12-23; corrected 2026-12-24 while writing the readable C
(`src/readable/camera_follow.c`, structs in `src/readable/types/camera_follow.h`). Nothing here was measured on a running game. "Read" means
the instructions say so; "guess" and "not traced" are marked.

## In short

- Crypto on foot has one camera object: vtable `0x2298B0`, made by `0x4CC80`, kept at player
  `+0x134`. It is a small state machine (states below), run **once per game step**.
- Yaw is `cam+0xBC`, pitch `cam+0xA4`, distance `cam+0x19C` times the collision fraction
  `cam+0x1E8`. The stick arrives as two numbers in a control block at `cam+0x260`.
- `0x4CF60` turns yaw, pitch, distance and target into the node's eye (`node+0x20`) and look-at
  point (`lens+0x1C`). `0xE9920` reads those two. It is the last place where the camera is
  still "angles about a target".
- For stick turning, `0x4E390` is the routine: it adds stick x rate x time to yaw and pitch.
- The saucer has another class (vtable `0x22EF48`, constructor `0x90290`, update `0x90560`).

## The order in one game step (`0x5C9F9`, `0x5CA01`)

1. `0x1048E0(dt)` sends message `0xFAEBB4DC` (dt at message `+8`), first to the object embedded at
   game `+0x3110` (only when not paused, `game+0x303C`), then to the camera manager.
2. `0x104A70(dt)` sends `0xBEEFED9E` ("Update"): camera manager first, then the rest, then the
   detail pass.
3. The on-foot camera acts on **`0xFAEBB4DC`**, not on "Update" (`0x4C9D7`). `0x113750` does not
   handle that message itself: it passes it on to the current camera's `vtable+0x08`.

Both are called from the same step, so the camera moves at the game's step rate.

## On-foot camera, class `0x2298B0`

| address | what it does | evidence |
|---|---|---|
| `0x4CC80` | constructor | writes the vtable, allocates the 0x4C-byte control block, called at `0x7F963` whose result goes to player `+0x134` |
| `0x4C9C0` (vtable `+0x08`) | message handler: not paused, message `0xFAEBB4DC`, `[0x258B48]` set -> run the state machine; then `0x7B880` | `0x4C9C0..0x4CA03` |
| `0x7B880` | measures the eye's velocity since the last step into `cam+0x40` | `(eye - cam[0x4C]) / dt` |
| `0x4C920` | state machine step: Exit to the old state, Enter to the new, else Process | messages `0x37EC8C25`, `0x9E7EDF34`, `0xBDF7C019` |
| `0x4CBE0` | asks for another state; always refuses `D752CEF6`, and while in `E3A1E4A7` takes only `0BBF9B51` and `48C1B938`, unless forced | `0x4CBE7`, `0x4CBFE`; looks the CRC up in the table `0x2473F0` |
| `0x4CA10` (vtable `+0x40`) | `camera.SetParam` | switch on the name's CRC, below |
| `0x4D140` | the common step of every state: tuning, collision, springs, place the eye | below |
| `0x4C4B0` | reads the target offset, pitch and distance from tuning and eases to them | `0x5BDE0` / `0x5BE40` on `+0xEC`, `+0x104`, `+0x11C`, `+0x194`, `+0x1CC` |
| `0x4C710` | smooths the collision fraction, moves the target with it, fades Crypto out when near | below |
| `0x4CF60` | **angles and distance -> eye and look-at** | below |
| `0x4E960` | the "Follow" state's input step; writes yaw and pitch, then clears both stick axes (`0x4EA9D`) | clamps, then stores to `+0xBC/+0xC0` and `+0xA4/+0xA8` |
| `0x4E390` | **stick -> yaw and pitch** | below |
| `0x4E280` | stretches the stick's circle to a square, limited to its length | `cos x length x sqrt(2)` |
| `0x4E6A0`, `0x4DFA0`, `0x4DB40` | pull yaw and pitch along with the lock-on target | target id at (player `+0x138`)`+0x154` |
| `0x4C310` | snaps the target springs to the player (no easing), after a teleport | all three of `+0x134`, `+0x14C`, `+0x164` |
| `0x4CC50` (vtable `+0x4C`) | reset: back to state "Initial" | |
| `0x4C1A0` (vtable `+0x5C`) | works out the camera's offset from the player for the default pitch and distance | |

### States (table `0x2473F0`: CRC, handler)

| CRC | name | handler | yaw comes from |
|---|---|---|---|
| `F0689A91` | Initial (name matches the CRC) | `0x4DCF0` | the body's heading (`0x81800`), then goes to Follow |
| `40FA971A` | Follow (name matches) | `0x4EAB0` | **the stick**, plus the lock-on pull |
| `3CF925FC` | not named | `0x4D340` | eases behind the body's heading (`0x7DDB0`); entered from Follow when the player is more than 0.84 under a surface (`0x7DDD0`; water, it seems), back to Follow above it. The distance grows by depth / sin 60 degrees |
| `0BBF9B51` | not named | `0x4D650` | looks at the focus point of player `+0x138` (`+0x68`); asked for by `0x80880` modes 3, 4 |
| `D752CEF6` | not named | `0x4D810` | like `0BBF9B51`, but without its downward bias, yaw kept in 0..2 pi, and nothing done while `+0x1B0` is set. **Never entered:** `0x4CBE0` refuses it, so `0x80880` mode 2 does nothing |
| `48C1B938` | not named | `0x4E090` | none: the eye stays where it is and the look-at point springs to an object (its id at `cam+0xA0`), or to the player if there is none |
| `E3A1E4A7` | not named | `0x4D9B0` | goes back behind Crypto: yaw = body heading, pitch = default. `0x4CF60` returns to Follow when both are within 5 degrees. Requested by `0x4CF10`; no direct caller found |

In every state but Follow and Initial the state sets the **wanted** angle (`+0xC0`, `+0xA8`) and a
spring moves the angle there. In Follow the angle and the wanted angle are written together, so the
spring does nothing.

### Fields

| offset | meaning | proof |
|---|---|---|
| `+0x10` | the camera node (`CameraNode` in `types/camera.h`) | `0x4D06A`, `0x4D093` |
| `+0x3C`, `+0x9C` | the player | tuning is `[+0x9C]+0x1C` |
| `+0x80` | byte: camera switched off (toggled by `0x83A50`) or held; the collision fraction then goes to 0.01, which also pulls the eye in to Crypto | `0x4D15B` |
| `+0x84`..`+0x98` | state machine; `+0x90` current state, `+0x94` the state asked for, `+0x98` set: the next change sends no Exit | `0x4C920` |
| `+0xA4`, `+0xA8`, `+0xAC` | **pitch**, wanted pitch, its speed (`+0xB4` stiffness, `+0xB8` damping) | `0x5BEB0`, axis (1,0,0) |
| `+0xBC`, `+0xC0`, `+0xC4` | **yaw**, wanted yaw, its speed (`+0xCC`, `+0xD0`); -pi..pi in Follow, 0..2 pi in others | `0x5BF00`, axis (0,0,1) |
| `+0xD4` | target offset in use, from the player's position | added at `0x4CFF2` |
| `+0xE0` | target offset wanted (eased parts at `+0xEC`, `+0x104`, `+0x11C`) | `0x4C7F7` |
| `+0x134`, `+0x14C`, `+0x164` | **target point** x, y, z, each a spring (value, wanted, speed, ...) | `0x4D006..0x4D030` |
| `+0x19C` | **distance** eased towards the tuning value (tween at `+0x194`) | `0x4D03B` |
| `+0x1D4` | default pitch, eased | `0x4DCDC`, `0x4DA36` |
| `+0x1B4`, `+0x1B8`, `+0x1BC` | countdowns; state `3CF925FC` swings round only when `+0x1B4` and `+0x1BC` have run out | `0x4D440`, `0x51448` |
| `+0x17C` | taken off the height of the focus point, eased | camera_follow.c |
| `+0x1AC`, `+0x1B0` | how long the focus point is held | tuning `+0x3F4` |
| `+0x1E4` | multiplies the collision fraction | camera_follow.c |
| `+0x1E8` | **collision fraction** 0.01..1 | `0x4C710` |
| `+0x1EC` | byte: use the near distance | camera_follow.c |
| `+0x1EE`, `+0x1EF` | bytes: spring on pitch, spring on yaw | arguments of the two spring calls |
| `+0x1F0` | the collision volume (vtable `0x22C7A0`), a stack of spheres along the arm | `0x7D390`, `0x7D440` |
| `+0x260` | the control block (below) | |

Control block `[cam+0x260]`: `+0x0C` **yaw axis**, `+0x10` **pitch axis**, `+0x14/+0x18` how long
each stick axis has been held far out, `+0x28/+0x2C` the lock-on target's angles last step, `+0x44/+0x48`
speeds carried over at entry from the springs.

Angle limits: pitch is kept between `[0x25AB94]` = -1.0472 (-60 degrees) and `[0x25ABA0]` = 0.3491
(+20 degrees), set at start-up by `0x1AE400` / `0x1AE3F0`. Direction for yaw t is (cos t, sin t) on
the map (`0x4D7F0` gets yaw as the angle of a map vector); z is up. Positive yaw turns x towards y.

### Stick -> angles

1. Lua, `gui_site_input_main_alien.lua`: on a right stick reading, `camera.SetParam(current,
   "RotateZ", x)` and `"RotateX", y`. Both CRCs match: `RotateZ` = `0x55FAB05D`, `RotateX` =
   `0x5C788B33`. On deactivation both are set to 0. The same two values also go to
   `player.SendWeaponEvent` as "MoveX" / "MoveY" (target switching).
2. `0x4C450` stores RotateZ at control `+0x0C`, times -1 when the player's setting byte (player
   `+0x12C`)`+0x51` is set; only in states Follow, `3CF925FC`, `D752CEF6`. `0x4C3F0` does the same
   for RotateX at `+0x10`, with byte `+0x50`, only in Follow and `D752CEF6`.
3. `0x4E390`, once a step in Follow. With s = yaw sensitivity (settings `+0x58`; pitch uses `+0x54`):

       base(s) = 0.3 + s x (1 + 0.67 s)
       yaw rate   = base x (0.5  + 3 x ramp)     ramp = held time x 2/3, at most 1 (reached after about 0.75 s: below)
       pitch rate = base x (0.25 + 3 x ramp)     ramp = held time x 4/3, at most 1 (0.75 s)
       yaw   -= yaw axis   x yaw rate   x dt
       pitch += pitch axis x pitch rate x dt

   in radians a second. The held time counts up while the axis is past 0.5, its square is past the
   limit (0.7 yaw, 0.5 pitch) and it has not changed sign; past 0.5 but under the limit it counts down
   twice as fast; else it is 0. For yaw the step is then added once more every time (`0x4E57A`), so yaw's
   time counts up at twice the rate and down only at the plain one.
4. `0x4E960` clamps pitch, wraps yaw to -pi..pi, writes both.
5. `SetCameraYawSensitivity`, `...PitchSensitivity`, `...YawInvert`, `...PitchInvert` are cases of
   `0x83A50`. That they fill settings `+0x58`, `+0x54`, `+0x51`, `+0x50` follows from the readers;
   the writers were not read.

### Following and placing (`0x4CF60`)

    target wanted = player position ([player+0x18] vtable +0) + offset (+0xD4)
    target        = spring towards it, one per axis (0x5BEB0)
    frame         = rotation(pitch about x, then yaw - 90 degrees about z)
    eye           = target - forward x (distance x collision fraction)
    lens+0x1C = target (look-at);  node+0x20 = eye;  each marks the node changed (0xE27D0)

The springs' stiffness and damping come from the state's Enter: 500 / 20 for Follow, 100 / 10 for most
others, 80 / 10 for `48C1B938` (table `0x25ABD0`).

### Collision

- `cam+0x1F0` holds spheres laid along the arm, built once by `0x7D440` from tuning `+0x484..+0x490`
  and the distance. `0x4D2EE` (`0x7D570`) places it each step with the eye's direction.
- `0x7D520` -> `0x129E40` asks the physics world for contacts and gives the distance from the target
  to the nearest. `0x4D1AA` clamps it to 0..distance and divides by the distance.
- `0x4C710` moves the fraction: in at 1.5 a second at most, out at 0.35 a second, never under 0.01. The
  target offset goes with it, from (0, 0, 1.2) at 0 to the full offset at 1.
- Below 0.3 Crypto is not drawn (`[player+0x14]` vtable `+0`, argument 0); between 0.3 and 0.5 he
  fades (vtable `+8`). **This is the game's own way of hiding him.** Phase 4 can use it.

### `camera.SetParam` names (`0x4CA10`)

| name | CRC | does |
|---|---|---|
| RotateZ, RotateX | `55FAB05D`, `5C788B33` | the stick, above |
| SetHeading | `737619E2` | yaw and wanted yaw = degrees |
| DefaultPitch | `2E569396` | tuning `+0x3D4`, and pitch now |
| DefaultCamDist | `C9BA5A20` | tuning `+0x3D8`: the distance |
| TargetOffset | `8CF40CDA` | tuning `+0x3BC..+0x3C4` |
| not named | `4D11B33F`, `DF0B7C25`, `375CC234` | tuning `+0x3DC`, `+0x3E4` (degrees); a switch at `[0x25AB78]` that nothing else reads |

DefaultPitch and DefaultCamDist were found by trying word pairs against the CRC, and fit the case's
work. The scripts on the disc read here do not call them.

## Saucer camera (`0x90560`)

Same message. Target = saucer position + height, on springs at `+0xD4`; distance spring `+0x11C` from a
collision query (`0x7D520`, volume at `+0x164`), at most `+0x84`; height from the angle `+0x88`; yaw is the
**saucer's own heading** (`0x81800`), so there is no camera yaw to turn: the right stick turns the
saucer (`player.Move`'s first number). The look-at point is the springs at `+0xD4`, the eye those at `+0x8C`.

## What this means for VR

- **Smooth turning:** set control `+0x0C`, or subtract from `cam+0xBC` **and** `+0xC0`. The axis
  is cleared after every step, so write it before each one. The ramp (up to
  7 times the starting rate in about 0.75 s) will feel bad in a headset: replace the rate, not the integration.
- **Snap turning:** in Follow add the step to `+0xBC` and `+0xC0` and clear `+0xC4`: the eye is worked
  out from the angle in the same step, so there is no swing. `SetHeading` does just that from Lua.
- **At display rate:** the camera moves only on game steps. A turn drawn between steps has to go into
  the head transform about the *target* point, then be handed to `+0xBC` at the next step.
- **Pitch:** hold the pitch axis at 0 for a level horizon; pitch then stays at its last value (the
  default is tuning `+0x3D4`). For a level view the head transform still has to undo that pitch.
- **Optional VR pitch limit:** `DAH_VR_PITCH_LIMIT=1` clamps only the on-foot Follow camera, with
  `DAH_VR_PITCH_MIN` / `DAH_VR_PITCH_MAX` in degrees (defaults -30 and +10). The input poll suppresses
  outward RY at a limit; a `0x4E960` wrapper clamps the final camera and control-block pitch after
  lock-on and stick updates. The option is off by default and does not change the camera pivot or the
  ordinary pad path. Shadow mode leaves the readable/lifted comparison path untouched.
- **Lock-on pulls the camera:** `0x4E6A0` turns yaw and pitch towards the target. The pull builds up
  over 0.1 s, is a quarter with the stick past 0.95, half while the ability is not locking, and is left
  out when the target jumps more than 22.5 degrees. That moves the view
  without the player asking, so it needs a comfort switch.
- **Collision** changes the distance at up to 1.5 of its length a second: another unasked-for movement.
- **First person (phase 4):** the smallest change is distance 0 at `0x4CF60`: eye = target. The target
  is the player's position plus the offset, on springs, so for a head camera skip the springs or call
  `0x4C310`. Eye and look-at must not be the same point: `0xE9920` and `0x111870` take the direction
  from their difference. Use the fade call above to hide him.
- `0x84F20` reads `cam+0xBC` to turn the body towards the camera in one movement state (`0x246654`).
  How the left stick is turned by the camera's yaw when walking was **not traced**; phase 4 needs it.
- `0x9D620` (a look direction for targeting) reads the *node's* eye and look-at, so changing yaw
  moves the aim too. Head turning added after `0xE9920` does not.

## Not checked

The state names beyond Initial and Follow; who writes the settings bytes; the walking
direction; the abilities' own cameras (`camera.Fixed`, mind reading); any value on a running game.
