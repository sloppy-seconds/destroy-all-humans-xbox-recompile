#!/usr/bin/env python3
"""Compare the game's binding calls with the headless engine's, for one group.

Verification 4 of docs/lua-engine-plan.md. Inputs:
  * the game's trace (src/dah_lua_trace.c, DAH_LUA_TRACE=<file>): C/G lines;
  * the headless engine's call log (web/headless, game_files/headless/*.calls.jsonl).

    .venv/bin/python -I tools/lua_trace_compare.py GAME_TRACE HEADLESS_JSONL \
        [--group N] [--frames N] [--first N]

--group picks the game's Nth group switch (0-based; default the last), --frames the
window after entering it (default: as long as the headless log). Game calls are
named through web/headless/src/bindings.generated.ts by (C function, selector),
the way the headless engine names them; calls into Lua's own libraries are
dropped, since the headless log does not record them.

Prints counts and engine binding names only (the names are the executable's).
"""
import argparse
import collections
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "web", "headless", "src", "bindings.generated.ts")


def catalogue():
    """{(func, crc or None): key}, and {func: [keys]} for selector-less lookups."""
    by_sel, by_func = {}, collections.defaultdict(list)
    pat = re.compile(r'key: "([^"]+)".*?func: 0x([0-9A-F]+), crc: (0x[0-9A-F]+|null)')
    for line in open(GEN):
        m = pat.search(line)
        if not m:
            continue
        key, func = m.group(1), int(m.group(2), 16)
        crc = None if m.group(3) == "null" else int(m.group(3), 16)
        by_sel.setdefault((func, crc), key)
        by_func[func].append(key)
    return by_sel, by_func


def merged_labels(by_sel, by_func):
    """{key: label} for bindings a trace cannot tell apart: several selector-less
    bindings on one C function (camera.GetCurrent and GetDebug get the camera
    manager as their upvalue, not a CRC; 0x0C7CA0 is one empty function behind 14
    names). Both sides are counted under the shared label."""
    out = {}
    for func, keys in by_func.items():
        bare = sorted({k for k in keys if (func, None) in by_sel and by_sel.get((func, None)) is not None
                       and k not in {v for (f, c), v in by_sel.items() if f == func and c is not None}})
        if len(bare) > 1:
            label = "{%s}" % "|".join(bare) if len(bare) <= 3 else "{0x%06X: %d names}" % (func, len(bare))
            for k in bare:
                out[k] = label
    return out


def game_calls(path, group, frames, by_sel, by_func, merged):
    starts, events = [], []
    for line in open(path):
        p = line.split()
        if not p:
            continue
        if p[0] == "G" and len(p) == 2:
            starts.append(int(p[1]))
            events.append(("G", int(p[1])))
        elif p[0] == "C" and len(p) == 5:
            events.append(("C", int(p[1]), int(p[2], 16),
                           None if p[3] == "-" else int(p[3], 16), int(p[4])))
    if not starts:
        sys.exit("no group switch in the game trace")
    g = starts[group]
    out, unnamed, nth, seen = [], collections.Counter(), -1, False
    for e in events:
        if e[0] == "G":
            nth += 1
            seen = nth == (group % len(starts))
            continue
        if not seen:
            continue
        _, fr, func, sel, nargs = e
        if frames is not None and fr - g >= frames:
            break
        key = by_sel.get((func, sel))
        if key is None and len(set(by_func.get(func, ()))) == 1:
            key = by_func[func][0]
        if key is None and func in by_func:
            labels = {merged.get(k) for k in by_func[func]} - {None}
            if len(labels) == 1:
                key = labels.pop()
        if key is None:
            if func in by_func:
                unnamed[(func, sel)] += 1
            continue                       # Lua's own libraries
        out.append((fr - g, merged.get(key, key), nargs))
    return out, unnamed, g


def headless_calls(path, frames, merged):
    out = []
    for line in open(path):
        r = json.loads(line)
        k = r.get("key", "")
        if k.startswith("#"):
            continue
        if frames is not None and r.get("frame", 0) >= frames:
            break
        out.append((r.get("frame", 0), merged.get(k, k), len(r.get("args", []))))
    return out


def first_order(calls):
    seen, order = set(), []
    for _, k, _ in calls:
        if k not in seen:
            seen.add(k)
            order.append(k)
    return order


def lcs(a, b):
    prev = [0] * (len(b) + 1)
    for x in a:
        cur = [0]
        for j, y in enumerate(b):
            cur.append(prev[j] + 1 if x == y else max(prev[j + 1], cur[j]))
        prev = cur
    return prev[-1]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("game")
    ap.add_argument("headless")
    ap.add_argument("--group", type=int, default=-1)
    ap.add_argument("--frames", type=int, default=None)
    ap.add_argument("--first", type=int, default=200,
                    help="calls compared in order from the group's start")
    a = ap.parse_args()
    by_sel, by_func = catalogue()
    merged = merged_labels(by_sel, by_func)
    h = headless_calls(a.headless, a.frames, merged)
    frames = a.frames if a.frames is not None else (h[-1][0] + 1 if h else 0)
    g, unnamed, gstart = game_calls(a.game, a.group, frames, by_sel, by_func, merged)
    print("window: %d frames from the game's group switch at frame %d" % (frames, gstart))
    print("calls: game %d, headless %d" % (len(g), len(h)))
    if unnamed:
        print("game calls to a catalogued C function with an unknown selector: %d (%d pairs)"
              % (sum(unnamed.values()), len(unnamed)))

    # the opening: call by call from the group's start
    n = min(a.first, len(g), len(h))
    div = next((i for i in range(n) if g[i][1] != h[i][1]), None)
    print("opening: first %d calls identical in order%s" % (
        n if div is None else div,
        "" if div is None else "; first difference at call %d: game %s (frame %d), headless %s (frame %d)"
        % (div, g[div][1], g[div][0], h[div][1], h[div][0])))
    nargs_diff = sum(1 for i in range(div if div is not None else n) if g[i][2] != h[i][2])
    print("   of those, argument counts differ in %d" % nargs_diff)

    # which bindings, how often
    cg, ch = collections.Counter(k for _, k, _ in g), collections.Counter(k for _, k, _ in h)
    both = set(cg) & set(ch)
    print("bindings called: game %d, headless %d, both %d" % (len(cg), len(ch), len(both)))
    only_g, only_h = sorted(set(cg) - set(ch)), sorted(set(ch) - set(cg))
    print("only in the game (%d): %s" % (len(only_g), ", ".join(
        "%s x%d" % (k, cg[k]) for k in sorted(only_g, key=lambda k: -cg[k]))))
    print("only headless (%d): %s" % (len(only_h), ", ".join(
        "%s x%d" % (k, ch[k]) for k in sorted(only_h, key=lambda k: -ch[k]))))
    same = sum(1 for k in both if cg[k] == ch[k])
    print("bindings in both with the same call count: %d of %d" % (same, len(both)))
    off = sorted(both, key=lambda k: -abs(cg[k] - ch[k]))
    print("largest count differences: %s" % ", ".join(
        "%s %d/%d" % (k, cg[k], ch[k]) for k in off[:12] if cg[k] != ch[k]))

    # order of first use
    og, oh = first_order(g), first_order(h)
    common = [k for k in og if k in set(oh)]
    common_h = [k for k in oh if k in set(og)]
    l = lcs(common, common_h)
    print("order of first use, over the %d bindings in both: %d in the same relative order (LCS)"
          % (len(common), l))


if __name__ == "__main__":
    main()
