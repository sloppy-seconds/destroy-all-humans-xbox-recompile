#!/usr/bin/env python3
"""Read constants and tables out of the title's image: what a routine loads from a
fixed address (a float constant, a jump table, a lookup table).

    .venv/bin/python tools/read_va.py 0x225C28                 # one float
    .venv/bin/python tools/read_va.py 0x6F3D4 6 --as dword     # a 6-entry jump table
    .venv/bin/python tools/read_va.py 0x233658 1 --as double
    .venv/bin/python tools/read_va.py 0x234064 --as string     # a C string

An address past a section's bytes in the file (.bss, the tail of .data) has no value
in the image: the game writes it at run time. The tool says so instead of printing
zeros; read such a value from a capture or a live run, never assume it.
"""
import argparse
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
XBE = os.path.join(ROOT, "game_files", "default.xbe")
KINDS = {"float": ("<f", 4), "dword": ("<I", 4), "double": ("<d", 8), "word": ("<H", 2), "byte": ("<B", 1)}


def section_for(d, va):
    base = struct.unpack_from("<I", d, 0x104)[0]
    cnt = struct.unpack_from("<I", d, 0x11C)[0]
    sh = struct.unpack_from("<I", d, 0x120)[0] - base
    for i in range(cnt):
        _fl, sva, vs, ra, rs, nm = struct.unpack_from("<IIIIII", d, sh + i * 56)
        if sva <= va < sva + vs:
            name = d[nm - base:nm - base + 16].split(b"\0")[0].decode(errors="replace")
            return name, sva, ra, rs
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("va", type=lambda s: int(s, 16))
    ap.add_argument("count", type=int, nargs="?", default=1)
    ap.add_argument("--as", dest="kind", choices=sorted(KINDS) + ["string"], default="float")
    a = ap.parse_args()
    d = open(XBE, "rb").read()
    if a.kind == "string":
        s = section_for(d, a.va)
        if not s:
            sys.exit(f"0x{a.va:08X}: not in any section of the image")
        name, sva, ra, rs = s
        if a.va >= sva + rs:
            sys.exit(f"0x{a.va:08X}  {name}: past the section's file data: written at run time")
        raw = d[ra + a.va - sva: ra + rs].split(b"\0", 1)[0][:256]
        print(f"0x{a.va:08X}  {name}  {len(raw)} bytes  {raw.decode('latin-1')!r}")
        return
    fmt, size = KINDS[a.kind]
    for k in range(a.count):
        va = a.va + k * size
        s = section_for(d, va)
        if not s:
            sys.exit(f"0x{va:08X}: not in any section of the image")
        name, sva, ra, rs = s
        if va + size > sva + rs:
            print(f"0x{va:08X}  {name}: past the section's file data: written at run time, no value in the image")
            continue
        raw = d[ra + va - sva: ra + va - sva + size]
        v = struct.unpack(fmt, raw)[0]
        shown = f"{v!r}" if a.kind in ("float", "double") else f"0x{v:X} ({v})"
        print(f"0x{va:08X}  {name}  {raw.hex()}  {shown}")


if __name__ == "__main__":
    main()
