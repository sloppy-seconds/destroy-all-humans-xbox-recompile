#!/usr/bin/env bash
# Linux port of xboxrecomp/tools/ghidra_naming/run_ghidra.sh.
# The upstream script drives analyzeHeadless.bat (Windows) and a Jython
# post-script; Ghidra 12.2 dropped Jython, so this uses the POSIX
# analyzeHeadless and a PyGhidra copy of the export script.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT="$(dirname "$HERE")"          # the game project (my_xbox_game)
TOOLKIT="${TOOLKIT:-$PROJECT/third_party/xboxrecomp}"
XBE="${XBE:-$PROJECT/game_files/default.xbe}"
PYTHON="$PROJECT/.venv/bin/python"

GHIDRA_HOME="${GHIDRA_HOME:-/home/linuxbrew/.linuxbrew/opt/ghidra/libexec}"
export JAVA_HOME="${JAVA_HOME:-/home/linuxbrew/.linuxbrew/opt/openjdk@25/libexec}"

WORK="$TOOLKIT/tools/ghidra_naming/work"
EXPORT_DIR="$TOOLKIT/tools/ghidra_naming/export"
SCRIPT_DIR="$HERE/ghidra_scripts"
FLAT="$WORK/xbe_flat.bin"
PROJ_DIR="$WORK/ghidra_project"
PROJ_NAME="dah"
HEADLESS="$GHIDRA_HOME/support/analyzeHeadless"

mkdir -p "$WORK" "$EXPORT_DIR" "$PROJ_DIR"

# Flat raw image (idempotent) - Ghidra has no XBE loader built in, so this is
# the fallback path; run_ghidra_xbe.sh uses the ghidra-xbe extension instead.
"$PYTHON" "$TOOLKIT/tools/ghidra_naming/extract_for_ghidra.py" "$XBE" --out-dir "$WORK"

echo " GHIDRA_HOME : $GHIDRA_HOME"
echo " JAVA_HOME   : $JAVA_HOME"
echo " flat image  : $FLAT"
echo " export dir  : $EXPORT_DIR"

"$HEADLESS" "$PROJ_DIR" "$PROJ_NAME" \
  -import "$FLAT" \
  -loader BinaryLoader \
  -loader-baseAddr 0x10000 \
  -processor "x86:LE:32:default" \
  -cspec windows \
  -overwrite \
  -scriptPath "$SCRIPT_DIR" \
  -preScript SetAnalysisOptions.java \
  -postScript ExportXbeNames.py "$EXPORT_DIR" nodecompile 4000 30

echo "=== export dir ==="
ls -la "$EXPORT_DIR"
