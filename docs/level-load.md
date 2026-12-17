# Level load: where the front end hands the farm over, and what it hands

Issue 044 (epic 043, "the farm from the disc"). Measured 2026-12-17 on
`tools/routes/farm_jetpack_steer.txt` (LOAD GAME, hangar, navicom, Turnipseed Farm)
with gdb and `DAH_LUA_TRACE`. Every claim below names the run that showed it; the
window is that route through the farm's first physics step (route loop ~2170).

## The entry is three Lua calls

The front end decides the level in its own script,
`shell/main/gui/input/gui_input_navicom.lua` (lines 53-73), when a site is picked on
the navicom:

```lua
driver.Load(format("blocks\\sites\\%s", currentSite))   -- "blocks\sites\farm"
driver.WarmAssetHeap(nextMission .. "_entry" .. "_xbox") -- "t1_entry_xbox"
progress.AddStr("mission.forcelaunch", nextMission)      -- "t1"
```

and the loading screen switches when the load is ready,
`shell/main/gui/input/gui_input_loading.lua:93`:

```lua
elseif this.currentState == this.STATE_WAITFORSWITCH and driver.ReadyToSwitch() then
  driver.Switch()
```

(With the progress key `debug.transitionloading` set, it loads `blocks\system\transitn`
first and that block's `transition_loadingstate.lua` loads the destination; not taken on
this route.)

## What those calls do in C

`driver.*` is one Lua C function, `0xDDC10`, dispatching on the CRC of the method name
(`Load` = `0xCCB3995F`) to `0xDCF20`. The block manager is static at `0x0025B1D0`:

| | |
|---|---|
| `[mgr+0x4A28]` | the current block (here the shell, `0x0025EFF4`) |
| `[mgr+0x4A2C]` | the pending block: for the farm the static object `0x0025E3F0`, vtable `0x00233BC4` |
| `0x0025B220` | the file object the stream thread opens through (vtable `0x0023402C`, path at `+8`) |

- `driver.Load(path)`: `0xDCF20 -> 0xDB0F0 -> 0xDBF40 -> 0x19E780 -> 0xD52A0` copies
  the path into the pending block at `+0x50C` (and `+0x750`).
- `driver.WarmAssetHeap(group)`: `0xDCF20 -> 0xDC680 -> 0xD52A0`, into `+0x4D8`.
- `driver.Switch()` reaches the block manager as message `0x1AE7CEFD` with parameter
  `0x9F05E66F`; the game object's handler `0x5A3C0` passes it to the manager's
  `0xDAEC0`, which starts the pending block (`0xDCC10`). The farm's `farm.dir` is
  then opened on the stream thread (`0xDD5B0 -> 0xDA030 -> 0xB200C`, NtCreateFile),
  the path having been copied into `0x0025B220` by `0xDEC80` under `0xDBF70`.

Main-thread chain at the copy: `0xD75E0 -> 0xD9420 -> 0x6B790 -> 0xDB610 -> 0xDAC90 ->
0xD9480 -> 0xDAA30 -> 0x5A3C0 -> 0xDAEC0 -> 0xDBF70 -> 0xDF0B0 -> 0xDEF90 -> 0xDEC80`.

## What the farm inherits from the front end

The scripts reach the engine only through bindings (`docs/lua-api.md`), so the front
end's effect on what outlives it is: the bindings it calls that the farm does not call
again, plus the progress store. From the Lua trace (`A` lines, added for this), every
state-setting binding called before the farm's group switch (frame 2198) and not after:

| binding | outlives the switch? |
|---|---|
| `driver.Load`, `driver.WarmAssetHeap` | they are the hand-over |
| `driver.LoadAudioBlock`, `driver.StartLoadResidentAudio`, `sound.LoadBank` | the resident audio block (`blocks\audio\E`): boot, issue 045 |
| `sound.SetVolumeModifierCategory`, `movie.SetVolume` | audio settings: kept, presentation only |
| `graphics.ClearColorBuffer`, `graphics.DisableBackBuffer` | presentation |
| `game.SetSimulateRealTime(true)` (`shell/main/ignition.lua:76`) | **no.** It writes `[[0x286768]+0x303D]`; that object is per block (`0x823BDBF0` before the switch, `0x82D1FB60` in the farm) and the farm's reads 0 |
| `world.StartNodeAnim`, the hangar's objects and cameras | no: the shell's world is unloaded |

`world.Load` and `world.SetGravity(0, 0, -9.81)` are called again by the farm itself
(`world.Load("terrain")` at its switch), so they are not inherited.

### The progress store at the switch

Dumped at the message above (`[0x249AE4]`; layout in `docs/lua-api.md`; each array's
header is `{?, count, capacity, data}`): **57 keys, 6 F32, 0 S32, 1 Str**, every entry
flagged "saved".

| source | entries |
|---|---|
| the save (`UDATA/54510026/<slot>/004-00n.bin`, the saved form from byte 32) | 7 keys: `farm`, `farm.mission.t1`, `rank.scout.alpha`, `awareness.nolowlimit`, `weapon.cortex`, `ability.jetpack`, `profile.active` |
| front-end scripts | 6 F32 `settings.sound.*` / `settings.display.screenX/Y` (frame 1542); ~49 keys `stats.*`, `statistic.*`, `unlockable.*`, `site_farm`, `probe_farm` (frame 1699); `site.entered`, `site.active` and Str `mission.forcelaunch = "t1"` (frame 1945, navicom) |

The trace's script attribution is the last Lua function the engine entered, not
necessarily the caller; the frames are exact.

## The split (epic 043): holds, with one correction

The front end hands the farm **a block path, a warm group and the progress store**.
Everything else it sets either dies with the shell block or is boot/audio state. The
correction: the progress store is not just "the save's profile". About 50 of its 64
entries are written by front-end scripts, so until the front end is ported (050) the
page must be given the **recorded store at the switch** (the game's own state,
replayed), not the save file alone.

## Probing notes

- gdb launching the game needs `set disable-randomization off`: with ASLR off the fixed
  guest mappings collide (`WARNING: contiguous window at 0x80000000 ... failed`).
- gdb's `$_regex` anchors at the start: use `".*farm\\.dir"`.
- Breakpoints with Python `stop()` on `0xDAEC0` (every engine message) slow the game
  to a crawl; inferior calls (`dah_route_loop()`) from a stop handler hang it.
- `analysis/icall_sites.dump` is written at `atexit`; the route runs of 2026-12-17 did
  not rewrite it (last written 2026-12-07). Why was not checked: issue 046.
