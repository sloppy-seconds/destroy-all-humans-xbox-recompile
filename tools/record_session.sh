#!/usr/bin/env bash
# Record a live play session with every capture on at once:
#
#   DAH_ROUTE_RECORD   input as a route file: <loops> <buttons> [lx ly rx ry], run-length
#   DAH_SCENE_TRACE    the scene trace (P/Q/N/T/M lines) in the same process
#   DAH_SHOT_AT        one screenshot per second, shots/shotN.png
#
# Everything lands in one directory, on one clock: the input file counts polls,
# the trace counts flips (same counter), and shot N is second N of the session.
# That is what makes the three joinable after the fact.
#
# TRACE THE LIVE SESSION. Do not record-then-replay when the question is "what
# did the player cause": the game is not deterministic across runs, so a replay
# diverges — camera, AI, whether the gun even fires — and its trace then
# describes a session that never happened. A real example: a replay analysis
# concluded "weapon fire starts no clips" because the replay never fired the
# gun; the live capture showed the fire pair every trigger press. Replay is
# only for input-timed questions (which route window a clip started in), where
# the T markers matter more than state fidelity.
#
# Usage: tools/record_session.sh [name]        (default: session-<HHMMSS>)
# Output: /var/tmp/dah-rec/<name>/
#   input.txt   the recorded route
#   scene.txt   the scene trace
#   shots/      screenshot per second (cap 500 s; SHOT_MAX in src/dah_gpu_sdl3.c)
#   run.log     game stderr
#
# Analyze afterwards with tools/session-map.mjs and tools/session-clips.mjs.
set -u
PROJ=$(cd "$(dirname "$0")/.." && pwd)
NAME=${1:-session-$(date +%H%M%S)}
DIR=${2:-/var/tmp/dah-rec/$NAME}
mkdir -p "$DIR/shots"
cd "$PROJ" || exit 1
echo "recording to $DIR (500 s of screenshots); Ctrl-C in the game window stops"
EXTRA_ENV="DAH_ROUTE_RECORD=$DIR/input.txt DAH_SCENE_TRACE=$DIR/scene.txt DAH_SHOT_DIR=$DIR/shots DAH_SHOT_AT=$(seq -s, 1 500)" \
  INTRO=0 exec tools/play.sh "$DIR/run.log"
