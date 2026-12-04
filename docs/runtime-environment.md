# Runtime environment — terminals, screenshots, gdb

Procedures specific to this machine (Fedora/Bazzite, `kwin_wayland`, no
`screenshot-tools` backend). Moved out of `AGENTS.md` so the rulebook stays short.
Every one of these cost real time to learn.

## Running long commands (tmux / live terminal)

The live terminal pane is a **rendering**, not a source of truth. Scraping it has
already cost real information here: scrollback is limited, lines are re-wrapped,
and the Bazzite MOTD pushes actual output off the top.

The pattern, every time:

1. **Redirect to a file, then read the file.**
   `cmd > /var/tmp/dah-<what>.log 2>&1` and read it with `read`/`ctx_execute`.
   Never `capture-pane` to recover results, and never `cat` a log into the pane
   just to look at it.
2. **Wait on a sentinel, not on `exit`.** `wait_for.event="exit"` fires when the
   wrapper script exits, which is often within milliseconds of the launch and says
   nothing about the real work. End the command with a marker and match it:
   ```bash
   { cmake --build build -j"$(nproc)"; echo "DONE rc=$?"; } > /var/tmp/dah-build.log 2>&1
   ```
   then `wait_for.regex = "DONE rc="`.
3. **Never pipe live output through `head`/`tail`.** `tee f | head -60` kills the
   producer with SIGPIPE and the log looks mysteriously truncated. Write the whole
   thing, then read the slice you want from the file.
4. **Do not wrap in `timeout` and then poll.** If a run may exceed the budget,
   start it detached (`cmd > log 2>&1 &`), then poll the log from a *separate*
   call. A `timeout` wrapper whose watcher got aborted leaves the process running
   with nobody attached -- that is how a 280 s gdb run was reported on while still
   alive.
5. **Check the process is alive before describing it.** `pgrep -f <name>` first.
   "It finished" and "I gave up watching it" are different statements.
6. **No arbitrary `sleep` guesses.** If there is no sentinel to wait on, there is no
   reason the run should be in a live terminal at all -- run it in `bash` with a
   timeout and read the log.
7. **Repro scripts live in `tools/`, never in `/var/tmp`.** A procedure that only
   exists outside version control gets lost, and then someone re-derives it badly
   from scratch. `/var/tmp` is for *output* (logs, dumps, frames), not for the
   scripts that produce it. The canonical drivers are `tools/run_newgame.sh`
   (PRESS START then NEW GAME) and `tools/run_farm.sh` (LOAD GAME path to the
   Turnipseed Farm level load). Note they use **different key sequences** -- the
   farm script's timings will not start a new game.
8. **Trust `build.ninja`, not the build tree, for what is compiled.** CMake leaves
   objects and archives from earlier configurations behind, and they look live.
   `build/xboxrecomp/src/d3d/` held `d3d8_gl.c.o` and `libxbox_d3d8.a` from a
   config that no longer builds D3D8 at all -- `grep -c <file> build/build.ninja`
   returned **0** for both. A dead `GetDeviceCaps` stub in a dead object sent a
   whole investigation down the wrong path. To check what a binary actually
   contains: `grep -A3 "^build dah_recomp:" build/build.ninja` for the linked
   archives, and `grep -c <object> build/build.ninja` before believing an artifact
   is part of the build.

## Screenshots on this runtime

**Prefer the game's own screenshots (since 12-04).** The SDL3 back end writes PNGs
of the frame it is about to present, with or without a window and with no
display at all:

```bash
DAH_SHOT_DIR=/var/tmp/<dir> DAH_SHOT_AT=40,150,200   # seconds after start-up
DAH_SHOT_VA=0x80DBE000[:w:h:pitch]   # also save that guest surface, alpha kept
```

`tools/gpu_shots.sh` runs the farm path headless with these (`GPU_DRAW=0` for the
CPU rasteriser, `EXTRA_KEYS` for extra input, `WINDOW=1` for a desktop window).
F12 in the game window saves a shot to `screenshots/` (or `DAH_SHOT_DIR`).
Headless means `-u WAYLAND_DISPLAY -u DISPLAY RECOMP_HEADLESS=1
DAH_GPU_NOWIN=1`: SDL falls back to its `offscreen` driver, which still has
Vulkan, and scripted `DAH_KEYS` run on their own thread. Everything below is
the desktop route, still needed only for things outside the game's frame.

Frame rates: on the farm a desktop window scored ~7.3 flips/s against ~25.5
headless (12-04, `bench_farm.sh`'s unit; the compositor throttles a window nobody
is looking at), so benchmark headless -- `tools/bench_farm.sh` does. The log's
`[GPU] N fps` line is a different measure, about half the flips/s: never compare
it with a `bench_farm.sh` score.

The `capture_screenshot` tool **does not work in this session** -- it returns
`Could not determine a supported screenshot backend for this session Backend:
unknown`, because the agent shell has no `WAYLAND_DISPLAY` and no
`XDG_CURRENT_DESKTOP`. Do not conclude screenshots are impossible from that.

Compositor is `kwin_wayland` (KDE Plasma). `grim` is not installed, `wlr-randr`
fails ("compositor doesn't support wlr-output-management-unstable-v1"), and
ImageMagick's `import -window root` cannot open a display. What works:

```bash
env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 \
    spectacle -b -n -o /var/tmp/<dir>/shot.png
```

**The gotcha that makes this look broken: `spectacle -b` returns immediately and
writes the file asynchronously.** Exit code 0 means nothing yet, and an `ls` in the
same command sees no file and reads as a failure. Wait, then verify:

```bash
sleep 2; identify /var/tmp/<dir>/shot.png
```

The capture is the whole display (2560x1440) and the game window is a small part of
it, so crop before reading it if you need detail:
`convert shot.png -crop WxH+X+Y +repage game.png`.

For "is the game actually rendering", prefer the emulator's own dumps to a desktop
capture -- they show what the GPU wrote rather than what the compositor
composited: `DAH_GPU_DUMP=<path-prefix>` with `DAH_GPU_DUMP_EVERY=<n>` (and
`DAH_GPU_DUMP_TARGET`) write render targets as `.ppm`.

Note also that an agent shell may have **no display at all** (`DISPLAY` and
`WAYLAND_DISPLAY` both unset). The emulator then falls back to a dummy SDL driver
and still runs, but flip counts and anything visual are not comparable to a
windowed run. Check before drawing conclusions from frame counts.

## gdb specifics on this runtime

- **Always `set disable-randomization off`.** gdb turns ASLR off by default, which
  changes where the toolkit maps guest memory and produces crashes that do not
  happen in a normal run. Attaching with `gdb -p` is safe; `gdb --args run` is not.
- `record full` is far too slow to be useful here -- recording from the entry of a
  frequently-called function never reached the point of interest inside any
  sensible budget. Trace the emitted assembly statically instead; the recompiler's
  guest registers are `__thread` variables (`&g_eax - $fs_base == -0x601C4`), so a
  `mov %fs:(-0x601C8),%eax` in the disassembly is a read of guest `ecx`.
- Hardware watchpoints on guest memory work well: attach, then
  `watch *(unsigned int *)((char *)g_xbox_mem_offset + 0xADDR)`. Put a condition on
  it (`if *addr == 1`) rather than stopping on every write, and never on a hot
  register slot -- that one stalled a run to five kernel calls in 280 s.
- The recompiler uses SIGSEGV deliberately for MMIO emulation, hundreds per second.
  Any gdb session needs `handle SIGSEGV nostop noprint pass` or it stops
  constantly on emulation traffic rather than on the real fault.
