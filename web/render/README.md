# web/render

A three.js viewer (three 0.187.0, pinned) for what `web/assets` decodes: a level's
textured terrain, instance sets (fences, ground cover) and its objects where the game
places them (trees, rocks, vehicles assembled from their parts, characters and
animals playing their clips), its meshes and terrain pieces one at a time, its textures. `?cam=ex,ey,ez,
tx,ty,tz` sets the camera in game coordinates, `?t=` freezes the animation clock,
`?clip=` offsets which clip each skin plays (and ignores a capture). A skin plays the
clip the game was seen playing on it, or on its kind, when the dev server serves
`captures/<group>.clips.json` from the disc folder (`web/assets/tools/clips-from-trace.ts`);
otherwise one of its clips. `?match=<shot>` renders from the game's camera for a
screenshot in `captures/<group>/` (`web/assets/tools/camera-from-capture.ts`), with the
game's frame over the view (a slider, from 0: the viewer only) or beside it; the panel folds to its title line (remembered). Objects in a layer show while their
layer's switch is on. With `?engine=1` the level's mission runs in the headless
engine (`web/headless`, on the wasm Lua VM, from the extracted scripts the dev server
lists at `/disc-scripts`), and the layers it starts turn the switches on. The keyboard is pad 1, with the
recompiled game's layout (`src/pad.ts`): WASD left stick, IJKL right stick, Z X C V
A B X Y, Q/E White/Black, 1/3 the triggers, arrows the d-pad, Enter START,
Backspace BACK. A controller works too, together with the keyboard (the browser's
Gamepad API, "standard" layout: Menu START, View BACK, LB Black, RB White, as the
recompiled game maps them). Browsers hide a controller until one of its buttons is
pressed with the page open, so press one after loading. The panel shows what the
engine reads and which controller it found.

On foot, the nearest targetable thing in front of the player has a thin ring on it
(grey); hold LT (key 1) to lock on (blue), and press A (key Z) while locked to read
its mind (red, with a line from the player's head): the target type's thought plays
from the disc's audio, its line shows in a box (the disc's string table), and the
mission's scripts see the read, as in the game
(`src/lock.ts`, choosing in `web/headless/src/targeting.ts`). The ring, the line and
the box are our own drawing. No lock or read while a popup or a loading screen has the pad.

When `captures/<group>/player.json` is served (`web/assets/tools/player-from-trace.ts`),
a stand-in player starts where the game's player stood on entering the level, with a
follow camera at the game camera's offset and pitch (`src/player.ts`). It walks with
the left stick as the engine reads it; the right stick turns and tilts the camera; the
engine's `player.GetPos` answers its position. It is a stand-in: a plain marker, not
the game's model; a fixed speed over the terrain height, no collision; a simple camera
rig. "follow the stand-in player" in the panel switches back to the free camera. The
engine's GUI display tree is drawn over the view at the game's 640x480 (`src/hud.ts`):
images from the level's materials, text from its fonts, at the positions and sizes the
scripts give. The native HUD classes (radar, weapon, bars) and the 3D read-outs are not
drawn: "outline the objects it does not draw" shows their boxes. Without the engine:
the layers a capture saw the game start (`captures/<group>/layers.json`,
`web/assets/tools/layers-from-trace.ts`), else all. Reads the player's own disc; holds
no game data.

```
npm install
DAH_DISC=../../game_files npm run dev     # serves the disc at /disc/ for the page
npm run dev                               # or pick the folder in the page
```

**Movies.** The disc's Bink movies (`movies/*.bik`) play over the page from the
panel's "movie" list: decoded in a worker by [unbikit](https://github.com/blennies/unbikit)
(pure TypeScript, MIT or Apache-2.0), YUV to RGB in WebGL2 (BT.601, studio range), sound
through Web Audio and used as the clock. Any key, click or pad button skips.
`npm test` checks the decoder against FFmpeg on the disc's movies (skipped without
them or without `ffmpeg`).

Not shown yet: game objects (buildings, trees, fences, actors: where the engine places
them is not decoded), skinned characters. See `docs/formats/assets.md`.

`jetpack.html?session=<name>` plays a recorded jetpack session
(`/session/<name>/jetpack.json`, made by `web/headless/tools/jetpack-session.ts` from a
`DAH_READABLE_LEAFLOG` recording) through the ported jetpack cluster
(`web/headless/src/jetpackMovement.ts`): its state, supply, thrust band and the clips it
starts, on the recording's own clock. Every value the cluster did not compute comes from
the recording.
