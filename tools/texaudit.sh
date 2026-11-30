#!/bin/bash
# Compare the GPU path's decoded textures against the CPU rasteriser's dump of
# the same guest address. Matching by address is the whole point: a per-texture
# mean is meaningless unless both sides are looking at the same bytes.
cd /var/tmp || exit 1
printf "%-12s %-10s %-8s %-8s %s\n" ADDR SIZE CPU GPU VERDICT
match=0; differ=0; only=0
for g in td3/f.src*.ppm; do
    base=$(basename "$g")
    # f.src<fmt>-<W>x<H>-<ADDR>.ppm
    addr=$(echo "$base" | sed -E 's/.*-([0-9A-F]{8})\.ppm/\1/')
    size=$(echo "$base" | sed -E 's/.*src[0-9A-F]+-([0-9]+x[0-9]+)-.*/\1/')
    c=$(ls ctx/*_"${addr}"_*.bmp 2>/dev/null | head -1)
    if [ -z "$c" ]; then
        continue
    fi
    gm=$(magick "$g" -resize 1x1! -format "%[fx:mean]" info: 2>/dev/null)
    cm=$(magick "$c" -resize 1x1! -format "%[fx:mean]" info: 2>/dev/null)
    d=$(python3 -c "print(f'{abs(${gm}-${cm}):.4f}')" 2>/dev/null)
    ok=$(python3 -c "print('match' if abs(${gm}-${cm}) < 0.02 else 'DIFFER')" 2>/dev/null)
    printf "%-12s %-10s %-8s %-8s %s\n" "$addr" "$size" "$cm" "$gm" "$ok"
    if [ "$ok" = "match" ]; then match=$((match+1)); else differ=$((differ+1)); fi
done
echo
echo "matching: $match   differing: $differ"
