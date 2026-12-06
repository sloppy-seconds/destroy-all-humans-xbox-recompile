# macOS (Apple Silicon) build: the plan

Goal: a native arm64 macOS build of the game. It runs the same farm route as the
Linux build and matches xemu frame for frame. It ships as one signed `.app`, with
no Homebrew needed on the player's machine.

Part of `docs/release-builds-plan.md` (shared work: disc reading, per-user paths,
licences). Written 2026-12-06. Nothing here has been tried on a Mac yet: every phase below is
a checklist, and the "done" evidence goes next to the box when it's ticked.

**arm64 without a Mac (2026-12-07).** `tools/arm64/build.sh [--release]` cross-builds
an arm64 *Linux* binary with clang in podman (`tools/arm64/Containerfile`,
`cmake/toolchains/aarch64-linux-gnu-clang.cmake`), and `tools/arm64/run.sh` runs it
on this machine through qemu-aarch64, headless (SDL console build: no window, no
audio, no GPU). Same compiler, same arm64 code generation as macOS; different OS,
4 KB pages, and many times slower than hardware. It answers the code-generation
questions of phases 0 and 2 (FMA, float-to-int, the SSE fallbacks, the arm64 trap
decoder) before there is a Mac. It can't answer the Metal, page-size or timing ones.

## Where we start

Already in place, from the toolkit or from us:

- **Guest memory is addressed by offset** (`XBOX_PTR(addr) = addr + g_xbox_mem_offset`,
  `src/recomp/gen/recomp_types.h:635`), not mapped at the guest's own addresses.
  macOS reserves the low 4 GB in every 64-bit process (`__PAGEZERO`), so a
  fixed-address design would not have worked.
- **x87 is modelled as `double` plus explicit 24-bit rounding** (`recomp_fp_round24`,
  our `x87_round`). Nothing depends on `long double`, which is only 64 bits on
  arm64 macOS.
- **SSE has plain C versions for aarch64** (`recomp_types.h` around line 950). They
  keep the hardware's MINPS/MAXPS tie-break and its out-of-range float-to-int value
  (0x80000000, `recomp_types.h:1646` and nearby). The toolkit's `tests/xmm_helpers`
  checks them lane by lane against the intrinsics.
- **Hardware register traps**: the arm64 instruction decoder is
  `platform/mmio_decode_a64.h`. It's more complete than the x86-64 path, which
  never arms the traps on POSIX.
- **16 KB pages**: the toolkit already places the TIB at 0x4000 so a guard page fits
  under Apple Silicon's page size (`xbox_memory_layout.h:445`). The fault-backtrace
  code has an `__APPLE__ && __aarch64__` branch (`xbox_memory_layout.c:2357`).
- **Bundled libraries** (`cmake/dah_bundled_deps.cmake`, on by default): SDL3 3.4.22
  and glslang 16.7.0 are downloaded as pinned, hash-checked tarballs and linked
  statically. OpenSSL is answered by an empty shim (`cmake/shims/FindOpenSSL.cmake`);
  the toolkit links it but calls none of it. SPIRV-Tools isn't built (glslang's
  optimiser is off). On Linux the binary now needs only libc, libm, libstdc++ and
  libgcc_s. On macOS the same file gives SDL3 with its Cocoa/Metal frameworks
  linked dynamically, which is normal, since they're on every Mac.

## Phase 0: make the code arm64-clean (on Linux, no Mac needed)

- [x] **FMA contraction off for the whole target** (2026-12-07): `add_compile_options(-ffp-contract=off)`
      at the top of `CMakeLists.txt`, before the toolkit is added, so it covers both. Add `-ffp-contract=off` to
      `${PROJECT_NAME}` and the toolkit, not only the rasteriser (`CMakeLists.txt:100`).
      Clang contracts `a*b + c` into a fused multiply-add by default. On x86 that
      can't happen without `-mfma`, but every arm64 chip has FMA, so the generated
      code would round differently from the Xbox. Nothing would crash; the floats
      would just drift. This is the most important item in the plan.
- [x] **No `-march=native` on Apple** (2026-12-07): off on Apple, in Release and when
      cross-compiling.: `DAH_NATIVE_RASTER` becomes `-mcpu=apple-m1`
      (or nothing) when `APPLE`.
- [x] **`main.c` instruction-pointer reads** (2026-12-07): one helper, `uc_pc()`,
      with Linux and macOS branches for x86-64 and arm64, used by both sites. The fault handler (`main.c:535`) is
      behind `#if __x86_64__`; add `#elif defined(__APPLE__) && defined(__aarch64__)`
      using `uc->uc_mcontext->__ss.__pc`. The self-profiler (`main.c:1093`,
      `gregs[REG_RIP]`) has no guard at all and won't compile: add the same branch.
- [x] **Linker flags** (2026-12-07): `-Wl,-export_dynamic` on Apple.
      `-Wl,--export-dynamic` (`CMakeLists.txt:256`) is GNU ld only;
      on Apple use `-Wl,-export_dynamic`, so `dladdr` still names guest functions in
      crash reports.
- [x] **arm64 compile check** (2026-12-07): went further, a full arm64 build
      (`tools/arm64/build.sh`). It compiles and links. Warnings read: clang style ones
      on generated code (`-Wparentheses-equality`, 680), printf length mismatches on
      `DWORD` in the toolkit, macro redefinitions in the toolkit's D3D11 renderer, and an
      array bound in the toolkit's menu-replay code for another title. None is
      arm64-specific; our one format mismatch is fixed. Original item:
      `clang --target=aarch64-linux-gnu -fsyntax-only` over `src/`, `src/readable/` and
      the toolkit. It catches x86-only code (intrinsics, `REG_*`, inline asm) without a Mac.
- [x] **Readable code audit** (2026-12-07): clang's AST (`-Xclang -ast-dump`, every
      `FloatingToIntegral` cast, implicit or explicit) finds six in `src/readable/`,
      all behind a guard that returns `INT32_MIN` out of range or NaN
      (`sse_cvttss2si`, `truncate_to_int`, `recomp_fist`). Nothing to change. Original item: in `src/readable/`, grep for bare `(int32_t)`/`(int)`
      casts of floats. Every one that stands in for `cvttss2si`/`fistp` must go through
      a helper that returns 0x80000000 out of range (`sse_cvttss2si` does), because
      ARM saturates instead.

## Phase 1: it compiles and links on a Mac

Either on a real Apple Silicon Mac, or on GitHub Actions `macos-14` and newer, which
run on Apple Silicon. Cross-compiling from Linux (osxcross + Apple's SDK copied from a
Mac + `rcodesign`) also works, but it's the most fiddly option and the SDK licence
says Apple hardware only.

- [ ] Xcode command-line tools, CMake, Ninja, and Python 3 with `capstone` (for the
      tools; the game doesn't need Python to build). No Homebrew libraries are needed:
      SDL3 and glslang come from `cmake/dah_bundled_deps.cmake`.
- [ ] `cmake -S . -B build -G Ninja && cmake --build build`.
- [ ] The intro uses C23 `#embed` (`src/dah_intro.c`, `-std=gnu23`). That needs a
      recent Xcode clang; without it, or without ffmpeg, the build skips the intro
      (already handled).
- [ ] Every `Warning:` line from configure and build is read and acted on or written
      down (hard rule 9).
- [ ] `otool -L build/dah_recomp` lists only `/usr/lib/*` and `/System/Library/*`.

Done when: the binary links, `otool -L` is clean, and it starts and prints the boot log.

## Phase 2: it runs without the GPU

- [ ] **Game files**: the binary looks for `game_files/default.xbe` relative to the
      working directory (`main.c:123`). Copy the user's own disc data, never anything
      from the repo.
- [ ] Headless route run (`DAH_ROUTE=tools/routes/farm_from_title.txt`, the flags from
      `tools/verify_readable.sh`) **without** `DAH_GPU_SDL3`. Done on arm64 Linux under
      qemu (2026-12-07, Release, `RECOMP_EXT_VMA=1`, 2400 s): it reaches the farm and
      draws it correctly, 0 shadow mismatches over 565 routines, no warnings, no faults
      beyond the APU traps. Still to repeat on a Mac. It boots, the route
      reaches the farm (the coverage file and the `[READABLE]` lines prove the code ran),
      and there are no faults.
- [ ] **Shadow harness, 300 s**: 0 mismatches over all readable routines. Both sides
      run on the same host, so this checks the harness and the build, **not** that
      arm64 matches the Xbox (see phase 5).
- [ ] **Hold the whole guest window on macOS** (`RECOMP_EXT_VMA=1`). Under qemu the
      default span stops at 1.8 GB and the contiguous window at +0x80000000 landed on
      the program's own libraries (`EEXIST`, "WARNING: contiguous window ... failed");
      native Linux only avoids that because the range happens to be free. With
      `RECOMP_EXT_VMA=1` it maps. macOS places mappings its own way: expect to need it,
      and make it the default there if so.
- [ ] Hardware register traps: the arm64 decoder is active here, unlike on x86-64
      Linux. Under qemu (2026-12-07) it decodes and resumes the APU register faults
      the same way the x86-64 path does. Run with `RECOMP_WATCHDOG_SECS` once to see the trap counts; anything
      the decoder rejects shows up as a fault.
- [ ] **16 KB pages**: `xbox_memory_layout.c:1606` probes with
      `mincore(page, 4096)`/`mmap(page, 4096)`, and `kernel_memory.c:143` reports
      `page_size = 4096`. The guest's page size must stay 4 KB, but host protection
      and mapping calls work in 16 KB units. List every host
      `mprotect`/`mmap`/`mincore` in the toolkit and check that each one is rounded
      to the host page size (`sysconf(_SC_PAGESIZE)`). A trap range that rounds
      outward can swallow ordinary RAM next to it.

## Phase 3: window and events on the main thread

macOS only allows windows to be created, and events to be pumped, on the main thread.
Today `src/dah_gpu_sdl3.c` creates the window on its own thread (`win_thread`, `:1344`),
reads keys on another (`keys_thread`, `:1350`), and pumps events from the NV2A poll
thread (`:765-782`, which already notes one race).

- [x] **Main thread to SDL, guest on a thread** (2026-12-07), the toolkit's
      `xbox_HostWindowMain` shape for SDL3: `dah_gpu_sdl3_run_main()` from `main()`.
      With a window (`DAH_GPU_SDL3` and no `DAH_GPU_NOWIN`) the guest runs on a
      pthread (at least the main thread's stack, its QoS on macOS) and the main
      thread does, in steps the guest asks for in the original order: SDL audio and
      gamepads right after the memory layout (`dah_gpu_sdl3_after_layout`), the GPU
      device in `dah_gpu_sdl3_start`, then the window and event loop. The toolkit's
      input is told the window pumps events (`xbox_InputSetMainPump(1)`), so it no
      longer pumps them from the guest's thread. Linux takes the same path. Headless
      runs (`DAH_GPU_NOWIN`) and Windows are unchanged.
- [x] **The guest's stack collides with the contiguous window**: a pthread stack is
      mapped before the memory layout, top-down, in the host range guest 0x80000000
      needs ("WARNING: contiguous window ... failed", then a fault on 0x8001003C; seen
      on the second run, the first got lucky). The window path therefore sets
      `RECOMP_EXT_VMA=1` (whole 4 GB guest window held first), as the toolkit's
      window path does. Starting SDL audio before the layout fails the same way,
      hence the steps.
- [x] **Linux verified** (2026-12-07): farm route with the window and the shadow
      harness, 300 s: 0 mismatches, no warnings; loop 3571 / 6000 screenshots differ
      from a pre-change run by 0.9% / 1.1%, the same as two runs of one build differ.
      Title in the window at ~49 fps as before (60 s).

## Phase 4: the Metal back end

SDL3's GPU API runs on Metal on macOS and takes MSL or metallib shaders, never
SPIR-V. We compile GLSL to SPIR-V with glslang at start-up (`dah_gpu_draw.c:706`).

- [x] **Shader translation, written** (2026-12-07): SPIRV-Cross `vulkan-sdk-1.4.363.0`,
      C API, MSL back end only, pinned in `cmake/dah_bundled_deps.cmake`
      (`DAH_SPIRV_CROSS`, on by default on Apple). `ddg_spirv_to_msl` in
      `dah_gpu_draw.c` translates when the device has MSL and no SPIR-V; binding n of a
      sampler set becomes `texture(n)`/`sampler(n)`, of a uniform set `buffer(n)`.
      Checked on Linux with `DAH_GPU_MSL_CHECK=1` / `DAH_GPU_MSL_DUMP=<dir>` (a
      `-DDAH_SPIRV_CROSS=ON` build): all 146 shaders of the farm route translate, 0
      failures (240 s), bindings as SDL's Metal driver numbers them. Not yet compiled
      by Apple's Metal compiler or run. Original item: add SPIRV-Cross (static, pinned in
      `cmake/dah_bundled_deps.cmake`, Apache-2.0) and translate each SPIR-V module to
      MSL at start-up when `SDL_GetGPUShaderFormats()` has no SPIR-V. SDL_shadercross
      wraps the same thing and also returns the binding counts SDL needs.
- [x] **Window flag** (2026-12-07): `SDL_WINDOW_METAL` on Apple. Original item: `SDL_WINDOW_VULKAN` (`dah_gpu_sdl3.c:825`) becomes
      `SDL_WINDOW_METAL` on Apple, or no flag at all, since SDL picks it.
- [x] **Bindings**: handled by the translation above. Original item: our shaders use SDL's Vulkan descriptor-set convention (fragment
      samplers in set 2, `dah_gpu_draw.c:98`). SDL's Metal convention is per-stage
      slot indices. Have the translator remap them, or derive both layouts from one
      table.
- [x] **Depth format** (2026-12-07): chosen once (`ddg_depth_fmt`), D32_FLOAT_S8_UINT
      when the device has no D24S8; `DAH_GPU_DEPTH32=1` forces it. On Linux, farm route
      at loops 3571 and 6000: D24 vs D32 differ by 1.0% / 1.1% of pixels, the same as
      two D24 runs differ from each other (0.9% / 1.1%): sky animation and HUD state,
      no geometry. The draw path sets no depth bias, so the bias units don't matter.
      Still to check against xemu on the Mac. Original item: `SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT` (3 uses) **doesn't
      exist on Apple GPUs**. Check `SDL_GPUTextureSupportsFormat` and fall back to
      `D32_FLOAT_S8_UINT`. The NV2A depth is 24-bit, so check every depth compare and
      the polygon offset/bias under the wider format against xemu.
- [ ] **Y direction and clip space**: the draw code relies on Vulkan's y-down screen
      coordinates (`dah_gpu_draw.c:16`, `:2063`). Check what SDL's Metal back end does
      (Metal's clip space is y-up) and add the flip in one place: the viewport, or the
      vertex shader's final line.
- [ ] **Texture formats**: B8G8R8A8, R8G8B8A8 and BC1-3 are all supported on Apple
      Silicon macOS. Confirm at run time with `SDL_GPUTextureSupportsFormat` and log
      any refusal.
- [ ] **Headless screenshots**: the `offscreen` video driver is our headless path
      (`dah_gpu_sdl3.c:137`). Check that it gives a Metal device on macOS, or that
      `DAH_GPU_NOWIN=1` works another way, so route runs can still take
      `DAH_SHOT_LOOP` screenshots.

Done when the farm route renders and the loop-6000 screenshot shows the same scene as
on Linux.

## Phase 5: faithful to the Xbox, and fast enough

- [ ] **Compare with xemu**, not with Linux: run the same route in xemu on the Mac
      (`tools/xemu_lab.py` needs its flatpak paths replaced with the macOS app's), and
      compare frames at the same loop counts. Look out for float drift, the first sign
      of a missed contraction or a conversion that saturates.
- [ ] **NaN bit patterns**: x86 produces 0xFFC00000 and ARM produces 0x7FC00000. That
      only matters if the game stores or compares NaN bits. If a frame differs and
      nothing else explains it, check this.
- [ ] **Performance**:
      - Guest registers are `__thread` (`RECOMP_TLS`, `recomp_types.h:191`). On Linux
        that's one `%fs:` load; on macOS each access goes through a thread-local
        descriptor. Profile it (Instruments, Time Profiler) before changing anything;
        a fix would be a toolkit change.
      - The SSE fallbacks are scalar loops; NEON versions are a later optimisation.
      - Build the generated code at `-O2` for any timing.

## Phase 6: packaging

- [ ] **`.app` bundle**: `DAH.app/Contents/MacOS/dah_recomp`, an `Info.plist` and an
      icon. Game files go outside the bundle, in a folder the player chooses: the
      bundle is replaced on update, and the disc data is theirs, not ours.
- [ ] **Signing**: every arm64 binary must be signed, even ad hoc
      (`codesign -s - DAH.app`). Apple's linker does that by itself; a hand-assembled
      bundle has to be re-signed after any change.
- [ ] **Distribution** to other people: a Developer ID signature, hardened runtime,
      notarization (`notarytool`, or `rcodesign` from Linux). Needs an Apple
      developer account.
- [ ] **Licence notices**: SDL3 (zlib), glslang (BSD-3-Clause/Apache-2.0), SPIRV-Cross
      (Apache-2.0), plus the toolkit's (its APU and NV2A parts derive from xemu,
      LGPL-2.1+). Ship them in `Contents/Resources/` and read the LGPL's terms for a
      static link before the first release.

## Open questions

- **Is there a Mac to test on?** Phase 0 can be done here. Phase 1 can be done in CI.
  Phases 2 to 5 need Apple Silicon hardware, and phase 4 is most of the work.
- **CI**: building in GitHub Actions means pushing the repo somewhere, which
  publishes it. The disc data can never go there, so CI can build but not run the game.
- **Linux releases** have the same packaging question. The current binary is built
  against glibc 2.44 and GCC 16, so it only runs on equally new distros. A release
  for other Linux machines would be built in an older base (e.g. the Steam Runtime
  container), which also provides a static libstdc++ (see `cmake/dah_bundled_deps.cmake`).
- **libdecor** is off in the bundled SDL (as it was in Homebrew's): Wayland windows
  on GNOME have no title bar. Linux-only; turn it on for Linux releases.
