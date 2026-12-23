#!/usr/bin/env python3
"""Ask the recomp index where things are, instead of grepping 1.4 M lines of lifted C.

    .venv/bin/python tools/recomp_query.py def SUB_0019F250
    .venv/bin/python tools/recomp_query.py def 0x51680
    .venv/bin/python tools/recomp_query.py callers sub_00051270
    .venv/bin/python tools/recomp_query.py callees sub_00051680
    .venv/bin/python tools/recomp_query.py offset +0x08
    .venv/bin/python tools/recomp_query.py offset 0X8207C800 --json

Reads references/recomp_index.json (tools/recomp_index.py writes it). Lookups are
case-insensitive and numbers are normalised, so `0x8207C800`, `8207c800` and
`0X8207C800` are one query and `+0x08`, `0x8` and `8` are another.

Every answer carries the source tag — gen, manual or replacement — because the same
address can have live hand-written code and superseded lifted code sitting on it at
once, and reading the wrong one is the expensive mistake. A `def` that has a readable
replacement says so on its own line, above the answer.

Numbers: a bare digit string is DECIMAL (so `8` is 0x8); use `0x` for hex. A token
with a letter in it is hex. This matches C, and it is the one rule worth remembering.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys

DEFAULT_INDEX = "references/recomp_index.json"
TAG_ORDER = {"gen": 0, "manual": 1, "replacement": 2}
KIND_NAME = {0: "call", 1: "direct", 2: "indirect"}


class Index:
    def __init__(self, path):
        with open(path, "r", encoding="utf-8") as fh:
            d = json.load(fh)
        self.raw = d
        self.sources = d["sources"]
        self.funcs = d["functions"]
        self.by_name = d["by_name"]
        self.callees = d["callees"]
        self.edges = d["edges"]
        self.values = d["values"]
        self.dispatch = d["dispatch"]
        self.replacements = d["replacements"]
        self.summary = d["summary"]
        self.kinds = {v: k for k, v in d["edge_kinds"].items()}
        self.va_to_fn = {r["va"]: r["fn"] for r in self.dispatch}
        self.replaced = {r["va"]: r for r in self.replacements}
        self.replaced_glue = {}
        for r in self.replacements:
            self.replaced_glue[r["glue"].lower()] = r
            self.replaced_glue[r["name"].lower()] = r

    # -- helpers --------------------------------------------------------------

    def src(self, i):
        return self.sources[i]

    def where(self, i, line):
        return "%s:%d" % (self.sources[i]["path"], line)

    def tag(self, i):
        return self.sources[i]["tag"]

    def func(self, fid):
        return self.funcs[fid]["name"] if fid >= 0 else "<file-scope>"

    def defs(self, name_lc):
        ids = self.by_name.get(name_lc, [])
        if not ids and name_lc.startswith("sub_"):
            # A bare VA query that arrived as a symbol: 0x51680 -> sub_00051680.
            ids = self.by_name.get("sub_" + name_lc[4:], [])
        return [self.funcs[i] for i in ids]

    def resolve(self, arg):
        """Turn a symbol or a VA into the canonical symbol name to look up."""
        s = arg.strip().strip("[](){};,'\"").strip()
        if re.fullmatch(r"(?i)0x[0-9a-f]+", s):
            key = "0x%x" % int(s, 16)
            fn = self.va_to_fn.get(key) or self.funcs_name_at_va(key)
            if fn:
                return fn.lower(), key
        return s.lower(), None

    def funcs_name_at_va(self, va):
        for f in self.funcs:
            if f["va"] == va:
                return f["name"]
        return None

    def callers_of(self, name_lc):
        out = []
        for caller, cid, src, line, kind in self.edges:
            if self.callees[cid].lower() == name_lc:
                out.append((caller, src, line, kind))
        return out

    def callees_of(self, name_lc):
        out = []
        for caller, cid, src, line, kind in self.edges:
            if caller >= 0 and self.funcs[caller]["name_lc"] == name_lc:
                out.append((self.callees[cid], src, line, kind))
        return out


def norm_number(arg):
    """Normalise a number written any of the ways the codebase writes it."""
    s = arg.strip().lstrip("+-").strip()
    neg = arg.strip().startswith("-")
    if re.fullmatch(r"(?i)0x[0-9a-f]+", s):
        v = int(s, 16)
    elif re.fullmatch(r"[0-9a-fA-F]+", s):
        v = int(s, 16) if re.search(r"[a-fA-F]", s) else int(s, 10)
    else:
        raise ValueError("not a number I understand: %r" % arg)
    return ("-" if neg else "") + "0x%x" % v


def note(msg):
    print("NOTE: " + msg)


# -- commands -----------------------------------------------------------------


def cmd_def(ix, arg, a):
    name_lc, va = ix.resolve(arg)
    defs = ix.defs(name_lc)
    rows = []
    for f in sorted(defs, key=lambda f: (TAG_ORDER.get(f["tag"], 9), f["src"], f["line"])):
        rows.append({"name": f["name"], "tag": f["tag"], "file": ix.src(f["src"])["path"],
                     "line": f["line"], "linkage": f["linkage"], "va": f["va"]})

    # The thing that actually matters: is hand-written code sitting on this address?
    alerts = []
    reg = ix.replaced.get(va) if va else None
    if reg is None:
        reg = ix.replaced_glue.get(name_lc)
    if reg and reg["gen"].lower() == name_lc:
        alerts.append("this lifted routine is REPLACED by readable code: %s (%s) at %s. "
                      "Under DAH_READABLE=on the readable one runs and this body does "
                      "not — read that file for current behaviour."
                      % (reg["name"], reg["glue"], ix.where(reg["src"], reg["line"])))
    elif reg:
        alerts.append("this is the live readable replacement for %s (%s), lifted VA %s"
                      % (reg["gen"], reg["name"], reg["va"]))
    if len({f["tag"] for f in defs}) > 1:
        alerts.append("defined in %d different layers: %s"
                      % (len({f["tag"] for f in defs}), ", ".join(sorted(
                          {f["tag"] for f in defs}, key=lambda t: TAG_ORDER.get(t, 9)))))
    if len(defs) > 1 and len({f["tag"] for f in defs}) == 1:
        alerts.append("%d definitions in one layer — %s, so they are distinct "
                      "file-scope helpers, not shadowing"
                      % (len(defs), "all static" if all(
                          f["linkage"] == "static" for f in defs) else "external linkage"))

    if a.json:
        print(json.dumps({"query": arg, "symbol": name_lc, "va": va,
                          "defs": rows, "alerts": alerts}, indent=1))
        return 0 if rows else 1
    if not rows:
        print("no definition for %s" % arg)
        if va:
            note("%s parses as a VA but no lifted routine owns it" % va)
        return 1
    for m in alerts:
        note(m)
    print("%s — %d definition(s)" % (rows[0]["name"], len(rows)))
    for r in rows:
        print("  %-11s %s:%d%s" % (r["tag"], r["file"], r["line"],
                                    "  va %s" % r["va"] if r["va"] else ""))
    return 0


def _graph(ix, arg, direction, a):
    name_lc, va = ix.resolve(arg)
    items = ix.callers_of(name_lc) if direction == "callers" else ix.callees_of(name_lc)
    # Sort by file then line so the answer reads top-to-bottom like the source.
    key = (lambda t: (t[1], t[2])) if direction == "callers" else (lambda t: (t[1], t[2]))
    items = sorted(items, key=key)
    shown = items[:a.limit]
    if a.json:
        out = []
        for it in shown:
            if direction == "callers":
                out.append({"from": ix.func(it[0]), "at": ix.where(it[1], it[2]),
                            "tag": ix.tag(it[1]), "kind": KIND_NAME[it[3]]})
            else:
                out.append({"to": it[0], "at": ix.where(it[1], it[2]),
                            "tag": ix.tag(it[1]), "kind": KIND_NAME[it[3]]})
        print(json.dumps({"query": arg, "symbol": name_lc, direction: out,
                          "total": len(items)}, indent=1))
        return 0 if items else 1
    print("%s of %s — %d" % (direction, name_lc, len(items)))
    if not items:
        note("no static %s. Most lifted routines are reached through a vtable or an "
             "indirect call, which no static index can name; check the dispatch table "
             "and the vtables in .rdata." % direction)
        return 1
    for it in shown:
        if direction == "callers":
            print("  %-11s %s  %s [%s]" % (ix.tag(it[1]), ix.where(it[1], it[2]),
                                           ix.func(it[0]), KIND_NAME[it[3]]))
        else:
            print("  %-11s %s  %s [%s]" % (ix.tag(it[1]), ix.where(it[1], it[2]),
                                           it[0], KIND_NAME[it[3]]))
    if len(items) > len(shown):
        note("%d more, --limit %d to see them" % (len(items) - len(shown), len(items)))
    return 0


def cmd_offset(ix, arg, a):
    key = norm_number(arg)
    slot = ix.values.get(key)
    if not slot:
        if a.json:
            print(json.dumps({"query": arg, "value": key, "sites": [], "total": 0}))
        else:
            print("no site references %s" % key)
            note("the index covers src/recomp/gen, src/recomp_manual.c and "
                 "src/readable/*.c only")
        return 1
    sites = slot["sites"]
    rows = []
    for i in range(0, len(sites), 4):
        src, line, func, off = sites[i:i + 4]
        rows.append({"at": ix.where(src, line), "tag": ix.tag(src),
                     "file": ix.src(src)["path"], "line": line,
                     "in": ix.func(func), "offset_context": bool(off)})
    rows.sort(key=lambda r: (TAG_ORDER.get(r["tag"], 9), r["file"], r["line"]))
    shown = rows[:a.limit]
    if a.json:
        print(json.dumps({"query": arg, "value": key, "total": slot["n"],
                          "truncated": slot.get("truncated", False),
                          "sites": shown}, indent=1))
        return 0
    print("%s — %d site(s)%s" % (key, slot["n"],
                                 ", index capped, see `truncated`"
                                 if slot.get("truncated") else ""))
    for r in shown:
        print("  %-11s %s  in %s%s" % (r["tag"], r["at"], r["in"],
                                       "  (offset)" if r["offset_context"] else ""))
    if len(rows) < slot["n"]:
        note("%d of %d stored; re-run recomp_index.py --full for every site"
             % (len(rows), slot["n"]))
    elif len(shown) < len(rows):
        note("%d more, --limit %d to see them" % (len(rows) - len(shown), len(rows)))
    return 0


def cmd_stats(ix, arg, a):
    s = ix.summary
    if a.json:
        print(json.dumps(s, indent=1))
        return 0
    print("index %s" % ix.raw.get("out", DEFAULT_INDEX))
    print("  %d files, %s lines: %s" % (
        s["files"], format(s["lines"], ","),
        ", ".join("%s %d" % (t, n) for t, n in sorted(s["files_by_tag"].items()))))
    print("  %s functions, %s dispatch rows, %d registry links"
          % (format(s["functions"], ","), format(s["dispatch_rows"], ","),
             s["registry_links"]))
    print("  %s call edges (%s direct, %s indirect, %s plain C)"
          % (format(s["call_edges"], ","), format(s["direct_edges"], ","),
             format(s["indirect_edges"], ","),
             format(s["call_edges"] - s["direct_edges"] - s["indirect_edges"], ",")))
    print("  %s unique normalised values" % format(s["unique_values"], ","))
    return 0


COMMANDS = {
    "def": cmd_def,
    "callers": lambda ix, arg, a: _graph(ix, arg, "callers", a),
    "callees": lambda ix, arg, a: _graph(ix, arg, "callees", a),
    "offset": cmd_offset,
    "value": cmd_offset,
    "const": cmd_offset,
    "stats": cmd_stats,
}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("cmd", nargs="?", choices=sorted(COMMANDS), help="what to ask")
    ap.add_argument("arg", nargs="?", default="", help="symbol, VA, or number")
    ap.add_argument("--index", default=None, help="index path (default %s)" % DEFAULT_INDEX)
    ap.add_argument("--root", default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument("--json", action="store_true", help="machine-readable output")
    ap.add_argument("--limit", type=int, default=40, help="max rows (default 40)")
    a = ap.parse_args()

    if not a.cmd:
        ap.print_help()
        return 2
    path = a.index if (a.index and os.path.isabs(a.index)) else os.path.join(
        a.root, a.index or DEFAULT_INDEX)
    if not os.path.exists(path):
        sys.stderr.write("no index at %s\n"
                         "build it: .venv/bin/python tools/recomp_index.py\n" % path)
        return 3
    ix = Index(path)
    try:
        return COMMANDS[a.cmd](ix, a.arg, a)
    except ValueError as e:
        sys.stderr.write("%s\n" % e)
        return 2


if __name__ == "__main__":
    sys.exit(main())
