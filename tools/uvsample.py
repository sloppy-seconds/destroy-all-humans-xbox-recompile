#!/usr/bin/env python3
"""Sample the decoded texture at the UV the rasteriser would actually use for the
probe pixel, instead of trusting a whole-image mean."""
import re, sys, collections

log = open(sys.argv[1], errors="replace").read()
px, py = float(sys.argv[2]), float(sys.argv[3])

pat = re.compile(
    r"probe hit \(([\d.]+),([\d.]+)\) tri#(\d+) "
    r"v=\(([-\d.]+),([-\d.]+)\)\(([-\d.]+),([-\d.]+)\)\(([-\d.]+),([-\d.]+)\) "
    r"uv=\(([-\d.]+),([-\d.]+)\)\(([-\d.]+),([-\d.]+)\)\(([-\d.]+),([-\d.]+)\) "
    r"t0=([0-9A-F]+) (\d+)x(\d+)")

import os
def load_ppm(path):
    with open(path, "rb") as f:
        d = f.read()
    # P6 header
    parts = d.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    off = len(b"\n".join(parts[:3])) + 1
    return w, h, d[off:]

def wrap(v, n):
    v = v % n
    return int(v) % n

rows = collections.defaultdict(list)
for m in pat.finditer(log):
    g = [float(x) for x in m.groups()[:15]]
    addr, tw, th = m.group(16), int(m.group(17)), int(m.group(18))
    (ax, ay), (bx, by), (cx, cy) = (g[2], g[3]), (g[4], g[5]), (g[6], g[7])
    (u0, v0), (u1, v1), (u2, v2) = (g[8], g[9]), (g[10], g[11]), (g[12], g[13])
    den = (by - cy) * (ax - cx) + (bx - cx) * (cy - ay)
    if abs(den) < 1e-9:
        continue
    l1 = ((by - cy) * (px - cx) + (bx - cx) * (py - cy)) / den
    l2 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den
    l3 = 1.0 - l1 - l2
    u = l1 * u0 + l2 * u1 + l3 * u2
    v = l1 * v0 + l2 * v1 + l3 * v2
    rows[(addr, tw, th)].append((u, v, l1, l2, l3))

for (addr, tw, th), lst in sorted(rows.items()):
    cands = [f for f in os.listdir("/var/tmp/uvd")
             if f.endswith(".ppm") and addr in f and f.startswith("f.src")]
    if not cands:
        print(f"{addr} {tw}x{th}: no decoded dump; {len(lst)} hits")
        continue
    w, h, px_ = load_ppm("/var/tmp/uvd/" + cands[0])
    cols = []
    for (u, v, *_ ) in lst:
        tx, ty = wrap(u, w), wrap(v, h)
        i = (ty * w + tx) * 3
        cols.append((px_[i], px_[i + 1], px_[i + 2]))
    n = len(cols)
    mr = sum(c[0] for c in cols) / n / 255
    mg = sum(c[1] for c in cols) / n / 255
    mb = sum(c[2] for c in cols) / n / 255
    nonblack = sum(1 for c in cols if sum(c) > 24)
    print(f"{addr} {tw}x{th} ({w}x{h} dumped): hits={n} "
          f"sampled-at-UV mean r={mr:.3f} g={mg:.3f} b={mb:.3f} nonblack={nonblack}/{n}")
    print("   first few sampled rgb:", cols[:6])
