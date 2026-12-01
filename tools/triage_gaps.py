#!/usr/bin/env python3
"""Triage gap addresses by requiring a real reference, not just a decodable byte pattern.

Why: tools/audit_function_bounds.py reports ~149 gaps between functions whose bytes decode as
something other than int3/nop. That is a triage list, not a defect list. Two things defeat a naive
count, both observed while writing this:

  - "the address appears as a dword somewhere in the image" over-counts badly. Several gap starts are
    unaligned (0x29cdb, 0xb611d) and no compiler emits a code pointer to an unaligned address, so
    those matches are coincidence in data.
  - decodability is weak evidence. Linear disassembly drifts over a table of pointers and happily
    produces `bound ebx, qword ptr [ebx - 0x632cfffe]`. Two of the three hits this script reports are
    actually jump tables (data) sitting in gaps, not unlifted code.

The test that means something: a reference is a run of >= MIN_TABLE consecutive dwords that all land
in .text -- a jump table or a function-pointer table. Anything else is coincidence.

Usage: .venv/bin/python tools/triage_gaps.py [--show N]
"""

import argparse
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(GAME_DIR, "third_party", "xboxrecomp"))

from capstone import Cs, CS_ARCH_X86, CS_MODE_32          # noqa: E402
from tools.xbe_parser.xbe_parser import XBEParser          # noqa: E402

XBE = os.path.join(GAME_DIR, "game_files", "default.xbe")
FUNCS = os.path.join(GAME_DIR, "third_party/xboxrecomp/tools/disasm/output/functions.json")
MIN_TABLE = 3          # dwords in a run that all point into .text


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--show", type=int, default=15)
    args = ap.parse_args()

    xbe = XBEParser(XBE).parse()
    raw = open(XBE, "rb").read()
    secs = [(s.virtual_addr, s.virtual_size, s.raw_addr, s.name) for s in xbe.sections
            if s.raw_size and s.virtual_size]
    text = next((s for s in secs if s[3] == ".text"), secs[0])
    t_lo, t_hi = text[0], text[0] + text[1]

    def to_off(va):
        for b, vs, r, _n in secs:
            if b <= va < b + vs:
                return r + (va - b)
        return None

    # Build the set of addresses that are members of a jump table: any dword that is part of a run of
    # >= MIN_TABLE consecutive dwords, all landing inside .text.
    table_targets = set()
    run = []
    n = len(raw) - 4
    i = 0
    while i <= n:
        v = struct.unpack_from("<I", raw, i)[0]
        if t_lo <= v < t_hi:
            run.append((i, v))
        else:
            if len(run) >= MIN_TABLE:
                for _off, val in run:
                    table_targets.add(val)
            run = []
        i += 4
    if len(run) >= MIN_TABLE:
        for _off, val in run:
            table_targets.add(val)

    print(f"jump-table targets found in image: {len(table_targets)}")

    data = json.load(open(FUNCS))
    items = data.values() if isinstance(data, dict) else data
    funcs = sorted((int(f["start"], 16), int(f["end"], 16)) for f in items if isinstance(f, dict))

    md = Cs(CS_ARCH_X86, CS_MODE_32)
    hits = []
    code_gaps = 0
    for (s1, e1), (s2, e2) in zip(funcs, funcs[1:]):
        if s2 <= e1 or (s2 - e1) < 2:
            continue
        off = to_off(e1)
        if off is None:
            continue
        ins = list(md.disasm(raw[off:off + min(s2 - e1, 64)], e1))
        if not ins or all(x.mnemonic in ("int3", "nop") for x in ins):
            continue
        code_gaps += 1
        # Any instruction boundary in the gap that a jump table points at means real code is unlifted.
        hit = [x.address for x in ins if x.address in table_targets]
        if hit:
            text_ = "; ".join(f"{x.mnemonic} {x.op_str}".strip() for x in ins)
            hits.append((e1, s2, s2 - e1, hit, text_))

    print(f"code-shaped gaps examined: {code_gaps}")
    print(f"gaps with a jump-table target inside them: {len(hits)}")
    print()
    for e1, s2, gsize, hit, text_ in hits[: args.show]:
        print(f"  {e1:#010x}..{s2:#010x} {gsize:>3}B  table-> {[hex(h) for h in hit]}")
        print(f"      {text_[:90]}")
    if not hits:
        print("  none -- every code-shaped gap is unreferenced padding or drift")

    print()
    print("control: 0x13F420 (the unresolved icall target) should appear as a table target or be")
    print("explained by the thunk block documented in docs/unresolved-icall-0013F420.md")
    print("  0x13F420 in jump-table targets:", 0x13F420 in table_targets)


if __name__ == "__main__":
    main()
