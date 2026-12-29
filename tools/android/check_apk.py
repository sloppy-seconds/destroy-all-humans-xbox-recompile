#!/usr/bin/env python3
"""Check that an APK (or a staged folder) holds our code, SDL's and Khronos's loader, and nothing else.

    tools/android/check_apk.py app-debug.apk [game_files]

Prints every entry. Fails on any path that is not on the list below, on any entry
that is too big or looks like disc content, and on any run of RUN bytes or more in
common with the disc's executable, if that is there to compare (second argument,
default game_files/ here; shorter runs are printed). Lifted code is not caught by
this, and is meant to be there: it is the point of the project. The list names what may be in; a new
kind of file has to be added by hand, on purpose.
"""
import re
import sys
import zipfile
from pathlib import Path

MB = 1 << 20
RUN = 256
ALLOWED = [  # pattern, size limit
    (r"AndroidManifest\.xml", MB),
    (r"resources\.arsc", MB),
    (r"classes\d*\.dex", 8 * MB),
    (r"res/[\w./-]+\.(xml|png)", MB),
    (r"lib/arm64-v8a/libmain\.so", 60 * MB),
    (r"lib/arm64-v8a/libopenxr_loader\.so", 20 * MB),      # Khronos's, vr flavour only
    (r"META-INF/[\w./-]+\.(SF|RSA|MF|version|properties)", MB),
    (r"META-INF/version-control-info\.textproto", MB),
    (r"DebugProbesKt\.bin|kotlin/[\w./-]+\.kotlin_builtins", MB),
]
MAGIC = {
    b"XBEH": "an Xbox executable",
    b"MICROSOFT*XBOX*MEDIA": "an Xbox disc image",
    b"BIKi": "a Bink movie", b"BIKh": "a Bink movie",
    b"\x1bLua": "compiled Lua",
}


def entries(target):
    if target.is_dir():
        for p in sorted(target.rglob("*")):
            if p.is_file():
                yield p.relative_to(target).as_posix(), p.read_bytes()
    else:
        with zipfile.ZipFile(target) as z:
            for i in z.infolist():
                if not i.is_dir():
                    yield i.filename, z.read(i)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    root = Path(__file__).resolve().parents[2]
    xbe = Path(sys.argv[2] if len(sys.argv) > 2 else root / "game_files") / "default.xbe"
    disc = xbe.read_bytes() if xbe.exists() else b""
    # Samples with some variety: runs of zeros and the like are in every file.
    samples = [o for o in range(0, len(disc) - 48, 192) if len(set(disc[o:o + 48])) > 12]
    bad, total, n = [], 0, 0
    for name, data in entries(Path(sys.argv[1])):
        n += 1
        total += len(data)
        print(f"{len(data):>12}  {name}")
        limit = next((lim for pat, lim in ALLOWED if re.fullmatch(pat, name)), None)
        if limit is None:
            bad.append(f"{name}: not on the list")
        elif len(data) > limit:
            bad.append(f"{name}: {len(data)} bytes, over its {limit} limit")
        for m, what in MAGIC.items():
            if data.startswith(m):
                bad.append(f"{name}: starts like {what}")
        end = 0
        for o in samples:
            if o < end:
                continue
            at = data.find(disc[o:o + 48])
            if at < 0:
                continue
            a, b = 0, 48
            while o - a > 0 and at - a > 0 and disc[o - a - 1] == data[at - a - 1]:
                a += 1
            while o + b < len(disc) and at + b < len(data) and disc[o + b] == data[at + b]:
                b += 1
            end = o + b
            line = f"{name}: {a + b} bytes as in default.xbe at 0x{o - a:X}"
            print("      note ", line)
            if a + b >= RUN:
                bad.append(line)
    print(f"{total:>12}  in {n} files; compared with {len(samples)} samples of the game's executable"
          + ("" if disc else " (no default.xbe here: NOT compared)"))
    for b in bad:
        print("FAIL", b)
    if Path(sys.argv[1]).is_file() and Path(sys.argv[1]).stat().st_size > total + MB:
        bad.append("the file is much bigger than what is in it")
        print("FAIL", bad[-1])
    if not n:
        print("FAIL nothing in it")
    print("not clean" if bad or not n else "clean: only code that belongs here")
    return bool(bad) or not n


if __name__ == "__main__":
    sys.exit(main())
