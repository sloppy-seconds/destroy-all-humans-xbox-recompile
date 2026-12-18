"""Compare the browser's WebGL frames with the CPU rasteriser's, flip by flip (issue 055).

Both logs come from the page with ?report=1&shotseq=a,b,... (web/render/src/game.ts), one
run with ?present=0&enhance=0 (WebGL, read back to guest memory at the console's size) and
one with ?draw=cpu, so both pictures went through the same guest-memory path. The route
is timed by the game's frame counter, so the same seq is the same moment of the game.

    .venv/bin/python tools/wasm/frame_compare.py gl.log cpu.log out_dir

That pairing is only flip for flip where the game ran at full speed on both: it steps by
time, and the CPU rasteriser is slower, so the same seq can be a different moment. The
sound comparison is ONE run with RECOMP_PB_SHADOW_CPU=1 (the CPU rasteriser also draws
what WebGL draws, into guest memory) and ?shotseq: its log has "seq=n gl" and "seq=n cpu"
for each seq, both of the same flip:

    .venv/bin/python tools/wasm/frame_compare.py shadow.log out_dir

Per seq both have: the mean absolute difference per channel, the share of pixels whose
largest channel difference is over 16 and over 64, and out_dir/seq_<n>.png: WebGL | CPU |
the difference times 4.
"""
import base64, os, re, struct, sys, zlib


def png_decode(b):
    assert b[:8] == b"\x89PNG\r\n\x1a\n"
    i, idat, w = 8, b"", 0
    while i < len(b):
        n, t = struct.unpack(">I4s", b[i:i + 8])
        d = b[i + 8:i + 8 + n]
        if t == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", d[:10])
            assert depth == 8 and ctype in (2, 6), (depth, ctype)
            bpp = 4 if ctype == 6 else 3
        elif t == b"IDAT":
            idat += d
        i += 12 + n
    raw, stride = zlib.decompress(idat), w * bpp
    out, prev = bytearray(), bytearray(stride)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            c = prev[x - bpp] if x >= bpp else 0
            u = prev[x]
            if f == 1: line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + u) & 255
            elif f == 3: line[x] = (line[x] + (a + u) // 2) & 255
            elif f == 4:
                p = a + u - c; pa, pb, pc = abs(p - a), abs(p - u), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else u if pb <= pc else c)) & 255
        out += line; prev = line
    if bpp == 4:   # to RGB
        out = bytearray(b for k, b in enumerate(out) if k % 4 != 3)
    return w, h, out


def png_encode(w, h, rgb):
    raw = b"".join(b"\0" + bytes(rgb[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def shots(path, tag=None):
    out = {}
    for line in open(path, errors="replace"):
        m = re.match(r"\[SHOTSEQ\] seq=(\d+)(?: (gl|cpu))? data:image/png;base64,(\S+)", line)
        if m and m.group(2) == tag:
            out[int(m.group(1))] = png_decode(base64.b64decode(m.group(3)))
    return out


def main():
    if len(sys.argv) == 3:
        gl, cpu, out = shots(sys.argv[1], "gl"), shots(sys.argv[1], "cpu"), sys.argv[2]
    else:
        gl, cpu, out = shots(sys.argv[1]), shots(sys.argv[2]), sys.argv[3]
    os.makedirs(out, exist_ok=True)
    print(f"seqs: WebGL {len(gl)}, CPU {len(cpu)}, both {len(set(gl) & set(cpu))}")
    print("   seq   mean |d| R G B    >16     >64")
    for s in sorted(set(gl) & set(cpu)):
        (w, h, a), (w2, h2, b) = gl[s], cpu[s]
        if (w, h) != (w2, h2):
            print(f"{s:6d}  sizes differ {w}x{h} {w2}x{h2}"); continue
        n = w * h
        sums, o16, o64 = [0, 0, 0], 0, 0
        diff = bytearray(n * 3)
        for p in range(n):
            m = 0
            for c in range(3):
                d = abs(a[p * 3 + c] - b[p * 3 + c]); sums[c] += d; m = max(m, d)
                diff[p * 3 + c] = min(255, d * 4)
            o16 += m > 16; o64 += m > 64
        print(f"{s:6d}  {sums[0]/n:5.1f} {sums[1]/n:5.1f} {sums[2]/n:5.1f}  {100*o16/n:5.1f}%  {100*o64/n:5.1f}%")
        side = bytearray()
        for y in range(h):
            for img in (a, b, diff):
                side += img[y * w * 3:(y + 1) * w * 3]
        open(os.path.join(out, f"seq_{s}.png"), "wb").write(png_encode(w * 3, h, side))


if __name__ == "__main__":
    main()
