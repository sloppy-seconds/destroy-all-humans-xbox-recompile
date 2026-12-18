"""Compare two DAH_POSLOG series ("[POS] loop n x y z" lines, src/dah_route.c) taken
on the same route in two builds (native, wasm in node, the browser page's log).

  .venv/bin/python tools/wasm/cmp_pos.py <a.log> <b.log>

A line is printed only when the position changed, so each series is carried forward to
every loop either one has. Reports the loops both cover, the first loop they differ,
the largest difference, and the peaks of z (the jumps and flights) in each.
"""
import re
import sys

POS = re.compile(r"^\[POS\] loop (\d+) (\S+) (\S+) (\S+)")


def series(path):
    out = {}
    for line in open(path, errors="replace"):
        m = POS.match(line)
        if m:
            out[int(m[1])] = tuple(float(v) for v in m.groups()[1:])
    return out


def peaks(s, loops):
    """Local maxima of z more than 0.5 above the series' lowest z."""
    zs = [s[l][2] for l in loops]
    floor = min(zs)
    out = []
    for i in range(1, len(zs) - 1):
        if zs[i] > floor + 0.5 and zs[i] >= zs[i - 1] and zs[i] > zs[i + 1]:
            out.append((loops[i], round(zs[i], 3)))
    return out


def main():
    a, b = series(sys.argv[1]), series(sys.argv[2])
    if not a or not b:
        print(f"no [POS] lines: {len(a)} / {len(b)}")
        return 2
    lo, hi = max(min(a), min(b)), min(max(a), max(b))
    loops = sorted(l for l in set(a) | set(b) if lo <= l <= hi)
    ca, cb, fa, fb = {}, {}, None, None
    for l in sorted(set(a) | set(b)):
        fa = a.get(l, fa)
        fb = b.get(l, fb)
        if lo <= l <= hi:
            ca[l], cb[l] = fa, fb
    first, worst = None, (0.0, None)
    for l in loops:
        d = max(abs(x - y) for x, y in zip(ca[l], cb[l]))
        if d > 0 and first is None:
            first = l
        if d > worst[0]:
            worst = (d, l)
    print(f"loops {lo}..{hi} ({len(loops)} with a change in either)")
    print(f"first difference: {'none' if first is None else f'loop {first}: {ca[first]} / {cb[first]}'}")
    if worst[1] is not None:
        print(f"largest: {worst[0]:.4f} at loop {worst[1]}: {ca[worst[1]]} / {cb[worst[1]]}")
    print(f"z peaks a: {peaks(ca, loops)}")
    print(f"z peaks b: {peaks(cb, loops)}")
    # The same flights, frame by frame from each take-off: a load that is faster in
    # one build lets an earlier press land in the level, so absolute loops can shift.
    for (la, za), (lb, zb) in zip(takeoffs(a), takeoffs(b)):
        n = min(len(za), len(zb))
        d = max(abs(x - y) for x, y in zip(za[:n], zb[:n]))
        print(f"take-off a loop {la} / b loop {lb}: {n} frames, max |dz| {d:.4f}")
    return 0 if first is None else 1


def takeoffs(s, frames=400):
    """Each rise off the ground: (loop, z for the next `frames` loops, carried forward)."""
    ls = sorted(s)
    ground = min(v[2] for v in s.values())
    out, i = [], 1
    while i < len(ls):
        if s[ls[i]][2] > s[ls[i - 1]][2] and s[ls[i - 1]][2] < ground + 0.05:
            start, z, cur, j = ls[i - 1], [], s[ls[i - 1]][2], i - 1
            for l in range(start, start + frames):
                if j < len(ls) and ls[j] == l:
                    cur = s[l][2]
                    j += 1
                z.append(cur)
            out.append((start, z))
            while i < len(ls) and ls[i] < start + frames:
                i += 1
        i += 1
    return out


if __name__ == "__main__":
    sys.exit(main())
