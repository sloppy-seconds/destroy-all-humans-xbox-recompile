#!/usr/bin/env python3
"""Add or update one line of src/readable/manifest.json without re-dumping the file.

The manifest holds one entry per line; every other line is left byte-for-byte as it
is, the previous last entry gains its comma, and the file must still parse afterwards
(or nothing is written).

    # after the fast check prints "[PASS] ... 13 of 14 cases"
    .venv/bin/python tools/readable_manifest.py add 0xF34D0 --name lod_index \\
        --file src/readable/small.c --convention "thiscall 1p; ret 4; eax" \\
        --summary "the detail level for a distance" --cases 13 --owner claude

    # after readable_check.py --live: marks every [PASS] routine in the output verified
    .venv/bin/python tools/readable_manifest.py verify /var/tmp/dah-check/gate.out
"""
import argparse
import datetime
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PATH = os.path.join(ROOT, "src", "readable", "manifest.json")


def load_lines():
    return open(PATH).read().split("\n")


def save(lines):
    text = "\n".join(lines)
    json.loads(text)                      # refuses to write a file that does not parse
    open(PATH, "w").write(text)


def entry_index(lines, va):
    for i, l in enumerate(lines):
        if f'"va": "{va}"' in l:
            return i
    return None


def cmd_add(a):
    va = "0x%08X" % int(a.va, 16)
    lines = load_lines()
    if entry_index(lines, va) is not None:
        sys.exit(f"{va} already has a manifest line; edit it, do not add a second")
    today = a.date or datetime.date.today().isoformat()
    e = {"va": va, "state": "written", "owner": a.owner, "claimed": today, "name": a.name,
         "file": a.file, "convention": a.convention, "summary": a.summary,
         "replay": {"cases": a.cases, "mismatches": 0, "route": a.route, "date": today}}
    close = max(i for i, l in enumerate(lines) if l.strip() == "]")
    last = close - 1
    while not lines[last].strip():
        last -= 1
    if not lines[last].rstrip().endswith(","):
        lines[last] = lines[last].rstrip() + ","
    lines.insert(close, "    " + json.dumps(e, ensure_ascii=False))
    save(lines)
    print(f"added {va} {a.name} (written, {a.cases} cases)")


def cmd_verify(a):
    out = open(a.output).read()
    hits = re.findall(r"\[PASS\] 0x([0-9A-F]{8}) \S+ \(live, (\S+), (\d+) s\): (\d+) calls, 0 mismatches", out)
    if not hits:
        sys.exit("no live [PASS] lines in " + a.output)
    lines = load_lines()
    today = a.date or datetime.date.today().isoformat()
    marked, skipped = 0, []
    for vahex, route, secs, calls in hits:
        va = "0x" + vahex
        i = entry_index(lines, va)
        if i is None:
            skipped.append(va + " (no line)")
            continue
        l = lines[i].rstrip()
        comma = l.endswith(",")
        e = json.loads(l.rstrip(","))
        if e.get("state") == "verified" and not a.refresh:
            skipped.append(va + " (already verified)")
            continue
        e["state"] = "verified"
        e["verified"] = {"calls": int(calls), "mismatches": 0, "route": route,
                         "window_s": int(secs), "date": today}
        indent = lines[i][:len(lines[i]) - len(lines[i].lstrip())]
        lines[i] = indent + json.dumps(e, ensure_ascii=False) + ("," if comma else "")
        marked += 1
    save(lines)
    print(f"{marked} marked verified" + (f"; skipped: {', '.join(skipped)}" if skipped else ""))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("add", help="a new routine, state written")
    p.add_argument("va")
    for f in ("name", "file", "convention", "summary"):
        p.add_argument("--" + f, required=True)
    p.add_argument("--cases", type=int, required=True, help="the usable count from the [PASS] line")
    p.add_argument("--owner", required=True)
    p.add_argument("--route", default="farm_from_title")
    p.add_argument("--date")
    p.set_defaults(fn=cmd_add)
    p = sub.add_parser("verify", help="mark the [PASS] routines of a --live output verified")
    p.add_argument("output")
    p.add_argument("--refresh", action="store_true", help="also replace an existing verified block")
    p.add_argument("--date")
    p.set_defaults(fn=cmd_verify)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
