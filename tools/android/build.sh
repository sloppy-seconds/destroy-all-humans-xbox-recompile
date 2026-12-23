#!/usr/bin/env bash
# Build the game's native library for Android (arm64-v8a) with the NDK.
#   tools/android/build.sh [--vr] [-- extra cmake --build args]
# --vr builds the OpenXR one (-DDAH_SDL3_XR=ON, SDL's 3.5.2 preview) in build-android-vr.
# Output: build-android[-vr]/libmain.so with symbols, and the stripped copy the APK
# takes, android/app/src/{flat,vr}/jniLibs/arm64-v8a/libmain.so (gitignored).
#
# ANDROID_NDK_HOME names the NDK: r28c, the revision SDL's own Android project pins
# (android/README.md has its terms). tools/android/apk.sh runs this in a container
# that has it, and the linker the fast build wants (CMakeLists.txt).
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
NDK=${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME, or use tools/android/apk.sh}
API=${ANDROID_API:-29}
DIR=build-android FLAVOUR=flat XR=OFF
[ "${1:-}" = --vr ] && { DIR=build-android-vr FLAVOUR=vr XR=ON; shift; }
[ "${1:-}" = -- ] && shift
[ -f "$NDK/build/cmake/android.toolchain.cmake" ] || { echo "no NDK at $NDK" >&2; exit 1; }
cd "$PROJ"
[ -f "$DIR/build.ninja" ] || cmake -G Ninja -S . -B "$DIR" \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM="android-$API" -DANDROID_STL=c++_static \
    -DCMAKE_BUILD_TYPE=Release -DDAH_SDL3_XR="$XR"
cmake --build "$DIR" --target dah_recomp -j"${JOBS:-$(nproc)}" "$@"

OUT=android/app/src/$FLAVOUR/jniLibs/arm64-v8a
mkdir -p "$OUT"
"$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" --strip-unneeded \
    -o "$OUT/libmain.so" "$DIR/libmain.so"
ls -l "$DIR/libmain.so" "$OUT/libmain.so"
