#!/usr/bin/env bash
# Print a one-line signature for the fatal fault in each log, so runs group by
# fault instead of by "it crashed".
#
# A [CRASH] block is fatal when it is not followed by "attributed to MMIO": the
# handler reports first, then asks the MMIO dispatcher, and only prints that
# line when the fault was decoded and stepped over. A fatal block re-raises and
# the process dies.
#
# The signature is the first few named host frames of the LAST fatal block,
# which is the one that killed the process.
#
#   tools/crashclass.sh /var/tmp/dah-crashloop/gate0.*.log
set -u
for log in "$@"; do
    awk -v tag="$(basename "$log")" '
    /^\[CRASH\] signal/ {
        if (inblk && fatal && nf > 0) last = frames
        inblk = 1; fatal = 1; nf = 0; frames = ""
        next
    }
    inblk && /^\[CRASH\] attributed to MMIO/ { fatal = 0; next }
    inblk && /dah_recomp\(/ && nf < 5 {
        s = $0
        sub(/.*dah_recomp\(/, "", s); sub(/\).*/, "", s)
        if (s ~ /^\[/) next                       # unnamed frame, skip
        frames = frames " " s; nf++
    }
    END {
        if (inblk && fatal && nf > 0) last = frames
        if (last == "") print tag, "no-fatal-crash"
        else            print tag, last
    }' "$log"
done
