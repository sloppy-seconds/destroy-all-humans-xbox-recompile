# VR plan: the game on a Meta Quest 3S

Goal: a standalone Quest 3S app that shows the game in stereo 3D with head tracking.
Third person first; first person is an option at the end. Written 2026-12-23.

**Status (2026-12-25): the VR app has been played on a Quest 2, on the farm, at close to the game's
own 30 pictures a second.** That run and what it took are under "On a Quest 2" below. A 3S has not been tried. "Read"
means read in the disassembly; "expected" means it still has to be shown.

Issues: 059 (stereo on the PC), 060 (Android, flat), 061 (OpenXR), 062 (first person),
063 (the routines to rewrite first), 064 (controls).

## Decisions

- **Third person first.** The player sits behind Crypto and looks around. The game's camera
  still follows Crypto; the head moves relative to it.
- **The disc is never in the APK.** The app ships our code only, as every other release does
  (`docs/release-builds-plan.md`). See "The player's disc" below.
- **Every VR change is a switch, off = today's output** (`docs/graphics-improvement-plan.md`,
  ground rule 1), so the comparison with the console keeps working.
- **The game stays at its fixed 30 steps a second.** Running it faster speeds the game up.
- Whether the translated code may be handed out at all is issue 028's question, not this plan's.

## How a frame gets its camera (read)

`cam` is the object at `[0x250E60]`, `queue` the one at `[0x251D6C]`. Vectors are rows.

| step | routine | what it does |
|---|---|---|
| 1 | `0x113750` | a camera's message handler; one message makes its node the current one, `cam+0xEC` |
| 2 | `0xE9650` | draws the world: begin frame, scene (`0xF6420`), hooks at `cam+0x278`, end frame |
| 3 | `0xE0A40` | begin frame: calls `0xE9920`, then builds the **projection** at `cam+0x10` (its x scale is negative: view x points left) |
| 4 | `0xE9920` | from the current camera node: the **view** matrix `cam+0x50`, its inverse `+0x90`, near/far `+0x108/+0x10C`, half-width and half-height at depth 1 `+0x100/+0x104`, the frustum's corners `+0x114` and side planes `+0x18C` |
| 5 | `0xDFED0` (verified) | tests a sphere against those near/far limits and planes |
| 6 | `0xEFF80`, `0xECA70`, `0xE86F0`, ... | each drawable multiplies its world-view matrix by `cam+0x10` (`0xD64A0`, verified) and stores the 64-byte result in the queue's array at `queue+0x58` |
| 7 | `0xEAAE0` | runs the queue. For each item whose matrix index changed it uploads that matrix to vertex constants `0x24..0x27` |
| 8 | `0xEA0D0` | runs the queue's command words: viewport, render targets, the sun-flare visibility test (which uploads a matrix to `0x24` too) |

## Why stereo should be one matrix

Every matrix in step 7 is (world x view) x P, with P the one projection at `cam+0x10`. For an eye
whose view differs from the camera's by E and whose projection is P_eye:

    M_eye = M x C,    C = inverse(P) x E x P_eye

C is the same for every item drawn with the main camera. So the second eye should need no
change to the code that builds matrices: run the queue once per eye, multiplying by that
eye's C at the upload. It also gives head tracking between game steps: keep the last queue
and run it again with a new E.

To be shown, not assumed:

- [x] Every world item takes its position from `0x24..0x27`: 18 of the 20 vertex programs captured on
      the farm. The other two are given pixels already (HUD, the glow's blur).
- [x] Which items must not get C: found by the matrix itself. A batch belongs to the main camera when
      the columns of `0x24..0x27` fit its projection; the 3D windows have another one. Full-screen
      passes, and batches whose texture stage 0 is a render target, stay where they are. Only stage 0
      counts: the game leaves a target bound on later stages all the time.
- [ ] Lighting, fog and reflections use other constants computed for one eye. Nothing wrong was seen
      on the farm; not looked at anywhere else.
- [x] What the readable C of the drawables says (2026-12-24, `src/readable/draw.c`): the meshes, ground,
      plants, shadow volumes, strips and the sky all take their matrix from `cam+0x10`, so C fits them.
      Exceptions and things to look at:
  - `0xE9090` (sprites) is given screen positions: C must not touch it.
  - `0xF1B00` (particles) builds its quads on the CPU in view space, then uses the projection alone. C
    still puts them at the right depth; both eyes see them facing the point between.
  - `0xAD520`, `0xADB70`, `0xAD420` and `0xAB6E0` (streaks, stalks, insects) put world corners in the
    loose quad buffer `[0x270904]`, whose drawing is not read yet: check these in stereo.
  - `0xE7150` (sky) uses the view's turn without its position. C adds the eye's offset, so the sky gets a
    depth of its own size. Not checked whether that shows.
  - `0xE8FF0` and `0xE0C00` must run once a picture: a second `0xE8FF0` overwrites vertices still in use.
- [x] Nothing has to be kept: each batch is drawn for both eyes at once. So the head's pose is the one
      of the game's frame, and the runtime turns the last pair for the pictures in between.

## The hard parts

1. **Speed on the headset decided the project** (measured since: "On a Quest 2"). An early profile on the
   PC had the thread that decodes the GPU commands at about 95% of a core
   (`docs/gpu-vertex-shaders-plan.md`); vertex programs have since moved to the GPU. Measure on the
   Quest before building anything past phase 2. Running the second eye by replaying
   decoded batches in our back end, rather than running the queue twice, would avoid decoding twice.
2. **Things missing at the edges.** Widening the planes in `0xE9920` is not enough: `0xF6420` picks
   map cells from the frustum's corners (`+0x114`) and a triangle on the map (`+0x174`), and
   `0xDFED0` also cuts at the near depth. `src/dah_vr_view.c` makes all of them from the head's
   view. The level of detail (`0xE2C90`, `0xF34D0`) uses the scale `+0x280`, which is left alone;
   `0xE5150` updates it only within 200 units.
   The box test (`0xDF0E0`) takes the half width and half height to be the same on both sides, so the
   view given to the scene pass must be symmetrical and hold both eyes; detail is chosen once for it.
3. **30 steps, 72 or more pictures.** The head must be sampled for every picture. Moving things
   still step at 30; turning by the stick will judder unless we do it in the head transform.
4. **The interface.** Drawn for a 640x480 screen. Put it on a panel in front of the player.
5. **Cutscenes, movies and camera cuts.** Show them on the same kind of panel at first: a camera
   the player does not control is the usual cause of sickness.
6. **Scale.** The farm's script sets gravity to 9.81 down: one unit is a metre.

## The player's disc

The disc is 2.2 GB of someone else's work. It stays out of the APK, the repository and any
download. The player copies their own disc image (or extracted folder) to the headset once.
Already done for the PC and reusable: reading an image in place without unpacking it, and
checking that it is this game (`docs/release-builds-plan.md`, "Game and save locations").

- [x] **First run**: no disc found -> a page in the headset says what to copy and where, with a
      "choose file" button (Android's own file picker, so the app needs no wide storage permission).
- [ ] **By cable**: the image goes in the app's own storage folder or in Downloads. Find out on
      the device which of the two the headset shows to a PC over USB; newer Android versions hide
      `Android/data` from other apps. `adb push` works for developers either way.
- [x] The picker returns an open file, not a path: `xbox_disc_mount_fd`, on the PC `--game-disc-fd`.
- [x] On Android only a disc image, not an extracted folder.
- [x] Remember the choice, and re-check it at start.
- [ ] Saves go in the app's private storage, with export and import: uninstalling deletes them.
- Not used: Android expansion files (OBB). They are for a publisher's own data.

## Controls

What the game reads (its own binding table in the disc's scripts, and `docs/lua-api.md` § Input):

| Xbox pad | on foot | with the target lock held | elsewhere |
|---|---|---|---|
| left stick | move | move | menus; saucer: move |
| right stick | camera | flick to the next target | saucer: left/right turns it, up/down nothing |
| right stick click | camera behind Crypto | | |
| left trigger | target lock | held | |
| right trigger | fire | fire | saucer: fire |
| A | jump, held: jetpack; start a mission, talk, or board the saucer where offered | read mind | menus: accept; saucer: land, start a mission |
| B | | second ability; holding an object: move it away | menus: back |
| X | next weapon | hypnotise; holding an object: pull it in | saucer: next weapon |
| Y | nothing | psychokinesis; holding an object: throw | |
| START, BACK | pause; BACK answers a waiting message | the same | menus: START accepts or closes, BACK goes back |
| d-pad | nothing | only while hypnotising: left/right choose the thought | menus, the same as the left stick |
| Black, White | nothing | nothing | only cheat codes, in two menus with the left trigger held |
| left stick click | nothing | | |

A pair of Touch controllers has two sticks with clicks, two triggers, two grips, A B X Y and one
menu button. The other system button belongs to the headset. Missing against the pad: BACK, the
d-pad, Black and White. First layout, third person:

| Touch | gives |
|---|---|
| sticks, stick clicks (right), triggers, A B X Y | the same as on the pad |
| menu button | START |
| left stick click | BACK (the game does not use this click) |
| left grip held + left stick | d-pad: the thought while hypnotising, and cheat codes |
| left grip held + X, Y | White, Black (cheat codes) |
| right grip + A, B (second layout) | X, Y, so the left thumb can stay on the stick |
| both grips | recentre |

- [x] One more input source that fills the same Xbox pad state as the SDL gamepad (`src/dah_vr_input.c`,
      `DAH_VR_INPUT=1`, on by itself with `DAH_XR=1`). `DAH_VR_TOUCH=<file>` plays a script of
      controller states. Rebinding: through the headset's own settings.
- [x] No extra dead zone: the game applies its own (0.25). It counts a trigger as pressed past half.
- [x] The jump and the mind reading are both A. The lock must reach the game at least one poll before
      A; in the same poll the game reads A first and jumps.
- [ ] Vibration: the speeds the game sets reach the headset side. Not felt on a device. A PC pad does
      not rumble today: the game's call never reaches SDL.
- [x] The left stick alone drives the menus: the game sends the same events for it as for the d-pad.
      Outside menus the d-pad does one thing, choosing the thought while hypnotising, so the grip
      shift is needed in play and not only for cheats.
- [ ] Button prompts on screen show Xbox buttons. A B X Y match by name but not by place: X and Y
      are under the left thumb. Lock + X or Y and the left stick need the same thumb, so you cannot
      walk while pulling an object in: `DAH_VR_LAYOUT=2` puts X and Y on right grip + A, B.
- [ ] Turning: smooth is the stick as it is. Snap cannot be a pad input, because the game builds up a
      turning speed; it is written to the on-foot camera's yaw (`DAH_VR_TURN=snap`,
      `DAH_VR_SNAP_DEG`). Saucer: smooth only. `DAH_VR_TILT=0` stops the stick tilting the camera.
      Which is comfortable: try on the headset. The optional `DAH_VR_PITCH_LIMIT=1` limits the
      on-foot Follow camera's pitch without moving its pivot; see `vr-camera.md`.
- [ ] A Bluetooth gamepad works too; phase 2 needs only that.
- Pointing with a hand (aim, lock, throw) changes how the game picks targets: phase 4, after the
  lock-on code is understood, and as an option.

## Results, 2026-12-23/24

All on the PC, on the farm, with the pictures read back from the GPU. The headset was Monado's
simulated one (its compositor shows nothing), or `DAH_VR_HEAD`, a head held still.

| what | how it was checked | result |
|---|---|---|
| the eye arithmetic | `DAH_STEREO=0 DAH_VR_CHECK=1`: the right half untouched, 8 pictures to loop 5000 | at most 0.02% of the values differ, by at most 13 of 255 |
| seeing beside and below the game's own view | head turned 80 degrees; 20 degrees and 60 down | no holes |
| the whole game in an OpenXR session | 130 s from the title to the farm | 71.9 frames a second at 72 Hz; panel for menus, eyes in the level |
| the session code alone | 300 s, 21,600 frames; start and stop 20 times | every frame showed the layers asked for |
| Touch controllers as a pad | 1,319 checks; a script of controller states reaches the farm | same loops and place as the pad route |
| gathered drawing (`DAH_GPU_GATHER`) | left eye the old way, right eye gathered, one picture | at most 0.005% differ; about 350 draws a submit |
| CPU time a frame on the farm route, two eyes | main + drawing thread, 33.3 ms frames, three runs at a time | drawing 21.3 ms the old way, 14.1 ms gathered (one eye: 17.1 and 12.3) |
| pause in the wait for the GPU (`DAH_VIS_SPIN=1`: as before) | same, all threads | 47.4 ms before, 21.1 ms after; 18.2 ms with two eyes; frame rate and hold times unchanged |
| game held while the app is in the background | `DAH_PAUSE_TEST=70,20` on the PC | goes on with its normal time step; the game caps a step at 0.1 s |
| the same, for real | Android emulator, title screen, Home for 30 s | 192% CPU, 10% after Home, 191% on return, still drawing |
| headset build with both | Monado, farm route | 72 frames a second, 19.6 ms of CPU a game frame (49.6 before) |
| the flat Android app | an emulator that translates arm64, about 2 frames a second | save loaded, farm reached |
| the headset Android app | same emulator, no OpenXR there | starts, finds no runtime, goes flat |

**Still not checked:** comfort over a long session, scale to the eye, vibration, the saucer and the
jetpack in VR, first person, and anything on a 3S.

### On a Quest 2, 2026-12-24

The headset there was to test with: Adreno 650, 1440x1584 an eye, 72 Hz, so slower than the 3S this plan names.
"Pairs" are new pictures for both eyes; the game makes 30 a second at most.

| what | how it was checked | result |
|---|---|---|
| the first build | the user, playing | 3 to 5 pictures a second in the game, 15 to 24 in menus and films; it crashed after 4.5 minutes |
| after the changes below | the farm from a copy of the PC's saves, standing still | 28 pairs a second (6 before), the head followed at 71 (37 before) |
| MSAA 4 instead of 2 | same | about 49 ms a picture for the graphics chip instead of 11.7; the head at 18 at worst. Not usable |
| a stronger mip bias (`DAH_GPU_MIP_BIAS=1.0`) | same, twice | no figure: the headset lay still, lost tracking and put its own message up |
| pauses of 1/4 to 1 s | the log of a 12 minute session | about 200 s of 11.5 minutes in the game |
| the same with shaders made ahead | the user, playing | "good"; the log was lost, so no figure |

What made the difference, largest first:

- **The table of readable routines was searched from the top on every indirect call:** 79% of the main thread. Now a hash.
- **Settings meant for a PC.** The display's height chose 4x and MSAA 4, 90 ms a picture. A headset starts at 2x,
  MSAA 2, anisotropic 4 and no sharpening (`k_mobile`, `src/dah_settings.c`); a saved setting still wins.
- **Textures were checked for change one byte at a time** (16% of the drawing thread), and **a depth buffer nobody read was cleared** (7%).
- `-mcpu=cortex-a77`, and the runtime is asked for its highest steady clocks.

The other faults:

- **The crash** was inside the driver, while waiting for earlier drawing. `src/dah_gpu_gather.c` submitted without the lock that OpenXR
  needs on the queue. With it, one session of 12 minutes ended without the crash, which had come after 2.5 to
  4.5 minutes in all three runs before. Likely fixed; one session is not proof.
- **The pauses:** every new colour of a fade or a flash was a new shader and pipeline, made inside a frame. Colours are shader
  parameters now, and what a run makes is kept in `gpu-shaders.bin` and made again on a thread at the next start
  (`src/dah_gpu_warm.c`). The file holds shaders translated from the game: never ship one. An effect seen for the
  first time can still hitch.
- **Shimmer in the distance:** alpha to coverage for leaves, fences and gravel, and a mip bias of 0.5. The user still sees some. Next to
  try, with the head moving: `DAH_GPU_MIP_BIAS=1.0`.

In the flat app the Touch controllers are a pointer, not a gamepad; a Bluetooth gamepad was not tried.
What of this is worth having on the PC: issue 066.

The renderer used to give every batch its own command buffer, render pass and submit. On a tiled GPU
that is a load and a store of the whole picture for each of hundreds of batches, so gathering them was
needed for the flat game on the Quest as much as for stereo.

Scale: 1 unit = 1 metre rests on the gravity of 9.81 the farm sets, and fits the 0.5 above his feet
at which the targeting code takes Crypto's middle (`docs/targeting-plan.md`). Not measured on a model.

Switches: top of `src/dah_vr_view.c` (view), `src/dah_vr_input.h` (controllers), `src/dah_xr.h` (session).
The build for a headset: `-DDAH_BUNDLED_DEPS=ON -DDAH_SDL3_XR=ON`, then run with `DAH_XR=1`.

## Phases

### 1. Stereo on the PC, no headset (issue 059)

Side by side in one window. The cheapest test of the riskiest idea.

- [x] `DAH_STEREO=<units between the eyes>[,<depth where they agree>]`, off by default. In our back
      end, constants `0x24..0x27` are multiplied by C for the main camera's items.
- [x] A check that does not depend on looks: with E and P_eye set to the camera's own, the
      picture equals the normal one.
- [x] What uses C and what does not, and why ("Why stereo should be one matrix"). The end-of-run
      statistics count them.
- [x] Widen the view and show that objects at the edge stay.
- [ ] Frame time from `tools/bench_farm.sh`, before and after.

### 2. The flat game on the Quest (issue 060)

- [x] Android NDK build (`tools/android/apk.sh`, `android/README.md`). The arm64 work is done on Linux (`docs/macos-build-plan.md` phase 0).
      Expected trouble: signals and memory mapping in the toolkit's POSIX layer.
- [x] SDL3's Android project and Vulkan: in an emulator the flat app loads a save and reaches the farm.
- [ ] A Bluetooth gamepad and audible sound: not tried. The Touch controllers are only a pointer in
      the flat app (Quest 2).
- [x] The disc, as above.
- [ ] **Measure**: the farm route for 300 s, time per frame on each thread, temperature. The user played on
      a Quest 2 and it is a go; the 300 s figures by thread were not kept.

### 3. OpenXR (issue 061)

- [x] SDL's OpenXR support is in no release yet (2026-12-23): it is on the way to 3.6.0 and in the
      preview 3.5.2, which `-DDAH_SDL3_XR=ON` takes. Off, the game keeps 3.4.22. One version for both
      when 3.6.0 is out.
- [x] A session, one image per eye, head pose -> E, the runtime's own projection -> P_eye.
- [x] Pictures at the headset's rate: the last pair again, with the pose it was drawn for, which the
      runtime turns. Not done: drawing again for each new pose, and depth for the runtime.
- [x] Menus, movies and scenes with a camera of their own on a panel (`DAH_VR_SCENES=3d`: around the
      player). The HUD stands on a virtual screen in the world. Recentre with both grips.
- [ ] Pause the game when the headset comes off: today it goes on, flat, in the window.
- [x] The Touch controllers (issue 064, "Controls" above).

### 4. First person, optional (issue 062)

- [x] The camera at the point the game's camera circles, Crypto not drawn (`DAH_VR_FIRST_PERSON=1`).
      On foot only. The point is on springs: see how that feels.
- [ ] Aiming: the lock-on (`src/readable/lockon.c`) scores targets around the camera's direction.
      Decide whether head, hand or stick aims.
- [ ] Jetpack, saucer and mind reading each move the camera: a comfort setting for each.

## Routines to rewrite first (issue 063)

Stereo can start without any of these: the hooks sit in our back end. Readable C makes them
safe to **change**, and says what the fields mean. Order: what VR has to modify, then what
it has to understand. Calls a frame are from `farm_jetpack` coverage, 9,289 frames. "Waits for"
lists callees with no verified readable C.

| # | routine | bytes | calls a frame | why | waits for |
|---|---|---|---|---|---|
| 1 | `0xE9920` view set-up | 1200 | 1 | position, field of view, culling planes: the routine VR changes most | nothing |
| 2 | `0xE0A40` begin frame | 357 | 1 | builds the projection | `0xE9920`, `0xE8FF0`; D3D calls |
| 3 | `0x1A02D0`, `0x1A0160` interface 3D window, begin and end | 896, 269 | 8 | must be left out of stereo. `0x1A0160` is written, not yet verified | `0x19FE80` |
| 4 | `0x19FE80` window rectangle in pixels | 210 | 4 | needed by 3 | nothing |
| 5 | `0x113750`, `0x1133E0`, `0x1138E0` current camera | 386, 100, 61 | 6 | who sets the camera, and when it cuts | each other |
| 6 | `0xE03F0`, `0xE0300` viewport | 202, 99 | 10, 5 | viewport constants 1 and 2 | D3D calls |
| 7 | `0xE9650` draw the world | 85 | 1 | the frame's order; where a second pass would go | `0xF6420` |
| 8 | `0xEAAE0`, `0xEA0D0`, `0xEBB40` queue | 4034, 1513, 377 | 370, 120, 1 | uploads every matrix | 6, `0xE9E80`, `0xE6610`, others; many D3D calls |
| 9 | `0xEFF80`, `0xECA70`, `0xEF570`, `0xEFAD0`, `0xE86F0` main drawables | 1284, 592, 799, 617, 1239 | 107, 61, 53, 20, 34 | confirm that all positions go through `cam+0x10` | `0xEF3B0`, `0xF7C90`, `0x19FDD0`, `0xE8290` |
| 10 | `0xE2C90`, `0xE5150`, `0xF33B0` level of detail | 412, 199, 42 | 231, 1, 143 | detail by distance from the camera | `0xF30E0`, `0xF31F0`, `0xF2A40`, `0x139AF0` |
| 11 | `0xF6420`, `0xDF0E0` scene and lights | 2489, 3565 | 1, 205 | what is drawn, shadow passes | `0xF2680`, `0xF2A40` |

`0x139AF0` (float to integer) is called by many of these and is not ported: worth doing early.
Rows 1, 4 and 5 are ready now and make a first batch. Rows 2, 6 and 8 call Direct3D: settle how
such a routine is checked before starting them.

The third-person camera is the object with vtable `0x2298B0`; how it follows, turns and is held off
walls is in `docs/vr-camera.md`.

## Sources

- Quest 3S: 1832x1920 per eye, 72/90/120 Hz, Snapdragon XR2 Gen 2, 8 GB
  (https://www.meta.com/quest/compare/, https://developers.meta.com/horizon/resources/compare-devices/)
- Touch controller inputs: https://docs.unity3d.com/Packages/com.unity.xr.openxr@1.17/manual/features/oculustouchcontrollerprofile.html
- SDL and OpenXR: https://wiki.libsdl.org/SDL3/README-xr, https://wiki.libsdl.org/SDL3/SDL_CreateGPUXRSession
