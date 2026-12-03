#!/usr/bin/env bash
# Compare hanger visuals under each pushbuffer walk mode.
#
# tools/walkcmp.sh boots to the title screen and compares how far each walk gets.
# That cannot see the bug this looks for: scene content from the title screen
# leaking into the hanger (saucer, logo, a second Earth) plus textures that bind
# wrong or not at all. Flip counts are blind to that; only the image shows it.
#
# Capture uses RECOMP_FB_DUMP_FLIPS' touch-file gate: frames are dumped only
# while the named file exists, so a run can start capturing at the hanger instead
# of writing gigabytes of menus first.
#
# Usage: tools/hangercmp.sh [runs-per-mode] [seconds] [capture-at-seconds] [capture-for-seconds]
set -u
PROJ=$(cd "$(dirname "$0")/.." && pwd)
N=${1:-3}
SECS=${2:-120}
AT=${3:-75}
CAP=${4:-6}
cd "$PROJ" || exit 1

for w in dma segment; do
    for i in $(seq 1 "$N"); do
        pkill -x dah_recomp 2>/dev/null; sleep 1
        out=/var/tmp/hangercmp/$w-$i
        rm -rf "$out"; mkdir -p "$out"
        flag="$out/cap.on"

        # Capture window: open it, let frames land, close it. A window rather
        # than an instant, because runs reach the hanger at different times and a
        # one-shot capture compares the title screen in one run against the
        # hanger in another and proves nothing.
        ( sleep "$AT"; touch "$flag"; sleep "$CAP"; rm -f "$flag" ) &
        watcher=$!

        RECOMP_HEADLESS=1 RECOMP_PB_WALK="$w" \
        RECOMP_FB_DUMP="$out/f" RECOMP_FB_DUMP_FLIPS="$flag" \
        DAH_RAM_ACK=0x80774810:3 DAH_GPU_SDL3=1 RECOMP_VBLANK=immediate \
        RECOMP_KEY_PRESS='0x0D:120:12000:5' \
            timeout "$SECS" ./build/dah_recomp >"$out/log" 2>&1 </dev/null

        wait "$watcher" 2>/dev/null

        last=$(ls -t "$out"/cap_*.bmp "$out"/*.bmp 2>/dev/null | head -1)
        [ -n "${last:-}" ] && magick "$last" "$out/last.png" 2>/dev/null
        printf 'walk=%-8s run=%s %-16s badtargets=%-4s refused=%-4s dumps=%-3s img=%s\n' \
            "$w" "$i" \
            "$(grep -oE '\([0-9]+ flips\)' "$out/log" | tail -1)" \
            "$(grep -oE 'totals: [0-9]+ bad targets' "$out/log" | grep -oE '[0-9]+' | tail -1)" \
            "$(grep -c 'REFUSING' "$out/log")" \
            "$(ls "$out"/*.bmp 2>/dev/null | wc -l)" \
            "${last:-NONE}"
    done
done
