#!/usr/bin/env bash
# Cross-build an arm64 Linux binary in podman (tools/arm64/Containerfile).
#   tools/arm64/build.sh [--release] [--rebuild-image]
# Output: build-arm64/dah_recomp (or build-arm64-rel/), plus the image's arm64
# sysroot exported once to /var/tmp/dah-arm64/sysroot for tools/arm64/run.sh.
#
# Headless only: the image has no X11, Wayland or ALSA headers, so SDL is built
# as a console build (no window, no audio device) and its "Unable to find the
# alsa development library" warning is expected here. The run is for checking
# arm64 code generation on the CPU path, not for the window.
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
IMAGE=dah-arm64-builder
DIR=build-arm64 TYPE=
while [ $# -gt 0 ]; do
  case "$1" in
    --rebuild-image) podman build -t "$IMAGE" -f "$PROJ/tools/arm64/Containerfile" "$PROJ/tools/arm64"; shift ;;
    --release) DIR=build-arm64-rel TYPE=Release; shift ;;
    *) break ;;
  esac
done
podman image exists "$IMAGE" ||
  podman build -t "$IMAGE" -f "$PROJ/tools/arm64/Containerfile" "$PROJ/tools/arm64"

SYS=/var/tmp/dah-arm64/sysroot
if [ ! -e "$SYS/lib/ld-linux-aarch64.so.1" ]; then
  mkdir -p "$SYS"
  podman run --rm --userns=keep-id -v "$SYS:/out:Z" "$IMAGE" \
    cp -a /usr/aarch64-linux-gnu/lib /out/
fi

exec podman run --rm --userns=keep-id -v "$PROJ:/src:Z" -w /src \
  -e DIR="$DIR" -e TYPE="$TYPE" "$IMAGE" bash -c '
  set -e
  [ -f "$DIR/build.ninja" ] || cmake -G Ninja -B "$DIR" \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/aarch64-linux-gnu-clang.cmake \
      ${TYPE:+-DCMAKE_BUILD_TYPE=$TYPE} \
      -DSDL_UNIX_CONSOLE_BUILD=ON
  cmake --build "$DIR" -j"$(nproc)" "$@"
' bash "$@"
