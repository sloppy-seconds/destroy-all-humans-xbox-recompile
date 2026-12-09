#!/usr/bin/env python3
"""Catalogue the Lua bindings: what the retail XBE registers, and how the scripts use it.

    .venv/bin/python -I tools/lua_api_scan.py [--write docs/lua-api.md]

Two sources, kept apart:
  * the XBE (game_files/default.xbe): every registration call, read from the code. A
    binding's name is the string the executable registers, its C function the address
    it passes. Function boundaries come from src/recomp/gen. Each binding's case is
    then walked statically for the argument reads and pushes it makes through the
    engine's Lua wrapper (Code.walk), and the numeric constants the engine stores in
    its tables are collected too.
  * the player's decompiled scripts (game_files/scripts, via tools/lua4dec.py): for
    each registered binding only counts are taken (call sites, scripts, argument
    counts, results used). Names that only the scripts define are counted, never
    listed: they are the game's content.

Without --write it prints a summary. With --write it replaces the generated section
of the doc (between the BEGIN/END GENERATED markers). With --json [PATH] it also writes
the catalogue as data (default game_files/lua_api.json): engine data only, from the
XBE; nothing from the scripts goes into it (web/headless generates its stubs from it).
"""
import argparse
import bisect
import collections
import glob
import json
import os
import re
import struct
import sys

import capstone

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lua4dec as D  # noqa: E402

def disassembler():
    """Capstone for 32-bit x86, with skipdata on.

    By default capstone's disasm() stops silently at the first byte it cannot decode
    (a jump table, padding): one sweep over all of .text ends at 0xA6E25, 40% of the
    way. skipdata emits such bytes as ".byte" entries and carries on; callers drop
    those with code_only().
    """
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.skipdata = True
    return md


def code_only(insns):
    return (i for i in insns if i.mnemonic != ".byte")


# registration routines (thiscall, ecx = the Lua state wrapper); see docs/lua-api.md
OPEN_PATH = 0x139880      # (path): get or create the table at a dotted path, leave it on top
OPEN_PATH2 = 0x139790     # (path, create)
SET_FIELD = 0x1395F0      # (name, f): top[name] = f
REGISTER = 0x1392F0       # (path or 0, name, f, crc or 0): one function, crc as upvalue
REGISTER_N = 0x1393B0     # (path or 0, entries, count): {name, f, crc} * count
SET_CONST = 0x139890      # (path, name, int): path.name = number
SET_NUM = 0x1395C0        # (name, int): top[name] = number
STD_TABLES = (0x23EB40, 0x23EC08, 0x23EE40)   # Lua's math, string and base libraries
TABLE_IN_EDX = {0x8BF30: 0x5CEA3}             # registers into a table named by its caller
# Registering functions with no direct caller (reached through a vtable): the table they
# fill, inferred from the scripts (the only table its names are read from). Marked
# "inferred" in the output.
INHERIT_HINT = {0x104550: "gui.input"}
CRC_TABLE_VA, LOWERCASE_VA = 0x2504A8, 0x2508A8   # string_crc, src/readable/strcrc.c
OBJECT = "<object>"
BEGIN, END = "<!-- BEGIN GENERATED: tools/lua_api_scan.py -->", "<!-- END GENERATED -->"


class XBE:
    def __init__(self, path):
        d = self.d = open(path, "rb").read()
        base = struct.unpack_from("<I", d, 0x104)[0]
        n, sh = struct.unpack_from("<II", d, 0x11C)
        self.secs = []
        for i in range(n):
            fl, va, vs, ra, rs, na = struct.unpack_from("<6I", d, sh - base + i * 56)
            self.secs.append((va, vs, ra, rs))

    def off(self, va):
        for v, vs, ra, rs in self.secs:
            if v <= va < v + rs:
                return ra + va - v
        return None

    def cstr(self, va):
        o = self.off(va) if va else None
        if o is None:
            return None
        e = self.d.find(b"\0", o, o + 256)
        s = self.d[o:e] if e > o else b""
        return s.decode() if s and all(32 < c < 127 for c in s) else None

    def u32(self, va):
        return struct.unpack_from("<I", self.d, self.off(va))[0]


def string_crc(x, s):
    table = struct.unpack_from("<256I", x.d, x.off(CRC_TABLE_VA))
    c = 0xFFFFFFFF
    for ch in s.encode():
        b = x.d[x.off(LOWERCASE_VA + (ch - 256 if ch > 127 else ch))]
        c = ((c << 8) & 0xFFFFFFFF) ^ table[b ^ (c >> 24)]
    return ~c & 0xFFFFFFFF


def registrations(x, constants=None):
    """Every binding registration. If constants is a list, the numeric constants
    (SET_CONST) are appended to it as dicts too."""
    starts = sorted({int(m, 16) for f in glob.glob("src/recomp/gen/*.c")
                     for m in re.findall(r"^void [A-Za-z0-9_]*?_?([0-9A-F]{8})\(", open(f).read(), re.M)})
    text_va, text_len = 0x11000, x.secs[0][1]
    t = x.d[x.off(text_va):x.off(text_va) + text_len]
    md = disassembler()
    targets = (OPEN_PATH, OPEN_PATH2, SET_FIELD, REGISTER, REGISTER_N, SET_CONST, SET_NUM)
    callers, call_sites = set(), collections.defaultdict(list)
    for m in re.finditer(rb"\xE8(....)", t, re.S):
        site = text_va + m.start()
        tgt = (site + 5 + struct.unpack("<i", m.group(1))[0]) & 0xFFFFFFFF
        call_sites[tgt].append(site)
        if tgt in targets:
            callers.add(starts[bisect.bisect_right(starts, site) - 1])
    callers.discard(REGISTER_N)                # its own loop: handled at its call sites
    callers.discard(SET_CONST)

    def signed(v):
        return v if v is None or v < 0x80000000 else v - (1 << 32)
    edx_names = {}
    for f, site in TABLE_IN_EDX.items():
        fs = starts[bisect.bisect_right(starts, site) - 1]
        o = x.off(fs)
        for ins in code_only(md.disasm(x.d[o:o + (site - fs) + 5], fs)):
            if ins.mnemonic == "mov" and ins.op_str.startswith("edx, 0x"):
                edx_names[f] = x.cstr(int(ins.op_str.split(", ")[1], 16))

    def table(arg):
        # 0: a global; an immediate: that table; a register: a table name the caller
        # passes at run time (one per object), written OBJECT
        if arg == 0:
            return None
        return x.cstr(arg) if arg is not None else OBJECT

    INHERIT = object()                          # the table the caller left on the stack

    def replay(fs, stop=None):
        """Registrations in fs, and the open table when execution reaches stop."""
        i = bisect.bisect_right(starts, fs)
        end = starts[i] if i < len(starts) else fs + 0x4000
        o = x.off(fs)
        pend, path, out, consts = [], INHERIT, [], []
        for ins in code_only(md.disasm(x.d[o:o + (end - fs)], fs)):
            if ins.address == stop:
                return out, consts, path
            if ins.mnemonic == "push":
                try:
                    pend.append(int(ins.op_str, 16))
                except ValueError:
                    pend.append(None)
            elif ins.mnemonic == "call":
                try:
                    tgt = int(ins.op_str, 16)
                except ValueError:
                    continue                    # an indirect getter between the pushes
                a = list(reversed(pend))
                pend = []
                if tgt in (OPEN_PATH, OPEN_PATH2) and a:
                    path = x.cstr(a[0]) or edx_names.get(fs)
                elif tgt == SET_FIELD and len(a) >= 2:
                    out.append(dict(path=path, name=x.cstr(a[0]), func=a[1], crc=None, site=fs))
                elif tgt == REGISTER and len(a) >= 4:
                    out.append(dict(path=table(a[0]), name=x.cstr(a[1]), func=a[2], crc=a[3] or None, site=fs))
                elif tgt == REGISTER_N and len(a) >= 3 and a[1] and a[2]:
                    for k in range(a[2]):
                        nm, fn, crc = struct.unpack_from("<3I", x.d, x.off(a[1]) + 12 * k)
                        out.append(dict(path=table(a[0]), name=x.cstr(nm), func=fn, crc=crc or None, site=fs))
                elif tgt == SET_CONST and len(a) >= 3 and a[0] and a[1]:
                    consts.append(dict(path=x.cstr(a[0]), name=x.cstr(a[1]), value=signed(a[2]), site=fs))
                elif tgt == SET_NUM and len(a) >= 2 and a[0]:
                    consts.append(dict(path=path, name=x.cstr(a[0]), value=signed(a[1]), site=fs))
        return out, consts, path

    def inherited(fs):
        """The tables fs's callers have open when they call it."""
        paths = set()
        for site in call_sites.get(fs, ()):
            cfs = starts[bisect.bisect_right(starts, site) - 1]
            paths.add(replay(cfs, stop=site)[2])
        paths.discard(INHERIT)
        return sorted(paths, key=str) or [None]

    regs = []
    for fs in sorted(callers):
        out, consts, _ = replay(fs)
        for r in out + consts:
            dest = constants if "value" in r else regs
            if dest is None:
                continue
            if r["path"] is not INHERIT:
                dest.append(r)
            else:
                ps = inherited(fs)
                if ps == [None] and fs in INHERIT_HINT:
                    dest.append(dict(r, path=INHERIT_HINT[fs], inferred=True))
                else:
                    dest.extend(dict(r, path=p) for p in ps)
    return regs


# The engine's Lua-state wrapper (thiscall, argument index pushed) and the stock API
# (index in edx). docs/lua-api.md, "Reading a binding".
READ = {0x139510: "number", 0x1394F0: "integer", 0x139520: "string", 0x1395A0: "string, hashed",
        0x139580: "userdata", 0x139530: "function",
        0x1390B0: "any, passed on", 0x139290: "table",  # 0x139290: lua_getn            # lua_pushvalue: copied, typically to forward it
        # engine helpers (index, default), stdcall: the default when the argument is absent
        0x70D50: "boolean, optional", 0x814B0: "integer, optional", 0x814E0: "string, optional"}
TEST = {0x139430: "number", 0x139410: "string", 0x139490: "nil", 0x1394B0: "present",
        0x139470: "userdata", 0x139450: "table", 0x1393F0: "function",
        0x1394D0: "compared (lua_equal)"}
API_READ = {0x191A40: "number", 0x191A80: "number, optional", 0x191960: "string",
            0x1919E0: "string, optional", 0x190D70: "number", 0x190DC0: "string",
            0x190E40: "userdata", 0x190B90: "any, passed on"}
API_TEST = {0x190C20: "number", 0x190C70: "string", 0x190BD0: "type", 0x1918D0: "type",
            0x191930: "present"}
# bindings that hand the Lua state to a virtual method the walk cannot resolve: the
# implementation found by hand (camera.SetParam -> camera vtable 0x2298B0, slot +0x40)
DELEGATE = {0x113050: 0x4CA10}
# helpers that take the argument index in ecx and read it through the global Lua state
# ([0x286768] + 0x3048), which the walk cannot follow
ECX_READ = {0x11C2A0: "function (finds the script thread running it)"}
PUSH = {0x139120: "number", 0x139100: "integer", 0x1390D0: "boolean", 0x1390F0: "nil",
        0x139130: "string", 0x139140: "userdata", 0x139160: "string", 0x1391A0: "table",
        0x190ED0: "number", 0x190F50: "string", 0x190F10: "string", 0x190EA0: "nil",
        0x191180: "table", 0x190FB0: "userdata"}
WRAPPERS = set(READ) | set(TEST) | set(API_READ) | set(API_TEST) | set(ECX_READ) | set(PUSH)


class Code:
    def __init__(self, x):
        self.x = x
        self.starts = sorted({int(m, 16) for f in glob.glob("src/recomp/gen/*.c")
                              for m in re.findall(r"^void [A-Za-z0-9_]*?_?([0-9A-F]{8})\(", open(f).read(), re.M)})
        self.md = disassembler()
        self.cache = {}

    def body(self, fs):
        if fs not in self.cache:
            i = bisect.bisect_right(self.starts, fs)
            end = self.starts[i] if i < len(self.starts) else fs + 0x2000
            o = self.x.off(fs)
            self.cache[fs] = {ins.address: ins for ins in code_only(self.md.disasm(self.x.d[o:o + (end - fs)], fs))}
        return self.cache[fs]

    def case_entry(self, fs, crc):
        """Where a dispatcher's compare tree sends crc; None if it has no such case."""
        ins = self.body(fs)
        addrs = sorted(ins)
        for k, a in enumerate(addrs):
            i = ins[a]
            if i.mnemonic == "cmp" and i.op_str.endswith(", 0x%x" % crc):
                for b in addrs[k + 1:k + 9]:          # moves and pushes may sit between
                    j = ins[b]
                    if j.mnemonic in ("cmp", "test", "call", "ret"):
                        break
                    if j.mnemonic == "je":
                        return int(j.op_str, 16)
                    if j.mnemonic == "jne":
                        return addrs[addrs.index(b) + 1]
        return None

    def crc_sites(self, crc):
        """Functions anywhere in .text that compare a register with crc (cmp r32, imm32)."""
        if not hasattr(self, "_cmp"):
            self._cmp = collections.defaultdict(set)
            va, n = 0x11000, self.x.secs[0][1]
            t = self.x.d[self.x.off(va):self.x.off(va) + n]
            for m in re.finditer(rb"(?:\x3D|\x81[\xF8-\xFF])(....)", t, re.S):
                fs = self.starts[bisect.bisect_right(self.starts, va + m.start()) - 1]
                self._cmp[struct.unpack("<I", m.group(1))[0]].add(fs)
        return sorted(self._cmp.get(crc, ()))

    def entry(self, func, crc):
        """(function, entry) whose code carries out the binding; None if not found."""
        if not crc:
            return func, func
        if not self.is_dispatcher(func):        # forwards the crc through a vtable
            for fs in self.crc_sites(crc):
                e = self.case_entry(fs, crc)
                if e is not None:
                    return fs, e
            return func, func
        e = self.case_entry(func, crc)
        if e is not None:
            return func, e
        for fs in self.crc_sites(crc):         # a component's handler (the vtable+0x5C hook)
            if fs != func:
                e = self.case_entry(fs, crc)
                if e is not None:
                    return fs, e
        return None

    def is_dispatcher(self, fs):
        return any(i.mnemonic == "cmp" and re.search(r", 0x[0-9a-f]{6,8}$", i.op_str)
                   for i in self.body(fs).values())

    def walk(self, fs, entry, limit=800, depth=0, init=()):
        """All paths from entry to ret: argument reads/tests by index, pushes, eax at ret.
        Follows direct calls into helpers (two levels) for their reads. Pushes are kept
        as a stack; a direct callee pops as many as its own `ret N` says."""
        # every function's code, so a jump into a split-off piece or a tail call into
        # another function is followed: the recompiler's function list starts a new
        # "function" at some jump targets (0x82660's compare tree continues at 0x82C66)
        ins = self.anywhere()
        reads, tests, pushes, rets = collections.defaultdict(set), collections.defaultdict(set), [], set()
        seen = set()
        init = dict(init)                       # constant ecx/edx handed in by a caller
        base = self.base_register(fs) if entry != fs and depth == 0 else None
        work = [(entry, (), init.get("edx"), None, tuple(init.items()))]
        steps = 0
        num = re.compile(r"-?(0x[0-9a-f]+|\d+)")
        while work and steps < limit:
            pc, stk, edx, eax, regs = work.pop()
            regs, stk = dict(regs), list(stk)
            self_loaded = {base} if base and base not in regs else set()
            last_cmp = None
            while pc in ins and steps < limit:
                key = (pc, eax, edx, stk[-1] if stk else None, frozenset(regs.items()))
                if key in seen:
                    break
                seen.add(key)
                steps += 1
                i = ins[pc]
                m, op = i.mnemonic, i.op_str
                nxt = pc + i.size
                imm = int(op, 0) if num.fullmatch(op) else None
                dst, _, src = op.partition(", ")
                if m == "cmp" and re.fullmatch(r"e[a-d]x|e[sd]i|ebp", dst) and num.fullmatch(src):
                    last_cmp = (dst, int(src, 0))
                elif not m.startswith("j"):
                    last_cmp = None
                if m == "push":
                    v = imm if imm is not None else regs.get(op)
                    if v is None and re.fullmatch(r"e[a-d]x|e[sd]i|ebp", op):
                        v = "var"                              # an index computed at run time
                    stk.append(v)
                elif m == "pop":
                    if stk:
                        stk.pop()
                    regs.pop(op, None)
                elif m in ("add", "sub") and dst == "esp" and num.fullmatch(src):
                    k = int(src, 0) // 4
                    if m == "add":
                        del stk[max(0, len(stk) - k):]
                    else:
                        stk.extend([None] * k)
                elif m == "lea" and re.fullmatch(r"e[a-d]x|e[sd]i|ebp", dst):
                    mm = re.fullmatch(r"\[(e[a-d]x|e[sd]i|ebp) \+ (\d+)\]", src)
                    if mm and mm.group(1) not in regs and int(mm.group(2)) < 16:
                        regs[dst] = ("rel", int(mm.group(2)))   # base register + k
                    else:
                        regs.pop(dst, None)
                    if dst == "edx":
                        edx = regs.get("edx")
                elif m == "add" and dst in self_loaded and num.fullmatch(src) and int(src, 0) < 16:
                    regs[dst] = ("rel", int(src, 0))           # spilled base + k
                    self_loaded.discard(dst)
                    if dst == "edx":
                        edx = regs[dst]
                elif m == "mov" and re.fullmatch(r"e[a-d]x|e[sd]i|ebp", dst) and src.startswith("dword ptr [esp"):
                    regs.pop(dst, None)
                    self_loaded.add(dst)
                elif (m == "mov" and re.fullmatch(r"e[a-d]x|e[sd]i|ebp", dst)
                      and re.fullmatch(r"e[a-d]x|e[sd]i|ebp", src or "")):
                    if src in regs:                    # a register copy keeps what we know
                        regs[dst] = regs[src]
                    else:
                        regs.pop(dst, None)
                    if dst == "edx":
                        edx = regs.get("edx")
                    elif dst == "eax":
                        eax = regs.get("eax") if isinstance(regs.get("eax"), int) else None
                elif m == "mov" and src and num.fullmatch(src) and re.fullmatch(r"e[a-d]x|e[sd]i|ebp", dst):
                    v = int(src, 0)
                    regs[dst] = v
                    if dst == "edx":
                        edx = v
                    elif dst == "eax":
                        eax = v
                elif m == "xor" and dst == src and re.fullmatch(r"e[a-d]x|e[sd]i|ebp", dst):
                    regs[dst] = 0
                    if dst == "eax":
                        eax = 0
                elif m == "call":
                    if imm is not None:
                        def pos(v):
                            if v == "var":
                                return "var"
                            if isinstance(v, tuple):
                                return ("rel", v[1] - 1) if v[1] > 1 else None
                            return v if v is not None and 0 < v < 0x100 else None
                        idx, didx = pos(stk[-1] if stk else None), pos(edx)
                        if imm in READ:
                            if idx:
                                reads[idx].add(READ[imm])
                        elif imm in TEST:
                            if idx:
                                tests[idx].add(TEST[imm])
                        elif imm in API_READ:
                            if didx:
                                reads[didx].add(API_READ[imm])
                        elif imm in API_TEST:
                            if didx:
                                tests[didx].add(API_TEST[imm])
                        elif imm in ECX_READ:
                            if pos(regs.get("ecx")):
                                reads[pos(regs.get("ecx"))].add(ECX_READ[imm])
                        elif imm in PUSH:
                            pushes.append(PUSH[imm])
                        elif depth < 2 and imm in self.body_starts():
                            seed = tuple((r, regs[r]) for r in ("ecx", "edx")
                                         if isinstance(regs.get(r), int))
                            rd, ts, _, _ = self.walk(imm, imm, 400, depth + 1, seed)
                            # a helper's base-relative indices are relative to a base
                            # this walk did not see: drop them. Constants and run-time
                            # loops (forwarding the remaining arguments) are kept
                            for k, v in rd.items():
                                if not isinstance(k, tuple):
                                    reads[k] |= v
                            for k, v in ts.items():
                                if isinstance(k, int):
                                    tests[k] |= v
                    n = self.argc(imm) if imm is not None else None
                    if n is None:
                        stk = []                           # unknown callee: forget the stack
                    elif n:
                        del stk[max(0, len(stk) - n):]
                    edx, eax = None, None
                    for r in ("eax", "ecx", "edx"):
                        regs.pop(r, None)
                elif m == "ret":
                    rets.add(eax)
                    break
                elif m == "jmp":
                    if imm is None:
                        break
                    if imm not in ins or imm in WRAPPERS:   # tail call to a wrapper
                        if imm in PUSH:
                            pushes.append(PUSH[imm])
                        rets.add(eax)
                        break
                    nxt = imm
                elif m.startswith("j") and imm is not None:
                    taken = (tuple(stk), edx, eax, dict(regs))
                    if last_cmp and m in ("je", "jne"):
                        # whichever side means "equal" knows the compared register's value
                        r, v = last_cmp
                        if m == "je":
                            t_push, t_edx, t_eax, t_regs = taken
                            t_regs[r] = v
                            taken = (t_push, v if r == "edx" else t_edx, v if r == "eax" else t_eax, t_regs)
                        else:
                            regs[r] = v
                            edx = v if r == "edx" else edx
                            eax = v if r == "eax" else eax
                    work.append((imm, taken[0], taken[1], taken[2], tuple(taken[3].items())))
                elif dst in regs and m not in ("cmp", "test"):
                    regs.pop(dst)
                pc = nxt
        return reads, tests, pushes, rets

    def argc(self, fs):
        """Stack arguments a callee pops (`ret N` / 4); 0 for a plain ret (cdecl: the
        caller's `add esp` pops them); None if unknown."""
        if not hasattr(self, "_argc"):
            self._argc = {}
        if fs not in self._argc:
            n = None
            if fs in self.body_starts():
                for a in sorted(self.body(fs)):
                    i = self.body(fs)[a]
                    if i.mnemonic == "ret":
                        n = int(i.op_str, 0) // 4 if i.op_str else 0
                        break
            self._argc[fs] = n
        return self._argc[fs]

    def takes_object(self, fs):
        """The prologue asks whether argument 1 is userdata (an object handle) and sets the
        argument base to 0 or -1 from the answer: the binding takes an optional object first."""
        ins = self.body(fs)
        push = None
        for a in sorted(ins)[:40]:
            i = ins[a]
            if i.mnemonic == "push":
                push = i.op_str
            elif i.mnemonic == "call":
                if i.op_str == "0x139470" and push == "1":
                    return True
                push = None
        return False

    def base_register(self, fs):
        """The register a per-object dispatcher keeps its argument base in, when its
        prologue sets it (xor R, R; IsUserdata(1); or R, -1) and the cases use it directly
        (add R, k). None when the base is spilled to the stack instead."""
        ins = self.body(fs)
        probed = False
        for a in sorted(ins)[:40]:
            i = ins[a]
            if i.mnemonic == "call" and i.op_str == "0x139470":
                probed = True
            elif probed and i.mnemonic == "or" and i.op_str.endswith(", 0xffffffff"):
                return i.op_str.split(",")[0]
        return None

    def anywhere(self):
        code = self

        class Anywhere:
            def _b(self, pc):
                k = bisect.bisect_right(code.starts, pc)
                return code.body(code.starts[k - 1]) if k else {}

            def __contains__(self, pc):
                return pc in self._b(pc)

            def __getitem__(self, pc):
                return self._b(pc)[pc]
        return Anywhere()

    def body_starts(self):
        if not hasattr(self, "_starts_set"):
            self._starts_set = set(self.starts)
        return self._starts_set


def describe(reads, tests):
    out = []
    var = reads.get("var", set())
    keys = (set(reads) | set(tests)) - {"var"}
    rel = any(isinstance(k, tuple) for k in keys)
    for k in sorted(keys, key=lambda k: (k[1], 1) if isinstance(k, tuple) else (k, 0)):
        r = "/".join(sorted(reads.get(k, ())))
        t = tests.get(k, set())
        if isinstance(k, tuple):
            k = k[1]
        elif rel and k == 1 and not r and t <= {"userdata"}:
            continue                      # the object-handle probe itself
        if r:
            out.append("%d %s%s" % (k, r, "?" if t & {"present", "nil"} else ""))
        else:
            out.append("%d tested: %s" % (k, "/".join(sorted(t))))
    if var:
        out.append("... %s" % "/".join(sorted(var)))
    return "; ".join(out)


def structured(reads, tests):
    """describe()'s content as data: one record per argument index as a script sees it,
    plus the types of a run-time-indexed tail ("rest")."""
    args = []
    keys = (set(reads) | set(tests)) - {"var"}
    rel = any(isinstance(k, tuple) for k in keys)
    for k in sorted(keys, key=lambda k: (k[1], 1) if isinstance(k, tuple) else (k, 0)):
        r = sorted(reads.get(k, ()))
        t = sorted(tests.get(k, ()))
        if isinstance(k, tuple):
            k = k[1]
        elif rel and k == 1 and not r and set(t) <= {"userdata"}:
            continue                      # the object-handle probe itself
        args.append(dict(index=k, types=r, tests=t,
                         optional=bool(r) and bool(set(t) & {"present", "nil"})))
    return args, sorted(reads.get("var", ()))


def std_names(x):
    out = set()
    for va in STD_TABLES:
        while True:
            nm, fn = x.u32(va), x.u32(va + 4)
            if not nm or not x.cstr(nm):
                break
            out.add(x.cstr(nm))
            va += 8
    return out


def path_of(e):
    if isinstance(e, D.Name) and e.kind == "global":
        return e.text
    if isinstance(e, D.Index) and isinstance(e.key, D.Str) and D.is_ident(e.key.b):
        p = path_of(e.obj)
        return p + "." + e.key.b.decode() if p else None
    return None


def walk(o, visit, seen):
    if id(o) in seen:
        return
    seen.add(id(o))
    if isinstance(o, list):
        for v in o:
            walk(v, visit, seen)
        return
    if isinstance(o, D.Func):
        walk(o.fd.body, visit, seen)
        return
    if isinstance(o, (D.E, D.S)):
        visit(o)
        for v in vars(o).values():
            if isinstance(v, (list, D.E, D.S)):
                walk(v, visit, seen)


def usage(bytecode_dir):
    calls = collections.defaultdict(lambda: {"calls": 0, "scripts": set(), "nargs": set(), "nret": set()})
    methods = collections.Counter()
    refs = collections.Counter()               # table.field read or written, not called
    nscripts = 0
    for dp, _, fs in sorted(os.walk(bytecode_dir)):
        for f in sorted(fs):
            if not f.endswith(".luac"):
                continue
            nscripts += 1
            fd, _ = D.decompile_tree(open(os.path.join(dp, f), "rb").read())
            rel = os.path.join(dp, f)

            def visit(o):
                if isinstance(o, D.Index):
                    p = path_of(o)
                    if p:
                        refs[p] += 1
                if not isinstance(o, D.Call):
                    return
                if isinstance(o.func, D.Method):
                    methods[o.func.name] += 1
                    return
                p = path_of(o.func)
                if not p:
                    return
                u = calls[p]
                u["calls"] += 1
                u["scripts"].add(rel)
                args = [a for a in o.args if not isinstance(a, D.MultCont)]
                open_ = bool(args) and isinstance(args[-1], D.Call) and args[-1].nret == D.MULT_RET
                u["nargs"].add("%d+" % (len(args) - 1) if open_ else str(len(args)))
                u["nret"].add("all" if o.nret == D.MULT_RET else str(o.nret))
            walk(fd.body, visit, set())
    for p, u in calls.items():                 # a called path is also visited as an Index
        refs[p] -= u["calls"]
    return calls, methods, nscripts, refs


def spread(vals):
    nums = sorted(int(v) for v in vals if v.isdigit())
    rest = sorted(v for v in vals if not v.isdigit())
    s = ""
    if nums:
        s = str(nums[0]) if nums[0] == nums[-1] else "%d-%d" % (nums[0], nums[-1])
    return ", ".join([x for x in [s] + rest if x])


def group_tables(x, code, sites):
    """The table each per-object group is registered into, where its callers name it.

    A group routine passes its table name straight to REGISTER_N, taken from edx, from
    a stack argument, or from a global string pointer. Its callers (direct calls, or
    tail jumps from a stub) load that name just before the call, as an immediate
    string or through such a pointer. A caller that passes on its own edx inherits
    its own callers' names (0x1063E0 hands "actor" on to 0x10B660). Returns
    {site: sorted names}; a site none of whose callers can be read maps to [].
    """
    text_va, n = 0x11000, x.secs[0][1]
    t = x.d[x.off(text_va):x.off(text_va) + n]
    refs = collections.defaultdict(list)
    for m in re.finditer(rb"[\xE8\xE9](....)", t, re.S):
        site = text_va + m.start()
        refs[(site + 5 + struct.unpack("<i", m.group(1))[0]) & 0xFFFFFFFF].append(site)

    def name_at(v):
        s = x.cstr(v)
        if s is None and x.off(v) is not None and x.off(v) + 4 <= len(x.d):
            s = x.cstr(x.u32(v))                    # a global pointer to the name
        return s

    def source(fs):
        """Where fs takes the name it hands to REGISTER_N: ("edx",), ("arg", k), ("ptr", va)."""
        body = code.body(fs)
        addrs = sorted(body)
        call = next((k for k, a in enumerate(addrs) if body[a].mnemonic == "call"
                     and body[a].op_str == "0x%x" % REGISTER_N), None)
        if call is None:
            return None
        ps = [k for k in range(call) if body[addrs[k]].mnemonic == "push"]
        if len(ps) < 3:
            return None
        k = ps[-1]                                 # the path: the last push (thiscall, right to left)
        reg = body[addrs[k]].op_str
        if re.fullmatch(r"0x[0-9a-f]+", reg):
            return ("ptr_imm", int(reg, 16))
        for kk in range(k - 1, -1, -1):             # the last write to reg before the push
            i = body[addrs[kk]]
            dst, _, src = i.op_str.partition(", ")
            if i.mnemonic == "call" and reg not in ("ebx", "esi", "edi", "ebp"):
                return None                         # a call clobbers eax, ecx, edx
            if dst != reg or i.mnemonic != "mov":
                continue
            if re.fullmatch(r"e[a-d]x|e[sd]i|ebp", src):
                reg = src
                continue
            mm = re.fullmatch(r"dword ptr \[esp \+ (0x[0-9a-f]+|\d+)\]", src)
            if mm:
                pushes = sum(1 for q in range(kk) if body[addrs[q]].mnemonic == "push")
                return ("arg", (int(mm.group(1), 0) - 4 * pushes) // 4 - 1)
            mm = re.fullmatch(r"dword ptr \[(0x[0-9a-f]+)\]", src)
            if mm:
                return ("ptr", int(mm.group(1), 16))
            return None
        return ("edx",) if reg == "edx" else None

    def at_site(site, how, depth):
        fs = code.starts[bisect.bisect_right(code.starts, site) - 1]
        body = code.body(fs)
        before = [body[a] for a in sorted(body) if a < site]
        if how[0] == "edx":
            for i in reversed(before):
                if i.mnemonic in ("call", "ret", "jmp"):
                    break
                dst, _, src = i.op_str.partition(", ")
                if i.mnemonic == "mov" and dst == "edx":
                    if re.fullmatch(r"0x[0-9a-f]+", src):
                        return {name_at(int(src, 16))} - {None}
                    if re.fullmatch(r"dword ptr \[0x[0-9a-f]+\]", src):
                        return {x.cstr(x.u32(int(src[11:-1], 16)))} - {None}
                    return set()
            # edx untouched since the caller's entry: the caller passes its own edx on
            if depth < 3 and source(fs) == ("edx",):
                return resolve(fs, depth + 1)
            return set()
        if how[0] == "arg":
            pushes = []
            for i in reversed(before):
                if i.mnemonic in ("call", "ret", "jmp"):
                    break
                if i.mnemonic == "push":
                    pushes.append(i.op_str)
            if how[1] < len(pushes) and re.fullmatch(r"0x[0-9a-f]+", pushes[how[1]]):
                return {name_at(int(pushes[how[1]], 16))} - {None}
        return set()

    def resolve(fs, depth=0):
        how = source(fs)
        if how is None:
            return set()
        if how[0] == "ptr_imm":
            return {x.cstr(how[1])} - {None}
        if how[0] == "ptr":
            return {x.cstr(x.u32(how[1]))} - {None}
        out = set()
        for site in refs.get(fs, ()):
            out |= at_site(site, how, depth)
        return out

    return {fs: sorted(resolve(fs)) for fs in sites}


# When a registering routine runs (docs/lua-boot-order.md): every new Lua state gets the
# app's message 0x149B61E5 (handled by 0x05A3C0, then 0x0DAEC0); the gameplay set is
# registered when driver.CreateMode constructs the game object (0x05CB60).
PHASE_ROOTS = {0x5CB60: "game", 0x5A3C0: "state", 0xDAEC0: "state"}


def phases(x, code, sites):
    """{site: "state" | "game" | None}: the root a registering routine is reached from,
    walking direct calls and tail jumps up from it."""
    text_va, n = 0x11000, x.secs[0][1]
    t = x.d[x.off(text_va):x.off(text_va) + n]
    up = collections.defaultdict(set)
    for m in re.finditer(rb"[\xE8\xE9](....)", t, re.S):
        site = text_va + m.start()
        tgt = (site + 5 + struct.unpack("<i", m.group(1))[0]) & 0xFFFFFFFF
        up[tgt].add(code.starts[bisect.bisect_right(code.starts, site) - 1])
    out = {}
    for fs in sites:
        seen, todo, found = set(), [fs], set()
        while todo:
            f = todo.pop()
            if f in seen or len(seen) > 200:
                continue
            seen.add(f)
            if f in PHASE_ROOTS:
                found.add(PHASE_ROOTS[f])
                continue
            todo.extend(up.get(f, ()))
        out[fs] = "game" if found == {"game"} else "state" if found == {"state"} else None
    return out


# Constants computed at run time from a getter over an initialised table that nothing
# writes: 0x0FF270 returns [0x2584F8 + 4 * ecx] (the generic pad buttons, 0x100C70).
STATIC_GETTERS = {0x0FF270: 0x2584F8}


def static_values(x, code, consts):
    """{(site, name): value} for computed constants whose getter reads a static table."""
    out = {}
    for c in consts:
        if c["value"] is not None:
            continue
        body = code.body(c["site"])
        addrs = sorted(body)
        for k, a in enumerate(addrs):
            i = body[a]
            if i.mnemonic != "push" or not re.fullmatch(r"0x[0-9a-f]+", i.op_str) \
                    or x.cstr(int(i.op_str, 16)) != c["name"]:
                continue
            ecx, getter = None, None
            for b in reversed(addrs[max(0, k - 6):k]):
                j = body[b]
                if j.mnemonic == "call" and getter is None:
                    getter = STATIC_GETTERS.get(int(j.op_str, 16)) if re.fullmatch(r"0x[0-9a-f]+", j.op_str) else None
                    if getter is None:
                        break
                elif getter is not None and j.mnemonic == "mov" and j.op_str.startswith("ecx, ") \
                        and re.fullmatch(r"(0x[0-9a-f]+|\d+)", j.op_str[5:]):
                    ecx = int(j.op_str[5:], 0)
                    break
                elif getter is not None and j.op_str == "ecx, ecx" and j.mnemonic == "xor":
                    ecx = 0
                    break
            if getter is not None and ecx is not None:
                out[(c["site"], c["name"])] = x.u32(getter + 4 * ecx)
            break
    return out


def write_json(path, records, consts, tables=None, phase=None, static=None):
    """The catalogue as data, from the XBE only (no script-derived field)."""
    def hx(v):
        return None if v is None else "0x%06X" % v
    bindings = []
    for r in records:
        bindings.append(dict(
            table=r["table"], name=r["name"], func=hx(r["func"]),
            crc=None if r["crc"] is None else "0x%08X" % r["crc"], selector=r["selector"],
            group=hx(r["group"]), registered_in=hx(r["registered_in"]), shared=r["shared"],
            again=r["again"], kind=r["kind"], takes_object=r["takes_object"],
            component=hx(r["component"]), args=r["args"], rest=r["rest"],
            returns=r["returns"], returns_unknown=r["returns_unknown"], pushes=r["pushes"],
            phase=(phase or {}).get(r["registered_in"])))
    groups = collections.defaultdict(list)
    for b in bindings:
        if b["group"]:
            groups[b["group"]].append(b["name"])
    tables = {"0x%06X" % k: v for k, v in (tables or {}).items()}
    doc = dict(
        source="tools/lua_api_scan.py --json: the retail XBE only, no script data",
        object_table=OBJECT,
        bindings=bindings,
        groups=[dict(registered_in=g, tables=tables.get(g, []), names=n)
                for g, n in sorted(groups.items())],
        constants=[dict(table=c["path"], name=c["name"], value=c["value"], set_in=hx(c["site"]),
                        inferred=bool(c.get("inferred")), phase=(phase or {}).get(c["site"]),
                        static_value=(static or {}).get((c["site"], c["name"])))
                   for c in sorted(consts, key=lambda c: (str(c["path"]), c["name"]))])
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w") as f:
        json.dump(doc, f, indent=1)
        f.write("\n")
    print("wrote %s: %d bindings, %d groups, %d constants" % (
        path, len(bindings), len(groups), len(doc["constants"])))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--xbe", default="game_files/default.xbe")
    ap.add_argument("--bytecode", default="game_files/scripts")
    ap.add_argument("--write", metavar="DOC")
    ap.add_argument("--json", metavar="PATH", nargs="?", const="game_files/lua_api.json",
                    help="write the engine-side catalogue as JSON (default %(const)s)")
    a = ap.parse_args()
    sys.setrecursionlimit(20000)
    x = XBE(a.xbe)
    consts = []
    regs = registrations(x, consts)
    std = std_names(x)
    calls, methods, nscripts, refs = usage(a.bytecode)
    readable = {int(r["va"], 16): r["name"] for r in json.load(open("src/readable/manifest.json"))["routines"]
                if r.get("name")}                  # a claimed entry has no name yet
    share = collections.Counter(r["func"] for r in regs)
    tables = {r["path"] for r in regs if r["path"] and r["path"] != OBJECT}
    # per-object bindings are reached as <an object's table>.<name>: pool those calls
    # by name (a name shared by several object kinds shares the count)
    by_tail = {}
    for p, u in calls.items():
        head, _, tail = p.rpartition(".")
        if head and "." not in head and head not in tables and head not in std:
            t = by_tail.setdefault(tail, {"calls": 0, "scripts": set(), "nargs": set(), "nret": set()})
            t["calls"] += u["calls"]
            t["scripts"] |= u["scripts"]
            t["nargs"] |= u["nargs"]
            t["nret"] |= u["nret"]
    code = Code(x)
    rows, seen, records = [], set(), []
    for r in regs:
        where = code.entry(r["func"], r["crc"])
        first = [code.body(r["func"])[q] for q in sorted(code.body(r["func"]))[:2]]
        rec = dict(kind="ok", args=[], rest=[], returns=[], returns_unknown=False,
                   pushes=[], takes_object=False, component=None)
        records.append(rec)
        if [(i.mnemonic, i.op_str) for i in first] == [("xor", "eax, eax"), ("ret", "")]:
            reads, rets = "(empty: does nothing)", "0"
            rec.update(kind="empty", returns=[0])
        elif where is None:
            reads, rets = "(no handler)", ""
            rec.update(kind="no_handler")
        else:
            rd, ts, pu, rt = code.walk(*where)
            if r["func"] in DELEGATE:
                d = DELEGATE[r["func"]]
                drd, dts, _, _ = code.walk(d, d)
                for k, v in drd.items():
                    rd[k] |= v
                for k, v in dts.items():
                    ts[k] |= v
            reads = describe(rd, ts)
            rec["args"], rec["rest"] = structured(rd, ts)
            n = sorted(v for v in rt if v is not None)
            rec.update(returns=n, returns_unknown=None in rt, pushes=sorted(set(pu)))
            kinds = "/".join(sorted(set(pu)))
            rets = "/".join(str(v) for v in n) + ("?" if None in rt else "")
            if kinds and n != [0]:
                rets += " (%s)" % kinds
            if code.takes_object(r["func"]) or code.takes_object(where[0]):
                reads = "[obj]" + (" " + reads if reads else "")
                rec["takes_object"] = True
            if where[0] != r["func"]:
                reads = (reads + " " if reads else "") + "[component `0x%06X`]" % where[0]
                rec["component"] = where[0]
        full = (r["path"] + "." if r["path"] else "") + r["name"]
        u = by_tail.get(r["name"]) if r["path"] == OBJECT else calls.get(full)
        crc = r["crc"]
        if crc is None:
            sel = ""
        elif crc == string_crc(x, r["name"]):
            sel = "crc(name)"
        elif r["path"] and crc == string_crc(x, r["path"] + "." + r["name"]):
            sel = "crc(table.name)"
        else:
            sel = "0x%08X" % crc
        rec.update(table=r["path"], name=r["name"], func=r["func"], crc=crc,
                   selector={"": None, "crc(name)": "name", "crc(table.name)": "table.name"}.get(sel, "other"),
                   group=r["site"] if r["path"] == OBJECT else None, registered_in=r["site"],
                   shared=share[r["func"]], again=full in seen)
        rows.append((full if r["path"] != OBJECT else "%s.%s" % (OBJECT, r["name"]),
                     r["func"], share[r["func"]], sel, reads, rets,
                     u["calls"] if u else 0, len(u["scripts"]) if u else 0,
                     spread(u["nargs"]) if u else "", spread(u["nret"]) if u else "",
                     readable.get(r["func"], ""), full in seen, r["site"]))
        seen.add(full)
    registered = {r[0] for r in rows}
    obj_names = {r["name"] for r in regs if r["path"] == OBJECT}
    used = [r for r in rows if r[6]]
    unknown = [p for p in calls if p not in registered and p.split(".")[0] not in std
               and not (p.count(".") == 1 and p.split(".")[1] in obj_names)]
    stats = [
        "registrations in the XBE: %d (%d distinct names, %d C functions, %d tables)" % (
            len(rows), len(registered), len(share), len({r["path"] for r in regs if r["path"] and r["path"] != OBJECT})),
        "dispatched by CRC upvalue: %d (string_crc of the name %d, of table.name %d, other %d)" % (
            sum(1 for r in rows if r[3]), sum(1 for r in rows if r[3] == "crc(name)"),
            sum(1 for r in rows if r[3] == "crc(table.name)"),
            sum(1 for r in rows if r[3] and not r[3].startswith("crc("))),
        "registered bindings the %d scripts call: %d; never called from a script: %d" % (
            nscripts, len({r[0] for r in used}), len(registered - {r[0] for r in used})),
        "registered into a table named per object at run time: %d bindings in %d groups" % (
            sum(1 for r in regs if r["path"] == OBJECT), len({r["site"] for r in regs if r["path"] == OBJECT})),
        "call sites to registered bindings: %d; to Lua's standard library: %d" % (
            sum(calls[p]["calls"] for p in registered if p in calls) + sum(
                by_tail[nm]["calls"] for nm in obj_names if nm in by_tail),
            sum(v["calls"] for p, v in calls.items() if p.split(".")[0] in std)),
        "other global call paths (script-defined, not listed): %d paths, %d call sites" % (
            len(unknown), sum(calls[p]["calls"] for p in unknown)),
        "method calls (obj:name()): %d sites, %d names (script-side tables, not listed)" % (
            sum(methods.values()), len(methods)),
    ]
    def most_args(seen):
        return max([int(v) for v in re.findall(r"\d+", seen)] + [0])

    def covered(reads):
        if "... " in reads:
            return 99
        n = max([int(v) for v in re.findall(r"(?:^|; |\] )(\d+) ", reads)] + [0])   # the highest read
        return n + (1 if reads.startswith("[obj]") else 0)

    static = static_values(x, code, consts)
    stats.append("numeric constants the engine sets: %d (%d read by scripts; %d computed at run "
                 "time, %d of them read from a static table)" % (
        len(consts), sum(1 for c in consts if refs.get("%s.%s" % (c["path"], c["name"]), 0) > 0),
        sum(1 for c in consts if c["value"] is None), len(static)))
    called = [r for r in rows if r[6]]
    def accounted(r):                          # every argument the scripts pass is explained
        if r[4].startswith("("):               # empty function, or no handler: nothing is read
            return True
        return most_args(r[8]) <= covered(r[4])
    stats.append("called bindings: %d; arguments accounted for: %d (%d read nothing and are "
                 "passed nothing; %d do nothing); scripts pass more arguments than the reads "
                 "found (unfollowed code, or ignored by the engine): %d" % (
                     len(called), sum(1 for r in called if accounted(r)),
                     sum(1 for r in called if not r[4] and most_args(r[8]) == 0),
                     sum(1 for r in called if r[4].startswith("(")),
                     sum(1 for r in called if not accounted(r))))
    if a.json:
        write_json(a.json, records, consts,
                   group_tables(x, code, {r["site"] for r in regs if r["path"] == OBJECT}),
                   phases(x, code, {r["site"] for r in regs} | {c["site"] for c in consts}),
                   static)
    if not a.write:
        print("\n".join(stats))
        return 0
    out = [BEGIN, "", "Generated from the XBE and the player's scripts; regenerate with",
           "`tools/lua_api_scan.py --write docs/lua-api.md`.", ""]
    out += ["- " + s for s in stats] + [""]
    def group(r):
        full = r[0]
        if full.startswith(OBJECT):
            return (2, r[12], full.lower())
        if "." in full:
            return (1, 0, full.lower())
        return (0, 0, full.lower())
    head = ("| binding | C function | engine reads | returns | calls | scripts | args seen | results used | readable |",
            "|---|---|---|---|---:|---:|---|---|---|")
    last = None
    for r in sorted(rows, key=group):
        full, fn, n, sel, reads, rets, c, sc, na, nr, rd, dup, site = r
        g = group(r)[:2]
        if g != last:
            title = {0: "### Globals", 1: "### Tables"}.get(g[0]) or \
                "### Object tables registered by `0x%06X`" % g[1]
            out += ["", title, ""] + list(head)
            last = g
        out.append("| `%s`%s | `0x%06X`%s | %s | %s | %s | %s | %s | %s | %s |" % (
            full, " (again)" if dup else "", fn, " x%d" % n if n > 1 else "", reads, rets,
            c or "", sc or "", na, nr, rd))
    out += ["", "### Constants", "",
            "Numbers the engine stores in its tables (`0x139890` with a path, `0x1395C0` into "
            "the open table). *computed*: the value comes from a call at run time; "
            "*static N*: that call reads N from an initialised table nothing writes.", "",
            "| constant | value | set in | script references |", "|---|---:|---|---:|"]
    for c in sorted(consts, key=lambda c: (str(c["path"]), c["name"])):
        full = "%s.%s" % (c["path"], c["name"])
        out.append("| `%s` | %s | `0x%06X`%s | %s |" % (
            full, c["value"] if c["value"] is not None
            else "*static %d*" % static[(c["site"], c["name"])] if (c["site"], c["name"]) in static
            else "*computed*", c["site"],
            " (table inferred)" if c.get("inferred") else "", refs.get(full, 0) or ""))
    out += ["", END]
    doc = open(a.write).read()
    i, j = doc.index(BEGIN), doc.index(END) + len(END)
    open(a.write, "w").write(doc[:i] + "\n".join(out) + doc[j:])
    print("\n".join(stats))
    return 0


if __name__ == "__main__":
    sys.exit(main())
