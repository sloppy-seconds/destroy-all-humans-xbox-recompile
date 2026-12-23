#!/usr/bin/env bash
# Records the jetpack cluster's edges on a route (DAH_READABLE_LEAFLOG, the cluster's
# readable C live) and makes the page's session from it:
#   /var/tmp/dah-rec/<name>/jetpack.json  ->  web/render/jetpack.html?session=<name>
#
#   tools/record_jetpack_session.sh [name] [route] [seconds]
# defaults: farm_jetpack tools/routes/farm_jetpack.txt 300. Needs build/dah_recomp and
# the player's saves (copied to a scratch DAH_SAVE_DIR; the real ones are never written).
set -euo pipefail
cd "$(dirname "$0")/.."
NAME=${1:-farm_jetpack}; ROUTE=${2:-tools/routes/farm_jetpack.txt}; SECS=${3:-300}
OUT=/var/tmp/dah-jet-$NAME; SESS=${DAH_SESSION:-/var/tmp/dah-rec}/$NAME
rm -rf "$OUT" "$OUT.saves"; mkdir -p "$OUT" "$SESS"
cp -r ~/.local/share/SloppySeconds/DestroyAllHumans/saves "$OUT.saves"

# the movement object, its type and character, the world's clock and the ground query
W='@0x286768:0x4,@0x286768/0:0x14,@0x286768/0+0x3050:0x4,@0x286768/0/0x3050:0x4,@0x286768/0/0x3050/0+0x30:0x4,@0x286768/0/0x3050/0/0x30+0x34:0x4'
SPAN="0x114,0x28:0x58,0x28/0x8:0x1E0,0xC0:0x500,0xC0/0x1C:0x280,0xCC:0x70,$W,0xC0/0x12C:0x70"
ENTRY=0x54680,0x4F800,0x4F9E0,0x4FB50,0x4FBA0,0x4FBF0
INNER=0x4FC30,0x4F5C0,0x4F7D0,0x4FFD0,0x50120,0x50300,0x503D0,0x504E0,0x505E0,0x4F6B0,0x991A0

env -u WAYLAND_DISPLAY -u DISPLAY DAH_SAVE_DIR="$OUT.saves" RECOMP_HEADLESS=1 DAH_GPU_NOWIN=1 \
  DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 RECOMP_MISSING_FILES=1 DAH_INTRO=0 DAH_ROUTE="$ROUTE" \
  DAH_READABLE=on DAH_READABLE_ONLY="$ENTRY,$INNER" \
  DAH_READABLE_LEAFLOG="$OUT/leaf.log" DAH_READABLE_LEAFLOG_ENTRY="$ENTRY" DAH_READABLE_LEAFLOG_INNER="$INNER" \
  DAH_READABLE_LEAFLOG_SUBJECT=0x54680:0xC4 DAH_READABLE_LEAFLOG_SPAN="$SPAN" \
  DAH_READABLE_LEAFLOG_ECX_SPAN="0x2B0,0x4C:0x10,0x6C/0x138:0x60,0x6C/0x138/0x58+0x1B0:0x4,@0x286768/0+0x303C:0x4" \
  'DAH_READABLE_LEAFLOG_EXTRA=0x4F800=$0:0x10' \
  timeout "$SECS" ./build/dah_recomp > "$OUT/log" 2>&1 || true
echo "$(grep -oE '\[ROUTE\] loop +[0-9]+' "$OUT/log" | tail -1) fatal $(grep -c 'dumped core' "$OUT/log" || true) warnings $(grep -c '^Warning:' "$OUT/log" || true)"

cd web/headless
node tools/jetpack-replay.ts --composed "$OUT/leaf.log"
node tools/jetpack-session.ts "$OUT/leaf.log" "$SESS/jetpack.json"
