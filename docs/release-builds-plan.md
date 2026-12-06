# Release builds: Linux, Windows, macOS with nothing to install

Goal: one download per platform that runs on a clean machine. The player needs
only:

- the operating system,
- a GPU driver (Vulkan on Linux and Windows, Metal on macOS, which is built in),
- **their own copy of the game disc**.

No SDL, no runtime installer, no Homebrew, no Visual C++ redistributable, nothing
from this repo's `game_files/`.

Written 2026-12-06. The macOS details are in `docs/macos-build-plan.md`; this file
covers what all three platforms share, then Linux and Windows.

## What "no dependencies" allows at run time

| platform | allowed (always there) | must be inside our binary |
|---|---|---|
| Linux | glibc (oldest supported version: see below), the desktop's X11/Wayland, PipeWire/PulseAudio/ALSA and the Vulkan loader, all loaded by SDL with dlopen only if present | SDL3, glslang, libstdc++, libgcc |
| Windows | `kernel32`, `user32`, `ucrtbase` (part of Windows 10+), the GPU driver's Vulkan/D3D12 | SDL3, glslang, the C/C++ runtime (static), pthreads (static) |
| macOS | libSystem, libc++, the system frameworks (Cocoa, Metal, AudioToolbox ...) | SDL3, glslang, SPIRV-Cross |

## Shared work

### Done
- [x] **SDL3 and glslang bundled and linked statically** (`cmake/dah_bundled_deps.cmake`,
      `DAH_BUNDLED_DEPS=ON`): pinned, hash-checked tarballs. OpenSSL is dropped with a
      shim (the toolkit links it but never calls it). Verified 2026-12-06: the farm
      route at 300 s, 0 mismatches over 224 readable routines, and the same frame at
      loop 6000 as the shared build. `ldd` lists only libc, libm, libstdc++, libgcc_s.

### To do
- [x] **Finding the game and the saves** (`src/dah_paths.c`, 2026-12-06). Design and
      what was tested are in [Game and save locations](#game-and-save-locations) below.
- [x] **Read the disc image in place** (2026-12-06): the toolkit's file layer serves
      D:\ from the image (`third_party/xboxrecomp/src/kernel/kernel_disc.c`), nothing
      is extracted. POSIX backend only: the Win32 half of `kernel_file.c` needs the
      same hooks for the Windows release. See [Disc images](#game-and-save-locations).
- [x] **A dialog when no game is found** (2026-12-06), for players who double-click
      the program. It runs on the main thread before the game starts, as the intro
      does, so it didn't need the window restructure.
- [ ] **Other paths that still depend on the working directory**: the ICALL feedback
      dump (`RECOMP_ICALL_FEEDBACK_PATH`, a dev-only definition) and logs.
- [ ] **Release configuration**: `CMAKE_BUILD_TYPE=Release` for the shipped binary
      (the dev build is `-O0 -g` on purpose). Drop the dev-only definitions
      (`RECOMP_ABI_CHECK`, `RECOMP_ICALL_FEEDBACK`) or make them run-time options.
      `-ffp-contract=off` stays on in every configuration (see the macOS plan, phase 0).
- [ ] **Licence notices** in the download: SDL3 (zlib), glslang (BSD-3/Apache-2.0),
      SPIRV-Cross (Apache-2.0, macOS), pl_mpeg (MIT), the toolkit, and the toolkit's
      xemu-derived APU/NV2A code (LGPL-2.1+). LGPL with static linking means letting
      users relink: ship the object files or link those parts dynamically. Decide
      before the first release.
- [ ] **"Clean machine" check per platform**: run the release download on a machine
      or VM with no developer tools and nothing installed, with only a disc image,
      on the farm route, and compare the screenshot.

### A question that isn't technical
The binary contains the game's own code, translated to C and compiled. "Requires
the original disc" covers the assets, but not that. Other static-recompilation
projects handle this in different ways, from shipping the translated code to
having the player build it from their own disc. Decide which model this project
follows before anything is published.

## Game and save locations

Implemented in `src/dah_paths.c`; `dah_recomp --help` prints the summary.

**The game** can be a disc image (`.iso`/`.xiso`, trimmed or full dump), the extracted
disc folder (`default.xbe`, `blocks/`, `movies/`), or the path of `default.xbe`
(standing for its folder). The XBE alone isn't enough: it's 2.5 MB of code, and the
game's data is the 2.2 GB beside it. It's found in this order:

1. `--game-disc <path>` (or `DAH_GAME_DISC`). Remembered in `settings.ini`.
2. The path remembered from an earlier run.
3. Beside the binary (`SDL_GetBasePath()`, not the working directory): a folder
   holding `default.xbe` (the binary's own, `game_files/` or `game/`), or exactly one
   `.iso`/`.xiso`. Several images is an error that names `--game-disc`.
4. `game_files/` in the working directory: the development layout.

If nothing is found, the error lists every place it looked, in a message box and on stderr.

**The XBE check**: SHA-1 `0d560a63c543c7b484fc596fe56956b21b293189` (title 0x54510026,
NTSC, regions 0x3, version 1). The recompiled code *is* that executable's machine code,
so no other region or revision can run. A refused file is explained: another version of
this game, a modified or damaged copy, a different game, or not an XBE at all. For a disc
image, the check happens before anything is extracted. `DAH_ALLOW_ANY_XBE=1` skips it,
for development only.

**Disc images are read in place**, by the toolkit's file layer
(`third_party/xboxrecomp/src/kernel/kernel_disc.c`, hooked into the POSIX half of
`kernel_file.c`):

- `xbox_disc_mount(image)` finds the game partition by its volume descriptor at the
  known offsets (0 for a trimmed `.xiso`; 0x18300000, 0x0FD90000, 0x02080000 for full
  XGD1/2/3 dumps) and reads the whole XDVDFS directory tree into a table (91 entries
  for this disc). Names that aren't plain (`.`, `..`, separators) are refused.
- The image's own path is the game dir given to `xbox_path_init`. It names a regular
  file, so nothing real can exist under it, and every translated path under it means
  the disc. Lookups ignore case, as the console does.
- An XDVDFS file is one contiguous run of sectors, so an open disc file is a fresh
  read-only descriptor of the image plus the file's offset and size: reads stop at the
  file's end, and positions, sizes and directory listings are the file's. File times
  are the image's modification time; attributes are the ones the disc records.
- Anything that would write (write access, create, overwrite, delete) is refused with
  the status the folder backend gives for the same case, and a stderr line, as a real
  drive refuses it.
- The XBE is read out of the image, checked, and handed to the loader
  (`dah_paths_take_xbe`), so what runs is what was checked.

**When nothing is found** and someone is there to ask (not `RECOMP_HEADLESS` or
`DAH_GPU_NOWIN`), a message box lists where it looked and offers "Choose disc image...",
"Choose folder..." or "Quit". The choice goes through the same checks as
`--game-disc`; a refused one is explained and the box comes back. A good choice is
remembered. On Linux, SDL's dialog uses the desktop portal (D-Bus) or zenity; with
neither, the plain error message is shown instead.

**The saves** (the toolkit's emulated hard disk):

1. `--save-dir <path>` (or `DAH_SAVE_DIR`).
2. Portable mode: a `portable.txt` beside the binary puts saves (`saves/`) and settings
   there.
3. Otherwise the per-user data folder, `SDL_GetPrefPath("SloppySeconds",
   "DestroyAllHumans")`: `~/.local/share/SloppySeconds/DestroyAllHumans/` on Linux,
   `~/Library/Application Support/SloppySeconds/DestroyAllHumans/` on macOS,
   `%APPDATA%\SloppySeconds\DestroyAllHumans\` on Windows. Saves in `saves/`,
   `settings.ini` beside them.

Saves made earlier went to the toolkit's generic `~/.local/share/xboxrecomp/`, shared by
every xboxrecomp game. The first run with the default location copies this title's
folders (`UDATA/54510026`, `TDATA/54510026`) across and leaves the originals in place.
An explicit `--save-dir` gets no copy.

**Tested 2026-12-06.**

Reading the image in place (the real USA disc image, a trimmed xiso):
- the farm route (LOAD GAME) ran **300 s** straight from the image (`/var/tmp/dah-disc1`):
  0 mismatches over the 224 readable routines, 0 `Warning:` lines, no write refused on the
  disc. The loop-6000 frame is the usual farm scene.
- every read the game made matches the earlier run from the extracted folder
  (`/var/tmp/dah-paths1`): the same offsets, lengths, statuses and first bytes, in the
  same order. The only extras are the save menu re-reading its two saves' metadata a
  few more times, which is timing, and the last read the timeout cut short.
- screenshots aren't bit-reproducible between runs (three earlier folder runs give
  three different loop-6000 hashes), so the frame was compared by eye.

The dialog: driven by a stand-in `zenity` that answers from a queue (offscreen video, no
display connection, `SDL_FILE_DIALOG_DRIVER=zenity`), from a folder with no game in it:
- "Choose disc image...", cancel, "Quit": exit 1, nothing remembered;
- a file that isn't a disc image: explained, then "That was not the game"; "Choose
  folder..." with `game_files/`: boots, the folder is remembered;
- "Choose disc image..." with the USA image: boots from the image, remembered;
- no file dialog available: the plain "Could not find the game" message, exit 1;
- `RECOMP_HEADLESS=1`: no dialog, the message on stderr, exit 1.

Also re-run on the new reader: the same image laid out as a full dump (game partition
at 0x18300000) mounts and boots (40 s, 321 reads, none refused). From the first version,
on code that didn't change: the XBE refusals (another Xbox build of the game, an XBE
with one byte changed), the search beside the binary launched from `/` (one image, two
images refused, portable mode), and copying the old saves.

## Linux

The current binary is built on Fedora 45 (glibc 2.44, GCC 16), so it only runs on
distros at least that new. A release is built on an older base.

- [ ] **Build container**: the Steam Runtime 3 "sniper" SDK (Debian 11, glibc 2.31),
      or an equally old Debian/Ubuntu image. It has a static libstdc++, so
      `-static-libstdc++ -static-libgcc` takes effect (`dah_bundled_deps.cmake` checks
      for it already).
- [ ] **SDL back-end headers** in that container: X11, Wayland, xkbcommon, PipeWire,
      PulseAudio, ALSA, **and libdecor** (off in today's dev build; turn it on for
      releases, or GNOME windows get no title bar).
- [ ] **Verify** with `ldd`: only `libc`, `libm`, `libpthread`/`libdl` (folded into
      libc on newer glibc) and the dynamic loader. `objdump -T` shows no
      `GLIBC_2.3x` symbol versions newer than the base.
- [ ] **Package**: a `.tar.gz` with the binary, the licences and a README. An
      AppImage or Flatpak is optional; the binary is already self-contained.
- [ ] **Test** on at least one other distro, with the Steam Deck (SteamOS) as the
      obvious one.

## Windows

The toolkit is Windows-first (its own D3D11 renderer, MSVC), but our renderer is
the SDL3 GPU back end, and our own files (`main.c`, `dah_gpu_sdl3.c`,
`dah_gpu_draw.c`, `recomp_manual.c`, `src/readable/registry.c`) use POSIX:
pthreads, `mmap`, signals. `main.c` keeps the template's `_WIN32` branches (the
vectored exception handler), but nobody has built them since.

- [ ] **Toolchain: MinGW-w64 (llvm-mingw), cross-compiled from Linux.** It keeps the
      GCC/Clang extensions our code and the generated code use (`__thread`, GNU C,
      C23 `#embed`), and links everything statically (`-static`: the C runtime,
      libc++, winpthreads), so the output is one `.exe` with no DLLs. MSVC is the
      alternative, at the cost of porting every GNU extension.
- [ ] **POSIX in our files**: threads through winpthreads (static) or SDL's thread
      API, `mmap` through the toolkit's memory layer, and the crash handler through
      the template's vectored-exception branch in `main.c`. The toolkit's own Windows
      path (`CreateFileMapping`/`MapViewOfFileEx`, VEH, the x86-64 trap decoder) is
      its primary platform and needs no work.
- [ ] **Disc images in the Win32 file backend**: `kernel_disc.c` is hooked into the
      POSIX half of `kernel_file.c` only. The Win32 half needs the same hooks
      (NtCreateFile, NtReadFile, the information classes, directory listing), keyed
      by HANDLE, with `ReadFile` at an offset in place of `pread`.
- [ ] **GPU**: SDL3's GPU API on Windows prefers D3D12, which takes DXIL, not SPIR-V.
      First step: ask for the Vulkan driver (`SDL_HINT_GPU_DRIVER=vulkan`), which
      keeps today's SPIR-V path unchanged; current NVIDIA, AMD and Intel drivers ship
      Vulkan. Later, for machines without it: SPIR-V to HLSL (SPIRV-Cross) to DXIL
      (DXC). That's the same translation step as the macOS Metal work, aimed at a
      different language.
- [ ] **Smoke test under Wine** on this machine. Wine passes Vulkan through
      (`winevulkan`), so a headless route run can catch a broken build before anyone
      touches real Windows. Real Windows (or a VM with GPU passthrough) is the
      release check.
- [ ] **Package**: a `.zip` with the `.exe`, the licences and a README. Unsigned
      `.exe`s trip SmartScreen ("unknown publisher"); code signing is optional and
      costs money.

## Suggested order

1. **Shared**: disc reading and per-user paths (done on Linux; the Win32 file backend
   still needs the disc hooks).
2. **Linux release**: closest to what exists, and only needs a container.
3. **Windows** through llvm-mingw: built and smoke-tested from this machine under
   Wine.
4. **macOS** (`docs/macos-build-plan.md`): phase 0 here, the rest needs Apple
   Silicon hardware.

The Metal (macOS) and D3D12 (Windows) back ends share one piece: translating our
SPIR-V. Doing that once, behind one function, serves both.
