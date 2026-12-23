#!/usr/bin/env python3
"""Compare screenshots of the stereo renderer (docs/vr-plan.md, phase 1). Standard library only.

  vr_shots.py halves SHOT...          left half against right half, for each side-by-side picture
                                      (DAH_STEREO=0 DAH_VR_CHECK=1: any difference is an error)
  vr_shots.py pair A B                two pictures; a side-by-side one is compared by its left half
  vr_shots.py stack OUT SHOT...       the pictures one above another in OUT
"""
import struct
import sys
import zlib


def read(path):
    """(width, height, channels, rows)"""
    b = open(path, "rb").read()
    i, data = 8, b""
    while i < len(b):
        n, kind = struct.unpack(">I4s", b[i:i + 8])
        body = b[i + 8:i + 8 + n]
        i += 12 + n
        if kind == b"IHDR":
            w, h, _, colour = struct.unpack(">IIBB", body[:10])
        elif kind == b"IDAT":
            data += body
    ch = {2: 3, 6: 4}[colour]
    data, stride, prev, rows = zlib.decompress(data), w * ch, bytearray(w * ch), []
    for y in range(h):
        f, r = data[y * (stride + 1)], bytearray(data[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if f == 2:
            r = bytearray((a + c) & 255 for a, c in zip(r, prev))
        elif f:
            for x in range(stride):
                left = r[x - ch] if x >= ch else 0
                up, corner = prev[x], prev[x - ch] if x >= ch else 0
                if f == 1:
                    r[x] = (r[x] + left) & 255
                elif f == 3:
                    r[x] = (r[x] + ((left + up) >> 1)) & 255
                else:
                    q = left + up - corner
                    pa, pb, pc = abs(q - left), abs(q - up), abs(q - corner)
                    r[x] = (r[x] + (left if pa <= pb and pa <= pc else up if pb <= pc else corner)) & 255
        rows.append(bytes(r))
        prev = r
    return w, h, ch, rows


def difference(a, ax, b, bx, w, h):
    total = count = most = 0
    for y in range(h):
        for k in range(3):
            for p, q in zip(a[3][y][ax * a[2] + k:(ax + w) * a[2]:a[2]], b[3][y][bx * b[2] + k:(bx + w) * b[2]:b[2]]):
                if p != q:
                    total, count, most = total + abs(p - q), count + 1, max(most, abs(p - q))
    return f"mean {total / (w * h * 3):.4f}  most {most}  values that differ {100 * count / (w * h * 3):.3f}%"


def stack(out, paths):
    shots = [read(p) for p in paths]
    width, body = max(s[0] for s in shots), b""
    for w, _, ch, rows in shots:
        for r in rows:
            body += b"\0" + b"".join(r[x * ch:x * ch + 3] for x in range(w)) + bytes(3 * (width - w))

    def chunk(kind, d):
        return struct.pack(">I", len(d)) + kind + d + struct.pack(">I", zlib.crc32(kind + d))
    head = struct.pack(">IIBBBBB", width, sum(s[1] for s in shots), 8, 2, 0, 0, 0)
    open(out, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(body)) + chunk(b"IEND", b""))


def main(a):
    if len(a) >= 2 and a[0] == "halves":
        for p in a[1:]:
            s = read(p)
            print(p, difference(s, 0, s, s[0] // 2, s[0] // 2, s[1]))
    elif len(a) == 3 and a[0] == "pair":
        s, t = read(a[1]), read(a[2])
        print(difference(s, 0, t, 0, min(s[0], t[0]), min(s[1], t[1])))
    elif len(a) >= 3 and a[0] == "stack":
        stack(a[1], a[2:])
    else:
        sys.exit(__doc__)


main(sys.argv[1:])
