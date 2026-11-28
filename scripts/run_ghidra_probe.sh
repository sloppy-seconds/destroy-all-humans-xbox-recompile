#!/usr/bin/env bash
# Read-only probe: re-open the analyzed project and run ProbeAnalyzers.py.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT="$(dirname "$HERE")"          # the game project (my_xbox_game)
TOOLKIT="${TOOLKIT:-$PROJECT/third_party/xboxrecomp}"

GHIDRA_HOME="${GHIDRA_HOME:-/home/linuxbrew/.linuxbrew/opt/ghidra/libexec}"
export JAVA_HOME="${JAVA_HOME:-/home/linuxbrew/.linuxbrew/opt/openjdk@25/libexec}"

WORK="$TOOLKIT/tools/ghidra_naming/work"
SCRIPT_DIR="$HERE/ghidra_scripts"

# shellcheck disable=SC1091
source "$PROJECT/.venv/bin/activate"

"$GHIDRA_HOME/support/pyghidraRun" -H "$WORK/ghidra_project" dah \
  -process xbe_flat.bin \
  -noanalysis \
  -scriptPath "$SCRIPT_DIR" \
  -postScript ProbeAnalyzers.py 2>&1 | grep -E "^PROBE|ERROR|Exception" | head -60
