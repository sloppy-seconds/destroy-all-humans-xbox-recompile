#!/usr/bin/env python3
"""Decompile Lua 4.0 bytecode (the game's scripts) back to Lua source.

    .venv/bin/python -I tools/lua4dec.py IN.luac OUT.lua
    .venv/bin/python -I tools/lua4dec.py --all [--bytecode game_files/scripts]
                                               [--out game_files/scripts_src]

Written against Lua 4.0's own code generator (lcode.c, lparser.c), which is one pass
with a small peephole optimiser: every construct leaves a fixed shape, and this tool
reads the shapes back. Its output is meant to recompile to the *same* bytecode, which
tools/lua4_roundtrip.py checks; where two sources compile identically either is fine.

Prints counts only, never script source: the output is the game's content and stays
under game_files/ (gitignored).

Notes on the shapes, with the compiler function that makes each:
  * stack: locals occupy the bottom slots; debug info (locvars) gives each local's
    name and [startpc, endpc), so slot -> name at any pc.
  * statements end with the stack back at the number of active locals (chunk()).
  * conditions (luaK_goiftrue): a chain of conditional jumps to a true or a false
    exit; and/or rebuilt by splitting the chain (build()).
  * values with jumps (luaK_tostack): JMPONT/JMPONF keep their value and jump to the
    end; comparisons as values end in PUSHNILJMP; PUSHINT 1.
  * jump threading (luaK_jump with fs->jlt): a jump to a label that turns out to hold
    a JMP takes that JMP's target instead, so an exit may point past its block.
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lua4_roundtrip import Bad, Chunk  # noqa: E402

OPS = ("END RETURN CALL TAILCALL PUSHNIL POP PUSHINT PUSHSTRING PUSHNUM PUSHNEGNUM "
       "PUSHUPVALUE GETLOCAL GETGLOBAL GETTABLE GETDOTTED GETINDEXED PUSHSELF CREATETABLE "
       "SETLOCAL SETGLOBAL SETTABLE SETLIST SETMAP ADD ADDI SUB MULT DIV POW CONCAT MINUS "
       "NOT JMPNE JMPEQ JMPLT JMPLE JMPGT JMPGE JMPT JMPF JMPONT JMPONF JMP PUSHNILJMP "
       "FORPREP FORLOOP LFORPREP LFORLOOP CLOSURE").split()
for _i, _n in enumerate(OPS):
    globals()[_n] = _i
MAXARG_S = (1 << 25) - 1
MULT_RET = 255
CMP = {JMPNE: "~=", JMPEQ: "==", JMPLT: "<", JMPLE: "<=", JMPGT: ">", JMPGE: ">="}
INV = {JMPNE: JMPEQ, JMPEQ: JMPNE, JMPLT: JMPGE, JMPGE: JMPLT, JMPLE: JMPGT, JMPGT: JMPLE}
PLAIN = set(CMP) | {JMPT, JMPF}
ARITH = {ADD: "+", SUB: "-", MULT: "*", DIV: "/", POW: "^"}
RESERVED = set("and break do else elseif end for function if local nil not or repeat "
               "return then until while".split())
PRI = {"or": (1, 1), "and": (1, 1), "~=": (2, 2), "==": (2, 2), "<": (2, 2), "<=": (2, 2),
       ">": (2, 2), ">=": (2, 2), "..": (4, 3), "+": (5, 5), "-": (5, 5), "*": (6, 6),
       "/": (6, 6), "^": (9, 8)}
UNARY = 7


class Fail(Exception):
    pass


# ---------------------------------------------------------------- expressions

class E:
    pass


class Nil(E):
    pass


class Num(E):
    def __init__(self, text):
        self.text = text
        self.neg = text.startswith("-")


class Str(E):
    def __init__(self, b):
        self.b = b


class Name(E):          # global, local or %upvalue: rendered as is
    def __init__(self, text, kind):
        self.text, self.kind = text, kind


class Index(E):
    def __init__(self, obj, key):
        self.obj, self.key = obj, key


class Method(E):        # PUSHSELF: the function slot
    def __init__(self, obj, name):
        self.obj, self.name = obj, name


class SelfArg(E):       # PUSHSELF: the receiver slot
    def __init__(self, obj):
        self.obj = obj


class Call(E):
    def __init__(self, func, args):
        self.func, self.args = func, args
        self.nret = None        # results the caller takes: 0, n, or MULT_RET (all)


class MultCont(E):      # second and later results of a call with nresults > 1
    pass


class Garbage(E):       # table/key left by SETTABLE A 1 in a multiple assignment
    pass


class Bin(E):
    def __init__(self, op, a, b):
        self.op, self.a, self.b = op, a, b


class Un(E):
    def __init__(self, op, a):
        self.op, self.a = op, a


class Concat(E):
    def __init__(self, items):
        self.items = items


class Table(E):
    def __init__(self):
        self.lst, self.rec, self.order = [], [], []


class Func(E):
    def __init__(self, fd):
        self.fd = fd


def is_ident(b):
    try:
        s = b.decode("ascii")
    except (UnicodeDecodeError, AttributeError):
        return False
    return (s.isidentifier() and s not in RESERVED and s.isascii()
            and all(c.isalnum() or c == "_" for c in s))


def lua_str(b):
    out = ['"']
    for i, c in enumerate(b):
        if c == 0x22:
            out.append('\\"')
        elif c == 0x5C:
            out.append("\\\\")
        elif c == 10:
            out.append("\\n")
        elif c == 9:
            out.append("\\t")
        elif c == 13:
            out.append("\\r")
        elif 32 <= c < 127:
            out.append(chr(c))
        else:
            out.append("\\%03d" % c)
    out.append('"')
    return "".join(out)


def f32(v):
    return struct.unpack("<f", struct.pack("<f", v))[0]


def num_text(v):
    if v != v or v in (float("inf"), float("-inf")):
        raise Fail("number not representable")
    if v == int(v) and abs(v) < 1e15:
        return str(int(v))
    t = f32(v)
    for p in range(1, 18):
        s = "%.*g" % (p, v)
        if f32(float(s)) == t:
            return s
    return repr(v)


def lprio(e):
    if isinstance(e, Bin):
        return PRI[e.op][0]
    if isinstance(e, Concat):
        return 4
    return None


def rprio(e):
    if isinstance(e, Bin):
        return PRI[e.op][1]
    if isinstance(e, Concat):
        return 3
    if isinstance(e, Un) or (isinstance(e, Num) and e.neg):
        return UNARY
    return 100


def is_prefix(e):
    return isinstance(e, (Name, Index, Call))


class R:
    """Renders expressions and statements; ind is the indent level."""

    def __init__(self):
        self.ind = 0

    def pad(self, n=0):
        return "  " * (self.ind + n)

    def ex(self, e):
        if isinstance(e, Nil):
            return "nil"
        if isinstance(e, Num):
            return e.text
        if isinstance(e, Str):
            return lua_str(e.b)
        if isinstance(e, Name):
            return e.text
        if isinstance(e, Index):
            o = self.prefix(e.obj)
            if isinstance(e.key, Str) and is_ident(e.key.b):
                return o + "." + e.key.b.decode()
            return o + "[" + self.ex(e.key) + "]"
        if isinstance(e, Call):
            args = e.args
            if isinstance(e.func, Method):
                if not args or not isinstance(args[0], SelfArg):
                    raise Fail("method call without receiver")
                head = self.prefix(e.func.obj) + ":" + e.func.name
                args = args[1:]
            else:
                head = self.prefix(e.func)
            return head + "(" + self.exlist(args) + ")"
        if isinstance(e, Bin):
            a, b = self.ex(e.a), self.ex(e.b)
            pl, pr = PRI[e.op]
            mixed = e.op in ("and", "or")
            if rprio(e.a) < pl or (mixed and isinstance(e.a, Bin) and e.a.op in ("and", "or") and e.a.op != e.op):
                a = "(" + a + ")"
            lp = lprio(e.b)
            if lp is not None and lp <= pr:
                b = "(" + b + ")"
            return "%s %s %s" % (a, e.op, b)
        if isinstance(e, Concat):
            parts = []
            for i, it in enumerate(e.items):
                s = self.ex(it)
                if i < len(e.items) - 1:
                    if rprio(it) < 4:
                        s = "(" + s + ")"
                else:
                    lp = lprio(it)
                    if lp is not None and lp <= 3:
                        s = "(" + s + ")"
                parts.append(s)
            return " .. ".join(parts)
        if isinstance(e, Un):
            s = self.ex(e.a)
            lp = lprio(e.a)
            if lp is not None and lp <= UNARY:
                s = "(" + s + ")"
            if e.op == "not":
                return "not " + s
            return "- " + s if s.startswith("-") else "-" + s
        if isinstance(e, Table):
            return self.table(e)
        if isinstance(e, Func):
            return self.func(e.fd)
        raise Fail("cannot render %s" % type(e).__name__)

    def prefix(self, e):
        s = self.ex(e)
        return s if is_prefix(e) else "(" + s + ")"

    def exlist(self, es):
        return ", ".join(self.ex(x) for x in es if not isinstance(x, MultCont))

    def table(self, t):
        def rec(k, v):
            if isinstance(k, Str) and is_ident(k.b):
                return k.b.decode() + " = " + self.ex(v)
            return "[" + self.ex(k) + "] = " + self.ex(v)
        parts = []
        for kind in t.order:
            if kind == "l":
                parts.append([self.ex(v) for v in t.lst])
            else:
                parts.append([rec(t.rec[i], t.rec[i + 1]) for i in range(0, len(t.rec), 2)])
        flat = sum(len(p) for p in parts)
        if flat == 0:
            return "{}"
        long = flat > 4 or any("\n" in x for p in parts for x in p)
        if not long:
            return "{" + "; ".join(", ".join(p) for p in parts) + "}"
        self.ind += 1
        body = []
        for pi, p in enumerate(parts):
            for xi, x in enumerate(p):
                last = xi == len(p) - 1
                sep = "" if (last and pi == len(parts) - 1) else (";" if last else ",")
                body.append(self.pad() + x + sep)
        self.ind -= 1
        return "{\n" + "\n".join(body) + "\n" + self.pad() + "}"

    def params(self, fd, skip_self=False):
        ps = list(fd.params)
        if skip_self:
            ps = ps[1:]
        if fd.vararg:
            ps.append("...")
        return ", ".join(ps)

    def func(self, fd, head="function", skip_self=False):
        s = head + "(" + self.params(fd, skip_self) + ")\n"
        self.ind += 1
        s += self.stmts(fd.body)
        self.ind -= 1
        return s + self.pad() + "end"

    def stmts(self, ss):
        return "".join(self.st(s) for s in ss)

    def values(self, vals, n, keep_one):
        vals = [v for v in vals if not isinstance(v, MultCont)]
        # trailing nils within the target count are what adjust_mult_assign pads with
        # anyway, unless the value before them is a call (it would become open)
        if len(vals) <= n:
            while vals and isinstance(vals[-1], Nil) and len(vals) > (1 if keep_one else 0) \
                    and not (len(vals) > 1 and isinstance(vals[-2], Call)):
                vals.pop()
        return vals

    def st(self, s):
        p = self.pad()
        k = s.kind
        if k == "local":
            vals = self.values(s.values, len(s.names), False)
            line = "local " + ", ".join(s.names)
            if vals:
                line += " = " + self.exlist(vals)
            return p + line + "\n"
        if k == "assign":
            vals = self.values(s.values, len(s.targets), True)
            if len(s.targets) == 1 and len(vals) == 1 and isinstance(vals[0], Func):
                t = s.targets[0]
                fd = vals[0].fd
                if isinstance(t, Name) and t.kind == "global":
                    return p + self.func(fd, "function " + t.text) + "\n"
                if (isinstance(t, Index) and isinstance(t.obj, Name) and t.obj.kind != "up"
                        and isinstance(t.key, Str) and is_ident(t.key.b)):
                    nm = self.ex(t.obj)
                    if fd.params and fd.params[0] == "self":
                        return p + self.func(fd, "function %s:%s" % (nm, t.key.b.decode()), True) + "\n"
                    return p + self.func(fd, "function %s.%s" % (nm, t.key.b.decode())) + "\n"
            return p + ", ".join(self.ex(t) for t in s.targets) + " = " + self.exlist(vals) + "\n"
        if k == "call":
            return p + self.ex(s.call) + "\n"
        if k == "return":
            v = self.exlist(s.values)
            return p + ("return " + v if v else "return") + "\n"
        if k == "break":
            return p + "break\n"
        if k == "comment":
            return p + "-- [lua4dec] " + s.text + "\n"
        if k == "do":
            self.ind += 1
            b = self.stmts(s.body)
            self.ind -= 1
            return p + "do\n" + b + p + "end\n"
        if k == "while":
            c = "1" if s.cond is None else self.ex(s.cond)
            self.ind += 1
            b = self.stmts(s.body)
            self.ind -= 1
            return p + "while " + c + " do\n" + b + p + "end\n"
        if k == "repeat":
            self.ind += 1
            b = self.stmts(s.body)
            self.ind -= 1
            return p + "repeat\n" + b + p + "until " + self.ex(s.cond) + "\n"
        if k == "fornum":
            hdr = "for %s = %s, %s" % (s.var, self.ex(s.a), self.ex(s.b))
            if not (isinstance(s.c, Num) and s.c.text == "1"):
                hdr += ", " + self.ex(s.c)
            self.ind += 1
            b = self.stmts(s.body)
            self.ind -= 1
            return p + hdr + " do\n" + b + p + "end\n"
        if k == "forin":
            self.ind += 1
            b = self.stmts(s.body)
            self.ind -= 1
            return p + "for %s, %s in %s do\n" % (s.k, s.v, self.ex(s.t)) + b + p + "end\n"
        if k == "if":
            out = p + "if " + self.ex(s.cond) + " then\n"
            node = s
            while True:
                self.ind += 1
                out += self.stmts(node.then)
                self.ind -= 1
                els = node.els
                if els is None:                        # an empty else still emits its JMP
                    break
                if len(els) == 1 and els[0].kind == "if":
                    node = els[0]
                    out += p + "elseif " + self.ex(node.cond) + " then\n"
                    continue
                out += p + "else\n"
                self.ind += 1
                out += self.stmts(els)
                self.ind -= 1
                break
            return out + p + "end\n"
        raise Fail("cannot render statement " + k)


class S:
    def __init__(self, kind, start, **kw):
        self.kind, self.start = kind, start
        self.__dict__.update(kw)


class Atom:
    def __init__(self, op, operands, jpc, target):
        self.op, self.operands, self.jpc, self.target = op, operands, jpc, target


class Region:
    """A value computed with jumps (luaK_tostack): its jumps and where it ends."""

    def __init__(self, final):
        self.final = final
        self.mat = False
        self.p_nil = self.p_1 = self.tail = None
        self.jumps = set()
        self.pending = []

    def lo(self):
        s = set(self.jumps)
        if self.tail is not None:
            s.add(self.tail)
        return min(s) if s else self.final


# ---------------------------------------------------------------- one function

class FuncDec:
    def __init__(self, f, upnames, failures):
        self.f = f
        self.code = []
        for i in f["code"]:
            u = i >> 6
            self.code.append((i & 63, u, u - MAXARG_S, i >> 15, u & 511))
        # DumpString writes the terminating NUL as part of each string
        self.k = [b[:-1] if b.endswith(b"\0") else b for b in f["strings"]]
        self.locvars = [(n.rstrip(b"\0").decode("latin-1"), s, e) for n, s, e in f["locals"]]
        self.upnames = upnames
        self.failures = failures
        self.nparams = f["params"]
        self.vararg = bool(f["vararg"])
        npar = self.nparams + (1 if self.vararg else 0)
        self.declared = set(range(min(npar, len(self.locvars))))
        self.params = [self.locvars[i][0] for i in range(min(self.nparams, len(self.locvars)))]
        self.starts = {}
        for i, (_, s, _) in enumerate(self.locvars):
            if i not in self.declared:
                self.starts.setdefault(s, []).append(i)
        self._active = {}
        self.stack = []
        self.regions()
        self.back = {}
        for pc, (op, *_r) in enumerate(self.code):
            if (op == JMP or op in PLAIN) and pc not in self.value_jumps:
                t = self.target(pc)
                if t <= pc:
                    self.back.setdefault(t, []).append(pc)

    # -- helpers
    def fail(self, why):
        self.failures.append(why)

    def target(self, pc):
        return pc + 1 + self.code[pc][2]

    def op(self, pc):
        return self.code[pc][0] if 0 <= pc < len(self.code) else None

    def jmp_target(self, pc):
        return {self.target(pc)} if self.op(pc) == JMP else set()

    def active(self, pc):
        a = self._active.get(pc)
        if a is None:
            a = [i for i, (_, s, e) in enumerate(self.locvars) if s <= pc < e]
            self._active[pc] = a
        return a

    def nact(self, pc):
        return len(self.active(pc))

    def local(self, pc, slot):
        act = self.active(pc)
        if slot >= len(act):
            raise Fail("local slot out of range")
        return Name(self.locvars[act[slot]][0], "local")

    def view(self, pc):
        return [Name(self.locvars[i][0], "local") for i in self.active(pc)]

    def undeclared(self, pc):
        return [i for i in self.starts.get(pc, ()) if i not in self.declared]

    def pop(self, n=1):
        if n == 0:
            return []
        if len(self.stack) < n:
            raise Fail("stack underflow")
        v = self.stack[-n:]
        del self.stack[-n:]
        return v

    # -- value regions (luaK_tostack)
    def regions(self):
        regs = {}
        code = self.code

        def reg(final):
            if final not in regs:
                regs[final] = Region(final)
            return regs[final]
        for pc, (op, u, s, a, b) in enumerate(code):
            if op in (JMPONT, JMPONF):
                reg(self.target(pc)).jumps.add(pc)
            elif op == PUSHNILJMP and pc + 1 < len(code) and code[pc + 1][0] == PUSHINT and code[pc + 1][2] == 1:
                r = reg(pc + 2)
                r.mat, r.p_nil, r.p_1 = True, pc, pc + 1
                if pc >= 2 and code[pc - 2][0] == JMP and self.target(pc - 2) == pc + 2 \
                        and code[pc - 1][0] == POP and code[pc - 1][1] == 1:
                    r.tail = pc - 2
        plain = [pc for pc, c in enumerate(code) if c[0] in PLAIN]
        assigned = set()
        for pc in plain:
            t = self.target(pc)
            for r in regs.values():
                if r.mat and t in (r.p_nil, r.p_1):
                    r.jumps.add(pc)
                    assigned.add(pc)
        changed = True
        while changed:
            changed = False
            for pc in plain:
                if pc in assigned:
                    continue
                t = self.target(pc)
                best = None
                for r in regs.values():
                    lo = r.lo()
                    if pc < t and lo < t < r.final and (best is None or r.final - lo < best.final - best.lo()):
                        best = r
                if best is not None:
                    best.jumps.add(pc)
                    assigned.add(pc)
                    changed = True
        self.regs = regs
        self.value_jumps = set()
        self.at_final, self.at_tail, self.at_pnil = {}, {}, {}
        for r in regs.values():
            self.value_jumps |= r.jumps
            if r.mat:
                self.at_pnil[r.p_nil] = r
                if r.tail is not None:
                    self.at_tail[r.tail] = r
            else:
                self.at_final[r.final] = r

    def collapse(self, r, tail):
        atoms, r.pending = r.pending, []
        n = len(atoms)
        dest = []
        for i, a in enumerate(atoms):
            t = a.target
            if t == r.final and a.op in (JMPONT, JMPONF):
                d = -1 if a.op == JMPONT else -2
            elif r.mat and t == r.p_1:
                d = -1
            elif r.mat and t == r.p_nil:
                d = -2
            else:
                d = None
                for x in range(i, n):
                    if atoms[x].jpc + 1 == t:
                        d = x + 1
                        break
                if d is None or (d == n and tail is None):
                    raise Fail("value jump with no home")
            dest.append(d)
        last = n if tail is not None else n - 1
        e = self.build(atoms, dest, tail, 0, last, -1, -2, {})
        if e is None:
            raise Fail("value expression shape")
        self.stack.append(e)

    # -- conditions
    def atom_cond(self, a, positive):
        if a.op in CMP:
            op = a.op if positive else INV[a.op]
            return Bin(CMP[op], a.operands[0], a.operands[1])
        when_true = a.op in (JMPT, JMPONT)
        return a.operands[0] if when_true == positive else Un("not", a.operands[0])

    def build(self, atoms, dest, tail, i, j, tx, fx, memo):
        key = (i, j, tx, fx)
        if key in memo:
            return memo[key]
        memo[key] = None
        n = len(atoms)
        res = None
        if i == j:
            if j == n:
                res = tail
            elif dest[j] == tx:
                res = self.atom_cond(atoms[j], True)
            elif dest[j] == fx:
                res = self.atom_cond(atoms[j], False)
        else:
            for k in range(j - 1, i - 1, -1):
                d = dest[k]
                if d == fx:
                    x = self.build(atoms, dest, tail, i, k, k + 1, fx, memo)
                    y = x and self.build(atoms, dest, tail, k + 1, j, tx, fx, memo)
                    if y:
                        res = Bin("and", x, y)
                        break
                if d == tx:
                    x = self.build(atoms, dest, tail, i, k, tx, k + 1, memo)
                    y = x and self.build(atoms, dest, tail, k + 1, j, tx, fx, memo)
                    if y:
                        res = Bin("or", x, y)
                        break
        memo[key] = res
        return res

    def cond_expr(self, atoms, tset, fset):
        m = len(atoms)
        dest = []
        for i, a in enumerate(atoms):
            t = a.target
            d = None
            for x in range(i, m - 1):
                if atoms[x].jpc + 1 == t:
                    d = x + 1
                    break
            if d is None:
                if t in fset:
                    d = -2
                elif t in tset:
                    d = -1
                else:
                    return None
            dest.append(d)
        if dest[-1] != -2:
            return None
        return self.build(atoms, dest, None, 0, m - 1, -1, -2, {})

    def parse_atom(self, pc, e):
        saved = self.stack
        snap = {f: list(r.pending) for f, r in self.regs.items()}
        nf = len(self.failures)
        self.stack = self.view(pc)
        n = len(self.stack)
        atom = None
        try:
            p = self.exec(pc, e)
            if p < e and self.op(p) in PLAIN and p not in self.value_jumps and not self.undeclared(p):
                ops = self.pop(2 if self.op(p) in CMP else 1)
                if len(self.stack) == n:
                    atom = Atom(self.op(p), ops, p, self.target(p))
        except Fail:
            atom = None
        finally:
            self.stack = saved
            for f, r in self.regs.items():
                r.pending = snap[f]
            if atom is None:
                del self.failures[nf:]
        return atom

    def atoms_from(self, pc, e, limit=64):
        atoms = []
        while pc < e and len(atoms) < limit:
            if atoms and self.loop_end(pc, e) is not None:
                break
            a = self.parse_atom(pc, e)
            if a is None:
                break
            atoms.append(a)
            pc = a.jpc + 1
        return atoms

    def loop_end(self, pc, e):
        qs = [q for q in self.back.get(pc, ()) if q < e]
        return max(qs) if qs else None

    def resolve(self, t, lo, hi):
        """The natural end of a block whose exit jump t was threaded past it."""
        if self.op(hi) == JMP and self.target(hi) == t:
            return hi
        for x in range(hi - 1, lo - 1, -1):
            if self.op(x) == JMP and self.target(x) == t:
                return x
        return None

    # -- expression execution
    def exec(self, pc, e):
        code = self.code
        st = self.stack
        while pc < e:
            # a value region ends before anything else happens at its final label
            # (a local may start right there: local x = a and b or c)
            r = self.at_final.get(pc)
            if r is not None and r.pending:
                self.collapse(r, self.pop()[0])
                st = self.stack
            if self.undeclared(pc):
                return pc
            r = self.at_tail.get(pc)
            if r is not None:
                self.collapse(r, self.pop()[0])
                pc = r.final
                continue
            r = self.at_pnil.get(pc)
            if r is not None:
                self.collapse(r, None)
                pc = r.final
                continue
            op, u, s, a, b = code[pc]
            st = self.stack
            if op == PUSHNIL:
                st.extend(Nil() for _ in range(u))
            elif op == PUSHINT:
                st.append(Num(str(s)))
            elif op == PUSHSTRING:
                st.append(Str(self.k[u]))
            elif op == PUSHNUM:
                st.append(Num(num_text(self.f["numbers"][u])))
            elif op == PUSHNEGNUM:
                st.append(Num("-" + num_text(self.f["numbers"][u])))
            elif op == PUSHUPVALUE:
                if u >= len(self.upnames):
                    raise Fail("upvalue out of range")
                st.append(Name("%" + self.upnames[u], "up"))
            elif op == GETLOCAL:
                st.append(self.local(pc, u))
            elif op == GETGLOBAL:
                nm = self.k[u]
                if not is_ident(nm):
                    raise Fail("global name is not an identifier")
                st.append(Name(nm.decode(), "global"))
            elif op == GETTABLE:
                key, t = self.pop(), self.pop()
                st.append(Index(t[0], key[0]))
            elif op == GETDOTTED:
                t = self.pop()[0]
                st.append(Index(t, Str(self.k[u])))
            elif op == GETINDEXED:
                t = self.pop()[0]
                st.append(Index(t, self.local(pc, u)))
            elif op == PUSHSELF:
                t = self.pop()[0]
                nm = self.k[u]
                if not is_ident(nm):
                    raise Fail("method name is not an identifier")
                st.append(Method(t, nm.decode()))
                st.append(SelfArg(t))
            elif op == CREATETABLE:
                st.append(Table())
            elif op == SETLIST:
                vals = self.pop(b)
                t = st[-1]
                if not isinstance(t, Table):
                    raise Fail("SETLIST without table")
                if "l" not in t.order:
                    t.order.append("l")
                t.lst.extend(vals)
            elif op == SETMAP:
                vals = self.pop(2 * u)
                t = st[-1]
                if not isinstance(t, Table):
                    raise Fail("SETMAP without table")
                if "r" not in t.order:
                    t.order.append("r")
                t.rec.extend(vals)
            elif op in ARITH:
                y, x = self.pop()[0], self.pop()[0]
                st.append(Bin(ARITH[op], x, y))
            elif op == ADDI:
                x = self.pop()[0]
                st.append(Bin("+", x, Num(str(s))) if s >= 0 else Bin("-", x, Num(str(-s))))
            elif op == CONCAT:
                st.append(Concat(self.pop(u)))
            elif op == MINUS:
                st.append(Un("-", self.pop()[0]))
            elif op == NOT:
                st.append(Un("not", self.pop()[0]))
            elif op == CALL and b != 0:
                call = self.make_call(a)
                call.nret = b
                st.append(call)
                if b != MULT_RET:
                    st.extend(MultCont() for _ in range(b - 1))
            elif op == CLOSURE:
                ups = self.pop(b)
                names = []
                for x in ups:
                    if not isinstance(x, Name) or x.kind == "up":
                        raise Fail("upvalue is not a name")
                    names.append(x.text)
                if a >= len(self.f["protos"]):
                    raise Fail("closure index out of range")
                fd = FuncDec(self.f["protos"][a], names, self.failures)
                fd.run()
                st.append(Func(fd))
            elif (op in PLAIN or op in (JMPONT, JMPONF)) and pc in self.value_jumps:
                ops = self.pop(2 if op in CMP else 1)
                reg = None
                for r in self.regs.values():
                    if pc in r.jumps:
                        reg = r
                        break
                reg.pending.append(Atom(op, ops, pc, self.target(pc)))
            else:
                return pc
            pc += 1
        return pc

    def make_call(self, a):
        if a >= len(self.stack):
            raise Fail("call slot out of range")
        func, args = self.stack[a], self.stack[a + 1:]
        del self.stack[a:]
        if any(isinstance(x, Garbage) for x in args):
            raise Fail("call over assignment garbage")
        return Call(func, args)

    # -- statements
    def block(self, s, e, ctx, stop=None):
        saved = self.stack
        self.stack = self.view(s)
        out = []
        pc = s
        while pc < e:
            if stop is not None and stop(pc):
                break
            npc = self.statement(pc, e, ctx, out)
            if npc <= pc:
                raise Fail("no progress")
            pc = npc
        self.stack = saved
        return self.wrap_do(out), pc

    def sub(self, s, e, ctx):
        return self.block(s, e, ctx)[0]

    def wrap_do(self, ss):
        out = []
        i = 0
        while i < len(ss):
            st = ss[i]
            if st.kind == "local":
                later = [j for j in range(i + 1, len(ss)) if ss[j].start >= st.endpc]
                if later:
                    k = later[0]
                    out.append(S("do", st.start, body=[st] + self.wrap_do(ss[i + 1:k])))
                    i = k
                    continue
            out.append(st)
            i += 1
        return out

    def statement(self, pc, e, ctx, out):
        q = self.loop_end(pc, e)
        if q is not None:
            return self.loop(pc, q, e, ctx, out)
        start = pc
        stores, extras = [], []
        while True:
            pc = self.exec(pc, e)
            names = self.undeclared(pc)
            if names:
                if stores:
                    raise Fail("local declared mid-assignment")
                n_new = self.nact(pc)
                n_old = n_new - len(names)
                if len(self.stack) < n_new or n_old < 0:
                    raise Fail("local without value")
                vals = self.stack[n_old:n_new] + extras
                self.stack = self.view(pc) + self.stack[n_new:]
                self.declared.update(names)
                out.append(S("local", start, names=[self.locvars[i][0] for i in names],
                             values=vals, endpc=min(self.locvars[i][2] for i in names)))
                return pc
            if pc >= e:
                if stores:
                    self.flush(out, start, stores, extras)
                elif extras or len(self.stack) > self.nact(pc):
                    raise Fail("expression left on stack at block end")
                return pc
            op, u, s, a, b = self.code[pc]
            if op in (SETLOCAL, SETGLOBAL, SETTABLE):
                if op == SETLOCAL:
                    v = self.pop()[0]
                    stores.append((self.local(pc, u), v))
                elif op == SETGLOBAL:
                    v = self.pop()[0]
                    nm = self.k[u]
                    if not is_ident(nm):
                        raise Fail("global name is not an identifier")
                    stores.append((Name(nm.decode(), "global"), v))
                else:
                    n = len(self.stack)
                    if a < 2 or n < a or n < b:
                        raise Fail("SETTABLE operands")
                    t, key, v = self.stack[n - a], self.stack[n - a + 1], self.stack[n - 1]
                    stores.append((Index(t, key), v))
                    self.stack[n - a] = Garbage()
                    self.stack[n - a + 1] = Garbage()
                    self.pop(b)
                pc += 1
                if self.assign_done(pc):
                    self.flush(out, start, stores, extras)
                    return pc
                continue
            if op == POP:
                if stores:
                    self.pop(u)
                    pc += 1
                    if self.assign_done(pc):
                        self.flush(out, start, stores, extras)
                        return pc
                    continue
                if len(self.stack) - u >= self.nact(pc) and len(self.stack) > self.nact(pc):
                    extras = self.pop(u) + extras
                    pc += 1
                    continue
                if extras or len(self.stack) > self.nact(pc):
                    raise Fail("POP over a partial statement")
                if ctx and self.op(pc + 1) == JMP and self.target(pc + 1) in ctx:
                    out.append(S("break", start))
                    nxt = pc + 2
                    # breakstat re-pushes what it popped, for the compiler's own count
                    if self.op(nxt) == PUSHNIL and self.code[nxt][1] == u:
                        nxt += 1
                    self.stack = self.view(nxt)
                    return nxt
                self.stack = self.view(pc + 1)
                return pc + 1
            if op == CALL:            # b == 0: no results
                call = self.make_call(a)
                call.nret = 0
                if stores:
                    raise Fail("call statement mid-assignment")
                # locals about to start at pc + 1 are still values here (local x = v, f())
                if len(self.stack) > self.nact(pc + 1) - len(self.undeclared(pc + 1)):
                    extras.append(call)
                    pc += 1
                    continue
                if extras:
                    raise Fail("dropped values before a call statement")
                out.append(S("call", start, call=call))
                return pc + 1
            if op == RETURN:
                if stores or extras:
                    raise Fail("return mid-assignment")
                vals = self.stack[u:]
                out.append(S("return", start, values=vals))
                self.stack = self.view(pc + 1)
                return pc + 1
            if op == TAILCALL:
                if stores or extras:
                    raise Fail("return mid-assignment")
                call = self.make_call(a)
                call.nret = MULT_RET
                vals = self.stack[b:] + [call]
                out.append(S("return", start, values=vals))
                self.stack = self.view(pc + 1)
                return pc + 1
            if op == END:
                if stores or extras or len(self.stack) > self.nact(pc):
                    raise Fail("END mid-statement")
                return e
            if stores or extras:
                raise Fail("control flow mid-assignment")
            if op in PLAIN:
                self.stack = self.view(start)
                return self.if_stmt(start, e, ctx, out)
            if op == JMP:
                if ctx and self.target(pc) in ctx and len(self.stack) == self.nact(pc):
                    out.append(S("break", start))
                    self.stack = self.view(pc + 1)
                    return pc + 1
                raise Fail("unstructured jump")
            if op in (FORPREP, LFORPREP):
                return self.for_stmt(pc, start, out)
            raise Fail("unexpected %s" % OPS[op])

    def assign_done(self, pc):
        n = self.nact(pc)
        return len(self.stack) <= n

    def flush(self, out, start, stores, extras):
        targets = [t for t, _ in reversed(stores)]
        values = [v for _, v in reversed(stores)] + extras
        out.append(S("assign", start, targets=targets, values=values))

    def for_stmt(self, j, start, out):
        op = self.op(j)
        loop = FORLOOP if op == FORPREP else LFORLOOP
        L = None
        for x in range(j + 1, len(self.code)):
            if self.op(x) == loop and self.target(x) == j + 1:
                L = x
                break
        if L is None:
            raise Fail("for without its loop instruction")
        act = self.active(j + 1)
        if len(act) < 3:
            raise Fail("for without control variables")
        ctl = act[-3:]
        self.declared.update(ctl)
        exits = {L + 1, self.target(j)} | self.jmp_target(L + 1)
        if op == FORPREP:
            a, b, c = self.pop(3)
            body = self.sub(j + 1, L, exits)
            out.append(S("fornum", start, var=self.locvars[ctl[0]][0], a=a, b=b, c=c, body=body))
        else:
            t = self.pop()[0]
            body = self.sub(j + 1, L, exits)
            out.append(S("forin", start, k=self.locvars[ctl[1]][0], v=self.locvars[ctl[2]][0],
                         t=t, body=body))
        self.stack = self.view(L + 1)
        return L + 1

    def if_stmt(self, start, e, ctx, out):
        atoms = self.atoms_from(start, e)
        if not atoms:
            raise Fail("condition did not parse")
        for m in range(len(atoms), 0, -1):
            A = atoms[:m]
            T, F = A[-1].jpc + 1, A[-1].target
            if T <= F <= e:
                ne, threaded = F, False
            else:
                ne, threaded = self.resolve(F, T, e), True
                if ne is None:
                    continue
            cond = self.cond_expr(A, {T} | self.jmp_target(T), {F})
            if cond is not None:
                break
        else:
            raise Fail("condition shape")
        then_end, els, end = ne, None, ne
        if threaded and ne - 1 >= T and self.op(ne - 1) == JMP and self.target(ne - 1) == F:
            then_end, els = ne - 1, (ne, ne)           # empty else; both exits rethreaded
        elif not threaded and ne - 1 >= T and self.op(ne - 1) == JMP:
            tgt = self.target(ne - 1)
            if ctx and tgt in ctx:
                pass                                   # then-part ends with break
            elif T <= tgt <= ne - 1:
                pass                                   # then-part ends with a loop
            else:
                if ne <= tgt <= e:
                    end = tgt
                else:
                    end = self.resolve(tgt, ne, e)
                    if end is None:
                        raise Fail("else end")
                then_end = ne - 1
                els = (ne, end)
        then = self.sub(T, then_end, ctx)
        el = self.sub(els[0], els[1], ctx) if els else None
        out.append(S("if", start, cond=cond, then=then, els=el))
        self.stack = self.view(end)
        return end

    def loop(self, pc, q, e, ctx, out):
        if self.op(q) == JMP:
            exits = {q + 1} | self.jmp_target(q + 1)
            atoms = self.atoms_from(pc, q)
            cond, T = None, pc
            for m in range(len(atoms), 0, -1):
                A = atoms[:m]
                tm = A[-1].jpc + 1
                if A[-1].target not in exits:
                    continue
                c = self.cond_expr(A, {tm} | self.jmp_target(tm), exits)
                if c is not None:
                    cond, T = c, tm
                    break
            body = self.sub(T, q, exits)
            out.append(S("while", pc, cond=cond, body=body))
            self.stack = self.view(q + 1)
            return q + 1
        T = q + 1
        tset = {T} | self.jmp_target(T)
        found = {}

        def stop(s):
            atoms = []
            p = s
            while p <= q:
                a = self.parse_atom(p, q + 1)
                if a is None:
                    return False
                atoms.append(a)
                p = a.jpc + 1
            if p != q + 1:
                return False
            c = self.cond_expr(atoms, tset, {pc})
            if c is None:
                return False
            found["c"] = c
            return True
        body, _ = self.block(pc, q, tset, stop)
        if "c" not in found:
            raise Fail("repeat condition")
        out.append(S("repeat", pc, body=body, cond=found["c"]))
        self.stack = self.view(q + 1)
        return q + 1

    def run(self):
        try:
            self.body = self.sub(0, len(self.code), None)
        except Fail as ex:
            self.fail(str(ex))
            self.body = [S("comment", 0, text="could not decompile this function: " + str(ex))]
        except (IndexError, KeyError, TypeError, AttributeError) as ex:
            self.fail("internal: %s" % type(ex).__name__)
            self.body = [S("comment", 0, text="could not decompile this function")]
        return self


def decompile_tree(data):
    """Returns (main FuncDec with .body, list of failure reasons)."""
    failures = []
    return FuncDec(Chunk(data).main, [], failures).run(), failures


def decompile(data):
    """Returns (source text, list of failure reasons)."""
    fd, failures = decompile_tree(data)
    r = R()
    try:
        text = r.stmts(fd.body)
    except Fail as ex:
        failures.append("render: " + str(ex))
        text = ""
    if not text and not failures:
        text = "-- (no statements)\n"
    return text, failures


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("inp", nargs="?")
    ap.add_argument("out", nargs="?")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--bytecode", default="game_files/scripts")
    ap.add_argument("--out", dest="outdir", default="game_files/scripts_src")
    ap.add_argument("--reasons", action="store_true", help="tally failure reasons (no source)")
    a = ap.parse_args()
    sys.setrecursionlimit(20000)
    if not a.all:
        if not a.inp or not a.out:
            ap.error("give IN.luac OUT.lua, or --all")
        text, fails = decompile(open(a.inp, "rb").read())
        open(a.out, "w", encoding="latin-1").write(text)
        print("decompiled, %d gap(s)" % len(fails))
        return 0 if not fails else 1
    tally = {"clean": 0, "with gaps": 0, "unreadable": 0}
    reasons = {}
    for dp, _, fs in sorted(os.walk(a.bytecode)):
        for f in sorted(fs):
            if not f.endswith(".luac"):
                continue
            src = os.path.join(dp, f)
            rel = os.path.relpath(src, a.bytecode)
            dst = os.path.join(a.outdir, rel[:-5] + ".lua")
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            try:
                text, fails = decompile(open(src, "rb").read())
            except (Bad, RecursionError) as ex:
                tally["unreadable"] += 1
                reasons[type(ex).__name__] = reasons.get(type(ex).__name__, 0) + 1
                continue
            open(dst, "w", encoding="latin-1").write(text)
            tally["clean" if not fails else "with gaps"] += 1
            for x in set(fails):
                reasons[x] = reasons.get(x, 0) + 1
    print("scripts: %d" % sum(tally.values()))
    for k, v in tally.items():
        print("  %-11s %5d" % (k, v))
    if a.reasons and reasons:
        print("gap reasons (scripts): " + ", ".join(
            "%s %d" % kv for kv in sorted(reasons.items(), key=lambda kv: -kv[1])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
