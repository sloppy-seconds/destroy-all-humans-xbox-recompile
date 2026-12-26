<div align="center">

# Destroy All Humans! (2005): Static Recompilation for Linux

<img src="assets/sloppy-seconds-logo-1200.jpg" alt="Sloppy Seconds logo" width="480">

**A work-in-progress native port of the original Xbox release, built with
[xboxrecomp](https://github.com/sp00nznet/xboxrecomp). It runs on Linux today;
a Windows build runs under Wine, and macOS is in progress.**

![Platform](https://img.shields.io/badge/platform-Linux%20x86--64-FCC624?style=flat-square)
![Target](https://img.shields.io/badge/target-Original%20Xbox-107C10?style=flat-square)
![Renderer](https://img.shields.io/badge/renderer-SDL3%20GPU%20(Vulkan)-A41E22?style=flat-square)
![Frame rate](https://img.shields.io/badge/accuracy%20target-30%20FPS-734F96?style=flat-square)
![Development](https://img.shields.io/badge/development-AI--assisted-8A2BE2?style=flat-square)
![License](https://img.shields.io/badge/license-MIT-blue?style=flat-square)

[Status](#status) · [Building](#building-from-source) · [Running](#running) ·
[Known issues](#known-issues) · [How it works](#how-it-works) · [Roadmap](#roadmap)

</div>

This project translates the original Xbox executable of *Destroy All Humans!*
(Pandemic Studios / THQ, 2005) into C, function by function, and compiles that into
a native 64-bit program. The xboxrecomp runtime stands in for the Xbox: its kernel,
memory map, NV2A GPU, MCPX audio processor and controllers. On top of that, this
project adds a Linux host: an SDL3 window, a Vulkan renderer for the NV2A
command stream, audio, input, and the tools to check all of it against the real
game running in [xemu](https://xemu.app).

The game's own code is not reimplemented. It runs as the translated original, so
its behaviour is the original's. The long-term goal goes further: a readable C
version of every game routine, each one proven to behave exactly like the
translation it replaces (see [Readable C](#readable-c)).

The repository does **not** contain the game or any of its data. You need your own
copy of the original Xbox release.

> [!NOTE]
> **This is an AI-assisted project.** Much of the code, tooling, analysis and
> documentation here was written with Claude Code (Anthropic), under human direction
> and review. Claims are backed by measurements, not by the AI's say-so; how that
> works, and who is responsible for what is committed:
> [AI-assisted development](#ai-assisted-development).

> [!IMPORTANT]
> This is active reverse-engineering work, not a finished PC release. There are no
> player downloads yet. Builds from source are for development and testing.

## Contents

- [Status](#status)
- [Features](#features)
- [Requirements](#requirements)
- [Game files](#game-files)
- [Saves](#saves)
- [Building from source](#building-from-source)
- [Running](#running)
- [Controls](#controls)
- [Known issues](#known-issues)
- [How it works](#how-it-works)
- [Readable C](#readable-c)
- [Accuracy and validation](#accuracy-and-validation)
- [Project layout](#project-layout)
- [Roadmap](#roadmap)
- [AI-assisted development](#ai-assisted-development)
- [Legal](#legal)
- [Credits](#credits)

## Status

| Area | Current state |
|---|---|
| Linux x86-64 | Development build (tested on Fedora 45 / Bazzite, KDE, NVIDIA) |
| macOS (Apple Silicon), Windows | Planned: [`docs/release-builds-plan.md`](docs/release-builds-plan.md), [`docs/macos-build-plan.md`](docs/macos-build-plan.md) |
| Meta Quest | Two Android apps, flat and VR. Played in VR on a Quest 2 (2026-12-24); a 3S is not tried yet: [`docs/quest.md`](docs/quest.md) |
| Boot and front end | Boots through the legal screens and boot movies to the title screen and menus; NEW GAME and LOAD GAME work |
| Gameplay | Turnipseed Farm, the first mission, is playable on foot. Later missions haven't been validated |
| Graphics | SDL3 GPU (Vulkan) back end: register combiners, vertex programs on the GPU, fog, stencil shadows, render-target effects (bloom, smoke) and the gamma ramp. At the frames checked, the farm's colours match xemu. A CPU rasteriser remains as a fallback |
| Frame rate | Paced to the game's own 30 fps on the farm, with flips held to the vblank as on the console |
| Audio | MCPX APU emulation (from xemu) through SDL3; the crackle is fixed |
| Movies | The boot movies play through the game's own (translated) Bink decoder |
| Input | Keyboard. Controllers go through SDL but are untested |
| Readable C | 224 of 12,676 routines rewritten as readable C and shadow-verified on real gameplay ([details](#readable-c)) |

The project is validated scene by scene against the retail game in xemu.
"Matches" in this table means checked at specific frames on a scripted route, not
across the whole game.

## Features

- A native x86-64 Linux executable from statically translated Xbox code: no emulator
  core, no interpreter, no JIT.
- An SDL3 GPU renderer that consumes the game's own NV2A pushbuffer: the game drives
  the GPU exactly as it did on the Xbox, and the back end translates the commands.
- Self-contained builds: SDL3 and glslang are built from pinned sources and linked
  statically. The binary needs only the system C and C++ libraries.
- Scripted input routes (`tools/routes/`) timed by the game's frame counter. The same
  route drives this build and xemu, for frame-by-frame comparison.
- Headless runs with in-game screenshots, coverage of every routine the run calls, and
  a watchdog that dumps guest state.
- A **shadow harness** that runs each readable-C routine side by side with the
  translated original on every call, and reports any difference.

## Requirements

### Building (Linux)

- CMake 3.20+, Ninja, and GCC or Clang (C11 and C++17; C23 `#embed` for the optional
  intro video).
- Headers for SDL's Linux back ends: X11, Wayland, xkbcommon, PipeWire, PulseAudio,
  ALSA. On Fedora Atomic / Bazzite these come from Homebrew; see
  [`DECOMP_LOG.md` § Build environment](DECOMP_LOG.md).
- Internet access on first configure: SDL3 and glslang are downloaded as pinned,
  hash-checked tarballs.
- Optional: ffmpeg (converts the intro video at build time).
- For the analysis tools: Python 3 in `.venv` with `capstone`.

### Running

- Linux x86-64 with a Vulkan driver.
- Your own copy of the original Xbox *Destroy All Humans!* (2005).

## Game files

Give the game your disc in any of these forms:

- a **disc image**: `.iso` or `.xiso`, trimmed or a full dump. It's checked, then
  read in place: nothing is copied or extracted;
- the **extracted disc folder**: `default.xbe`, `blocks/`, `movies/`;
- the path of **`default.xbe`** in that folder.

Pass it with `--game-disc <path>`; the choice is remembered. Without it, the game looks
beside the program (a folder with `default.xbe` in it, or a single `.iso`), then in
`game_files/` in the working directory, which is the development layout. If it finds
nothing, it asks: a window offers to choose the disc image or the folder.

Only the **NTSC release** works (title 0x54510026, version 1). The translated code is
that exact executable, so the game checks it and explains a mismatch, such as another
region, another revision or a damaged copy, instead of crashing.

Never commit game data, disc images or extracted files (`game_files/` is gitignored).

## Saves

Saves go in the per-user data folder:

| OS | folder |
|---|---|
| Linux | `~/.local/share/SloppySeconds/DestroyAllHumans/saves/` |
| macOS | `~/Library/Application Support/SloppySeconds/DestroyAllHumans/saves/` |
| Windows | `%APPDATA%\SloppySeconds\DestroyAllHumans\saves\` |

`--save-dir <path>` picks another folder. For **portable mode**, put an empty
`portable.txt` beside the program: saves and settings then live in that folder. Saves from builds before 2026-12-06 (in `~/.local/share/xboxrecomp/`) are
copied over on the first run.

## Building from source

```bash
git clone --recurse-submodules <this repository>
cd my_xbox_game
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build build -j"$(nproc)"
```

The translated game code is in `src/recomp/gen/` and is tracked, so building doesn't
need the analysis pipeline. Regenerating it from the XBE (Ghidra, the toolkit's lifter,
the name merge) is described in [`DECOMP_LOG.md`](DECOMP_LOG.md) and
[`docs/pipeline-reference.md`](docs/pipeline-reference.md).

`-DDAH_BUNDLED_DEPS=OFF` links installed shared SDL3 and glslang instead of the
bundled static ones.

### Meta Quest / VR

[`docs/quest.md`](docs/quest.md) has the step-by-step VR build, install, disc-copy,
and controls instructions. The [`android-vr` GitHub Actions workflow](.github/workflows/android-vr.yml)
builds the VR debug APK on pushes to `main` that change Android/build inputs, and on
manual dispatch; download the `dah-vr-debug` artifact from the workflow run. Local
container build commands are in [`android/README.md`](android/README.md).

## Running

```bash
tools/play.sh
```

This runs `build/dah_recomp` from the repository root, with the GPU renderer, the
window and frame pacing on. `build/dah_recomp --help` lists the arguments
(`--game-disc`, `--save-dir`). Useful variations:

| command | what it does |
|---|---|
| `KEY='0x0D:120:12000:5' tools/play.sh` | presses Enter five times over ~48 s: through PRESS START to NEW GAME |
| `tools/run_farm.sh` | LOAD GAME, then Turnipseed Farm |
| `tools/bench_farm.sh` | reaches the farm and reports frame rate and crashes |
| `tools/verify_readable.sh <dir> <secs>` | headless farm route with the shadow harness and screenshots |

**Graphics settings: press `F1` in the game window.** The menu sets internal
resolution, MSAA, anisotropic and trilinear filtering, FXAA, sharpening, detail
distance and widescreen. Choices are saved to `settings.ini` in the data folder (next
to `saves/`). Filtering, post-processing and detail distance change immediately;
resolution, MSAA and widescreen take effect at the next start. A variable on the
command line (`DAH_GPU_RES_SCALE=4 tools/play.sh`) wins over the saved choice, and
`ENHANCE=0 tools/play.sh` shows the console's own picture.

Diagnostics and environment switches are documented in [`docs/`](docs/), starting from
the index in [`AGENTS.md`](AGENTS.md).

## Controls

Keyboard, from the toolkit's mapping:

| Xbox controller | Key |
|---|---|
| Left stick (move) | `W` `A` `S` `D` (or keypad `8` `4` `2` `6`) |
| Right stick (camera) | `I` `J` `K` `L` |
| A / B / X / Y | `Z` / `X` / `C` / `V` |
| White / Black | `Q` / `E` |
| Left / right trigger | `1` / `3` |
| D-pad / menus | Arrow keys |
| START / BACK | `Enter` / `Backspace` |
| Left / right stick click | `Shift` / `Ctrl` |

Window keys: `F1` graphics menu (arrows to choose and change, `D` defaults, `F1` or
`Esc` to close; the game keeps running and gets no keys while it is open), `F12`
screenshot to `screenshots/`.

From `third_party/xboxrecomp/src/input/keyboard.c`. This is a development mapping,
not a designed keyboard-and-mouse scheme.

## Known issues

- Only the farm has been played through in any depth; later missions, the saucer and
  the full campaign haven't been validated.
- Long sessions need more stability testing. A crash after 400+ seconds was under
  investigation when the pushbuffer fixes landed, and hasn't been re-measured since.
- An intermittent freeze during the boot movies has been seen on the GPU path. Its
  cause is not known yet ([`docs/rasterizer-paths.md`](docs/rasterizer-paths.md)).
- Under Wayland on GNOME the window has no title bar (libdecor is off in the bundled
  SDL). KDE is unaffected.
- Controllers are untested.

## How it works

1. **Analysis**: Ghidra (with the ghidra-xbe loader and XbSymbolDatabase) finds the
   functions in the retail XBE and names the linked XDK and C runtime code.
2. **Translation**: the toolkit's lifter turns every x86 function into C over a model
   of the CPU: guest registers, an x87 stack with the console's rounding, SSE
   registers, and guest memory addressed through one offset. The output is
   `src/recomp/gen/`. `tools/verify_lift.sh` re-lifts to scratch and fails on any
   unmarked hand edit.
3. **Runtime**: the toolkit implements the Xbox kernel's 371 exports and models the
   hardware the game talks to directly: the NV2A's registers and pushbuffer, the MCPX
   APU, AC'97, USB and the EEPROM.
4. **Host**: this project's `src/` connects that to Linux: the SDL3 window and Vulkan
   renderer (`dah_gpu_sdl3.c`, `dah_gpu_draw.c`), crash handling and profiling
   (`main.c`), game-specific overrides (`recomp_manual.c`), scripted routes and coverage.

Fixes go where the cause is: a toolkit defect is fixed in the toolkit, on its own
branch, so it can go upstream (`upstream/patches/`). Game-specific behaviour stays in
this repository.

## Readable C

The translation is faithful but unreadable: register globals, `MEM32(esp + 8)`, one
x87 stack slot at a time. The second goal of the project is a readable C version of
every game routine, with real types, names and structure, **proven** equal to the
translation rather than reviewed as equal.

Every readable routine is registered with a **shadow harness**
(`src/readable/registry.c`). In shadow mode, each call runs the readable version,
snapshots everything it wrote, restores the state, runs the translated original, and
compares: return values, callee-saved registers, the stack pointer, the x87 result and
stack depth, every declared memory range, and the caller's argument area. A negative
control (`DAH_READABLE_BREAK`) corrupts every result, to prove the comparison sees each
routine's outputs.

Progress, 2026-12-06: **224 routines** readable and verified. A 300-second farm run
compared **201 million calls with 0 mismatches**. The game also plays with the readable
versions switched on in place of the originals. The work plan, procedure and
per-routine checklists are in [`docs/routines/`](docs/routines/README.md); the history
is in [`docs/readable-c-plan.md`](docs/readable-c-plan.md).

## Accuracy and validation

The reference is the retail game, not our expectations of it:

1. Run the same scripted route here and in an isolated xemu
   (`tools/xemu_lab.py`).
2. Compare frames, and guest memory where needed, at the same frame counts.
3. Find the earliest divergence and fix its cause, in the runtime or the host.
4. Repeat the route, and record the observation window with every result: a clean
   run means "0 failures **over N seconds**".

Rules that came out of this, such as treating every tool warning as blocking, or
bounding guest memory writes by an external fact and never by values read from the
state under test, are collected in [`AGENTS.md`](AGENTS.md). The investigations
behind them are in [`docs/`](docs/) and [`DECOMP_LOG.md`](DECOMP_LOG.md).

## Project layout

```text
src/                     host: window, renderer, crash handling, overrides
  recomp/gen/            translated game code (generated; not covered by the MIT licence)
  readable/              readable C routines and the shadow harness
third_party/xboxrecomp/  toolkit and runtime (submodule; fixes on branches)
third_party/pl_mpeg/     MPEG-1 decoder for the intro video
cmake/                   bundled static dependencies
assets/                  the Sloppy Seconds logo and intro video
tools/                   run, route, benchmark, verification and analysis tools
scripts/                 Ghidra scripts and Linux adaptations of the pipeline
analysis/                Ghidra name maps
docs/                    investigations, plans and references
upstream/                patches prepared for the toolkit upstream
game_files/              your game data (gitignored)
```

## Roadmap

- Validate the rest of the campaign, mission by mission, against xemu.
- Long-session stability: re-measure the 400 s+ crash rate on the current build.
- Self-contained release builds for Linux, Windows and macOS (Apple Silicon) that need
  only the OS, a GPU driver and your disc ([plan](docs/release-builds-plan.md)).
- Controller testing and a proper keyboard-and-mouse scheme.
- Keep converting routines to readable C, bottom-up, each one shadow-verified.
- Performance headroom: the frame currently costs more host CPU than it should.

## AI-assisted development

This project is **AI-assisted**. Claude Code (Anthropic) is used under human direction
to analyse the retail executable, write and review code, build the verification tools,
investigate bugs and keep the documentation.

AI output is not treated as proof of accuracy. A behavioural claim needs evidence:
the retail executable, a controlled xemu comparison, a reproducible run with its
observation window, or the shadow harness. The documents keep wrong turns on record:
retracted theories stay in the logs, marked as retracted, with the measurement that
disproved them. The maintainer is responsible for everything committed.

## Legal

This is an unofficial community project. It is not affiliated with or endorsed by
THQ Nordic, Pandemic Studios, Black Forest Games, Microsoft, or the owners of the
*Destroy All Humans!* intellectual property.

The project's own code is under the [MIT licence](LICENSE). That licence does **not**
cover the translated game code in `src/recomp/gen/`, which derives from the retail
executable and belongs to its copyright holders, or the third-party components, which
keep their own licences. Details: [`NOTICE.md`](NOTICE.md).

No game data is distributed here. Contributors must not submit executables, disc
images, movies, audio, textures, extracted files or anything else they have no right to
distribute.

### For rights holders

If you own rights in *Destroy All Humans!* or in anything else in this repository,
and you believe something here infringes them, please
[open a GitHub issue](../../issues/new?labels=rights-holder&title=Rights+holder+contact)
and tell us what it is. We take this seriously and will work with you to resolve it:
removing or changing the material, rewriting the repository's history if it comes to
that, or whatever other remedy fits. You don't need to send a formal notice first.

Issues are public. If you'd rather talk privately, open an issue that says only that,
with a way to reach you, and we'll follow up off GitHub.

## Credits

- Pandemic Studios: the original game.
- sp00nznet and the xboxrecomp contributors: the static recompilation toolkit and
  runtime.
- The xemu contributors: Xbox emulation, the APU and NV2A work the runtime builds on,
  and the reference every result here is checked against.
- The Ghidra, ghidra-xbe and XbSymbolDatabase projects: the analysis this starts from.
- The SDL, glslang and pl_mpeg authors.
- The Xbox reverse-engineering community, for the documentation it has built up over
  twenty years.
