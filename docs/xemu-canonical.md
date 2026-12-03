# Canonical reference screens (xemu playthrough)

Ground truth for what each screen of the Destroy All Humans boot/menu/hanger
sequence is supposed to look like. Before this existed, "the graphics look wrong"
kept getting argued from memory, and several claims turned out to be misread
thumbnails. Every rendering claim should be checked against these frames.

## Source

`~/Videos/Screencasts/Screencast_20261201_062921.webm` — 130 s, xemu 0.8.136,
1274x982 window. **The video is not in this repo**; these frames are the extract
that matters. If the video is ever deleted, the frames here survive.

Frames were taken at 2 fps and one per screen was chosen by eye, at native
resolution, because the small text (legal block, save-slot names) is exactly what
has to be legible to be useful.

## The canonical sequence

`docs/evidence/xemu-canonical/`, in order. The number in each filename is the
screen's approximate second in the video.

| file | ~sec | screen | notes |
|---|---|---|---|
| `01-legal-disclaimer.png` | 18 | copyright text block | © 2005 THQ / Pandemic Studios |
| `02-thq-logo-spinning.png` | 21 | THQ logo mid-rotation | **not** an Xbox boot logo — see corrections |
| `03-thq-logo.png` | 26 | THQ logo settled | |
| `04-pandemicolor.png` | 35 | FILMED IN PANDEMICOLOR | types in letter by letter |
| `05-pandemic-logo.png` | 38 | PANDEMIC gas-mask card | |
| `06-title-press-start.png` | 42 | title screen | saucer + Earth + PRESS START |
| `07-new-game-load-game.png` | 60 | NEW GAME / LOAD GAME panel | appears over the title screen |
| `08-select-game.png` | 62 | SELECT GAME save slots | reference has 1 save + 2 EMPTY |
| `09-load-successful.png` | 63 | LOAD SUCCESSFUL panel | |
| `10-hanger-menu.png` | 66 | hanger menu | ARCHIVES / **HANGAR** / OPTIONS / POX'S LAB, Select A / Exit Game B |
| `11-destination-select.png` | 68 | destination select | TURNIPSEED FARM / DESTINATION EARTH!, NEW!, INVADE! / BACK |
| `12-saucer-cinematic.png` | 77 | mission cinematic | camera pushes into the saucer cockpit |
| `13-destination-earth-card.png` | 83 | static mission card | "DESTINATION EARTH!" comic card |
| `14-moon-cinematic.png` | 86 | moon / clouds | |
| `15-blue-moon-billboard.png` | 90 | Blue Moon drive-in billboard | |
| `16-farm-approach.png` | 96 | farm exterior | still opening cutscene, not gameplay |

Everything from `12` onward is the mission-start cutscene. Actual gameplay is not
in this video.

## Corrections recorded while deriving this

These were all asserted wrongly at first and then checked. Recorded so nobody
re-derives them from a squinted thumbnail:

1. **There is no Xbox boot logo.** The frame at ~21 s that looks like one is the
   THQ logo mid-spin.
2. **The hanger menu text and the hanger room only coexist for about half a
   second.** The menu fades in over a dark room, the room lights up, then the
   text fades out before the destination select appears. A frame picked at the
   wrong half-second shows the room with no menu and looks like a missing-menu
   bug. `10-hanger-menu.png` is the frame where both are present.
3. **The destination-select title types in letter by letter** ("TURNIPSEED FARM /
   D" → "DESTINATIO" → "DESTINATION EARTH!"). A partially typed title is normal,
   not a text-rendering bug.
4. **"The hanger" is two screens** — the menu (`10`) and the destination select
   (`11`). Bug reports that say "the hanger" need to say which one.

## Our side, and the leak this exposed

`docs/evidence/hanger-earth-leak/` — four frames from a single run of our
emulator, captured at ~1 frame/sec:

| file | what it shows |
|---|---|
| `ours-select-game.png` | SELECT GAME. Slots 1 and 2 both hold Cryptosporidium-1, slot 3 EMPTY |
| `ours-hanger-menu-clean.png` | hanger menu rendering correctly |
| `ours-hanger-menu-earth-leak.png` | same screen, title-screen Earth bleeding up from the bottom |
| `ours-hanger-menu-earth-leak-later.png` | still leaking, camera has shifted |

Two things came out of this:

- **Our run does take the LOAD GAME path**, matching the reference. The earlier
  assumption that we go via NEW GAME was wrong.
- **The Earth leak is not run-to-run nondeterminism.** Clean and leaked frames
  come from the *same run*, seconds apart. It appears partway through the hanger
  menu and persists. Any experiment that compares whole runs against each other
  cannot see this; the capture has to be time-resolved.

## Regenerating

```
tools/refwalk.sh [video] [fps] [outdir]     # labelled contact sheets of the video
tools/menuwalk.sh [secs] [key-schedule] [outdir]   # our game, ~1 frame/sec, contact sheets
```

`menuwalk.sh` dumps the emulator's own framebuffer via `RECOMP_FB_DUMP` +
`RECOMP_FB_DUMP_FLIPS`, not the desktop, so it is immune to window overlap and to
`spectacle`'s asynchronous write. It subsamples to ~1/sec and builds labelled
contact sheets, which is what makes it possible to read "where is the game right
now" and then decide what input to send next instead of blind-scripting buttons.

Scene boundaries in the video can be found objectively with:

```
ffmpeg -i <video> -vf "select='gt(scene,0.12)',showinfo" -f null - 2>&1 \
  | grep -oE 'pts_time:[0-9.]+'
```

Cuts at 20/22, 36, 44, 60, 77, 84, 104, 110, 123, 126 s. Fades do not register as
cuts, so scene detection alone is not sufficient — it bounds the regions, and the
frames still have to be looked at.
