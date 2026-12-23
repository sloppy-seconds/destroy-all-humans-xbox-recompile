# Bundled third-party libraries, linked statically (DAH_BUNDLED_DEPS=ON).
#
# The game links two outside libraries: SDL3 (window, input, audio, GPU) and
# glslang (compiles the GPU draw path's GLSL to SPIR-V at start-up, through its C
# interface). Both are downloaded as pinned release tarballs, checked against a
# SHA-256, and built here as static libraries, so the binary needs neither at run
# time and the same steps work on Linux and macOS.
#
# What is deliberately not built:
# - SPIRV-Tools: glslang only needs it for its optimiser (ENABLE_OPT), which
#   dah_gpu_draw.c does not use.
# - OpenSSL: the toolkit's kernel links OpenSSL::Crypto, but its SHA-1, HMAC and
#   RC4 are its own software implementations and the binary references no
#   OpenSSL symbol (checked with nm against the shared build). cmake/shims holds
#   a FindOpenSSL that answers the toolkit's find_package with an empty target.
#   The real fix is to drop the dependency in the toolkit itself.
#
# Licences: SDL3 is zlib, glslang is BSD-3-Clause / Apache-2.0 (with some files
# under other permissive licences), SPIRV-Cross (Apple builds) is Apache-2.0. Both allow static linking; ship their licence
# texts with any binary (_deps/*-src/LICENSE*).
#
# Run-time libraries that stay dynamic on purpose. On Linux, SDL loads X11,
# Wayland, xkbcommon, PipeWire, PulseAudio and ALSA with dlopen when the machine
# has them (SDL_*_SHARED, SDL's default), so none of them is a link dependency.
# Their headers are needed to build those back ends: on this machine they come
# from Homebrew (libxkbcommon, pipewire, pulseaudio, libx11 ...); a back end
# whose headers are missing is left out of SDL, and SDL says so in its configure
# summary. glibc stays dynamic as usual; libstdc++ and libgcc (from glslang's
# C++) are linked statically. On macOS the system frameworks and libc++ are
# always dynamic, which is normal: every Mac has them.

include(FetchContent)

# The VR build (issue 061) needs SDL's OpenXR support in the GPU API. No SDL release
# has it yet (checked 2026-12-23): it is on SDL's main branch for 3.6.0, and in the
# tagged beta preview-3.5.2, which is what this option takes, pinned by hash. Off, the
# game keeps the released 3.4.22. When 3.6.0 is out: one version for both, and drop this.
option(DAH_SDL3_XR "Use the SDL 3.6 preview (3.5.2), whose GPU API has OpenXR" OFF)
if(DAH_SDL3_XR)
    set(DAH_SDL3_VERSION 3.5.2)
    set(DAH_SDL3_TAG preview-${DAH_SDL3_VERSION})
    set(DAH_SDL3_SHA256 344e93814dc2cb5b64af5f7e5c239e6e20330c088f921a1813bb863ac4c43350)
else()
    set(DAH_SDL3_VERSION 3.4.22)
    set(DAH_SDL3_TAG release-${DAH_SDL3_VERSION})
    set(DAH_SDL3_SHA256 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427)
endif()
set(DAH_GLSLANG_VERSION 16.7.0)

FetchContent_Declare(dah_sdl3
    URL https://github.com/libsdl-org/SDL/releases/download/${DAH_SDL3_TAG}/SDL3-${DAH_SDL3_VERSION}.tar.gz
    URL_HASH SHA256=${DAH_SDL3_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
# SPIRV-Cross translates our SPIR-V to MSL for SDL's Metal driver (macOS has no
# SPIR-V driver; docs/macos-build-plan.md, phase 4). On by default only on
# Apple. Turn it on elsewhere to check the translation with DAH_GPU_MSL_CHECK=1.
# Apache-2.0.
if(APPLE)
    set(DAH_SPIRV_CROSS_DEFAULT ON)
else()
    set(DAH_SPIRV_CROSS_DEFAULT OFF)
endif()
option(DAH_SPIRV_CROSS "Bundle SPIRV-Cross to translate shaders to MSL" ${DAH_SPIRV_CROSS_DEFAULT})
set(DAH_SPIRV_CROSS_VERSION vulkan-sdk-1.4.363.0)
FetchContent_Declare(dah_spirv_cross
    URL https://github.com/KhronosGroup/SPIRV-Cross/archive/refs/tags/${DAH_SPIRV_CROSS_VERSION}.tar.gz
    URL_HASH SHA256=f708982e88b763ef5b0394ed468fc2c3628f68cdab89f2e7a946cd628c04e721
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(dah_glslang
    URL https://github.com/KhronosGroup/glslang/archive/refs/tags/${DAH_GLSLANG_VERSION}.tar.gz
    URL_HASH SHA256=68b6beb0d4575fdac61b0530a46a427993543124f751fd08954048b4bf6ec04e
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

# A function, so the settings below (optimisation, PIC, the libraries' own
# options) stay in its scope: the game and the toolkit keep their own flags.
# glslang is C++. At file scope, not in the function: CMake's C++ rules
# (CMAKE_CXX_LINK_EXECUTABLE ...) are variables, and set inside a function they
# vanish with it -- the game's link step then becomes an empty command.
enable_language(CXX)

function(dah_make_bundled_deps)

    # The project builds with no CMAKE_BUILD_TYPE (-O0 -g, for the debugger on
    # the generated code). The libraries do not need that: SDL's audio resampler
    # and glslang's start-up shader compiles run at -O2.
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2")
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    set(BUILD_SHARED_LIBS OFF)

    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_TEST_LIBRARY OFF)
    set(SDL_TESTS OFF)
    set(SDL_EXAMPLES OFF)
    set(SDL_INSTALL OFF)
    set(SDL_DISABLE_INSTALL ON)
    # libdecor draws window borders on Wayland desktops that do not (GNOME,
    # Weston). Its headers are not installed here and Homebrew's only libdecor
    # pulls in GTK, so it is off explicitly -- as it was in Homebrew's own SDL3
    # build. KDE draws the borders itself; on GNOME under Wayland the window has
    # none. Turn it on (and install libdecor's headers) for builds shipped to
    # other people.
    set(SDL_WAYLAND_LIBDECOR OFF)

    set(ENABLE_OPT OFF)                 # no SPIRV-Tools
    set(ENABLE_GLSLANG_BINARIES OFF)
    set(ENABLE_HLSL OFF)
    set(ENABLE_SPVREMAPPER OFF)
    set(GLSLANG_TESTS OFF)
    set(GLSLANG_ENABLE_INSTALL OFF)
    set(BUILD_EXTERNAL OFF)

    FetchContent_MakeAvailable(dah_sdl3 dah_glslang)

    if(DAH_SPIRV_CROSS)
        # The C API with the MSL back end only: no CLI, tests, HLSL, C++ or
        # JSON reflection. GLSL stays on: the MSL back end derives from it.
        set(SPIRV_CROSS_STATIC ON)
        set(SPIRV_CROSS_SHARED OFF)
        set(SPIRV_CROSS_CLI OFF)
        set(SPIRV_CROSS_ENABLE_TESTS OFF)
        set(SPIRV_CROSS_ENABLE_HLSL OFF)
        set(SPIRV_CROSS_ENABLE_CPP OFF)
        set(SPIRV_CROSS_ENABLE_REFLECT OFF)
        set(SPIRV_CROSS_ENABLE_UTIL OFF)
        set(SPIRV_CROSS_ENABLE_C_API ON)
        set(SPIRV_CROSS_SKIP_INSTALL ON)
        # SPIRV-Cross asks for an old CMake, under which option() clears a
        # variable set here instead of honouring it (policy CMP0077, which
        # configure warned about while every setting above was being ignored).
        set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
        FetchContent_MakeAvailable(dah_spirv_cross)
    endif()

    # On Windows glslang names its Debug libraries with a "d" suffix
    # (CMAKE_DEBUG_POSTFIX), and it sets CMAKE_BUILD_TYPE to Debug in its own
    # scope when none is given, while the game's link line asks for the
    # unsuffixed names. One name everywhere.
    foreach(t glslang glslang-default-resource-limits MachineIndependent
              GenericCodeGen OSDependent SPIRV)
        if(TARGET ${t})
            set_target_properties(${t} PROPERTIES DEBUG_POSTFIX "")
        endif()
    endforeach()
endfunction()

# Included before the toolkit is added: its audio library (src/apu) looks for
# SDL3 itself, and must find this one. With find_package(SDL3) disabled it sees
# the SDL3::SDL3 target defined here (SDL's alias for SDL3-static) and links
# that, instead of an installed shared SDL3 -- two SDLs in one binary is the
# failure its own CMakeLists warns about.
set(CMAKE_DISABLE_FIND_PACKAGE_SDL3 TRUE)
dah_make_bundled_deps()

# Called after add_executable.
function(dah_link_bundled_deps target)
    target_link_libraries(${target} PRIVATE
        SDL3::SDL3-static
        glslang::glslang
        glslang::glslang-default-resource-limits)
    if(DAH_SPIRV_CROSS)
        target_link_libraries(${target} PRIVATE spirv-cross-c)
        target_compile_definitions(${target} PRIVATE DAH_HAVE_SPIRV_CROSS=1)
    endif()
    # The C++ runtime glslang needs, statically where the toolchain has it.
    # Fedora ships libstdc++.a only in libstdc++-static, which this machine's
    # image lacks; the binary then needs libstdc++.so.6, which every Linux
    # system has. A release build for other machines is built on an older base
    # anyway (glibc sets the floor), and there the static runtime is available.
    if(NOT APPLE)
        include(CheckCXXSourceCompiles)
        set(CMAKE_REQUIRED_LINK_OPTIONS -static-libstdc++ -static-libgcc)
        check_cxx_source_compiles("#include <string>\nint main(){std::string s(\"x\");return (int)s.size()-1;}"
            DAH_HAVE_STATIC_LIBSTDCXX)
        unset(CMAKE_REQUIRED_LINK_OPTIONS)
        if(DAH_HAVE_STATIC_LIBSTDCXX)
            target_link_options(${target} PRIVATE -static-libstdc++ -static-libgcc)
        else()
            message(STATUS "No static libstdc++ (install libstdc++-static): the C++ runtime stays dynamic")
        endif()
    endif()
    # Nothing is loaded from Homebrew's lib directory at run time any more;
    # without this, a leftover RUNPATH there would make SDL's dlopen of PipeWire
    # or xkbcommon pick Homebrew's copies over the system's.
    # glslang is C++: link with the C++ driver so its runtime comes along (the
    # project itself is C, and the C driver leaves libstdc++ out).
    set_target_properties(${target} PROPERTIES SKIP_BUILD_RPATH ON LINKER_LANGUAGE CXX)
endfunction()
