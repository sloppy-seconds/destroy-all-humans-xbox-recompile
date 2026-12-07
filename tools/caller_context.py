#!/usr/bin/env python3
"""What do a routine's callers say about it?

    .venv/bin/python -I tools/caller_context.py 0xVA [0xVA ...] [--depth 2]

For each direct caller in the lifted code (src/recomp/gen/), list the strings
the caller references -- constants that land in the retail XBE and read as
text -- and the readable names of the other routines it calls. Strings in the
retail binary (Lua function names, log formats, asset names) are evidence a
name can rest on; quote them in the commit that renames.

Evidence only from the retail disc and our own manifest: nothing here reads
the prototype builds.
"""
import argparse
import glob
import json
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "src", "recomp", "gen")
XBE = os.path.join(ROOT, "game_files", "default.xbe")
FUNC_RE = re.compile(r'^void (sub_([0-9A-Fa-f]{8}))\(void\)')
CALL_RE = re.compile(r'RECOMP_ABI_CALL\(0x([0-9A-Fa-f]{8})u')
CONST_RE = re.compile(r'\b0x([0-9A-Fa-f]{6,8})u?\b')


def xbe():
    d = open(XBE, "rb").read()
    base = struct.unpack_from("<I", d, 0x104)[0]
    n = struct.unpack_from("<I", d, 0x11C)[0]
    sh = struct.unpack_from("<I", d, 0x120)[0] - base
    secs = []
    for i in range(n):
        _fl, va, vs, ra, rs, _nm = struct.unpack_from("<IIIIII", d, sh + i * 56)
        secs.append((va, va + min(vs, rs), ra))
    return d, secs


def string_at(d, secs, va, minlen=4):
    for lo, hi, ra in secs:
        if lo <= va < hi:
            off = ra + (va - lo)
            end = d.find(b"\0", off, off + 256)
            if end < 0:
                return None
            s = d[off:end]
            if len(s) >= minlen and all(32 <= c < 127 for c in s):
                return s.decode("ascii")
    return None


def load():
    funcs = {}
    for p in sorted(glob.glob(os.path.join(GEN, "recomp_*.c"))):
        cur = None
        for line in open(p, errors="replace"):
            m = FUNC_RE.match(line)
            if m:
                cur = int(m.group(2), 16)
                funcs[cur] = []
                continue
            if cur is not None:
                if line.startswith("}"):
                    cur = None
                else:
                    funcs[cur].append(re.sub(r'/\*.*?\*/', '', line))
    return funcs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("vas", nargs="+")
    ap.add_argument("--depth", type=int, default=1, help="callers of callers too")
    a = ap.parse_args()
    d, secs = xbe()
    funcs = load()
    callers = {}
    for f, lines in funcs.items():
        for l in lines:
            for m in CALL_RE.finditer(l):
                callers.setdefault(int(m.group(1), 16), set()).add(f)
    man = {int(r["va"], 16): r["name"] for r in
           json.load(open(os.path.join(ROOT, "src", "readable", "manifest.json")))["routines"]}

    def show(va, depth, indent):
        for c in sorted(callers.get(va, ())):
            body = "".join(funcs[c])
            strs = []
            for m in CONST_RE.finditer(body):
                s = string_at(d, secs, int(m.group(1), 16))
                if s and s not in strs:
                    strs.append(s)
            calls = []
            for m in CALL_RE.finditer(body):
                t = int(m.group(1), 16)
                nm = man.get(t)
                if nm and nm not in calls:
                    calls.append(nm)
            print("%scaller 0x%08X%s (%d lines)" % (indent, c, " = " + man[c] if c in man else "", len(funcs[c])))
            if strs:
                print("%s  strings: %s" % (indent, " | ".join(repr(s) for s in strs[:12])))
            if calls:
                print("%s  calls readable: %s" % (indent, ", ".join(calls[:16])))
            if depth > 1:
                show(c, depth - 1, indent + "    ")

    for v in a.vas:
        va = int(v, 16)
        print("== 0x%08X %s: %d direct callers" % (va, man.get(va, ""), len(callers.get(va, ()))))
        show(va, a.depth, "  ")
    return 0


if __name__ == "__main__":
    sys.exit(main())
