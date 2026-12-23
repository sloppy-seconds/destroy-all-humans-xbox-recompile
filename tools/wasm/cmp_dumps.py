"""Compare two RECOMP_DUMP_ON_OPEN dumps (<prefix>.ram, <prefix>.contig) taken at the
same event in two builds: the wasm runtime against the native one (issue 052).

  .venv/bin/python tools/wasm/cmp_dumps.py /var/tmp/dah-wasm/cmp-n /var/tmp/dah-wasm/cmp-w

Reads what the farm is handed at its switch (docs/level-load.md): the progress store
(singleton at [0x249AE4], layout in docs/lua-api.md) and the pending block's path, and
diffs the XBE's .data section word by word.
"""
import struct
import sys

STORE_PTR = 0x249AE4
PENDING = 0x0025E3F0                # the farm's pending block (docs/level-load.md)
DATA = (0x002441A0, 277396)         # .data, from the XBE section table
KINDS = (("key", 0x3A4C, 8), ("F32", 0x3A5C, 12), ("S32", 0x3A6C, 12), ("Str", 0x3A7C, 72))


class Dump:
    def __init__(self, prefix):
        self.ram = open(prefix + ".ram", "rb").read()
        self.contig = open(prefix + ".contig", "rb").read()

    def read(self, va, n):
        if va >= 0x80000000 and va - 0x80000000 + n <= len(self.contig):
            return self.contig[va - 0x80000000: va - 0x80000000 + n]
        va &= 0x03FFFFFF
        return self.ram[va: va + n]

    def u32(self, va):
        return struct.unpack("<I", self.read(va, 4))[0]

    def store(self):
        base = self.u32(STORE_PTR)
        out = {}
        for name, hdr, size in KINDS:
            count, data = self.u32(base + hdr + 4), self.u32(base + hdr + 12)
            recs = []
            for i in range(count):
                r = self.read(data + i * size, size)
                crc, flag = struct.unpack("<II", r[:8])
                if name == "F32":
                    val = struct.unpack("<f", r[8:12])[0]
                elif name == "S32":
                    val = struct.unpack("<i", r[8:12])[0]
                elif name == "Str":
                    val = r[8:].split(b"\0")[0].decode("latin-1")
                else:
                    val = None
                recs.append((crc, flag, val))
            out[name] = recs
        return base, out

    def cstr(self, va, n=128):
        return self.read(va, n).split(b"\0")[0].decode("latin-1")


def main():
    a, b = Dump(sys.argv[1]), Dump(sys.argv[2])
    ok = True
    (ba, sa), (bb, sb) = a.store(), b.store()
    print(f"progress store at 0x{ba:08X} / 0x{bb:08X}")
    for name, _, _ in KINDS:
        same = sa[name] == sb[name]
        ok &= same
        print(f"  {name}: {len(sa[name])} / {len(sb[name])} entries, {'identical' if same else 'DIFFER'}")
        if not same:
            for x, y in zip(sa[name], sb[name]):
                if x != y:
                    print(f"    {x} != {y}")
    for off in (0x4D8, 0x50C, 0x750):
        pa, pb = a.cstr(PENDING + off), b.cstr(PENDING + off)
        ok &= pa == pb
        print(f"  pending block +0x{off:X}: {pa!r} / {pb!r}")
    va, n = DATA
    da, db = a.read(va, n), b.read(va, n)
    diff = [va + i for i in range(0, n - 3, 4) if da[i:i + 4] != db[i:i + 4]]
    print(f".data: {len(diff)} of {n // 4} words differ")
    for d in diff[:40]:
        print(f"  0x{d:08X}: 0x{a.u32(d):08X} / 0x{b.u32(d):08X}")
    print("store and hand-over identical" if ok else "HAND-OVER DIFFERS")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
