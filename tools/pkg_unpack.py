#!/usr/bin/env python3
"""The disc's package compression (docs/formats/pkg.md), as a decoder and a checker.

    .venv/bin/python -I tools/pkg_unpack.py [game_files/blocks]

For every .pkg on the disc: is it packed, does the stream decode to exactly the
size its header declares, using exactly the packed size it declares, and how many
Lua 4.0 chunks parse out of the result (tools/lua4_scan.py). Prints sizes and
counts only. It writes nothing: the decoded data is the game's, and stays in memory.

The codec, as read from the loader (sub_0019ECB0, called from sub_0019EDC0):

    u32 unpacked_size, u32 packed_size, then packed_size bytes of stream.
    The stream is groups: a 32-bit big-endian control word, then the data for up to
    30 tokens. Bits 31..2 of the control word, most significant first, are the
    tokens: 0 = one literal byte; 1 = a back-reference, a 16-bit big-endian value v
    with length (v >> (14 - n)) + 3 and distance (v & (0x3FFF >> n)) + 1, where n is
    the control word's low two bits. Decoding stops when the output reaches
    unpacked_size, which may be part-way through a group.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lua4_scan  # noqa: E402


class Bad(Exception):
    pass


def unpack(d, start=0):
    """Decode the packed block at d[start:]. Returns (output, bytes consumed)."""
    if start + 8 > len(d):
        raise Bad("no header")
    out_len, in_len = struct.unpack_from("<II", d, start)
    if not 0 < in_len <= len(d) - start - 8 or out_len < in_len // 2 or out_len > 64 << 20:
        raise Bad("implausible sizes")
    src, end = start + 8, start + 8 + in_len
    out = bytearray()
    while len(out) < out_len:
        if src + 4 > end:
            raise Bad("ran out of input")
        ctl = struct.unpack_from(">I", d, src)[0]
        src += 4
        n = ctl & 3
        shift, mask = 14 - n, 0x3FFF >> n
        for bit in range(31, 1, -1):
            if len(out) >= out_len:
                break
            if ctl >> bit & 1:
                if src + 2 > end:
                    raise Bad("ran out of input")
                v = d[src] << 8 | d[src + 1]
                src += 2
                length, dist = (v >> shift) + 3, (v & mask) + 1
                if dist > len(out):
                    raise Bad("reference before the start")
                for _ in range(length):         # may overlap: byte by byte
                    out.append(out[-dist])
            else:
                if src >= end:
                    raise Bad("ran out of input")
                out.append(d[src])
                src += 1
    if len(out) != out_len:
        raise Bad("overran the declared size")
    return bytes(out), src - start


def lua_chunks(data):
    ok = 0
    i = data.find(lua4_scan.HEADER)
    while i >= 0:
        st = dict.fromkeys(("functions", "with_source_name", "locals", "lineinfo",
                            "string_constants", "instructions"), 0)
        try:
            lua4_scan.function(lua4_scan.Reader(data, i + len(lua4_scan.HEADER)), st)
            ok += 1
            yield st
        except lua4_scan.Bad:
            pass
        i = data.find(lua4_scan.HEADER, i + 1)


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "game_files/blocks"
    tot = {"chunks": 0, "with_debug": 0, "functions": 0, "locals": 0, "lineinfo": 0}
    for dp, _, fs in sorted(os.walk(root)):
        for f in sorted(fs):
            if not f.endswith(".pkg"):
                continue
            path = os.path.join(dp, f)
            d = open(path, "rb").read()
            rel = os.path.relpath(path, root)
            try:
                data, used = unpack(d)
                state = "packed %9d -> %9d, used %d of %d bytes" % (
                    struct.unpack_from("<I", d, 4)[0], len(data), used, len(d))
            except Bad as e:
                data, state = d, "not packed at offset 0 (%s)" % e
            chunks = list(lua_chunks(data))
            for st in chunks:
                tot["chunks"] += 1
                tot["with_debug"] += bool(st["locals"] or st["lineinfo"])
                for k in ("functions", "locals", "lineinfo"):
                    tot[k] += st[k]
            print("%-30s %s; Lua chunks %d" % (rel, state, len(chunks)))
    print("Lua 4.0 chunks: %d, with debug info: %d; functions %d, local-variable records %d, "
          "line-info entries %d" % (tot["chunks"], tot["with_debug"], tot["functions"],
                                    tot["locals"], tot["lineinfo"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
