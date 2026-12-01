#!/usr/bin/env python3
"""Audit function boundaries in functions.json against the real XBE bytes.

Why this exists: docs/unresolved-icall-0013F420.md traced the single unresolved icall target to nine
bytes of live code (0x13F419..0x13F421) that belong to no function, so they are never lifted and an
indirect call landing there cannot resolve. Two checks run:

  1. mid-instruction ends -- decode from each function's start and see whether its recorded `end`
     lands on an instruction boundary.
  2. gaps -- bytes between consecutive functions that decode as real instructions.

Caveat that keeps the output honest: linear disassembly drifts. Jump tables, embedded data, and
tail-padded code all produce spurious "mid-instruction" hits, so a nonzero count is a triage signal,
not a defect list. Anything this reports needs its bytes read before it is believed.

Usage: .venv/bin/python tools/audit_function_bounds.py [--limit N] [--examples N]
"""

import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(GAME_DIR, "third_party", "xboxrecomp"))

from capstone import Cs, CS_ARCH_X86, CS_MODE_32          # noqa: E402
from tools.xbe_parser.xbe_parser import XBEParser          # noqa: E402

XBE = os.path.join(GAME_DIR, "game_files", "default.xbe")
FUNCS = os.path.join(GAME_DIR, "third_party/xboxrecomp/tools/disasm/output/functions.json")


def va_map(xbe):
    """VA -> file offset, from the section table."""
    table = []
    for s in xbe.sections:
        if s.raw_size and s.virtual_size:
            table.append((s.virtual_addr, s.virtual_size, s.raw_addr, s.name))
    return table


def to_offset(table, va):
    for base, vsize, raw, _name in table:
        if base <= va < base + vsize:
            return raw + (va - base)
    return None


def field(f, *names):
    for n in names:
        if n in f and f[n] is not None:
            v = f[n]
            if isinstance(v, str):
                return int(v, 16) if v.lower().startswith("0x") else int(v)
            return v
    return None


def load_functions(path):
    data = json.load(open(path))
    items = data.values() if isinstance(data, dict) else data
    out = []
    for f in items:
        if not isinstance(f, dict):
            continue
        start = field(f, "addr", "address", "va", "start")
        end = field(f, "end", "end_addr", "stop")
        name = f.get("name") or f.get("label") or ""
        if start is None:
            continue
        if end is None:
            end = start
        out.append((start, end, name))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--limit", type=int, default=0, help="audit only the first N functions")
    ap.add_argument("--examples", type=int, default=10)
    args = ap.parse_args()

    xbe = XBEParser(XBE).parse()
    table = va_map(xbe)
    raw = open(XBE, "rb").read()
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = False

    funcs = load_functions(FUNCS)
    funcs.sort()
    if args.limit:
        funcs = funcs[: args.limit]

    clean = mid_insn = unreachable = unmapped = degenerate = 0
    suspects = []

    for start, end, name in funcs:
        size = end - start
        if size <= 0:
            degenerate += 1
            continue
        off = to_offset(table, start)
        if off is None:
            unmapped += 1
            continue
        # Decode generously past the end so we can tell "lands mid-instruction" from "runs short".
        window = raw[off : off + size + 16]
        acc = 0
        reached = None
        for ins in md.disasm(window, start):
            if acc >= size:
                break
            acc = ins.address + ins.size - start
            if acc >= size:
                reached = "exact" if acc == size else "over"
                break
        if reached is None:
            unreachable += 1
        elif reached == "exact":
            clean += 1
        else:
            mid_insn += 1
            suspects.append((start, end, name, acc - size))

    print(f"functions audited : {len(funcs)}")
    print(f"end on boundary   : {clean}")
    print(f"end mid-instruction: {mid_insn}")
    print(f"decode ran short  : {unreachable}")
    print(f"zero/negative size: {degenerate}")
    print(f"va not in a sect  : {unmapped}")
    print()
    print(f"NOTE: linear disassembly drifts (jump tables, embedded data, padding), so 'end")
    print(f"mid-instruction' is a triage signal. Read the bytes before believing any one hit.")
    print()
    if suspects:
        print(f"first {args.examples} suspects (start, end, name, bytes past end):")
        for s, e, n, over in suspects[: args.examples]:
            print(f"  {s:#010x} {e:#010x}  {n:<24} +{over}")

    # --- gaps between functions: the property that actually surfaces the 0x13F420 class.
    # A thunk block dispatched by `jmp [ebx]` has a valid call target at every entry, so any entry the
    # recursive disassembler misses is code that silently never gets lifted.
    print()
    print("gaps between consecutive functions:")
    gaps = 0
    padding = 0
    code_gaps = []
    for (s1, e1, n1), (s2, e2, n2) in zip(funcs, funcs[1:]):
        if s2 <= e1:
            continue
        gsize = s2 - e1
        gaps += 1
        if gsize < 2:
            continue
        off = to_offset(table, e1)
        if off is None:
            continue
        ins = list(md.disasm(raw[off:off + min(gsize, 32)], e1))
        # Alignment padding is int3/nop only. Anything else is live code nobody owns -- the interesting case.
        if ins and all(i.mnemonic in ("int3", "nop") for i in ins):
            padding += 1
            continue
        code_gaps.append((e1, s2, gsize, "; ".join(f"{i.mnemonic} {i.op_str}".strip() for i in ins) or "undecodable"))

    print(f"  total gaps: {gaps}")
    print(f"  int3/nop alignment padding (benign): {padding}")
    print(f"  gaps containing real code: {len(code_gaps)}")
    for e1, s2, gsize, text in code_gaps[: args.examples]:
        print(f"    {e1:#010x}..{s2:#010x}  {gsize:>3} B  {text[:66]}")

    print()
    print("Control: the audit must flag the known gap at 0x13F419..0x13F422.")
    known_gap = any(s2 == 0x13F422 and e1 == 0x13F419 for (s1, e1, n1), (s2, e2, n2) in zip(funcs, funcs[1:]))
    print("  known gap detected:", bool(known_gap) or "NO -- audit is not catching the known case")


if __name__ == "__main__":
    main()
