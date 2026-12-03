#!/usr/bin/env python3
"""Reconstruct the guest wait-for graph at the end of a RECOMP_WAIT_LOG run.

The remaining freeze halts everything rather than spinning, so the question is not
what the walk decoded but which guest thread is blocked on what. The runtime already
logs every wait and every SetEvent; this reads that log after the fact and answers
the one question the flat log cannot: at the moment the run stopped, who was waiting
for whom.

Usage: tools/waitgraph.py <log> [...]

Reports, per log:
  - threads with a START and no END (still waiting when the run ended)
  - for each such wait, the thread that last Set that handle
  - the resulting chain, which is where a lock-ordering or mis-paired event shows up
    as a cycle or as a wait on a handle whose producer is itself waiting
"""

import re
import sys
from collections import defaultdict

RE_START = re.compile(r"\[WAIT\] START tid=(\d+) token=(0x[0-9a-fA-F]+) handle=(0x[0-9a-fA-F]+)")
RE_END = re.compile(r"\[WAIT\] END\s+tid=(\d+) token=(0x[0-9a-fA-F]+) handle=(0x[0-9a-fA-F]+)")
RE_SET = re.compile(r"\[WAIT\] NtSetEvent handle=(0x[0-9a-fA-F]+) .*tid=(\d+)")
RE_WAITRES = re.compile(r"\[WAIT\] NtWaitForSingleObjectEx tid=(\d+) handle=(0x[0-9a-fA-F]+)"
                        r" timeout=(\d+) ms result=(\d+) waited=(\d+) ms")


def analyse(path):
    pending = {}                 # tid -> (handle, token, line)
    last_set = {}                # handle -> (tid, line)
    sets_per_handle = defaultdict(int)
    starts = ends = 0
    timed_out = 0

    with open(path, "r", errors="replace") as fh:
        for n, line in enumerate(fh, 1):
            m = RE_START.search(line)
            if m:
                tid, tok, h = m.groups()
                pending[tid] = (h, tok, n)
                starts += 1
                continue
            m = RE_END.search(line)
            if m:
                tid, tok, h = m.groups()
                if pending.get(tid, (None,))[0] == h:
                    pending.pop(tid, None)
                ends += 1
                continue
            m = RE_SET.search(line)
            if m:
                h, tid = m.groups()
                last_set[h] = (tid, n)
                sets_per_handle[h] += 1
                continue
            m = RE_WAITRES.search(line)
            if m and m.group(4) == "258":     # STATUS_TIMEOUT
                timed_out += 1

    return {
        "pending": pending, "last_set": last_set, "sets": sets_per_handle,
        "starts": starts, "ends": ends, "timeouts": timed_out,
    }


def main(argv):
    for path in argv:
        r = analyse(path)
        print(f"=== {path}")
        print(f"  starts={r['starts']} ends={r['ends']} "
              f"timeouts={r['timeouts']} still_waiting={len(r['pending'])}")
        if not r["pending"]:
            print("  no unmatched waits: the freeze is not a wait-pairing deadlock")
            continue
        # Chain: who waits on what, and who last produced it.
        for tid, (h, tok, ln) in sorted(r["pending"].items()):
            producer = r["last_set"].get(h)
            note = ""
            if producer and producer[0] in r["pending"]:
                note = f"  <-- producer is ALSO waiting on {r['pending'][producer[0]][0]}"
            elif producer is None:
                note = "  <-- never set in this run"
            print(f"  tid={tid} waits on {h} (line {ln}, token {tok}); "
                  f"last set by tid={producer[0] if producer else '-'} "
                  f"x{r['sets'][h]}{note}")
        # Cycles in the wait-for graph.
        tids = set(r["pending"])
        for tid in sorted(tids):
            seen, cur, hops = set(), tid, 0
            while cur and cur in r["pending"] and hops < 12:
                if cur in seen:
                    print(f"  CYCLE involving tid={tid} after {hops} hops")
                    break
                seen.add(cur)
                h = r["pending"][cur][0]
                nxt = r["last_set"].get(h, (None,))[0]
                cur, hops = nxt, hops + 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
