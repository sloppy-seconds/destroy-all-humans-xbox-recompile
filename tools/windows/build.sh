#!/usr/bin/env bash
# Cross-build the Windows .exe in a podman container (tools/windows/Containerfile).
#   tools/windows/build.sh                  dev build (-O0 -g) into build-win/
#   tools/windows/build.sh --release        Release build into build-win-rel/
#   tools/windows/build.sh --rebuild-image  rebuild the container image first
# Output: <build dir>/dah_recomp.exe
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
IMAGE=dah-win-builder
DIR=build-win TYPE=

while [ $# -gt 0 ]; do
  case "$1" in
    --rebuild-image) podman build -t "$IMAGE" -f "$PROJ/tools/windows/Containerfile" "$PROJ/tools/windows"; shift ;;
    --release) DIR=build-win-rel TYPE=Release; shift ;;
    *) break ;;
  esac
done
podman image exists "$IMAGE" ||
  podman build -t "$IMAGE" -f "$PROJ/tools/windows/Containerfile" "$PROJ/tools/windows"

# :Z relabels for SELinux; --userns=keep-id makes the files ours, not root's.
exec podman run --rm --userns=keep-id -v "$PROJ:/src:Z" -w /src \
  -e DIR="$DIR" -e TYPE="$TYPE" "$IMAGE" bash -c '
  set -e
  [ -f "$DIR/build.ninja" ] || cmake -G Ninja -B "$DIR" \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/x86_64-w64-mingw32.cmake \
      ${TYPE:+-DCMAKE_BUILD_TYPE=$TYPE}
  cmake --build "$DIR" -j"$(nproc)" "$@"
' bash "$@"
