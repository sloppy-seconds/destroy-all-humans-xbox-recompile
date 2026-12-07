#!/usr/bin/env python3
"""Extract the game's Lua 4.0 scripts from YOUR OWN disc, as bytecode.

    .venv/bin/python -I tools/lua_extract.py [--blocks game_files/blocks] [--out game_files/scripts]

Unpacks every discard.pkg (tools/pkg_unpack.py), finds each Lua 4.0 chunk
(tools/lua4_scan.py) and writes it to OUT/<group>/<its source path>.luac, so the
tree mirrors the paths the chunks record. Prints counts only.

The output is the game's content: it stays on your machine. game_files/ is
gitignored; never commit what this writes, or anything decompiled from it, and
never paste script source into docs, issues or commits (docs/formats/pkg.md).
"""
import argparse
import os
import shutil
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lua4_scan  # noqa: E402
import pkg_unpack  # noqa: E402


def safe_relpath(src):
    """A chunk's recorded source name as a relative path under the output folder."""
    s = src.rstrip(b"\0").decode("latin-1").lstrip("@=").replace("\\", "/")
    parts = [p for p in s.split("/") if p not in ("", ".", "..") and not re.search(r'[:*?"<>|\x00-\x1f]', p)]
    if not parts:
        return None
    base = "/".join(parts)
    return base[:-4] + ".luac" if base.lower().endswith(".lua") else base + ".luac"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--blocks", default="game_files/blocks")
    ap.add_argument("--out", default="game_files/scripts")
    a = ap.parse_args()
    # start clean: names already present would read as duplicates and get suffixes
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    total = files = 0
    for dp, _, fs in sorted(os.walk(a.blocks)):
        if "discard.pkg" not in fs:
            continue
        group = os.path.relpath(dp, a.blocks).replace(os.sep, "/")
        d = open(os.path.join(dp, "discard.pkg"), "rb").read()
        try:
            data, _ = pkg_unpack.unpack(d)
        except pkg_unpack.Bad:
            data = d                                    # stored unpacked
        n = 0
        i = data.find(lua4_scan.HEADER)
        while i >= 0:
            r = lua4_scan.Reader(data, i + len(lua4_scan.HEADER))
            st = dict.fromkeys(("functions", "with_source_name", "locals", "lineinfo",
                                "string_constants", "instructions"), 0)
            try:
                src = lua4_scan.Reader(data, i + len(lua4_scan.HEADER)).string()
                lua4_scan.function(r, st)
            except lua4_scan.Bad:
                i = data.find(lua4_scan.HEADER, i + 1)
                continue
            rel = safe_relpath(src) or "chunk_%04d.luac" % n
            path = os.path.join(a.out, group, rel)
            if os.path.exists(path):                    # the same path twice in a group
                root, ext = os.path.splitext(path)
                path = "%s.%04d%s" % (root, n, ext)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                f.write(data[i:r.p])
            n += 1
            i = data.find(lua4_scan.HEADER, r.p)
        print("%-20s %4d chunks" % (group, n))
        total += n
        files += 1
    print("%d chunks from %d packages -> %s (gitignored; keep it local)" % (total, files, a.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
