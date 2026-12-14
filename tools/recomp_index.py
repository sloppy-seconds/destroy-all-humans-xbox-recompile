#!/usr/bin/env python3
"""Deterministic symbol / call-graph / offset index over the lifted and hand-written C.

    .venv/bin/python tools/recomp_index.py [--out PATH] [--pretty] [--full]

Queries go through tools/recomp_query.py, which reads what this writes. The point is
to answer "where is `sub_0019F250` defined", "who calls it", "what does it call" and
"who touches offset `+0x2A0`" without grepping 1.4 M lines of generated C, and to say
which LAYER each hit came from — generated, manual, or a readable replacement — so a
shadowed routine is never mistaken for the live one.

What gets scanned, and the tag each file gets:

    src/recomp/gen/*.c     gen           the lifter's output
    src/recomp_manual.c    manual        hand-written overrides and diagnostics
    src/readable/*.c       replacement   the readable-C ports

Nothing here is a build input: the index is a JSON artifact under references/, so
CMakeLists.txt and build.ninja are untouched by design.

Output is deterministic — same inputs, byte-identical file. Sources are walked in
sorted order, every list is sorted, keys are sorted, and there is no timestamp.
Diff two runs to see what a code change actually moved.

Numbers are normalised to one canonical form, `0x` + lowercase with leading zeros
stripped (`0x0` stays `0x0`), so `0x8207C800`, `8207c800` and `0X8207C800` land on the
same key. A bare token counts as hex only if it is at least MIN_BARE_HEX long and
contains a letter, which keeps identifiers like `add` or `cafe` out of the number
table while still catching the addresses the lifter writes bare.
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import re
import sys

INDEX_VERSION = 1
DEFAULT_OUT = "references/recomp_index.json"

# Tags, and the globs that earn them. Order is display order; scanning is sorted.
LAYERS = (
    ("gen", ("src/recomp/gen/*.c",)),
    ("manual", ("src/recomp_manual.c",)),
    ("replacement", ("src/readable/*.c",)),
)

# A bare hex token has to be this long AND contain a letter, so `sub_000507F0`'s
# innards and short identifiers are not mistaken for addresses.
MIN_BARE_HEX = 6

# How many sites to keep per value. The exact count is always stored; a value over the
# cap gets `truncated: true`. Common constants (0xFFFFFFFF, the flag masks) appear
# tens of thousands of times and listing them is noise, not information.
SITE_CAP = 64

C_KEYWORDS = frozenset("""
if for while switch return sizeof defined do else case default break continue goto
and and_eq bitand bitor compl not not_eq or or_eq static_assert va_arg asm __attribute__
__builtin_expect __extension__ typeof alignof _Alignof _Static_assert decltype
""".split())

RE_HEX_PREFIXED = re.compile(r"0[xX]([0-9A-Fa-f]+)")
RE_BARE_HEX = re.compile(r"\b([0-9A-Fa-f]{%d,})\b" % MIN_BARE_HEX)
RE_DECIMAL = re.compile(r"(?<![0-9A-Za-z_.])(\d+)(?![0-9A-Za-z_.])")
RE_IDENT_CALL = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)\s*\(")
RE_ORIGINAL_VA = re.compile(r"Original:\s*(0[xX][0-9A-Fa-f]+)")
RE_SUB_NAME = re.compile(r"^sub_[0-9A-Fa-f]+$", re.I)

# A definition starts at column 0, names a function, and is not a prototype.
RE_DEF_HEAD = re.compile(
    r"^((?:(?:static|extern|inline|__inline|_Noreturn|register)\s+)+)?"
    r"([A-Za-z_][A-Za-z0-9_]*)"          # return type
    r"(?:\s*\*)*\s+\**"                  # optional pointer stars
    r"([A-Za-z_][A-Za-z0-9_]*)"          # the function name
    r"\s*\("                             # and the open paren
)

# registry.c's k_routines rows: { VA, "name", sub_VA, glue, RET, writes }.
RE_REGISTRY_ROW = re.compile(
    r"\{\s*(0[xX][0-9A-Fa-f]+)u?\s*,\s*\"([^\"]*)\"\s*,\s*"
    r"([A-Za-z_][A-Za-z0-9_]*)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)"
)

# The lifted code does not call `sub_X()`; the lifter emits a macro that carries the
# guest VA alongside the symbol, and indirect calls are a macro whose target is only
# known at run time. A call graph that greps for `name(` finds almost none of this.
RE_ABI_CALL = re.compile(
    r"RECOMP_[A-Z_]*CALL\(\s*(0[xX][0-9A-Fa-f]+)u?\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
RE_ICALL_SITE = re.compile(r"RECOMP_ICALL_SAFE_AT\w*\(([^)]*)\)")

# recomp_dispatch.c's table: { VA, (recomp_func_t)symbol } — the authoritative
# VA-to-symbol map for the lifted code.
RE_DISPATCH_ROW = re.compile(
    r"\{\s*(0[xX][0-9A-Fa-f]+)u?\s*,\s*\(recomp_func_t\)\s*([A-Za-z_][A-Za-z0-9_]*)\s*\}")

# Edge kinds.
K_CALL, K_DIRECT, K_INDIRECT = 0, 1, 2


def canon(value: int) -> str:
    """Canonical key for a number: 0x, lowercase, no leading zeros, 0x0 stays 0x0."""
    return "0x%x" % value


def strip_comments_and_strings(line, in_block):
    """Blank out comments and string/char bodies, preserving column offsets.

    Returns (clean_line, still_in_block). Columns matter because `+ 0x58` is only
    recognisable as an offset by what sits to its left.
    """
    out = []
    i = 0
    n = len(line)
    while i < n:
        if in_block:
            j = line.find("*/", i)
            if j < 0:
                out.append(" " * (n - i))
                i = n
                break
            out.append(" " * (j + 2 - i))
            in_block = False
            i = j + 2
            continue
        c = line[i]
        if c == "/" and line[i + 1: i + 2] == "*":
            in_block = True
            out.append("  ")
            i += 2
            continue
        if c == "/" and line[i + 1: i + 2] == "/":
            out.append(" " * (n - i))
            break
        if c == '"' or c == "'":
            quote = c
            j = i + 1
            while j < n:
                if line[j] == "\\":
                    j += 2
                    continue
                if line[j] == quote:
                    j += 1
                    break
                j += 1
            out.append(" " + " " * max(0, min(j, n) - i - 1))
            i = max(j, i + 1)
            continue
        out.append(c)
        i += 1
    return "".join(out), in_block


def offset_flags(clean, matches):
    """Per match, True when the number sits in a `+ n` / `- n` offset position."""
    flags = []
    for m in matches:
        k = len(clean[:m.start()].rstrip())
        flags.append(bool(k) and clean[k - 1] in "+-")
    return flags


class Builder:
    def __init__(self, root, site_cap=SITE_CAP):
        self.root = root
        self.site_cap = site_cap
        self.sources = []        # [{path, tag, lines}]
        self.funcs = []          # [{name, name_lc, src, line, tag, va, dup}]
        self.func_index = {}     # name_lc -> [func id]
        self.callee_names = {}   # name -> callee id
        self.edges = []          # (caller, callee_id, src, line, kind)
        self.values = {}         # canon -> {"n": int, "sites": [src,line,func,flags,...]}
        self.replacements = []
        self.dispatch = []
        self.stats = {"call_tokens": 0, "const_tokens": 0}

    # -- tables ---------------------------------------------------------------

    def add_source(self, rel, tag, lines):
        self.sources.append({"path": rel, "tag": tag, "lines": lines})
        return len(self.sources) - 1

    def add_func(self, name, src, line, va, static_linkage):
        lc = name.lower()
        self.funcs.append({"name": name, "name_lc": lc, "src": src, "line": line,
                           "tag": self.sources[src]["tag"], "va": va,
                           "linkage": "static" if static_linkage else "external"})
        self.func_index.setdefault(lc, []).append(len(self.funcs) - 1)

    def callee_id(self, name):
        cid = self.callee_names.get(name)
        if cid is None:
            cid = len(self.callee_names)
            self.callee_names[name] = cid
        return cid

    def add_value(self, canon_key, src, line, func, is_offset):
        slot = self.values.get(canon_key)
        if slot is None:
            slot = self.values[canon_key] = {"n": 0, "sites": []}
        slot["n"] += 1
        if len(slot["sites"]) < self.site_cap * 4:      # sites are 4 ints each
            slot["sites"].extend((src, line, func if func is not None else -1,
                                  1 if is_offset else 0))

    # -- one file -------------------------------------------------------------

    def scan(self, rel, tag):
        path = os.path.join(self.root, rel)
        with open(path, "r", encoding="utf-8", errors="replace") as fh:
            raw = fh.read().splitlines()
        src = self.add_source(rel, tag, len(raw))

        # Pass 1: blank out comments and string bodies once, keeping line numbers and
        # columns so `+ 0x58` is still recognisable as an offset afterwards.
        codes = []
        in_block = False
        for text in raw:
            code, in_block = strip_comments_and_strings(text, in_block)
            codes.append(code)

        # Pass 2: definitions. A definition starts at column 0, names a function, is
        # not a prototype, and its '{' arrives before any ';' — possibly a few lines
        # down when the parameter list is wrapped.
        defs = {}                       # 0-based line -> name
        for i, code in enumerate(codes):
            if not code or code[0] in " \t#" or not code[0].isalpha():
                continue
            m = RE_DEF_HEAD.match(code)
            if not m or m.group(3) in C_KEYWORDS:
                continue
            sig = code
            j = i
            while "{" not in sig.split("(", 1)[-1] and ";" not in sig:
                j += 1
                if j >= len(codes) or j > i + 8:
                    break
                sig += codes[j]
            if "{" in sig.split("(", 1)[-1] and ";" not in sig[:sig.index("{")]:
                defs[i] = (m.group(3), "static" in (m.group(1) or ""))

        # Pass 3: walk the file once, tracking which function body we are inside.
        cur = None
        depth = 0
        pending_va = None
        for i, code in enumerate(codes):
            lineno = i + 1
            if "Original:" in raw[i]:
                m = RE_ORIGINAL_VA.search(raw[i])
                if m:
                    pending_va = canon(int(m.group(1), 16))

            if i in defs:
                self.add_func(defs[i][0], src, lineno, pending_va, defs[i][1])
                cur = len(self.funcs) - 1
                depth = 0
                pending_va = None

            # --- numbers ----------------------------------------------------
            hexes = list(RE_HEX_PREFIXED.finditer(code))
            spans = [m.span() for m in hexes]
            decs = [m for m in RE_DECIMAL.finditer(code)
                    if not any(s <= m.start() < e for s, e in spans)]
            dspans = spans + [m.span() for m in decs]
            bare = [m for m in RE_BARE_HEX.finditer(code)
                    if any(c in "abcdefABCDEF" for c in m.group(1))
                    and not any(s <= m.start() < e for s, e in dspans)]

            for group, base in ((hexes, 16), (decs, 10), (bare, 16)):
                if not group:
                    continue
                for m, is_off in zip(group, offset_flags(code, group)):
                    self.stats["const_tokens"] += 1
                    self.add_value(canon(int(m.group(1), base)), src, lineno, cur, is_off)

            # --- calls ------------------------------------------------------
            # Lifted code: the macro form is the call graph. `sub_X` only ever appears
            # as the macro's second argument, never as `sub_X(`.
            hit = False
            for m in RE_ABI_CALL.finditer(code):
                hit = True
                self.stats["call_tokens"] += 1
                self.edges.append((cur if cur is not None else -1,
                                   self.callee_id(m.group(2)), src, lineno, K_DIRECT))
            for m in RE_ICALL_SITE.finditer(code):
                hit = True
                self.stats["call_tokens"] += 1
                self.edges.append((cur if cur is not None else -1,
                                   self.callee_id("<indirect>"), src, lineno, K_INDIRECT))

            # Hand-written C, and anything the macros did not cover: ordinary calls.
            # Only inside a function body — at file scope `sub_X(void);` is a
            # declaration, and those are not callers.
            if cur is not None and not hit:
                for m in RE_IDENT_CALL.finditer(code):
                    name = m.group(1)
                    if name in C_KEYWORDS or name == self.funcs[cur]["name"]:
                        continue
                    self.stats["call_tokens"] += 1
                    self.edges.append((cur, self.callee_id(name), src, lineno, K_CALL))

            # --- VA-to-symbol dispatch table --------------------------------
            for m in RE_DISPATCH_ROW.finditer(code):
                self.dispatch.append({"va": canon(int(m.group(1), 16)),
                                      "fn": m.group(2), "src": src, "line": lineno})

            # --- registry cross-links --------------------------------------
            # Matched on the raw line: the row's name field is a string literal, and
            # pass 1 blanked string bodies out.
            if tag == "replacement":
                for m in RE_REGISTRY_ROW.finditer(raw[i]):
                    self.replacements.append({
                        "va": canon(int(m.group(1), 16)),
                        "name": m.group(2),
                        "gen": m.group(3),
                        "glue": m.group(4),
                        "src": src, "line": lineno,
                    })

            # --- brace depth, so we know where the body ends ----------------
            if cur is not None:
                depth += code.count("{") - code.count("}")
                if depth <= 0 and "}" in code:
                    cur = None
                    depth = 0

    # -- finish ---------------------------------------------------------------

    def finish(self):
        for fid, f in enumerate(self.funcs):
            f["dup"] = len(self.func_index[f["name_lc"]]) > 1

        # Which generated routine does each readable replacement stand in for?
        # The dispatch table is the authoritative VA-to-symbol map; the doc-comment
        # VA is the fallback for anything it does not list.
        va_to_func = {}
        for f in self.funcs:
            if f["va"] and f["tag"] == "gen":
                va_to_func.setdefault(f["va"], f["name"])
        for d in self.dispatch:
            va_to_func[d["va"]] = d["fn"]
        for r in self.replacements:
            r["replaces"] = va_to_func.get(r["va"])

        # Edges: keep the ones that point at something we actually index, plus every
        # sub_* target (the lifter's universe), and drop macro/libc chatter.
        by_id = {i: n for n, i in self.callee_names.items()}
        known = set(self.func_index)
        kept = []
        for caller, cid, src, line, kind in self.edges:
            name = by_id[cid]
            if kind != K_CALL or name.lower() in known or RE_SUB_NAME.match(name):
                kept.append((caller, cid, src, line, kind))
        kept.sort(key=lambda e: (e[2], e[3], e[0], e[1]))
        self.edges = kept

        values = {}
        for key in sorted(self.values, key=lambda k: (len(k), k)):
            slot = self.values[key]
            sites = slot["sites"]
            truncated = slot["n"] * 4 > len(sites)
            values[key] = {"n": slot["n"], "sites": sites}
            if truncated:
                values[key]["truncated"] = True

        callees = [n for n, _ in sorted(self.callee_names.items(), key=lambda kv: kv[1])]

        dupes = sorted({f["name_lc"] for f in self.funcs if f["dup"]})
        # A `static` name repeated across files is two unrelated file-scope helpers,
        # which is normal. Only external linkage can actually shadow or accompany a
        # generated routine, so that is what gets flagged.
        external = sorted(
            {name for name in dupes
             if len({self.funcs[i]["src"] for i in self.func_index[name]
                     if self.funcs[i]["linkage"] == "external"}) > 1})
        cross = []
        for name in dupes:
            tags = {self.funcs[i]["tag"] for i in self.func_index[name]
                    if self.funcs[i]["linkage"] == "external"}
            if len(tags) > 1:
                cross.append(name)

        return {
            "index_version": INDEX_VERSION,
            "tool": "tools/recomp_index.py",
            "layers": [t for t, _ in LAYERS],
            "sources": self.sources,
            "functions": self.funcs,
            "by_name": {k: sorted(v) for k, v in sorted(self.func_index.items())},
            "callees": callees,
            "edges": [[a, b, c, d, k] for a, b, c, d, k in self.edges],
            "edge_kinds": {"call": K_CALL, "direct": K_DIRECT, "indirect": K_INDIRECT},
            "dispatch": sorted(self.dispatch, key=lambda d: (d["src"], d["line"])),
            "values": values,
            "replacements": sorted(self.replacements,
                                   key=lambda r: (r["src"], r["line"])),
            "summary": {
                "files": len(self.sources),
                "files_by_tag": {t: sum(1 for s in self.sources if s["tag"] == t)
                                 for t, _ in LAYERS},
                "lines": sum(s["lines"] for s in self.sources),
                "functions": len(self.funcs),
                "call_edges": len(self.edges),
                "direct_edges": sum(1 for e in self.edges if e[4] == K_DIRECT),
                "indirect_edges": sum(1 for e in self.edges if e[4] == K_INDIRECT),
                "dispatch_rows": len(self.dispatch),
                "call_tokens_seen": self.stats["call_tokens"],
                "const_tokens_seen": self.stats["const_tokens"],
                "unique_values": len(values),
                "duplicate_symbols": len(dupes),
                "duplicate_symbol_names": dupes,
                "external_duplicates": external,
                "cross_layer_duplicates": cross,
                "registry_links": len(self.replacements),
            },
        }


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", default=os.path.dirname(os.path.dirname(
        os.path.abspath(__file__))), help="repo root (default: this tool's parent)")
    ap.add_argument("--out", default=None, help="output path (default %s)" % DEFAULT_OUT)
    ap.add_argument("--pretty", action="store_true", help="indent the JSON")
    ap.add_argument("--full", action="store_true",
                    help="keep every site for every value (no cap)")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()

    root = os.path.abspath(a.root)
    out_arg = a.out or DEFAULT_OUT
    out = out_arg if os.path.isabs(out_arg) else os.path.join(root, out_arg)
    cap = 10 ** 9 if a.full else SITE_CAP

    b = Builder(root, site_cap=cap)
    for tag, patterns in LAYERS:
        rels = set()
        for pat in patterns:
            rels.update(glob.glob(os.path.join(root, pat)))
        for path in sorted(rels):
            if os.path.isfile(path):
                b.scan(os.path.relpath(path, root), tag)

    doc = b.finish()
    doc["out"] = os.path.relpath(out, root)

    os.makedirs(os.path.dirname(out), exist_ok=True)
    text = (json.dumps(doc, indent=1, sort_keys=True, ensure_ascii=False) if a.pretty
            else json.dumps(doc, sort_keys=True, separators=(",", ":"), ensure_ascii=False))
    with open(out, "w", encoding="utf-8") as fh:
        fh.write(text + "\n")

    if not a.quiet:
        s = doc["summary"]
        print("indexed %d files, %s lines" % (s["files"], format(s["lines"], ",")))
        for tag, _ in LAYERS:
            print("  %-12s %3d files" % (tag, s["files_by_tag"][tag]))
        print("functions   %s" % format(s["functions"], ","))
        print("call edges  %s  (%s direct by VA, %s indirect site, %s plain C)"
              % (format(s["call_edges"], ","), format(s["direct_edges"], ","),
                 format(s["indirect_edges"], ","),
                 format(s["call_edges"] - s["direct_edges"] - s["indirect_edges"], ",")))
        print("dispatch    %s lifted VA-to-symbol rows" % format(s["dispatch_rows"], ","))
        print("values      %s unique  (from %s numeric tokens)"
              % (format(s["unique_values"], ","), format(s["const_tokens_seen"], ",")))
        print("duplicates  %d name(s) defined more than once, %d with external linkage%s"
              % (s["duplicate_symbols"], len(s["external_duplicates"]),
                 ": " + ", ".join(s["external_duplicates"][:8])
                 if s["external_duplicates"] else ""))
        if s["cross_layer_duplicates"]:
            print("            %d of them across layers: %s"
                  % (len(s["cross_layer_duplicates"]),
                     ", ".join(s["cross_layer_duplicates"][:8])))
        print("registry    %d readable replacement(s) linked to a lifted VA"
              % s["registry_links"])
        print("wrote       %s  (%s bytes)"
              % (os.path.relpath(out, root), format(os.path.getsize(out), ",")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
