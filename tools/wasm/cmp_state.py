"""Compare two captured guest states (RAM + registers) and print where they differ.
   cmp_state.py <layout.json> <a.ram> <a.regs> <b.ram> <b.regs> [--esp-floor HEX]
Byte runs that differ in RAM are grouped; with --esp-floor, bytes below that guest
stack address (dead stack below the caller's esp) are counted apart. Issue 047."""
import json, sys
lay, ar, ag, br, bg = sys.argv[1:6]
floor = int(sys.argv[sys.argv.index('--esp-floor') + 1], 16) if '--esp-floor' in sys.argv else None
a = open(ar, 'rb').read(); b = open(br, 'rb').read()
runs = []; i = 0; n = len(a)
import itertools
# fast scan in 4 KB pages
for p in range(0, n, 4096):
    if a[p:p+4096] == b[p:p+4096]: continue
    for j in range(p, p + 4096):
        if a[j] != b[j]:
            if runs and j - runs[-1][1] <= 16: runs[-1][1] = j + 1
            else: runs.append([j, j + 1])
dead = [r for r in runs if floor is not None and r[1] <= floor and r[0] >= floor - 0x10000]
live = [r for r in runs if r not in dead]
print('RAM: %d differing runs, %d bytes%s' % (len(live), sum(e - s for s, e in live),
      (', plus %d runs in dead stack below %08x' % (len(dead), floor)) if dead else ''))
for s, e in live[:20]:
    print('  %08x..%08x  a %s  b %s' % (s, e, a[s:min(e, s+16)].hex(), b[s:min(e, s+16)].hex()))
ra = open(ag, 'rb').read(); rb = open(bg, 'rb').read(); o = 0; bad = 0
for name, sz in json.load(open(lay)):
    if ra[o:o+sz] != rb[o:o+sz]:
        bad += 1; print('  reg %-18s a %s  b %s' % (name, ra[o:o+sz].hex(), rb[o:o+sz].hex()))
    o += sz
print('registers: %d differ' % bad)
