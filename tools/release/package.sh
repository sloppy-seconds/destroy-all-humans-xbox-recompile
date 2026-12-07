#!/usr/bin/env bash
# Package one platform's release build: the binary, the licence texts, a short
# README for players. Used by .github/workflows/release.yml and by hand.
#
#   tools/release/package.sh linux|windows|macos BUILD_DIR VERSION [OUTDIR]
#
# Writes OUTDIR/dah-recomp-VERSION-PLATFORM.{tar.gz,zip} (default OUTDIR: dist)
# and prints its path. Nothing from game_files/ goes in: players bring their disc.
set -euo pipefail
OS=${1:?linux|windows|macos}; BUILD=${2:?build dir}; VER=${3:?version}; OUT=${4:-dist}
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
NAME=dah-recomp-$VER-$OS
case $OS in
  linux)   EXE=dah_recomp;     ARCH=tar.gz ;;
  macos)   EXE=dah_recomp;     ARCH=tar.gz ;;
  windows) EXE=dah_recomp.exe; ARCH=zip ;;
  *) echo "unknown platform $OS" >&2; exit 1 ;;
esac
[ -f "$BUILD/$EXE" ] || { echo "no $BUILD/$EXE" >&2; exit 1; }

STAGE=$(mktemp -d); trap 'rm -rf "$STAGE"' EXIT
D=$STAGE/$NAME; mkdir -p "$D/licenses"
cp "$BUILD/$EXE" "$D/"
case $OS in
  linux)   strip "$D/$EXE" ;;
  windows) "${STRIP:-x86_64-w64-mingw32-strip}" "$D/$EXE" ;;
  macos)   strip -x "$D/$EXE"; codesign --force -s - "$D/$EXE" ;;  # arm64 needs a signature; ad hoc
esac
# Portable by default: saves and settings live beside the binary, so the folder
# is the whole install. Delete portable.txt to use the per-user data folder.
echo "Saves and settings live in this folder. Delete this file to keep them in your user data folder instead." > "$D/portable.txt"

lic() { if [ -f "$1" ]; then cp "$1" "$D/licenses/$2"; fi; }  # absent on this platform: skip
lic "$PROJ/LICENSE"                                  this-project-MIT.txt
lic "$PROJ/third_party/xboxrecomp/LICENSE"           xboxrecomp.txt
lic "$PROJ/third_party/xboxrecomp/LICENSES/LGPL-2.1.txt" xboxrecomp-xemu-derived-LGPL-2.1.txt
lic "$BUILD/_deps/dah_sdl3-src/LICENSE.txt"          SDL3-zlib.txt
lic "$BUILD/_deps/dah_glslang-src/LICENSE.txt"       glslang.txt
lic "$BUILD/_deps/dah_spirv_cross-src/LICENSE"       SPIRV-Cross-Apache-2.0.txt
sed -n '/SPDX-License-Identifier/,/^\*\//p' "$PROJ/third_party/pl_mpeg/pl_mpeg.h" > "$D/licenses/pl_mpeg-MIT.txt"

if [ "$OS" = windows ]; then
  # The Win32 file backend cannot read disc images yet (docs/release-builds-plan.md).
  GAME="Windows: a disc image (.iso) does NOT work yet. Extract your disc into a
folder (it holds default.xbe, blocks, movies), put that folder here named
game, or start the program and choose the folder when asked."
else
  GAME="Put your disc image (.iso) in this folder, or start the program and
choose it when asked; it is remembered. An extracted disc folder works too."
fi
cat > "$D/README.txt" <<EOF
Destroy All Humans! -- static recompilation, version $VER ($OS)

This is not the game. It runs YOUR OWN copy of Destroy All Humans! for the
original Xbox (NTSC/USA release).

$GAME

Start: $EXE (double-click). F1 in the game window opens the graphics menu.
Keyboard: W/A/S/D move, arrows D-pad, Enter START, Backspace BACK,
Z/X/C/V the A/B/X/Y buttons.

Needs a GPU with Vulkan (Linux, Windows) or Metal (macOS).
An AI-assisted project; source and issues: the project's GitHub page.
Licences of the parts this binary contains: licenses/.
EOF

mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
case $ARCH in
  tar.gz) tar -C "$STAGE" -czf "$OUT/$NAME.tar.gz" "$NAME"; echo "$OUT/$NAME.tar.gz" ;;
  zip)    (cd "$STAGE" && zip -qr "$OUT/$NAME.zip" "$NAME"); echo "$OUT/$NAME.zip" ;;
esac
