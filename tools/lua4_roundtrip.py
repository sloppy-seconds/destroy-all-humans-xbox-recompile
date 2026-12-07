#!/usr/bin/env python3
"""Prove a decompiled Lua 4.0 script by recompiling it: the shadow harness for scripts.

    .venv/bin/python -I tools/lua4_roundtrip.py --luac PATH [--bytecode game_files/scripts]
                                               [--source game_files/scripts_src] [--list]

For every NAME.luac under --bytecode with a NAME.lua under --source: compile the .lua
with a Lua 4.0 luac built by tools/build_luac4.sh, parse both chunks and compare,
function by function: parameter count, vararg flag, string and number constants,
nested functions, the whole instruction stream, and the local variables (names and
scope ranges). Line numbers are not compared (a decompiler cannot reproduce layout),
nor is maxstacksize (derived from the code). A script is PROVEN when everything else
matches.

The luac must match the game's compiler: LUA_NUM_TYPE=float, and without luac's
luaU_optchunk pass, which merges duplicate constants. The game's chunks keep the
duplicates that lparser.c's string_constant() makes when a nested function reuses a
string, so their compiler did not run it.

Prints counts and, with --list, file names and the first difference's kind: never
script source, names or constants. Everything it reads stays under game_files/.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile

SIG = b"\x1bLua\x40"


class Bad(Exception):
    pass


class Chunk:
    """A Lua 4.0 chunk parsed with the widths its own header declares."""

    def __init__(self, d):
        if not d.startswith(SIG):
            raise Bad("not a Lua 4.0 chunk")
        p = len(SIG)
        self.little = d[p] == 1
        self.sz_int, self.sz_size, self.sz_instr = d[p + 1], d[p + 2], d[p + 3]
        self.sz_num = d[p + 7]
        self.d, self.p = d, p + 8 + self.sz_num
        self.main = self.function()

    def take(self, n):
        if n < 0 or self.p + n > len(self.d):
            raise Bad("truncated")
        b = self.d[self.p:self.p + n]
        self.p += n
        return b

    def uint(self, n):
        return int.from_bytes(self.take(n), "little" if self.little else "big")

    def int(self):
        v = self.uint(self.sz_int)
        return v - (1 << (8 * self.sz_int)) if v >> (8 * self.sz_int - 1) else v

    def string(self):
        n = self.uint(self.sz_size)
        if n > 1 << 22:
            raise Bad("string too long")
        return self.take(n)

    def number(self):
        b = self.take(self.sz_num)
        fmt = {4: "f", 8: "d"}[self.sz_num]
        return struct.unpack(("<" if self.little else ">") + fmt, b)[0]

    def count(self):
        n = self.int()
        if not 0 <= n <= 1 << 22:
            raise Bad("bad count")
        return n

    def function(self):
        f = {}
        self.string()                               # source name
        self.int()                                  # lineDefined
        f["params"] = self.int()
        f["vararg"] = self.take(1)[0]
        self.int()                                  # maxstacksize
        f["locals"] = [(self.string(), self.int(), self.int()) for _ in range(self.count())]
        self.take(self.sz_int * self.count())       # line info
        f["strings"] = [self.string() for _ in range(self.count())]
        f["numbers"] = [self.number() for _ in range(self.count())]
        f["protos"] = [self.function() for _ in range(self.count())]
        f["code"] = [self.uint(self.sz_instr) & 0xFFFFFFFF for _ in range(self.count())]
        return f


def first_difference(a, b, path="main"):
    for k in ("params", "vararg"):
        if a[k] != b[k]:
            return "%s: %s" % (path, k)
    if a["strings"] != b["strings"]:
        return "%s: string constants" % path
    if len(a["numbers"]) != len(b["numbers"]) or any(
            struct.pack("<f", x) != struct.pack("<f", y) for x, y in zip(a["numbers"], b["numbers"])):
        return "%s: number constants" % path
    if len(a["protos"]) != len(b["protos"]):
        return "%s: nested function count" % path
    if a["code"] != b["code"]:
        if len(a["code"]) != len(b["code"]):
            return "%s: code length" % path
        return "%s: code" % path
    if [n for n, _, _ in a["locals"]] != [n for n, _, _ in b["locals"]]:
        return "%s: local names" % path
    if a["locals"] != b["locals"]:
        return "%s: local scopes" % path
    for i, (x, y) in enumerate(zip(a["protos"], b["protos"])):
        r = first_difference(x, y, "%s.%d" % (path, i))
        if r:
            return r
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--luac", required=True, help="the luac tools/build_luac4.sh builds")
    ap.add_argument("--bytecode", default="game_files/scripts")
    ap.add_argument("--source", default="game_files/scripts_src")
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    tally = {"proven": 0, "differs": 0, "no source": 0, "empty source": 0, "does not compile": 0}
    kinds = {}
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "x.luac")
        for dp, _, fs in sorted(os.walk(a.bytecode)):
            for f in sorted(fs):
                if not f.endswith(".luac"):
                    continue
                bc = os.path.join(dp, f)
                rel = os.path.relpath(bc, a.bytecode)
                src = os.path.join(a.source, rel[:-5] + ".lua")
                if not os.path.exists(src):
                    state = "no source"
                elif os.path.getsize(src) == 0:
                    state = "empty source"
                else:
                    r = subprocess.run([a.luac, "-o", out, src], capture_output=True)
                    if r.returncode != 0 or not os.path.exists(out):
                        state = "does not compile"
                    else:
                        try:
                            diff = first_difference(Chunk(open(bc, "rb").read()).main,
                                                    Chunk(open(out, "rb").read()).main)
                        except Bad as e:
                            diff = "unparsable: %s" % e
                        os.remove(out)
                        state = "proven" if diff is None else "differs"
                        if diff:
                            kind = diff.split(": ", 1)[1]
                            kinds[kind] = kinds.get(kind, 0) + 1
                tally[state] += 1
                if a.list and state != "proven":
                    print("%-14s %s" % (state, rel))
    total = sum(tally.values())
    print("scripts: %d" % total)
    for k, v in tally.items():
        print("  %-17s %5d  %5.1f%%" % (k, v, 100.0 * v / max(total, 1)))
    if kinds:
        print("first difference, by kind: " + ", ".join("%s %d" % kv for kv in sorted(kinds.items(), key=lambda kv: -kv[1])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
