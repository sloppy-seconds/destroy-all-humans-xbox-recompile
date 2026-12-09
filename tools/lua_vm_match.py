#!/usr/bin/env python3
"""Match the Lua 4.0 source functions to the functions of the retail XBE, by content.

    .venv/bin/python -I tools/lua_vm_match.py [--xbe game_files/default.xbe]
        [--lua-src references/lua40-dl/lua] [--json build/lua_vm_match/match.json]
        [--detail]

What it proves: that the Lua VM linked into the executable is the stock Lua 4.0 code,
function for function, apart from what an optimising compiler changes (inlining, tail
calls, function order). Nothing here depends on the game's scripts.

Method (docs/lua-vm-validation.md has the reasoning and the results):

 1. Source side. Every core and library file of the given Lua 4.0 tree (ltests.c
    excepted) is compiled with `cc -O0 -S -fno-inline` into build/lua_vm_match/asm/.
    From the assembly each function gives: its calls in order, the functions it takes
    the address of, the string literals it uses, and whether it is static.
 2. Executable side. Function boundaries come from the recompiler's function list
    (src/recomp/gen). Call edges (`call` and tail `jmp`) come from disassembly of each
    function in the Lua block, and callers from the whole program come from the
    generated C. A "function" that the lifter started at a jump target of the function
    before it (no call reaches it, nothing takes its address) is folded back into
    that function.
 3. Anchors: string literals unique to one function on both sides, the luaL_reg
    {"name", f} tables of the libraries, and the few pairs in REVIEWED (read from the
    disassembly, still checked against every edge). The binding scan's API addresses
    (API) are not anchors: they are reported as an independent check.
 4. Spread, repeated until nothing changes:
      calls  - in a matched pair, the unmatched callees between two agreeing calls are
               paired in order when both sides have the same number;
      score  - an unmatched pair with enough evidence (Matcher.fit: edges to matched
               callers and callees, inlining allowed for; self-calls; source order),
               nothing ruling it out (Matcher.conflicts), inside the region that link
               order assigns to its file, and the unique best for both sides;
      gap    - between two matched functions of one file, equal numbers of unmatched
               functions on both sides are paired in source order.
 5. Accounting. An unmatched source function is "inlined" when every matched caller's
    executable body carries its matched callees (or it has none to carry). A source
    call not found in the executable is "explained" when its callee is unmatched and
    accounted for as inlined.

Output is counts only.
"""
import argparse
import bisect
import collections
import glob
import itertools
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lua_api_scan import XBE, disassembler, code_only  # noqa: E402

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# The block of the executable that holds the Lua VM and its libraries: from lapi's
# first function to lzio's last (luaZ_read). 0x19E4D0 on is engine code again (it
# calls engine functions and is called only by them).
LO, HI = 0x190AC0, 0x19E4D0

# Lua API entry points identified earlier by the binding scan (docs/lua-api.md),
# each from the way the engine's registration code uses it.
API = {"lua_gettop": 0x190AD0, "lua_settop": 0x190AE0, "lua_pushvalue": 0x190B90,
       "lua_type": 0x190BD0, "lua_isnumber": 0x190C20, "lua_isstring": 0x190C70,
       "lua_tonumber": 0x190D70, "lua_tostring": 0x190DC0, "lua_pushnil": 0x190EA0,
       "lua_pushnumber": 0x190ED0, "lua_pushlstring": 0x190F10, "lua_pushstring": 0x190F50,
       "lua_pushcclosure": 0x190FA0, "lua_gettable": 0x191060, "lua_newtable": 0x191180,
       "lua_setglobal": 0x1911B0, "lua_settable": 0x1911D0, "lua_ref": 0x1912A0,
       "lua_next": 0x191410, "lua_getn": 0x191480, "luaL_checktype": 0x1918D0,
       "luaL_check_lstr": 0x191960, "luaL_check_number": 0x191A40,
       "luaL_opt_number": 0x191A80}

# Linked into stock lua, not expected in a game: checked, then left out of the totals.
# lgc.c's marking functions have no strings and near-identical call shapes, so the
# spread cannot tell them apart; lzio.c sits last with no matched neighbour after it.
# These were read from the disassembly. The run still checks each against every edge
# (a conflict is printed) and they are counted apart as "reviewed".
REVIEWED = {
    "lzio:luaZ_mopen": (0x19E420, "stores b, size, filbuf, name into the ZIO; filbuf is 0xB7360, "
                        "`or eax,-1; ret` (zmfilbuf, folded with an identical engine function)"),
    "lzio:luaZ_read": (0x19E450, "zread: refills through [z+8], then memcpy (rep movsd/movsb)"),
    "lgc:protomark": (0x198080, "the only function in the gap calling itself"),
    "lgc:markclosure": (0x198110, "calls protomark only; called by markall (marktagmethods inlined)"),
    "lgc:markobject": (0x198180, "calls protomark twice (markclosure inlined twice); called by marklock, markall"),
    "lgc:invalidaterefs": (0x198220, "loops refArray, st == HOLD (-2) -> COLLECTED (-3); hasmark's switch inlined"),
    "lgc:marklock": (0x198650, "loops refArray, calls markobject where st == LOCK (-4)"),
}
ANCHORS = ("api", "literal", "luaL_reg", "reviewed")
SCORE_MIN = 3      # evidence needed by the score step
GAP_MAX = 5000     # assignments tried for one gap
DEPTH = 3          # inlining levels allowed for when checking a pair's edges

NOT_LINKED_CANDIDATES = ("ldblib", "liolib")

CFLAGS = ["-O0", "-S", "-fno-inline", "-fno-builtin", "-w", "-DLUA_NUM_TYPE=float"]


# ---------------------------------------------------------------- source side
def build_asm(lua_src, out):
    """gcc -O0 assembly of every Lua 4.0 core and library file. Returns {file: path}."""
    srcs = sorted(glob.glob(os.path.join(lua_src, "src", "*.c")) +
                  glob.glob(os.path.join(lua_src, "src", "lib", "*.c")))
    srcs = [s for s in srcs if os.path.basename(s) != "ltests.c"]
    if not srcs:
        sys.exit("no Lua sources under %s/src" % lua_src)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    cc = os.environ.get("CC", "cc")
    res = {}
    for s in srcs:
        name = os.path.basename(s)[:-2]
        dst = os.path.join(out, name + ".s")
        subprocess.run([cc] + CFLAGS + ["-I" + os.path.join(lua_src, "include"),
                        "-I" + os.path.join(lua_src, "src"), s, "-o", dst], check=True)
        res[name] = dst
    return res


def parse_asm(asm):
    """{"file:func": {"file", "name", "calls" [ordered], "refs" set, "lits" set, "static"}}"""
    src = {}
    order = {}
    for fn, path in sorted(asm.items()):
        lines = open(path).read().split("\n")
        lc = {}
        for k, l in enumerate(lines):
            m = re.match(r"^(\.LC\d+):", l)
            if m:
                mm = re.match(r'\s*\.string\s+"(.*)"$', lines[k + 1])
                if mm:
                    lc[m.group(1)] = mm.group(1).encode().decode("unicode_escape").encode("latin-1")
        funcs = set(re.findall(r"^\s*\.type\s+(\w+),\s*@function", "\n".join(lines), re.M))
        globl = set(re.findall(r"^\s*\.globl\s+(\w+)", "\n".join(lines), re.M))
        cur = None
        order[fn] = []
        for l in lines:
            m = re.match(r"^([A-Za-z_]\w*):", l)
            if m and m.group(1) not in funcs:
                cur = None                          # a data object (luaL_reg table, ...)
                continue
            if m:
                cur = src.setdefault(fn + ":" + m.group(1), {
                    "file": fn, "name": m.group(1), "calls": [], "rawrefs": set(), "lits": set(),
                    "static": m.group(1) not in globl})
                order[fn].append(fn + ":" + m.group(1))
                continue
            if cur is None or l.startswith("."):
                continue
            m = re.match(r"\s+call\s+([A-Za-z_]\w*)", l)
            if m:
                cur["calls"].append(m.group(1))
                continue
            m = re.match(r"\s+jmp\s+([A-Za-z_]\w*)", l)      # sibling call (not at -O0)
            if m:
                cur["calls"].append(m.group(1))
                continue
            for r in re.findall(r"\b([A-Za-z_]\w*)(?:@\w+)?\(%rip\)", l):
                cur["rawrefs"].add(r)
            for r in re.findall(r"\.LC\d+", l):
                if r in lc:
                    cur["lits"].add(lc[r])
        # functions whose address sits in data (luaL_reg tables, hooks)
        for r in re.findall(r"^\s*\.quad\s+([A-Za-z_]\w*)", "\n".join(lines), re.M):
            src.setdefault("@data", {"refs": set()})["refs"].add(fn + ":" + r)
    data_refs = src.pop("@data", {"refs": set()})["refs"]
    by_name = collections.defaultdict(list)
    for k in src:
        by_name[k.split(":")[1]].append(k)

    def resolve(fn, c):
        if fn + ":" + c in src:
            return fn + ":" + c
        g = [k for k in by_name.get(c, []) if not src[k]["static"]]
        return g[0] if len(g) == 1 else None
    for k, v in src.items():
        v["calls"] = [r for r in (resolve(v["file"], c) for c in v["calls"]) if r]
        v["refs"] = {r for r in (resolve(v["file"], c) for c in v.pop("rawrefs")) if r} - {k}
    taken = {r for v in src.values() for r in v["refs"]}
    taken |= {r for r in (resolve(*d.split(":")) for d in data_refs) if r}
    for k, v in src.items():
        v["callers"] = set()
        v["taken"] = k in taken
    for k, v in src.items():
        for c in v["calls"]:
            src[c]["callers"].add(k)
    return src, order, by_name


# ---------------------------------------------------------------- executable side
class Exe:
    def __init__(self, xbe_path):
        self.x = XBE(xbe_path)
        self.d = self.x.d
        gen = glob.glob(os.path.join(PROJ, "src/recomp/gen/*.c"))
        if not gen:
            sys.exit("no src/recomp/gen/*.c: the function list comes from the recompiler")
        self.starts = []
        self.callers = collections.defaultdict(set)      # whole program, from the lifted C
        head = re.compile(r"^void [A-Za-z0-9_]*?_?([0-9A-F]{8})\(void\)\s*$", re.M)
        edge = re.compile(r"/\* (?:call|tail jmp) 0x([0-9A-F]{8})")
        for f in gen:
            t = open(f).read()
            hs = list(head.finditer(t))
            for k, h in enumerate(hs):
                s = int(h.group(1), 16)
                self.starts.append(s)
                body = t[h.end():hs[k + 1].start() if k + 1 < len(hs) else len(t)]
                for e in edge.findall(body):
                    self.callers[int(e, 16)].add(s)
        self.starts = sorted(set(self.starts))
        self.start_set = set(self.starts)
        self.md = disassembler()
        self.lua = [s for s in self.starts if LO <= s < HI]

    def raw_body(self, s):
        k = bisect.bisect_right(self.starts, s)
        end = self.starts[k] if k < len(self.starts) else s + 0x2000
        o = self.x.off(s)
        return list(code_only(self.md.disasm(self.d[o:o + end - s], s)))

    def fold_fragments(self):
        """Fold lifter-made starts back into the function they belong to.

        The lifter starts a "function" at some jump targets. Such a start is part of
        the code before it when that code falls through into it or jumps into it, and
        no call reaches it from outside that run of connected starts."""
        PAD = ("int3", "nop")
        starts = self.lua
        conn = {}
        for k in range(1, len(starts)):
            prev, s = starts[k - 1], starts[k]
            nxt = starts[k + 1] if k + 1 < len(starts) else HI
            body = [i for i in self.raw_body(prev) if i.mnemonic not in PAD and
                    not (i.mnemonic in ("lea", "mov") and len(set(re.findall(r"\w+", i.op_str))) == 1)]
            # MSVC pads between functions with int3; a jump table also ends the code
            padded = self.d[self.x.off(s) - 1] == 0xCC
            falls = not padded and bool(body) and body[-1].mnemonic not in ("ret", "jmp")
            into = any(i.mnemonic.startswith("j") and i.op_str.startswith("0x") and
                       s <= int(i.op_str, 16) < nxt for i in self.raw_body(prev))
            conn[s] = falls or into
        # runs of connected starts, then split wherever a start is called from outside
        group, g = {}, None
        for s in starts:
            g = g if conn.get(s) else s
            group[s] = g
        self.parent = {}
        owner = None
        for s in starts:
            outside = any(group.get(c) != group[s] for c in self.callers.get(s, ()) if c != s)
            if owner is not None and conn.get(s) and not outside and group[s] == group[owner]:
                self.parent[s] = owner
            else:
                owner = s
        self.funcs = [s for s in starts if s not in self.parent]
        self.info = {}
        for s in self.funcs:
            parts = [s] + [f for f, o in self.parent.items() if o == s]
            calls, lits, imms = [], set(), set()
            for p in sorted(parts):
                for i in self.raw_body(p):
                    if i.op_str.startswith("0x") and (i.mnemonic == "call" or i.mnemonic == "jmp"):
                        t = int(i.op_str, 16)
                        if t in self.parent or t in parts:
                            continue                # a jump inside the function
                        if i.mnemonic == "call" or t in self.start_set:
                            calls.append(t)
                        continue
                    for v in re.findall(r"0x[0-9a-f]{5,8}\b", i.op_str):
                        v = int(v, 16)
                        sv = self.cstr(v)
                        if sv and len(sv) >= 3:
                            lits.add(sv)
                        imms.add(v)
            self.info[s] = {"calls": calls, "lits": lits, "imms": imms,
                            "callers": {self.parent.get(c, c) for c in self.callers.get(s, ())}}

    def cstr(self, va):
        o = self.x.off(va)
        if o is None:
            return None
        e = self.d.find(b"\0", o)
        return self.d[o:e] if 0 <= e - o < 200 else None

    def str_vas(self, sb):
        out = []
        o = self.d.find(b"\0" + sb + b"\0")
        while o != -1:
            for v, vs, ra, rs in self.x.secs:
                if ra <= o + 1 < ra + rs:
                    out.append(v + o + 1 - ra)
            o = self.d.find(b"\0" + sb + b"\0", o + 1)
        return out


# ---------------------------------------------------------------- matching
class Matcher:
    def __init__(self, src, order, by_name, exe, lua_src):
        self.src, self.order, self.by_name, self.e = src, order, by_name, exe
        self.lua_src = lua_src
        self.m, self.how = {}, {}
        self.use_api = False

    @property
    def inv(self):
        return {v: k for k, v in self.m.items()}

    def add(self, n, s, how):
        if n in self.m or s in self.inv or n.split(":")[0] in self.skip or (n, s) in self.banned:
            return False
        if how not in ANCHORS:
            if self.conflicts(n, s):
                return False
            # another unmatched function of the file fits s better: wait
            g = self.fit(n, s)
            if any(o != n and o not in self.m and self.fit(o, s) > g and not self.conflicts(o, s)
                   for o in self.order[self.src[n]["file"]]):
                return False
        self.m[n] = s
        self.how[n] = how
        return True

    # -- anchors
    def anchors(self):
        for name, va in (API.items() if self.use_api else ()):
            self.add(self.by_name[name][0], va, "api")
        litsrc, litx = collections.defaultdict(set), collections.defaultdict(set)
        for n, v in self.src.items():
            for l in v["lits"]:
                litsrc[l].add(n)
        for s, v in self.e.info.items():
            for l in v["lits"]:
                litx[l].add(s)
        for l in litsrc:
            if len(litsrc[l]) == 1 and len(litx.get(l, ())) == 1:
                self.add(next(iter(litsrc[l])), next(iter(litx[l])), "literal")
        for n, (s, why) in REVIEWED.items():
            self.add(n, s, "reviewed")
        for nm, fn in self.reg_entries():
            for v in self.e.str_vas(nm.encode()):
                for r in re.finditer(re.escape(struct.pack("<I", v)), self.e.d):
                    tgt = struct.unpack_from("<I", self.e.d, r.start() + 4)[0]
                    if tgt in self.e.info and self.add(fn, tgt, "luaL_reg"):
                        break
                if fn in self.m:
                    break

    def reg_entries(self, files=None):
        """(name, source function) of every luaL_reg entry with one function per name."""
        regs = collections.defaultdict(set)
        for f in glob.glob(os.path.join(self.lua_src, "src", "lib", "*.c")):
            base = os.path.basename(f)[:-2]
            if files and base not in files:
                continue
            for mm in re.finditer(r'\{\s*"(\w+)"\s*,\s*(\w+)\s*\}', open(f, encoding="latin-1").read()):
                k = base + ":" + mm.group(2)
                if k in self.src:
                    regs[mm.group(1)].add(k)
        return [(nm, next(iter(fs))) for nm, fs in sorted(regs.items()) if len(fs) == 1]

    def linked(self, files):
        """How many of a library's registered names point at a function in the Lua block."""
        found = tot = 0
        for nm, fn in self.reg_entries(files):
            tot += 1
            for v in self.e.str_vas(nm.encode()):
                for r in re.finditer(re.escape(struct.pack("<I", v)), self.e.d):
                    if LO <= struct.unpack_from("<I", self.e.d, r.start() + 4)[0] < HI:
                        found += 1
                        break
                else:
                    continue
                break
        return found, tot

    # -- spread through call sequences
    def calls_step(self):
        added = 0
        for n, s in list(self.m.items()):
            inv = self.inv
            sc = list(dict.fromkeys(self.src[n]["calls"]))
            xc = list(dict.fromkeys(c for c in self.e.info[s]["calls"] if c in self.e.info))
            i = j = 0
            gs, gx = [], []

            def flush():
                nonlocal added
                if len(gs) == len(gx):
                    for a, b in zip(gs, gx):
                        added += self.add(a, b, "calls")
                gs.clear()
                gx.clear()
            while i < len(sc) or j < len(xc):
                if i < len(sc) and sc[i] in self.m and j < len(xc) and xc[j] == self.m[sc[i]]:
                    flush()
                    i += 1
                    j += 1
                elif i < len(sc) and sc[i] not in self.m:
                    gs.append(sc[i])
                    i += 1
                elif j < len(xc) and xc[j] not in inv:
                    gx.append(xc[j])
                    j += 1
                else:
                    gs.clear()
                    gx.clear()
                    if i < len(sc) and self.m[sc[i]] not in xc:
                        i += 1
                    elif j < len(xc) and inv[xc[j]] not in sc:
                        j += 1
                    else:
                        i += 1
                        j += 1
            flush()
        return added

    # -- link order of the files, from what is matched so far
    def file_order(self):
        per = collections.defaultdict(list)
        for n, s in self.m.items():
            per[self.src[n]["file"]].append(s)
        med = {f: sorted(v)[len(v) // 2] for f, v in per.items()}
        return sorted(med, key=med.get)

    def region_files(self, s):
        """Files the executable function s may belong to: those between its matched
        neighbours in link order (inclusive)."""
        inv = self.inv
        funcs = self.e.funcs
        k = funcs.index(s)
        prev = next((inv[f] for f in reversed(funcs[:k]) if f in inv), None)
        nxt = next((inv[f] for f in funcs[k + 1:] if f in inv), None)
        order = self.file_order()
        a = order.index(self.src[prev]["file"]) if prev else 0
        b = order.index(self.src[nxt]["file"]) if nxt else len(order) - 1
        if a > b:
            a, b = b, a
        return set(order[a:b + 1]) | (set() if order else set(self.order))

    def closure(self, n, depth=DEPTH, key="calls"):
        """n's callees, and theirs, to `depth` levels: what the executable function may
        call once the compiler has inlined some callees. key="callers" goes upwards."""
        out, frontier = set(), [n]
        for _ in range(depth):
            nxt = []
            for f in frontier:
                for c in self.src[f][key]:
                    if c not in out:
                        out.add(c)
                        nxt.append(c)
            frontier = nxt
        return out

    def fit(self, n, s, m=None):
        """Evidence for the pair (n, s) from s's edges to matched functions: a direct
        source edge counts 2, one through inlined functions 1. A function calling
        itself on both sides counts 2, and making exactly the source's calls 1 more; keeping
        source order within the file 1 more; each matched callee
        that is absent with all of its own callees 2 less."""
        m = self.m if m is None else m
        inv = {v: k for k, v in m.items()}
        xi, v = self.e.info[s], self.src[n]
        down, up = self.closure(n), self.closure(n, key="callers")
        good = sum(2 if inv[c] in v["calls"] else 1
                   for c in set(xi["calls"]) if c in inv and inv[c] in down)
        good += sum(2 if inv[c] in v["callers"] else 1
                    for c in xi["callers"] if c in inv and inv[c] in up)
        if s in xi["calls"] and n in v["calls"]:
            good += 2
        # the same calls, as often, as the source makes: no inlining happened
        xs = sorted(inv[c] for c in xi["calls"] if c in inv)
        if xs and xs == sorted(c for c in v["calls"] if c in m):
            good += 1
        # a matched callee that calls others cannot vanish: inlined, its calls remain
        xset = set(xi["calls"])
        for c in set(v["calls"]):
            if c in m and m[c] not in xset:
                sub = {m[d] for d in self.closure(c) if d in m}
                if sub and not sub & xset:
                    good -= 2
        # source order: +1 if s sits between the file's nearest matched neighbours, -1 if not
        seq = self.order[v["file"]]
        k = seq.index(n)
        lo = next((m[p] for p in reversed(seq[:k]) if p in m), None)
        hi = next((m[p] for p in seq[k + 1:] if p in m), None)
        if (lo is None or lo < s) and (hi is None or s < hi):
            good += 1 if lo is not None or hi is not None else 0
        return good

    def conflicts(self, n, s, m=None):
        """What rules out the pair (n, s): an edge of s, to or from a matched function,
        that n cannot have even allowing for inlining; or a call from engine code to a
        function that is static in the source."""
        m = self.m if m is None else m
        inv = {v: k for k, v in m.items()}
        xi = self.e.info[s]
        down = self.closure(n)
        up = self.closure(n, key="callers")
        bad = [("calls", inv[c]) for c in set(xi["calls"]) if c in inv and inv[c] not in down]
        bad += [("called by", inv[c]) for c in xi["callers"] if c in inv and inv[c] not in up]
        if self.src[n]["static"]:
            if any(not LO <= c < HI for c in xi["callers"]):
                bad.append(("called by", "engine code"))
            # a static function is called from its own file, or from a file that
            # inlined one of its callers (the files of its callers' closure)
            ok = {self.src[n]["file"], None} | {self.src[p]["file"] for p in up}
            bad += [("called by", "a function in " + g) for g in
                    {self.file_at(c, m) for c in xi["callers"]} - ok]
        return bad

    def file_at(self, s, m):
        """The file whose matched functions surround the address s on both sides."""
        key = (id(m), len(m))
        if getattr(self, "_fa_key", None) != key:
            self._fa_key = key
            self._fa = sorted((a, self.src[n]["file"]) for n, a in m.items())
        k = bisect.bisect_left(self._fa, (s, ""))
        if k < len(self._fa) and self._fa[k][0] == s:
            return self._fa[k][1]
        if 0 < k < len(self._fa) and self._fa[k - 1][1] == self._fa[k][1]:
            return self._fa[k][1]
        return None

    def score_step(self):
        inv = self.inv
        cand = {}
        un_x = [s for s in self.e.funcs if s not in inv]
        un_s = [n for n in self.src if n not in self.m and self.src[n]["file"] not in self.skip]
        for s in un_x:
            files = self.region_files(s)
            for n in un_s:
                if self.src[n]["file"] in files:
                    g = self.fit(n, s)
                    if g >= SCORE_MIN and not self.conflicts(n, s):
                        cand[(n, s)] = g
        best_s, best_x = {}, {}
        for (n, s), g in cand.items():
            for d, key in ((best_s, n), (best_x, s)):
                if key not in d or g > d[key][0]:
                    d[key] = (g, [(n, s)])
                elif g == d[key][0]:
                    d[key][1].append((n, s))
        added = 0
        for (n, s), g in cand.items():
            if best_s[n][1] == [(n, s)] and best_x[s][1] == [(n, s)]:
                added += self.add(n, s, "score")
        return added

    def gap_step(self):
        """Between two matched functions that are neighbours in link order (files in
        link order, each in source order), place the executable functions in between
        on the unmatched source functions in between, keeping order. Equal counts pair
        one to one; fewer executable functions (the rest inlined) are placed by the
        assignment with the most evidence, if it is the only one with that much and
        has some, and none of its pairs is ruled out."""
        added = 0
        files = [f for f in self.file_order() if f not in self.skip]
        seq = [n for f in files for n in self.order[f]]
        pos = {a: k for k, a in enumerate(self.e.funcs)}
        inv = self.inv
        idx = [k for k, n in enumerate(seq) if n in self.m]
        for p0, p1 in zip(idx, idx[1:]):
            a0, a1 = self.m[seq[p0]], self.m[seq[p1]]
            if a1 <= a0:
                continue
            gs = [n for n in seq[p0 + 1:p1] if n not in self.m]
            gx = [a for a in self.e.funcs[pos[a0] + 1:pos[a1]] if a not in inv]
            if not gx or len(gx) > len(gs):
                continue
            same_file = self.src[seq[p0]]["file"] == self.src[seq[p1]]["file"]
            if len(gs) == len(gx) and same_file:
                pairs = list(zip(gs, gx))
                if all(not self.conflicts(n, s) for n, s in pairs):
                    for n, s in pairs:
                        added += self.add(n, s, "gap")
                continue
            if math.comb(len(gs), len(gx)) > GAP_MAX:
                continue
            best, ties = None, 0
            for pick in itertools.combinations(gs, len(gx)):
                trial = dict(self.m)
                trial.update(zip(pick, gx))
                if any(self.conflicts(n, s, trial) for n, s in zip(pick, gx)):
                    continue
                g = sum(self.fit(n, s, trial) for n, s in zip(pick, gx))
                if best is None or g > best[0]:
                    best, ties = (g, pick), 1
                elif g == best[0]:
                    ties += 1
            if best and best[0] > 0 and ties == 1:
                for n, s in zip(best[1], gx):
                    added += self.add(n, s, "gap")
        return added

    def run(self):
        """Anchor and spread; then drop spread pairs that later matches contradict, or
        for which an unmatched source function has more evidence, ban them, and start
        again until no spread pair is in doubt."""
        self.banned = set()
        for _ in range(20):
            self.m, self.how = {}, {}
            self.spread()
            un_s = [n for n in self.src if n not in self.m and self.src[n]["file"] not in self.skip]
            bad = set()
            for n, s in self.m.items():
                if self.how[n] in ANCHORS:
                    continue
                if self.conflicts(n, s):
                    bad.add((n, s))
                    continue
                g = self.fit(n, s)
                rival = [o for o in un_s if self.src[o]["file"] == self.src[n]["file"]
                         and self.fit(o, s) > g and not self.conflicts(o, s)]
                if rival:
                    bad.add((n, s))
            if not bad:
                return
            self.banned |= bad

    def spread(self):
        self.anchors()
        while True:
            added = 0
            while self.calls_step():
                added += 1
            for step in (self.score_step, self.gap_step):
                k = step()
                added += k
                if k:
                    break
            if not added:
                break

    # -- accounting
    def found(self, n, c):
        return self.m[c] in self.e.info[self.m[n]]["calls"]

    def inlined(self, n):
        """Unmatched n whose matched callers carry its matched callees in their body."""
        v = self.src[n]
        if n in self.m or v["taken"]:
            return False
        cs = [p for p in v["callers"] if p in self.m]
        if not cs:
            return False
        need = {self.m[c] for c in self.closure(n, 1) if c in self.m}
        return all(need <= set(self.e.info[self.m[p]]["calls"]) for p in cs)

    def consistency(self):
        """(source function, edge) for every edge a matched pair cannot have."""
        return [(n, b) for n, s in self.m.items() for b in self.conflicts(n, s)]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--xbe", default=os.path.join(PROJ, "game_files/default.xbe"))
    ap.add_argument("--lua-src", default=os.path.join(PROJ, "references/lua40-dl/lua"))
    ap.add_argument("--build", default=os.path.join(PROJ, "build/lua_vm_match"))
    ap.add_argument("--json", help="write the map {source function: address} here")
    ap.add_argument("--detail", action="store_true",
                    help="also list engine-side addresses of unmatched functions")
    a = ap.parse_args()
    os.chdir(PROJ)

    asm = build_asm(a.lua_src, os.path.join(a.build, "asm"))
    src, order, by_name = parse_asm(asm)
    e = Exe(a.xbe)
    e.fold_fragments()
    M = Matcher(src, order, by_name, e, a.lua_src)

    print("source: %d functions in %d files (cc -O0, LUA_NUM_TYPE=float)" % (len(src), len(order)))
    print("executable: %d lifted starts in %06X-%06X, %d after folding %d jump-target fragments"
          % (len(e.lua), LO, HI, len(e.funcs), len(e.parent)))
    outside = {c for s in e.funcs for c in e.info[s]["callers"] if not LO <= c < HI}
    into = collections.Counter(s for s in e.funcs if any(not LO <= c < HI for c in e.info[s]["callers"]))
    print("  called from outside the block: %d functions, by %d engine functions"
          % (len(into), len(outside)))
    leave = {c for s in e.funcs for c in e.info[s]["calls"] if not LO <= c < HI}
    print("  calls leaving the block: %d distinct targets (the platform hooks)" % len(leave))
    for f in NOT_LINKED_CANDIDATES:
        k, t = M.linked({f})
        print("  %s: %d of %d registered names point into the block" % (f, k, t))
    M.skip = {f for f in NOT_LINKED_CANDIDATES if M.linked({f})[0] == 0}

    M.run()
    inv = M.inv
    agree = [k for k, v in API.items() if M.m.get(by_name[k][0]) == v]
    print("API addresses from the binding scan (not used as anchors): %d of %d reproduced"
          % (len(agree), len(API)))
    for k, v in API.items():
        if k not in agree:
            print("  %s: %06X is %s here" % (k, v, inv.get(v, "unmatched").split(":")[-1]))
    files = [f for f in M.file_order()] + sorted(set(order) - set(M.file_order()) - M.skip)
    tot = collections.Counter(v["file"] for v in src.values())
    per = collections.Counter(src[n]["file"] for n in M.m)
    inl = collections.Counter(src[n]["file"] for n in src if M.inlined(n))
    print("\nmatched: %d of %d source functions (%s), %d executable functions left"
          % (len(M.m), sum(tot[f] for f in tot if f not in M.skip),
             ", ".join("%s %d" % kv for kv in collections.Counter(M.how.values()).most_common()),
             len(e.funcs) - len(inv)))
    unused = collections.Counter(src[n]["file"] for n in src if n not in M.m and not M.inlined(n)
                                 and not src[n]["callers"] and not src[n]["taken"])
    print("%-9s %7s %7s %7s %7s %6s  %s" % ("file", "matched", "inlined", "uncalled", "other",
                                            "total", "order kept"))
    for f in files:
        seq = [M.m[n] for n in order[f] if n in M.m]
        mono = sum(1 for x, y in zip(seq, seq[1:]) if y > x)
        print("%-9s %7d %7d %7d %7d %6d  %d/%d" % (
            f, per[f], inl[f], unused[f], tot[f] - per[f] - inl[f] - unused[f], tot[f],
            mono, max(len(seq) - 1, 0)))
    print("  uncalled: no caller in the Lua source and address not taken (API the engine may"
          " not use)")
    print("TOTAL     %7d %7d %7d %7d %6d" % (
        sum(per[f] for f in files), sum(inl[f] for f in files), sum(unused[f] for f in files),
        sum(tot[f] - per[f] - inl[f] - unused[f] for f in files), sum(tot[f] for f in files)))
    for f in sorted(M.skip):
        print("%-9s not linked (0 of its registered names), %d functions left out" % (f, tot[f]))
    print("link order: " + " ".join(M.file_order()))

    calls = found = explained = 0
    for n in M.m:
        for c in set(src[n]["calls"]):
            calls += 1
            if c in M.m and M.found(n, c):
                found += 1
            elif M.inlined(c):
                explained += 1
    print("source calls of matched functions: %d; found in the executable %d, to an inlined "
          "callee %d, other %d" % (calls, found, explained, calls - found - explained))
    bad = M.consistency()
    print("edges of matched pairs the source cannot have (allowing %d levels of inlining): %d"
          % (DEPTH, len(bad)))
    unl = [n for n in src if n not in M.m and not M.inlined(n) and src[n]["file"] not in M.skip]
    print("source functions neither matched nor inlined: %d (%d of them static, %d never called)"
          % (len(unl), sum(src[n]["static"] for n in unl), sum(not src[n]["callers"] for n in unl)))
    if a.detail:
        print("unmatched executable functions:", " ".join("%06X" % s for s in e.funcs if s not in inv))
        print("neither matched nor inlined:", " ".join(sorted(unl)))
        print("inconsistent:", bad)
    for n, (s, why) in REVIEWED.items():
        c = M.conflicts(n, s) if M.m.get(n) == s else [("not placed", "")]
        print("reviewed %-20s %06X  %s" % (n, s, "ok" if not c else "conflicts: %s" % c))
    if a.json:
        os.makedirs(os.path.dirname(os.path.abspath(a.json)), exist_ok=True)
        json.dump({"map": {n: "%06X" % s for n, s in sorted(M.m.items())},
                   "how": M.how, "fragments": {"%06X" % k: "%06X" % v for k, v in e.parent.items()},
                   "inlined": sorted(n for n in src if M.inlined(n))},
                  open(a.json, "w"), indent=1)


if __name__ == "__main__":
    main()
