#!/usr/bin/env python3
"""Is a readable routine's register residue read by anyone?

The shadow harness compares eax, ST0, the callee-saved registers, esp and the
declared writes; it does not compare ecx or edx. Many glues still reproduce
what the original left in them. This finds out, per routine and register,
whether any caller can see it:

  dead     at every direct call site, the register is written before it is
           read on every path from the return address
  live     some path reads it first (a read, or a call that may take it as
           an argument: thiscall ecx, fastcall edx)
  unknown  some path leaves the function, or a branch target is outside it,
           before the register is settled
  indirect the routine has no direct call site (vtable, callback): unknown

Only `dead` licenses deleting residue. The scan walks the lifted C in
src/recomp/gen/ (registers are the globals eax/ecx/edx, control flow is goto
between loc_ labels), within the caller, from the return address.

    .venv/bin/python -I tools/residue_scan.py [--reg ecx,edx] [--va 0x...]
"""
import argparse
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "src", "recomp", "gen")
MANIFEST = os.path.join(ROOT, "src", "readable", "manifest.json")

CALL_RE = re.compile(r'RECOMP_ABI_CALL\(0x([0-9A-Fa-f]{8})u')
ANY_CALL_RE = re.compile(r'RECOMP_(ABI_CALL|ICALL\w*)\s*\(')
LABEL_RE = re.compile(r'^(loc_[0-9A-Fa-f]{8}):')
GOTO_RE = re.compile(r'goto\s+(loc_[0-9A-Fa-f]{8})\s*;')
FUNC_RE = re.compile(r'^void (sub_[0-9A-Fa-f]{8})\(void\)')
COMMENT_RE = re.compile(r'/\*.*?\*/')
MAX_STEPS = 4000


def load_functions():
    """[(name, [code lines without comments], {label: index})] for every
    lifted function, and the call sites: va -> [(func index, line index)]."""
    funcs, sites = [], {}
    for path in sorted(glob.glob(os.path.join(GEN, "recomp_*.c"))):
        cur = None
        for raw in open(path, errors="replace"):
            m = FUNC_RE.match(raw)
            if m:
                cur = (m.group(1), [], {})
                funcs.append(cur)
                continue
            if cur is None:
                continue
            if raw.startswith("}"):
                cur = None
                continue
            line = COMMENT_RE.sub("", raw).rstrip()
            lm = LABEL_RE.match(line.strip())
            if lm:
                cur[2][lm.group(1)] = len(cur[1])
            cm = CALL_RE.search(line)
            if cm:
                sites.setdefault(int(cm.group(1), 16), []).append((len(funcs) - 1, len(cur[1])))
            cur[1].append(line)
    return funcs, sites


CALLEE_RE = re.compile(r'RECOMP_ABI_CALL\(0x[0-9A-Fa-f]{8}u,\s*(sub_[0-9A-Fa-f]{8})\)')


class Scanner:
    def __init__(self, funcs):
        self.funcs = funcs
        self.by_name = {f[0]: f for f in funcs}
        self.entry_memo = {}
        self.why = None                  # (function, line) that decided the last walk

    def line_effect(self, line, reg):
        """'read', 'write', 'call:<name>', 'unknown' or None for one register
        on one line."""
        s = line.strip()
        cm = CALLEE_RE.search(s)
        if cm:
            return "call:" + cm.group(1)
        if ANY_CALL_RE.search(s):
            return "unknown"             # indirect: the target may take it
        tok = re.compile(r'\b%s\b' % reg)
        if not tok.search(s):
            return None
        if re.fullmatch(r'POP32\(esp,\s*%s\);' % reg, s):
            return "write"
        m = re.match(r'%s\s*=\s*(.*);$' % reg, s)
        if m and not tok.search(m.group(1)):
            return "write"
        return "read"

    @staticmethod
    def slot_reservation(lines, i, reg):
        """`push reg` used only to make room: the next statement stores over
        [esp] whole (fstp/mov dword [esp])."""
        if not re.fullmatch(r'PUSH32\(esp,\s*%s\);' % reg, lines[i].strip()):
            return False
        for nxt in lines[i + 1:i + 4]:
            t = nxt.strip()
            if not t:
                continue
            return bool(re.match(r'(MEMF|MEM32|MEMD)\(esp\)\s*=', t)) and \
                not re.search(r'\b%s\b' % reg, t.split('=', 1)[1])
        return False

    def entry(self, name, reg):
        """What a direct callee does with reg from its entry: 'read',
        'write' (settles it on every path), 'passes' (returns without
        touching it on some path, settles it on the others) or 'unknown'."""
        key = (name, reg)
        if key in self.entry_memo:
            return self.entry_memo[key]
        self.entry_memo[key] = "unknown"     # recursion: assume the worst
        f = self.by_name.get(name)
        r = "unknown" if f is None else self.walk(f, 0, reg, in_callee=True)
        self.entry_memo[key] = r
        return r

    def walk(self, func, start, reg, in_callee=False):
        """Every path from line `start`. Caller context: 'dead' / 'live' /
        'unknown'. Callee context: 'write' / 'read' / 'passes' / 'unknown'."""
        name, lines, labels = func
        todo, seen, steps, passes = [start], set(), 0, False
        LIVE, UNK = ("read", "unknown") if in_callee else ("live", "unknown")
        while todo:
            i = todo.pop()
            while True:
                if i in seen:
                    break
                seen.add(i)
                steps += 1
                if steps > MAX_STEPS:
                    return UNK
                if i >= len(lines):
                    if in_callee:
                        passes = True
                        break
                    return UNK           # the caller's caller would see it
                s = lines[i].strip()
                if s.startswith("return") or "RECOMP_TAILCALL" in s or "recomp_dispatch" in s:
                    if in_callee and s.startswith("return"):
                        passes = True
                        break
                    return UNK
                gm = GOTO_RE.search(s)
                cond = s.startswith("if") or s.startswith("} else") or "?" in s
                k = self.line_effect(re.sub(r'goto\s+loc_\w+\s*;', '', s), reg)
                if k == "read" and self.slot_reservation(lines, i, reg):
                    k = None             # push reg; fstp [esp]: the value is never seen
                if k == "read":
                    if not in_callee:
                        self.why = (name, s)
                    return LIVE
                if k == "unknown":
                    return UNK
                if k == "write":
                    break
                if k and k.startswith("call:"):
                    e = self.entry(k[5:], reg)
                    if e == "read":
                        if not in_callee:
                            self.why = (name, s + "   [callee reads it]")
                        return LIVE
                    if e == "unknown":
                        return UNK
                    if e == "write":
                        break
                    # passes: carry on after the call
                if gm:
                    tgt = gm.group(1)
                    if tgt not in labels:
                        return UNK
                    todo.append(labels[tgt])
                    if not cond:
                        break
                if s.startswith("switch") or "goto *" in s:
                    return UNK
                i += 1
        if in_callee:
            return "passes" if passes else "write"
        return "dead"


def scan(regs, only=None, why=False):
    funcs, sites = load_functions()
    sc = Scanner(funcs)
    man = json.load(open(MANIFEST))
    rows = man["routines"] if isinstance(man, dict) and "routines" in man else man
    out = []
    for r in rows:
        va = int(r["va"], 16) if isinstance(r["va"], str) else r["va"]
        if only is not None and va != only:
            continue
        name = r.get("name", "?")
        calls = sites.get(va, [])
        res = {}
        for reg in regs:
            if not calls:
                res[reg] = "indirect"
                continue
            worst = "dead"
            for fi, li in calls:
                v = sc.walk(funcs[fi], li + 1, reg)
                if v == "live":
                    worst = "live"
                    if why:
                        print("  %s %s: %s" % (name, reg, sc.why))
                    break
                if v == "unknown":
                    worst = "unknown"
            res[reg] = worst
        out.append((va, name, len(calls), res))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--reg", default="ecx,edx")
    ap.add_argument("--va")
    ap.add_argument("--json", help="write the result here")
    ap.add_argument("--why", action="store_true", help="print the line that made a register live")
    a = ap.parse_args()
    regs = a.reg.split(",")
    rows = scan(regs, int(a.va, 16) if a.va else None, a.why)
    tally = {}
    for va, name, n, res in rows:
        print("0x%08X  %-34s %3d sites  %s" % (va, name, n, "  ".join("%s=%s" % (k, res[k]) for k in regs)))
        for k in regs:
            tally[(k, res[k])] = tally.get((k, res[k]), 0) + 1
    print()
    for k in regs:
        print("%s: %s" % (k, ", ".join("%s %d" % (s, tally.get((k, s), 0))
                                      for s in ("dead", "live", "unknown", "indirect"))))
    if a.json:
        json.dump({"0x%08X" % va: {"name": name, "sites": n, **res} for va, name, n, res in rows},
                  open(a.json, "w"), indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
