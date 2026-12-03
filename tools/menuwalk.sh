#!/usr/bin/env bash
# Walk the game's menus with a picture of every second.
#
# The point is to drive navigation from what the screen actually shows instead of
# from a blind key schedule: dump the framebuffer once per second, assemble a
# labelled contact sheet, read it, then decide what input comes next.
#
# Uses the emulator's own dump path, not the desktop: RECOMP_FB_DUMP writes the
# CPU rasteriser's surface, so it is immune to window overlap, to spectacle's
# asynchronous write, and to whatever else is on screen. RECOMP_FB_DUMP_FLIPS=1
# dumps every presented frame; those are subsampled to ~1/sec afterwards.
#
# Canonical reference frames from the xemu playthrough are extracted by
# tools/refwalk.sh; compare the two sheets to tell a rendering bug from a
# navigation failure.
#
# Usage: tools/menuwalk.sh [seconds] [key-schedule] [outdir]
set -u
PROJ=$(cd "$(dirname "$0")/.." && pwd)
SECS=${1:-130}
KEY=${2-'0x0D:120:12000:5'}
OUT=${3:-/var/tmp/menuwalk}
cd "$PROJ" || exit 1

pkill -x dah_recomp 2>/dev/null; sleep 1
rm -rf "$OUT"; mkdir -p "$OUT/frames" "$OUT/sec"

RECOMP_HEADLESS=1 RECOMP_FB_DUMP="$OUT/frames/f" RECOMP_FB_DUMP_FLIPS=1 \
DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 RECOMP_VBLANK=immediate \
RECOMP_KEY_PRESS="$KEY" \
    timeout "$SECS" ./build/dah_recomp >"$OUT/log" 2>&1 </dev/null

mapfile -t files < <(ls "$OUT"/frames/f*.bmp 2>/dev/null | sort)
n=${#files[@]}
if [ "$n" -eq 0 ]; then
    echo "no frames dumped; see $OUT/log" >&2
    exit 1
fi
stride=$(( n / SECS )); [ "$stride" -lt 1 ] && stride=1

i=0; kept=0
for f in "${files[@]}"; do
    if [ $(( i % stride )) -eq 0 ]; then
        kept=$(( kept + 1 ))
        cp "$f" "$OUT/sec/$(printf '%03d' "$kept").bmp"
    fi
    i=$(( i + 1 ))
done

echo "frames=$n kept=$kept stride=$stride"
echo "last: $(grep -oE '[0-9.]+ fps \([0-9]+ flips\)' "$OUT/log" | tail -1)"
echo "badtargets: $(grep -oE 'totals: [0-9]+ bad targets' "$OUT/log" | grep -oE '[0-9]+' | tail -1)"

# Contact sheets, 66 tiles each, labelled with the kept index (~seconds).
per=66
split -l "$per" -d -a 3 <(ls "$OUT"/sec/*.bmp | sort) "$OUT/sec/split_" 2>/dev/null
for s in "$OUT"/sec/split_*; do
    tag=$(basename "$s" | sed 's/split_//')
    magick montage $(cat "$s") -tile 11x6 -geometry 200x150+1+1 \
        -background black -label "%f" -pointsize 11 \
        "$OUT/sheet_$tag.png" 2>/dev/null && \
        magick "$OUT/sheet_$tag.png" -depth 8 "$OUT/sheet_$tag"8.png 2>/dev/null
    echo "sheet: $OUT/sheet_$tag.png"
done
