#!/usr/bin/env python3
"""Find and check the Lua 4.0 bytecode chunks in the disc's packages.

    .venv/bin/python -I tools/lua4_scan.py [game_files/blocks]

Prints statistics only -- counts, sizes, whether debug information is present --
never a script's names, strings or code. The scripts are the game's content: this
tool exists to describe their format (docs/formats/lua-chunks.md), not to extract
them.

A chunk is found by its whole header (ESC "Lua", version 0x40, little-endian,
int/size_t/Instruction 4 bytes, 32-bit instructions with 6-bit opcodes and 9-bit
B fields, 4-byte floats as numbers, and the test number 3.14159265358979e8 as a
float), then parsed in full the way Lua 4.0's lundump.c does. A chance match in
other data does not survive the parse.
"""
import os
import struct
import sys

HEADER = b"\x1bLua\x40\x01\x04\x04\x04\x20\x06\x09\x04" + struct.pack("<f", 3.14159265358979323846e8)
SIZE_OP = 6
OP_END = 0          # Lua 4.0: the first opcode


class Bad(Exception):
    pass


class Reader:
    def __init__(self, d, p):
        self.d, self.p = d, p

    def take(self, n):
        if n < 0 or self.p + n > len(self.d):
            raise Bad("runs past the end")
        b = self.d[self.p:self.p + n]
        self.p += n
        return b

    def int(self):
        return struct.unpack("<i", self.take(4))[0]

    def size(self):
        return struct.unpack("<I", self.take(4))[0]

    def string(self):
        n = self.size()
        if n > 1 << 20:
            raise Bad("string too long")
        return self.take(n) if n else b""

    def count(self, limit=1 << 20):
        n = self.int()
        if not 0 <= n <= limit:
            raise Bad("bad count %d" % n)
        return n


def function(r, st, depth=0):
    if depth > 200:
        raise Bad("nesting")
    st["functions"] += 1
    src = r.string()
    st["with_source_name"] += bool(src)
    r.int()                     # lineDefined
    r.int()                     # numparams
    r.take(1)                   # is_vararg
    r.int()                     # maxstacksize
    nloc = r.count()
    st["locals"] += nloc
    for _ in range(nloc):
        r.string(); r.int(); r.int()
    nline = r.count()
    st["lineinfo"] += nline
    r.take(4 * nline)
    for _ in range(r.count()):  # string constants
        r.string()
        st["string_constants"] += 1
    r.take(4 * r.count())       # number constants (floats)
    for _ in range(r.count()):  # nested functions
        function(r, st, depth + 1)
    ncode = r.count()
    code = r.take(4 * ncode)
    if ncode == 0 or (struct.unpack_from("<I", code, 4 * (ncode - 1))[0] & ((1 << SIZE_OP) - 1)) != OP_END:
        raise Bad("code does not end in OP_END")
    st["instructions"] += ncode


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "game_files/blocks"
    total = {"chunks": 0, "bad": 0, "bytes": 0, "functions": 0, "with_source_name": 0,
             "locals": 0, "lineinfo": 0, "string_constants": 0, "instructions": 0}
    chunks_with_debug = 0
    per_file = {}
    for dp, _, fs in sorted(os.walk(root)):
        for f in sorted(fs):
            path = os.path.join(dp, f)
            d = open(path, "rb").read()
            i = d.find(HEADER)
            while i >= 0:
                st = dict.fromkeys(("functions", "with_source_name", "locals", "lineinfo",
                                    "string_constants", "instructions"), 0)
                r = Reader(d, i + len(HEADER))
                try:
                    function(r, st)
                except Bad:
                    total["bad"] += 1
                else:
                    total["chunks"] += 1
                    total["bytes"] += r.p - i
                    for k in st:
                        total[k] += st[k]
                    chunks_with_debug += bool(st["locals"] or st["lineinfo"])
                    rel = os.path.relpath(path, root)
                    per_file[rel] = per_file.get(rel, 0) + 1
                i = d.find(HEADER, i + 1)
    print("valid Lua 4.0 chunks: %d (%d header matches failed to parse)" % (total["chunks"], total["bad"]))
    print("total bytecode: %d bytes in %d files" % (total["bytes"], len(per_file)))
    print("functions: %d, instructions: %d, string constants: %d"
          % (total["functions"], total["instructions"], total["string_constants"]))
    print("debug info: %d of %d chunks; local-variable records %d, line-info entries %d; "
          "functions with a source name %d"
          % (chunks_with_debug, total["chunks"], total["locals"], total["lineinfo"], total["with_source_name"]))
    for k in sorted(per_file):
        print("  %-36s %d" % (k, per_file[k]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
