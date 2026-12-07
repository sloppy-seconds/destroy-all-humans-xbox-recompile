#!/usr/bin/env python3
"""Routine status page: every lifted routine and how far it has come.

    .venv/bin/python -I tools/routine_status.py [--log RUN.log ...] [--public]
        [--out build/status/index.html]

One row per routine lifted into src/recomp/gen/ (from the "Original:" header the
lifter writes above each function). For each: address, size, calling convention,
XBE section and library, names, and state:

    lifted                the generated C only
    readable              a readable C version exists (src/readable/manifest.json)
    shadow-verified       ...and a DAH_READABLE=shadow run compared every call: 0 mismatches
    mismatch              ...and a shadow run found differences

and, for a readable routine, its readability grade (R1 / R2 / R3? / R3) as
tools/routine_grade.py --write stored it in the manifest.

--log takes run logs containing "[READABLE] summary|final" lines (the last line
per routine wins, summed across logs).

Names: Ghidra names (analysis/ghidra_names_xbe.json) always; names carried over
from the 2004 dev build (references/old-builds/analysis/retail_names_from_2004dev.tsv,
gitignored, legal status undecided) only when that file exists and --public is
not given. Output goes to build/ (gitignored) by default for that reason.
"""
import argparse
import html
import json
import os
import re
import struct
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "src", "recomp", "gen")
DEV_NAMES = os.path.join(ROOT, "references", "old-builds", "analysis",
                         "retail_names_from_2004dev.tsv")

HDR = re.compile(r"^ \* Original: 0x([0-9A-F]+) - 0x([0-9A-F]+) \((\d+) bytes, (\d+) insns\)")
CC = re.compile(r"^ \* CC: (.*)$")
CAT = re.compile(r"^ \* Category: (\S+)")
FN = re.compile(r"^void ([A-Za-z_0-9]+)\(void\)")
SUMMARY = re.compile(r"\[READABLE\] (?:summary|final) +(\S+) +0x([0-9A-F]+) calls=(\d+) mismatches=(\d+)")


def xbe_sections(path):
    d = open(path, "rb").read()
    base = struct.unpack_from("<I", d, 0x104)[0]
    n = struct.unpack_from("<I", d, 0x11C)[0]
    sh = struct.unpack_from("<I", d, 0x120)[0] - base
    out = []
    for i in range(n):
        _fl, va, vs, _ra, _rs, name_va = struct.unpack_from("<IIIIII", d, sh + i * 56)
        no = name_va - base
        name = d[no:d.index(b"\0", no)].decode("ascii", "replace")
        out.append((va, va + vs, name))
    return out


def section_of(va, secs):
    for lo, hi, name in secs:
        if lo <= va < hi:
            return name
    return "?"


LIB_BY_SECTION = {"XMV": "XMV (movies)", "D3D": "D3D8", "XGRPH": "XGraphics",
                  "DSOUND": "DirectSound", "XPP": "XAPI input (XPP)"}
CRT_NAMES = set("memcpy memmove memset memcmp strlen strcpy strcat strcmp strncmp strncpy "
                "strchr strrchr strstr sprintf vsprintf _vsnprintf malloc free realloc calloc "
                "atoi atof qsort rand srand floor ceil sqrt sin cos atan2 pow fmod".split())


def library(va, sec, dev, ghidra):
    if sec in LIB_BY_SECTION:
        return LIB_BY_SECTION[sec]
    if sec.startswith("BINK"):
        return "Bink"
    if sec != ".text":
        return sec
    n = dev or ghidra or ""
    base = n.split("_0", 1)[0]
    if n.startswith("hk") or "::hk" in n or n.startswith("Havok"):
        return "Havok"
    if n.startswith("lua") or n.startswith("Lua"):
        return "Lua"
    if dev and "::" in dev and not dev.startswith(("std::", "D3D", "CDevice")):
        return "Game"
    if base.lstrip("_") in CRT_NAMES or n.startswith("_"):
        return "C runtime"
    if n:
        return "XDK / runtime (named)"
    return "Unclassified .text"


def load_functions():
    rows = []
    for fn in sorted(os.listdir(GEN)):
        if not (fn.startswith("recomp_") and fn.endswith(".c")) or fn == "recomp_dispatch.c":
            continue
        cur = None
        with open(os.path.join(GEN, fn), encoding="utf-8", errors="replace") as f:
            for ln, line in enumerate(f, 1):
                m = HDR.match(line)
                if m:
                    cur = {"va": int(m.group(1), 16), "end": int(m.group(2), 16),
                           "bytes": int(m.group(3)), "insns": int(m.group(4)),
                           "cc": "", "cat": "", "file": fn}
                    continue
                if cur is None:
                    continue
                m = CC.match(line)
                if m:
                    cur["cc"] = m.group(1)
                    continue
                m = CAT.match(line)
                if m:
                    cur["cat"] = m.group(1)
                    continue
                m = FN.match(line)
                if m:
                    cur["sym"] = m.group(1)
                    cur["line"] = ln
                    rows.append(cur)
                    cur = None
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--log", action="append", default=[])
    ap.add_argument("--public", action="store_true", help="omit dev-build names")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "status", "index.html"))
    a = ap.parse_args()

    secs = xbe_sections(os.path.join(ROOT, "game_files", "default.xbe"))
    ghidra = {int(k, 16): v for k, v in
              json.load(open(os.path.join(ROOT, "analysis", "ghidra_names_xbe.json"))).items()}
    dev = {}
    if not a.public and os.path.exists(DEV_NAMES):
        for line in open(DEV_NAMES, encoding="utf-8", errors="replace"):
            p = line.rstrip("\n").split("\t")
            if len(p) >= 4 and p[0] != "retail_va":
                dev[int(p[0], 16)] = (p[3], p[2])
    manifest = {int(r["va"], 16): r for r in
                json.load(open(os.path.join(ROOT, "src", "readable", "manifest.json")))["routines"]}

    stats = {}
    for lg in a.log:
        last = {}
        for line in open(lg, encoding="utf-8", errors="replace"):
            m = SUMMARY.search(line)
            if m:
                last[int(m.group(2), 16)] = (int(m.group(3)), int(m.group(4)))
        for va, (c, mm) in last.items():
            s = stats.setdefault(va, [0, 0, []])
            s[0] += c
            s[1] += mm
            s[2].append(os.path.basename(os.path.dirname(lg)) or lg)

    rows = load_functions()
    out_rows = []
    for r in rows:
        va = r["va"]
        sec = section_of(va, secs)
        dn = dev.get(va, (None, None))
        gn = ghidra.get(va)
        lib = library(va, sec, dn[0], gn)
        state = "lifted"
        rd = manifest.get(va)
        calls = mism = 0
        if rd:
            state = "readable"
            if va in stats:
                calls, mism = stats[va][0], stats[va][1]
                if calls and mism == 0:
                    state = "shadow-verified"
                elif mism:
                    state = "mismatch"
        out_rows.append({
            "va": "%08X" % va, "bytes": r["bytes"], "insns": r["insns"],
            "cc": (rd.get("convention") if rd else None) or r["cc"],
            "cat": r["cat"], "sec": sec, "lib": lib, "sym": r["sym"],
            "ghidra": gn or "", "dev": dn[0] or "", "devm": dn[1] or "",
            "ours": rd["name"] if rd else "", "rfile": rd["file"] if rd else "",
            "cc_real": rd.get("convention", "") if rd else "",
            "summary": rd["summary"] if rd else "",
            "state": state, "calls": calls, "mism": mism,
            "grade": rd.get("grade", "") if rd else "",
            "src": "src/recomp/gen/%s:%d" % (r["file"], r["line"]),
        })

    libs = {}
    for r in out_rows:
        L = libs.setdefault(r["lib"], {"n": 0, "lifted": 0, "readable": 0,
                                        "shadow-verified": 0, "mismatch": 0, "bytes": 0})
        L["n"] += 1
        L[r["state"]] += 1
        L["bytes"] += r["bytes"]
    meta = {
        "generated": time.strftime("%Y-%m-%d %H:%M"),
        "total": len(out_rows),
        "readable": sum(1 for r in out_rows if r["state"] != "lifted"),
        "verified": sum(1 for r in out_rows if r["state"] == "shadow-verified"),
        "calls": sum(r["calls"] for r in out_rows),
        "logs": sorted({x for s in stats.values() for x in s[2]}),
        "dev_names": bool(dev), "public": a.public,
    }
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    tpl = open(os.path.join(ROOT, "tools", "routine_status.html")).read()
    page = (tpl.replace("/*DATA*/null", json.dumps(out_rows, separators=(",", ":")))
               .replace("/*LIBS*/null", json.dumps(libs))
               .replace("/*META*/null", json.dumps(meta)))
    open(a.out, "w").write(page)
    print("wrote %s: %d routines, %d readable, %d shadow-verified (%d calls compared)%s"
          % (a.out, meta["total"], meta["readable"], meta["verified"], meta["calls"],
             "" if dev else "; dev-build names not included"))


if __name__ == "__main__":
    sys.exit(main())
