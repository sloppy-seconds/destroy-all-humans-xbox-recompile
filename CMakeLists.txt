cmake_minimum_required(VERSION 3.24)  # FetchContent DOWNLOAD_EXTRACT_TIMESTAMP (cmake/dah_bundled_deps.cmake)

# ============================================================================
# Destroy All Humans! - Static Recompilation
#
# Generated code lives in src/recomp/gen/ (see DECOMP_LOG.md Step 5).
# The xboxrecomp toolkit is a git submodule under third_party/.
# ============================================================================

project(dah_recomp C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Debug info for a POSIX build.
#
# Not a nicety. With no CMAKE_BUILD_TYPE set the generated code compiles at gcc's
# default -O0, so gdb had no line info and no locals at all -- every question about
# a guest register became disassembly archaeology through __thread TLS slots
# (guest esi is `mov %fs:(-0x601D8),%eax`, and getting that offset wrong produced
# a wrong conclusion that took a detour to undo). At -O0, -g is exact: no inlining,
# no spills misattributed to callees, every local present.
#
# Placed before add_subdirectory so the toolkit's own sources get it too -- the
# kernel bridges are where the interesting arguments are.
add_compile_options(-g)

# Release build (-DCMAKE_BUILD_TYPE=Release): the binary that ships to players.
# Optimised (CMake's -O3 -DNDEBUG becomes -O2 here), no developer-only checks
# below, and no -march=native, so it runs on any x86-64. The dev build stays
# -O0 -g for the debugger. FMA contraction off everywhere: contracting a*b+c
# changes the guest's float results (docs/macos-build-plan.md, phase 0).
set(DAH_RELEASE OFF)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(DAH_RELEASE ON)
    set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG")
    set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
endif()
add_compile_options(-ffp-contract=off)

# The app's library (Android). The guest's registers are thread-local, and lifted
# code touches them in nearly every statement. In a library opened at run time
# each one is reached by a call through a TLS descriptor, once per variable and
# function: 2,135 such calls in recomp_0010.c. (Android's linker refuses the
# models that need no call.) Local-dynamic makes that one call per function for
# all of them (249), but clang keeps it behind a flag on arm64, and LLVM's
# linker, the NDK's, does not know its relocations (checked: 19, 23). GNU ld
# does, so it is used where the machine has one (tools/android/Containerfile);
# without it, the slower code.
if(ANDROID)
    add_compile_options(-fvisibility=hidden)
    # The headset app only runs on a Quest 2 (Cortex-A77 cores) or later (A78C).
    if(DAH_SDL3_XR)
        add_compile_options(-mcpu=cortex-a77)
    endif()
    find_program(DAH_ANDROID_GNU_LD NAMES aarch64-linux-gnu-ld.bfd NO_CMAKE_FIND_ROOT_PATH)
    if(DAH_ANDROID_GNU_LD)
        add_compile_options(-ftls-model=local-dynamic
            "SHELL:-mllvm -aarch64-elf-ldtls-generation=1")
        foreach(v CMAKE_SHARED_LINKER_FLAGS CMAKE_EXE_LINKER_FLAGS)
            string(REPLACE "-Wl,--no-rosegment" "" ${v} "${${v}}")     # LLVM's own option
        endforeach()
    else()
        message(WARNING "No aarch64-linux-gnu-ld.bfd: guest registers are reached by the slow TLS "
                        "model. Build with tools/android/apk.sh for anything you want to time.")
    endif()
endif()
# No paths of the build machine in what ships (assert and log strings).
if(ANDROID)
    add_compile_options(-ffile-prefix-map=${CMAKE_SOURCE_DIR}/= -ffile-prefix-map=${CMAKE_BINARY_DIR}/=)
endif()

# Common definitions
add_compile_definitions(
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    # Indirect-branch target feedback: every ICALL records the target it actually
    # branched to, which is the only way to find vtable and function-pointer
    # targets static analysis cannot see. Must be defined for the toolkit AND the
    # generated code -- the observe lives in the ICALL macros in recomp_types.h.
    # Dump is written by atexit and by the crash handler; merge it with
    # `python -m tools.recomp.icall_feedback merge <dump>` and feed it back to
    # tools.disasm via --seed-functions.
    $<$<NOT:$<BOOL:${DAH_RELEASE}>>:RECOMP_ICALL_FEEDBACK>
    $<$<NOT:$<BOOL:${DAH_RELEASE}>>:RECOMP_ICALL_FEEDBACK_PATH="analysis/icall_targets.dump">

    # Verify the callee-saved/esp ABI invariant on every lifted call and name the
    # first offenders ([ABI] sub_XXXXXXXX:...). The invariant that matters here is
    # the one that holds under every calling convention: a callee always pops at
    # least its own return address, so esp must come back >= entry+4. Coming back
    # lower means the epilogue never ran. Boot is reporting a guest esp that ends
    # up ~15 MB outside the stack region, and this names the callee that did it
    # without needing a codegen change or a regenerate.
    # Costs three compares per call; drop it once the offender is identified.
    # Release builds leave both of these out.
    $<$<NOT:$<BOOL:${DAH_RELEASE}>>:RECOMP_ABI_CHECK>
)

# ── xboxrecomp toolkit ──────────────────────────────────────────
#
# Option A: xboxrecomp as a subdirectory (simplest)
#   Place xboxrecomp/ next to your game project and use a relative path.
#
# Option B: find_package (if you install xboxrecomp system-wide)
#   find_package(xboxrecomp REQUIRED)
#
# Adjust this path to point to your xboxrecomp clone:
set(XBOXRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/xboxrecomp" CACHE PATH
    "Path to the xboxrecomp toolkit root directory")

# Add xboxrecomp as a subdirectory -- this builds all 6 runtime libraries
# and provides the 'xboxrecomp' umbrella target to link against.
# SDL2 is left out of this binary completely. SDL2 and SDL3 export the same
# symbol names with different contracts, so a process that links both binds
# every caller to whichever the linker sees first -- and the loser fails
# silently. The window is SDL3 (src/dah_gpu_sdl3.c), so the toolkit's SDL2
# framebuffer window is replaced by inert entry points in src/dah_fb_stub.c
# rather than linked alongside a second SDL.
set(RECOMP_NO_SDL2 ON)
set(RECOMP_NO_SDL2_WINDOW ON)

# SDL3 and glslang built from pinned sources and linked statically, so the binary
# carries them (cmake/dah_bundled_deps.cmake). OFF links the installed shared
# libraries instead (Homebrew's, as before).
option(DAH_BUNDLED_DEPS "Build SDL3 and glslang from pinned sources and link them statically" ON)
if(DAH_BUNDLED_DEPS)
    # Answers the toolkit's find_package(OpenSSL) with an empty target: see the shim.
    list(PREPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake/shims)
    include(cmake/dah_bundled_deps.cmake)
endif()

add_subdirectory(${XBOXRECOMP_DIR} ${CMAKE_BINARY_DIR}/xboxrecomp)

# CPU rasteriser tuning: the per-pixel pipeline (register combiners, texture sampling,
# the row loop) is ~78% of all CPU in the farm (perf, 2026-12-04). Only these two files
# get -march=native: on the recompiled game code it would enable FMA contraction and
# change the guest's float results. -ffp-contract=off keeps it off here too, so the
# rasteriser's edge tests and colours stay bit-identical; the gain is vectorisation.
# The binary then needs this CPU's ISA, so a Release or cross build never gets it,
# nor macOS (clang's arm64 default already targets every Apple Silicon chip).
option(DAH_NATIVE_RASTER "Build the CPU rasteriser with -march=native" ON)
if(DAH_NATIVE_RASTER AND NOT MSVC AND NOT APPLE AND NOT DAH_RELEASE AND NOT CMAKE_CROSSCOMPILING)
    set_source_files_properties(
        ${XBOXRECOMP_DIR}/src/kernel/nv2a_pb_exec.c
        ${XBOXRECOMP_DIR}/src/kernel/nv2a_combiner.c
        DIRECTORY ${XBOXRECOMP_DIR}/src/kernel
        PROPERTIES COMPILE_OPTIONS "-march=native;-ffp-contract=off")
endif()

# ── Recompiled game executable ──────────────────────────────────

# Collect generated recompiled code.
# The recomp pipeline outputs files into src/recomp/gen/.
# With --split 1000, you get gen_0000.c, gen_0001.c, etc.
# CONFIGURE_DEPENDS so re-running the recompiler picks up added/removed files
# without a manual re-configure. A plain GLOB is evaluated once at configure
# time, so a newly generated file (an extra chunk, recomp_stubs_unresolved.c)
# is silently left out of the build and shows up as unresolved externals.
file(GLOB RECOMP_GEN_SOURCES CONFIGURE_DEPENDS "src/recomp/gen/*.c")

# Core game sources
set(GAME_SOURCES
    src/main.c
    src/recomp_manual.c
    src/dah_route.c
    src/dah_vr_input.c
    src/dah_vr_input_source.c
    src/dah_coverage.c
    src/dah_paths.c
    src/dah_settings.c
    src/readable/registry.c
    src/readable/replay.c
    src/readable/strcrc.c
    src/readable/rng.c
    src/readable/hashtable.c
    src/readable/fft.c
    src/readable/hooks.c
    src/readable/vecmath.c
    src/readable/small.c
    src/readable/health.c
    src/readable/resources.c
    src/readable/weapons.c
    src/readable/damage.c
    src/readable/view.c
    src/readable/draw.c
    src/readable/camera.c
    src/readable/camera_follow.c
    src/readable/anim.c
    src/readable/animation.c
    src/readable/locomotion.c
    src/readable/attach.c
    src/readable/anim_channels.c
    src/readable/emitters.c
    src/readable/abilities.c
    src/readable/movie.c
    src/readable/progression.c
    src/readable/script.c

    src/readable/gui_widgets.c
    src/readable/targeting.c
    src/readable/sounds.c
    src/readable/lockon.c
    src/readable/movement.c
    src/readable/movement_states.c
    src/readable/movement_owner.c
    src/readable/powers.c
    src/readable/x87.c
    src/readable/memstr.c
    src/readable/matrix.c
    src/readable/lod.c
    src/readable/clipping.c
    src/readable/objects.c
    src/readable/containers.c
    src/readable/lists.c
    src/readable/arrays.c
    src/readable/records.c
    src/readable/handles.c
    src/readable/memory.c
    src/readable/vertex.c
    src/readable/ids.c
    src/readable/geometry.c
    src/readable/timing.c
    src/readable/nodes.c
    src/readable/globals.c
    src/readable/classes.c
    src/readable/leaves.c
    src/readable/hull.c
    src/readable/contact.c
    src/dah_gpu_sdl3.c
    src/dah_gpu_draw.c
    src/dah_vr_math.c
    src/dah_gpu_gather.c
    src/dah_gpu_warm.c
    src/dah_vr_view.c
    src/dah_vr_present.c
    src/dah_rc_glsl.c
    src/dah_intro.c
    src/dah_fb_stub.c
    src/dah_xr.c
    src/dah_lua_selftest.c
    src/dah_lua_eval.c
    src/dah_lua_trace.c
    src/dah_scene_trace.c
    src/dah_capture.c
    # Add game-specific sources here, e.g.:
    # src/asset_loader.c
    # src/custom_renderer.c
)

# The recomp pipeline also generates a dispatch header and function declarations.
# These are included by the generated .c files:
#   src/recomp/gen/recomp_funcs.h    - extern declarations for all recompiled functions
#   src/recomp/recomp_dispatch.h     - binary search dispatch table
#   src/recomp/recomp_types.h        - register model, ICALL macros, MEM helpers

# The intro runs in a forked child before the game touches the GPU driver
# (src/dah_intro.c): POSIX only for now; Windows starts without it.
if(WIN32)
    list(REMOVE_ITEM GAME_SOURCES src/dah_intro.c)
endif()

if(ANDROID)
    list(APPEND GAME_SOURCES src/dah_android.c)
    # An Android app is a Java process that loads its native code as a library:
    # SDL's activity loads libmain.so and calls SDL_main in it (android/README.md).
    add_library(${PROJECT_NAME} SHARED
        ${GAME_SOURCES}
        ${RECOMP_GEN_SOURCES}
    )
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME main)
    target_link_options(${PROJECT_NAME} PRIVATE -Wl,--no-undefined)
    # Calls between our own functions go direct, not through the symbol table,
    # which would let another library replace them: there are 10,000s of them.
    target_link_options(${PROJECT_NAME} PRIVATE -Wl,-Bsymbolic)
    if(DAH_ANDROID_GNU_LD)
        target_link_options(${PROJECT_NAME} PRIVATE --ld-path=${DAH_ANDROID_GNU_LD})
    endif()
else()
add_executable(${PROJECT_NAME} WIN32
    ${GAME_SOURCES}
    ${RECOMP_GEN_SOURCES}
)
endif()

# objects.c has a struct that is only a flexible array. GCC takes it; clang
# before 20 calls it an error unless Microsoft's extensions are on.
if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_C_COMPILER_VERSION VERSION_LESS 20)
    set_source_files_properties(src/readable/objects.c PROPERTIES COMPILE_OPTIONS "-fms-extensions")
endif()

# Link against the xboxrecomp umbrella target (all 6 runtime libraries)
target_link_libraries(${PROJECT_NAME} PRIVATE xboxrecomp)

# The NV2A GPU model built fine on Linux all along -- libxbox_nv2a.a was being
# produced and simply never linked, so nothing could answer a GPU register write.
target_link_libraries(${PROJECT_NAME} PRIVATE xbox_nv2a)

# SDL3 GPU (Vulkan) back end for the NV2A pushbuffer executor, src/dah_gpu_sdl3.c.
# Optional: the file no-ops unless DAH_GPU_SDL3=1, but it must compile.
if(DAH_BUNDLED_DEPS)
    dah_link_bundled_deps(${PROJECT_NAME})
else()
find_package(SDL3 CONFIG QUIET)
if(NOT SDL3_FOUND)
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(SDL3 QUIET sdl3)
    endif()
endif()
if(TARGET SDL3::SDL3)
    target_link_libraries(${PROJECT_NAME} PRIVATE SDL3::SDL3)
elseif(SDL3_FOUND OR SDL3_CFLAGS)
    target_include_directories(${PROJECT_NAME} PRIVATE ${SDL3_INCLUDE_DIRS})
    target_link_libraries(${PROJECT_NAME} PRIVATE ${SDL3_LIBRARIES})
else()
    message(WARNING "SDL3 not found - building the SDL3 GPU back end stub-free")
endif()

# glslang, used by src/dah_gpu_draw.c to compile its GLSL to SPIR-V at start-up.
# Compiling at run time rather than shipping precompiled SPIR-V keeps the shaders
# readable text in the tree, and the toolkit's own reference renderer does the
# same thing through this same C interface.
find_path(GLSLANG_INCLUDE_DIR glslang/Include/glslang_c_interface.h)
find_library(GLSLANG_LIBRARY glslang)
find_library(GLSLANG_LIMITS_LIBRARY glslang-default-resource-limits)
if(GLSLANG_INCLUDE_DIR AND GLSLANG_LIBRARY AND GLSLANG_LIMITS_LIBRARY)
    target_include_directories(${PROJECT_NAME} PRIVATE ${GLSLANG_INCLUDE_DIR})
    target_link_libraries(${PROJECT_NAME} PRIVATE
        ${GLSLANG_LIBRARY} ${GLSLANG_LIMITS_LIBRARY})
else()
    message(WARNING "glslang not found - the GPU draw path cannot compile shaders")
endif()
endif()  # DAH_BUNDLED_DEPS

# VR through OpenXR (src/dah_xr.c, issue 061): only with the SDL that has it. The headers
# are SDL's own copy of Khronos's; the loader (libopenxr_loader) is opened at run time,
# and only when DAH_XR=1. dah_xr_session_test drives dah_xr.c alone against a real runtime.
if(DAH_BUNDLED_DEPS AND DAH_SDL3_XR)
    FetchContent_GetProperties(dah_sdl3 SOURCE_DIR dah_sdl3_src)
    target_compile_definitions(${PROJECT_NAME} PRIVATE DAH_HAVE_XR=1)
    set_source_files_properties(src/dah_xr.c PROPERTIES
        INCLUDE_DIRECTORIES ${dah_sdl3_src}/src/video/khronos)
    add_executable(dah_xr_session_test EXCLUDE_FROM_ALL tests/xr_session/main.c src/dah_xr.c)
    target_compile_definitions(dah_xr_session_test PRIVATE DAH_HAVE_XR=1)
    target_compile_options(dah_xr_session_test PRIVATE -Wall -Wextra)
    target_include_directories(dah_xr_session_test PRIVATE src)
    target_link_libraries(dah_xr_session_test PRIVATE SDL3::SDL3-static m)
endif()

# Vanity intro (src/dah_intro.c): assets/sloppy-seconds-intro.mp4 converted to
# MPEG-1 video + MP2 audio, 720p, which pl_mpeg (third_party/pl_mpeg, MIT)
# decodes, then embedded in the binary with C23 #embed. Without ffmpeg the
# game builds with no intro.
find_program(FFMPEG_EXE ffmpeg)
set(DAH_INTRO_SRC ${CMAKE_CURRENT_SOURCE_DIR}/assets/sloppy-seconds-intro.mp4)
set(DAH_INTRO_MPG ${CMAKE_CURRENT_BINARY_DIR}/intro.mpg)
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/pl_mpeg)
if(FFMPEG_EXE AND EXISTS ${DAH_INTRO_SRC} AND NOT WIN32 AND NOT ANDROID)
    add_custom_command(OUTPUT ${DAH_INTRO_MPG}
        COMMAND ${FFMPEG_EXE} -v error -y -i ${DAH_INTRO_SRC}
                -c:v mpeg1video -q:v 4 -s 1280x720 -r 24
                -c:a mp2 -b:a 192k -ar 48000 -ac 2 -f mpeg ${DAH_INTRO_MPG}
        DEPENDS ${DAH_INTRO_SRC}
        COMMENT "Converting the intro to MPEG-1")
    add_custom_target(dah_intro_video DEPENDS ${DAH_INTRO_MPG})
    add_dependencies(${PROJECT_NAME} dah_intro_video)
    set_source_files_properties(src/dah_intro.c PROPERTIES
        COMPILE_DEFINITIONS "DAH_INTRO_MPG=\"${DAH_INTRO_MPG}\""
        COMPILE_OPTIONS "-std=gnu23"
        OBJECT_DEPENDS ${DAH_INTRO_MPG})
else()
    message(STATUS "ffmpeg or the intro video missing: building without the intro")
endif()

# Include paths for generated recomp headers
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/recomp
    # The generated code includes "recomp_funcs.h" / "recomp_types.h" by bare
    # name, and main.c needs recomp_types.h for recomp_dispatch_init.
    ${CMAKE_CURRENT_SOURCE_DIR}/src/recomp/gen
    ${XBOXRECOMP_DIR}/include
    # dah_gpu_draw.c reaches for the toolkit's d3d/d3d8_swizzle.h DXT decoder.
    ${XBOXRECOMP_DIR}/src
    # recomp_manual.c reaches for the toolkit's input headers (input/xinput_xbox.h,
    # input/keyboard.h) to replace the title's statically-linked XInput, and
    # those resolve their own includes relative to src/.
    ${XBOXRECOMP_DIR}/src
)

# Windows SDK libraries needed at link time. On POSIX hosts the toolkit's own
# targets already carry the GL/SDL2/epoxy deps (src/d3d, src/video), so there is
# nothing extra to add here.
if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        d3d11
        dxgi
        dxguid
        $<IF:$<BOOL:${MINGW}>,xinput1_4,xinput>   # see src/input/CMakeLists.txt
        winmm
        # Lets the fault handler resolve the host RIP back to the generated
        # function's symbol, i.e. to the guest function that faulted.
        dbghelp
    )
    # Our own files use pthreads: winpthreads, linked statically (-static).
    find_package(Threads REQUIRED)
    target_link_libraries(${PROJECT_NAME} PRIVATE Threads::Threads)
else()
    # dladdr() resolves through the dynamic symbol table, and the generated
    # functions are only in .symtab by default -- so without this the crash
    # handler and RECOMP_SELF_PROFILE both report every guest block as
    # "(unsymbolicated)" instead of naming sub_XXXXXXXX.
    if(APPLE)
        target_link_options(${PROJECT_NAME} PRIVATE -Wl,-export_dynamic)
    else()
        target_link_options(${PROJECT_NAME} PRIVATE -Wl,--export-dynamic)
    endif()
endif()

# MSVC-specific: large address aware, increase section limit for big generated files
if(MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE
        /LARGEADDRESSAWARE
    )
    # The generated code files can be very large. Increase object file section limit.
    target_compile_options(${PROJECT_NAME} PRIVATE /bigobj)
endif()

# ── Game-specific additions ─────────────────────────────────────
#
# Add any game-specific libraries, loaders, or custom renderers below.
# Examples:
#
# # Custom texture loader for your game's format
# target_sources(${PROJECT_NAME} PRIVATE src/texture_loader.c)
#
# # If your game uses RenderWare, you may need a RW bridge layer
# target_sources(${PROJECT_NAME} PRIVATE src/rw_bridge.c)
#
# # Additional compile definitions for debugging
# target_compile_definitions(${PROJECT_NAME} PRIVATE
#     ENABLE_ICALL_TRACE=1
#     VERBOSE_KERNEL_LOG=1
# )
