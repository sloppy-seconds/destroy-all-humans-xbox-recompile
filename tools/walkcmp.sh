#!/bin/bash
# Boot to the title screen under each walk mode, no key input, and compare how
# far each gets. The question is whether reverting the dma-walk default is free.
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
for w in segment dma; do
    pkill -x dah_recomp 2>/dev/null; sleep 1
    : > "/var/tmp/walk-$w.log"
    RECOMP_HEADLESS=1 RECOMP_PB_WALK=$w RECOMP_FB_DUMP="/var/tmp/walk-$w" \
        RECOMP_FB_DUMP_FLIPS=600 \
        timeout 45 ./build/dah_recomp > "/var/tmp/walk-$w.log" 2>&1
    f=$(grep -oE "[0-9.]+ fps \([0-9]+ flips\)" "/var/tmp/walk-$w.log" | tail -1)
    sem=$(grep -c "GPU semaphore" "/var/tmp/walk-$w.log")
    echo "WALK=$w: ${f:-no-fps}  semlines=$sem"
done
