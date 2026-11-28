#!/usr/bin/env bash
# Step 4.6b: re-run the Ghidra pass using the XboxDev/ghidra-xbe loader instead
# of the flattened raw image, so the XbeSymbolDatabase and XTLID analyzers can
# name XDK library code. Runs through pyghidraRun -H because the export
# post-script needs PyGhidra (Ghidra 12.2 has no Jython).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT="$(dirname "$HERE")"          # the game project (my_xbox_game)
TOOLKIT="${TOOLKIT:-$PROJECT/third_party/xboxrecomp}"

GHIDRA_HOME="${GHIDRA_HOME:-/home/linuxbrew/.linuxbrew/opt/ghidra/libexec}"
export JAVA_HOME="${JAVA_HOME:-/home/linuxbrew/.linuxbrew/opt/openjdk@25/libexec}"

XBE="${XBE:-$PROJECT/game_files/default.xbe}"
WORK="$TOOLKIT/tools/ghidra_naming/work_xbe"
EXPORT_DIR="$TOOLKIT/tools/ghidra_naming/export_xbe"
SCRIPT_DIR="$HERE/ghidra_scripts"
PROJ_DIR="$WORK/ghidra_project"
PROJ_NAME="dah_xbe"

mkdir -p "$WORK" "$EXPORT_DIR" "$PROJ_DIR"

# shellcheck disable=SC1091
source "$PROJECT/.venv/bin/activate"

echo " XBE        : $XBE"
echo " project    : $PROJ_DIR ($PROJ_NAME)"
echo " export dir : $EXPORT_DIR"

"$GHIDRA_HOME/support/pyghidraRun" -H "$PROJ_DIR" "$PROJ_NAME" \
  -import "$XBE" \
  -overwrite \
  -scriptPath "$SCRIPT_DIR" \
  -preScript SetAnalysisOptions.java \
  -postScript ExportXbeNames.py "$EXPORT_DIR" nodecompile 4000 30

echo "=== export dir ==="
ls -la "$EXPORT_DIR"
