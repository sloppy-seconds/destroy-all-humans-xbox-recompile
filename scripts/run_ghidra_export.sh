#!/usr/bin/env bash
# Step 4.6 export pass: re-open the already-analyzed Ghidra project and run
# ExportXbeNames.py. Ghidra 12.2 has no Jython, so the .py post-script must run
# under PyGhidra, which means launching through pyghidraRun -H (that boots
# AnalyzeHeadless inside CPython) instead of support/analyzeHeadless.
#
# Prereq: PyGhidra installed in the active venv (installed from the wheel bundled
# in <ghidra>/Ghidra/Features/PyGhidra/pypkg/dist).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT="$(dirname "$HERE")"          # the game project (my_xbox_game)
TOOLKIT="${TOOLKIT:-$PROJECT/third_party/xboxrecomp}"

GHIDRA_HOME="${GHIDRA_HOME:-/home/linuxbrew/.linuxbrew/opt/ghidra/libexec}"
export JAVA_HOME="${JAVA_HOME:-/home/linuxbrew/.linuxbrew/opt/openjdk@25/libexec}"
export PYGHIDRA_JAVA_OPTIONS="${PYGHIDRA_JAVA_OPTIONS:--Xmx6g}"

WORK="$TOOLKIT/tools/ghidra_naming/work"
EXPORT_DIR="$TOOLKIT/tools/ghidra_naming/export"
SCRIPT_DIR="$HERE/ghidra_scripts"
PROJ_DIR="$WORK/ghidra_project"
PROJ_NAME="dah"

# shellcheck disable=SC1091
source "$PROJECT/.venv/bin/activate"
python3 -c "import pyghidra" || { echo "PyGhidra not importable in venv"; exit 1; }

echo " GHIDRA_HOME : $GHIDRA_HOME"
echo " python      : $(command -v python3)"
echo " export dir  : $EXPORT_DIR"

"$GHIDRA_HOME/support/pyghidraRun" -H "$PROJ_DIR" "$PROJ_NAME" \
  -process xbe_flat.bin \
  -noanalysis \
  -scriptPath "$SCRIPT_DIR" \
  -postScript ExportXbeNames.py "$EXPORT_DIR" nodecompile 4000 30

echo "=== export dir ==="
ls -la "$EXPORT_DIR"
