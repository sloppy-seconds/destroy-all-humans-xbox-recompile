# Notice: what the MIT licence covers

The [MIT licence](LICENSE) covers the work written for this project: the host
integration and runtime glue in `src/` (except `src/recomp/gen/`, below), the
readable C in `src/readable/`, the tools in `tools/` and `scripts/`, the build files,
the documentation in `docs/`, and the Sloppy Seconds logo and intro video in
`assets/`, which are the project author's own work.

## Not covered

- **`src/recomp/gen/`, the translated game code.** These files are a mechanical
  translation of the retail *Destroy All Humans!* Xbox executable into C. The game's
  code belongs to its copyright holders. This project claims no rights in it and
  grants none.
- **Game data.** No game data is in this repository, and none may be added: no
  executables, disc images, movies, audio, textures or extracted files. Players
  supply their own copy of the original Xbox release (`game_files/` is gitignored).
- **Third-party components**, which keep their own licences:

| component | where | licence |
|---|---|---|
| xboxrecomp (static recompilation toolkit and runtime) | `third_party/xboxrecomp` (submodule) | MIT, except the files below |
| xemu-derived MCPX APU sources and NV2A register definitions | `third_party/xboxrecomp/src/apu/apu_core.c`, `apu_dsp.c`, `apu_vp.c` and their headers; `src/nv2a/nv2a_regs.h` | LGPL-2.1-or-later (text in `third_party/xboxrecomp/LICENSES/`) |
| pl_mpeg (MPEG-1 decoder for the intro video) | `third_party/pl_mpeg/pl_mpeg.h` | MIT |
| SDL3 (downloaded at build time, linked statically) | `cmake/dah_bundled_deps.cmake` | zlib |
| glslang (downloaded at build time, linked statically) | `cmake/dah_bundled_deps.cmake` | BSD-3-Clause / Apache-2.0 |

A binary that includes the LGPL files must ship with the LGPL text and the source of
those files, and must let users relink it with a modified copy of that code. The
planned way to meet this is a separate shared library for the audio processor; see
`docs/release-builds-plan.md`.

## Names and trademarks

*Destroy All Humans!* and its names, characters and artwork belong to their
respective owners. This is an unofficial project, not affiliated with or endorsed by
them. Names for the game's own functions and structures were inferred during reverse
engineering; none is an original developer symbol. Names of linked library functions
(the XDK, the C runtime) come from signature matching by analysis tools.
