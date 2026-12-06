#!/usr/bin/env python3
"""Disassemble one lifted routine from the retail XBE.

    .venv/bin/python -I tools/disasm_va.py 0x000D54A0 [--bytes N]

Length comes from the generator's "Original:" header for that VA (or --bytes).
Direct call targets are annotated with their Ghidra name when there is one.
"""
import argparse
import json
import os
import re
import struct
import subprocess
import sys

import capstone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import routine_status as RS  # noqa: E402


def xbe_bytes(xbe, va, n):
    d = open(xbe, "rb").read()
    base = struct.unpack_from("<I", d, 0x104)[0]
    cnt = struct.unpack_from("<I", d, 0x11C)[0]
    sh = struct.unpack_from("<I", d, 0x120)[0] - base
    for i in range(cnt):
        _fl, sva, vs, ra, rs, _nm = struct.unpack_from("<IIIIII", d, sh + i * 56)
        if sva <= va < sva + vs:
            off = ra + (va - sva)
            return d[off:off + n]
    sys.exit("0x%08X is not in any XBE section" % va)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("va")
    ap.add_argument("--bytes", type=int)
    a = ap.parse_args()
    va = int(a.va, 16)
    n = a.bytes
    where = ""
    if not n:
        r = subprocess.run(["grep", "-rn", " \\* Original: 0x%08X " % va, RS.GEN],
                           capture_output=True, text=True).stdout
        m = re.search(r"^(.*?):(\d+):.*\((\d+) bytes", r, re.M)
        if not m:
            sys.exit("no lifted routine starts at 0x%08X (pass --bytes)" % va)
        n, where = int(m.group(3)), "%s:%s" % (os.path.relpath(m.group(1), RS.ROOT), m.group(2))
    ghidra = {int(k, 16): v for k, v in
              json.load(open(os.path.join(RS.ROOT, "analysis", "ghidra_names_xbe.json"))).items()}
    code = xbe_bytes(os.path.join(RS.ROOT, "game_files", "default.xbe"), va, n)
    print("; 0x%08X, %d bytes%s" % (va, n, ("  (" + where + ")") if where else ""))
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    for ins in md.disasm(code, va):
        note = ""
        if ins.mnemonic in ("call", "jmp") and ins.op_str.startswith("0x"):
            t = int(ins.op_str, 16)
            if t in ghidra:
                note = "  ; " + ghidra[t]
        print("  %08X  %-24s %-6s %s%s" % (ins.address, ins.bytes.hex(), ins.mnemonic,
                                          ins.op_str, note))


if __name__ == "__main__":
    main()
