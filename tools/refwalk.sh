#!/usr/bin/env bash
# Extract labelled contact sheets from a reference playthrough video (xemu), so
# our captured screens have a canonical thing to be compared against.
#
# Pairs with tools/menuwalk.sh, which produces the same kind of sheet from our
# own emulator. Reading the two side by side is what separates "this screen
# renders wrong" from "we never got to this screen".
#
# Usage: tools/refwalk.sh [video] [fps] [outdir]
set -u
VIDEO=${1:-$HOME/Videos/Screencasts/Screencast_20261201_062921.webm}
FPS=${2:-1}
OUT=${3:-/var/tmp/refwalk}
[ -f "$VIDEO" ] || { echo "no video: $VIDEO" >&2; exit 1; }

rm -rf "$OUT"; mkdir -p "$OUT/x"
ffmpeg -y -loglevel error -i "$VIDEO" -vf "fps=$FPS" "$OUT/x/x%03d.png" || exit 1

mapfile -t files < <(ls "$OUT"/x/x*.png | sort)
echo "frames=${#files[@]}  (1 per ${FPS}s of video)"

per=66
split -l "$per" -d -a 3 <(ls "$OUT"/x/x*.png | sort) "$OUT/split_" 2>/dev/null
for s in "$OUT"/split_*; do
    tag=$(basename "$s" | sed 's/split_//')
    magick montage $(cat "$s") -tile 11x6 -geometry 170x131+1+1 \
        -background black -label "%f" -pointsize 10 \
        "$OUT/sheet_$tag.png" 2>/dev/null && \
        magick "$OUT/sheet_$tag.png" -depth 8 "$OUT/sheet_$tag"8.png 2>/dev/null
    echo "sheet: $OUT/sheet_$tag.png"
done
