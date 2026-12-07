#!/usr/bin/env python3
"""Grade every readable routine against the readability standard.

The standard and the grades are in docs/routines/README.md ("The readability
standard"):

    R1  transliterated: behaviour proven, but the game logic still touches
        registers or raw offsets, or lives in the glue
    R2  typed: structs and fields, registers confined to the glue, but something
        a reviewer would still send back (a placeholder name, comments in
        instruction terms, float bit patterns, a long function, leaves.c)
    R3  finished: nothing the checks can find, AND a person has reviewed it
        (`review` below). The checks cannot judge whether a name or a comment
        is good, only whether it is obviously not; R3 needs the person.

How a routine is found: each row of k_routines in src/readable/registry.c names
its glue function. The glue's direct calls to functions defined in src/readable/
(other than glue, `_writes` and the helpers in readable.h / x87.c) are the
routine's *readable functions*, followed transitively through static helpers.
A glue that calls none has its logic inline: that is R1 by definition.

Checks (on the readable functions, comments stripped, unless stated):
  R1  logic_in_glue   no readable function, and the glue does game work (reads
                      guest memory, branches, loops, calls out, computes on a
                      register); one that only returns a constant, `this` or an
                      argument is calling convention and passes
  R1  registers       g_eax / g_ecx / ... / g_fp_* used
  R1  offsets         GUEST(...)/GUEST_U32(...) of an address with a numeric
                      offset or index (base + 0x0C, p + 4u * i)
  R2  name            the routine's name has an address or offset in it
                      (construct_23a35c, child_10_set_2c, global_..., field_...)
  R2  machine_words   the comment above a readable function speaks in
                      registers or instructions (eax, al, fnstsw, jp, ret 4 ...)
  R2  float_bits      a round float written as its bit pattern (0x3F800000)
  R2  long            a readable function over 40 lines
  R2  leaves_c        the routine is in leaves.c (being emptied by subsystem)

Usage:
  tools/routine_grade.py                 summary by file and grade
  tools/routine_grade.py --list R1       every routine at that grade, with why
  tools/routine_grade.py --va 0x00165160 one routine in detail (offending lines)
  tools/routine_grade.py --write         store "grade" and "grade_why" in the manifest
  tools/routine_grade.py review 0xVA --by <who>
                                         record a person's R3 review (refused
                                         unless the checks find nothing)
  tools/routine_grade.py --check         exit 1 if a reviewed routine now fails a
                                         check (a regression), for use before commit
"""
import argparse
import datetime
import json
import os
import re
import sys
from collections import Counter, defaultdict

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "src", "readable")
MANIFEST = os.path.join(SRC, "manifest.json")

# Infrastructure, not game logic: calls to these do not make a function a
# readable function of the routine.
INFRA_FILES = ("readable.h", "x87.c")

ROW_RE = re.compile(r'\{\s*0x([0-9A-Fa-f]+)u?,\s*"([^"]+)",\s*(sub_\w+),\s*(\w+),\s*(RET_\w+),\s*(\w+)\s*\}')
REG_RE = re.compile(r'\bg_(eax|ecx|edx|esp|ebx|esi|edi|ebp|eflags|seh_ebp|fp_\w+)\b')
# A round float written as bits: 1.0f = 0x3F800000, 100.0f = 0x42C80000. The low
# 16 bits must be zero, which keeps hashed ids (0x3F2A91C7) out.
FLOAT_BITS_RE = re.compile(r'\b0x(3[89A-Fa-f]|4[0-7]|[Bb][89A-Fa-f]|[Cc][0-7])[0-9A-Fa-f]{2}0000u?\b')
MACHINE_RE = re.compile(
    r'\b(eax|ecx|edx|ebx|esi|edi|ebp|esp|al|ah|ax|cl|dl|st0|ST0|ST\(0\)|fnstsw|fstp|fld|fild|'
    r'fcomp?|fucomp?|jp|jnp|jnz|jz|jne|je|ja|jb|jae|jbe|jg|jl|sete|setne|cmp|mov|movss|movaps|'
    r'lea|ret\s+\d+|ret)\b')
NUM_RE = re.compile(r'\b(0x[0-9A-Fa-f]+|\d+)[uUlL]*\b')
CALL_RE = re.compile(r'\b([A-Za-z_]\w*)\s*\(')
KEYWORDS = {"if", "for", "while", "switch", "return", "sizeof", "do", "else", "case",
            "GUEST", "GUEST_U32", "offsetof", "_Static_assert", "defined"}
LONG_LINES = 40


# ---------------------------------------------------------------- C scanning

def scan_functions(path):
    """Top-level function definitions in a C file.

    Returns {name: dict(file, start_line, body, comment, lines)}: body is the
    text between the braces with comments removed, comment the block or line
    comments immediately above the definition (blank lines allowed between).
    A deliberately small scanner: it knows comments, strings, preprocessor lines
    and brace depth, which is all this code base's style needs.
    """
    src = open(path).read()
    out = {}
    i, n, depth = 0, len(src), 0
    line = 1
    seg_start = 0            # start of the current top-level text segment
    last_comment = None      # (end_offset, text) of the latest top-level comment
    bol = True
    body_start = None
    header = None
    code_chars = []          # comment-free text of the current body
    while i < n:
        c = src[i]
        if bol and depth == 0 and c == '#':          # preprocessor line (with continuations)
            while i < n and not (src[i] == '\n' and src[i - 1] != '\\'):
                i += 1
            seg_start = i
            continue
        if src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            if depth == 0:
                last_comment = (j, src[i:j])
            line += src.count("\n", i, j)
            if depth > 0:
                code_chars.append(" ")
            i = j
            continue
        if src.startswith("//", i):
            j = src.find("\n", i)
            j = n if j < 0 else j
            if depth == 0:
                last_comment = (j, src[i:j])
            i = j
            continue
        if c in "\"'":
            j = i + 1
            while j < n and src[j] != c:
                j += 2 if src[j] == '\\' else 1
            if depth > 0:
                code_chars.append(src[i:j + 1])
            i = j + 1
            continue
        if c == '{':
            if depth == 0:
                head = re.sub(r'/\*.*?\*/|//[^\n]*', ' ', src[seg_start:i], flags=re.S)
                head = re.sub(r'(?m)^\s*#.*$', '', head)
                m = re.search(r'([A-Za-z_]\w*)\s*\(([^;{}]*)\)\s*$', head)
                if m and not re.search(r'=\s*$', head) and m.group(1) not in KEYWORDS:
                    # the latest comment is this function's if only the header
                    # (and preprocessor lines) stand between them
                    comment = ""
                    if last_comment:
                        gap = re.sub(r'(?m)^\s*#.*$', '', src[last_comment[0]:i])
                        if not re.search(r'[;{}]', gap):
                            comment = last_comment[1]
                    header = (m.group(1), line, comment, head)
                    body_start = i + 1
                    code_chars = []
                else:
                    header = None
            depth += 1
            if depth > 1:
                code_chars.append(c)
            i += 1
            continue
        if c == '}':
            depth -= 1
            if depth == 0:
                if header:
                    name, l0, comment, head = header
                    out[name] = {"file": os.path.basename(path), "start_line": l0,
                                 "body": "".join(code_chars), "comment": comment,
                                 "lines": line - l0 + 1, "static": "static" in head.split("(")[0]}
                header = None
                seg_start = i + 1
            else:
                code_chars.append(c)
            i += 1
            continue
        if c == ';' and depth == 0:
            seg_start = i + 1
        if depth > 0:
            code_chars.append(c)
        if c == '\n':
            line += 1
            bol = True
        elif not c.isspace():
            bol = False
        i += 1
    return out


def load_functions():
    funcs, infra = {}, set()
    names = sorted(os.listdir(SRC))
    types_dir = os.path.join(SRC, "types")
    if os.path.isdir(types_dir):         # shared types and their helpers: game logic
        names += [os.path.join("types", n) for n in sorted(os.listdir(types_dir))]
    for fn in names:
        if not fn.endswith((".c", ".h")):
            continue
        f = scan_functions(os.path.join(SRC, fn))
        if fn in INFRA_FILES:
            infra.update(f)
            continue
        for k, v in f.items():
            funcs.setdefault(k, v)
    return funcs, infra


def load_registry():
    src = open(os.path.join(SRC, "registry.c")).read()
    start = src.find("k_routines[]")
    rows = []
    for m in ROW_RE.finditer(src, start):
        rows.append({"va": int(m.group(1), 16), "name": m.group(2), "lifted": m.group(3),
                     "glue": m.group(4), "ret": m.group(5), "writes": m.group(6)})
    return rows


# ---------------------------------------------------------------- checks

def guest_args(body):
    """The address argument of every GUEST(type, addr) / GUEST_U32(addr)."""
    res = []
    for m in re.finditer(r'\b(GUEST_U32|GUEST)\s*\(', body):
        j, depth = m.end(), 1
        while j < len(body) and depth:
            depth += {"(": 1, ")": -1}.get(body[j], 0)
            j += 1
        args = body[m.end():j - 1]
        if m.group(1) == "GUEST":
            # split off the type at the first top-level comma
            d = 0
            for k, ch in enumerate(args):
                d += {"(": 1, ")": -1}.get(ch, 0)
                if ch == "," and d == 0:
                    args = args[k + 1:]
                    break
        res.append(args.strip())
    return res


def has_offset(addr):
    """base + 0x0C, p + 4u * i, x - 4: arithmetic with a numeric literal."""
    return bool(re.search(r'[+\-]\s*(\(?\s*)?(0x[0-9A-Fa-f]+|\d+)[uU]?\b', addr) or
                re.search(r'(0x[0-9A-Fa-f]+|\d+)[uU]?\s*\*|\*\s*(0x[0-9A-Fa-f]+|\d+)', addr))


def placeholder_name(name):
    why = []
    for tok in name.split("_"):
        if tok in ("global", "field", "unknown", "sub", "nothing"):
            why.append(tok)
        elif re.fullmatch(r'[0-9a-f]+', tok) and re.search(r'\d', tok):
            why.append(tok)
    return why


def glue_has_logic(body):
    """Does a glue with no readable function do more than the calling
    convention? Returning a constant, `this` or an argument, and popping, is
    convention; reading guest memory, branching, looping, calling out or
    computing on a register is game logic that belongs in a function."""
    if re.search(r'\b(GUEST_U32|GUEST|guest_call|guest_call_float)\s*\(|\b(if|for|while|switch)\b|\?', body):
        return True
    return bool(re.search(r'\bg_\w+\s*[-+*/&|^<>]|[-+*/&|^]\s*g_\w+', body))


def readable_functions(glue, funcs, infra):
    """Functions the glue reaches that are game logic, transitively."""
    seen, visited, todo = [], {glue}, [glue]
    while todo:
        f = todo.pop()
        body = funcs.get(f, {}).get("body", "")
        for m in CALL_RE.finditer(body):
            c = m.group(1)
            if c in KEYWORDS or c in infra or c not in funcs or c in visited:
                continue
            visited.add(c)
            if "_glue_" in c or "_writes" in c or re.fullmatch(r'sub_[0-9A-Fa-f]{8}', c):
                continue
            if c.startswith("glue_"):          # a shared glue helper: look through it
                todo.append(c)
                continue
            seen.append(c)
            todo.append(c)
    return seen


def grade_routine(row, funcs, infra):
    glue = funcs.get(row["glue"])
    findings = []     # (code, grade_cap, detail)
    if glue is None:
        return {"grade": "R1", "why": ["glue_not_found"], "findings": [("glue_not_found", 1, row["glue"])],
                "file": "?", "core": []}
    core = readable_functions(row["glue"], funcs, infra)
    if not core:
        core_bodies = [(row["glue"], glue)]
        if glue_has_logic(glue["body"]):
            findings.append(("logic_in_glue", 1, row["glue"]))
    else:
        core_bodies = [(c, funcs[c]) for c in core]

    for cname, f in core_bodies:
        in_glue = cname == row["glue"]
        regs = sorted(set(REG_RE.findall(f["body"])))
        if regs and not in_glue:
            findings.append(("registers", 1, "%s: g_%s" % (cname, ", g_".join(regs))))
        offs = [a for a in guest_args(f["body"]) if has_offset(a)]
        if offs:
            findings.append(("offsets", 1, "%s: %d, e.g. %s" % (cname, len(offs), offs[0])))
        fb = sorted(set(m.group(0) for m in FLOAT_BITS_RE.finditer(f["body"])))
        if fb:
            findings.append(("float_bits", 2, "%s: %s" % (cname, ", ".join(fb[:4]))))
        mw = sorted(set(m.group(0) for m in MACHINE_RE.finditer(f["comment"])))
        if mw:
            findings.append(("machine_words", 2, "%s: %s" % (cname, ", ".join(mw[:6]))))
        if f["lines"] > LONG_LINES and not in_glue:
            findings.append(("long", 2, "%s: %d lines" % (cname, f["lines"])))

    ph = placeholder_name(row["name"])
    if ph:
        findings.append(("name", 2, "%s (%s)" % (row["name"], ", ".join(ph))))
    if glue["file"] == "leaves.c":
        findings.append(("leaves_c", 2, "leaves.c"))

    cap = min([g for _, g, _ in findings], default=3)
    why = sorted(set(code for code, g, _ in findings if g == cap)) if cap < 3 else []
    return {"grade": "R%d" % cap, "why": why, "findings": findings, "file": glue["file"],
            "core": core}


def grade_all():
    funcs, infra = load_functions()
    res = {}
    for row in load_registry():
        g = grade_routine(row, funcs, infra)
        g["row"] = row
        res[row["va"]] = g
    return res


# ---------------------------------------------------------------- manifest

def load_manifest():
    return json.load(open(MANIFEST))


def save_manifest(m):
    # same format as tools/routine_plan.py writes
    m["routines"].sort(key=lambda r: int(r["va"], 16))
    with open(MANIFEST, "w") as f:
        f.write("{\n")
        f.write('  "_comment": %s,\n' % json.dumps(m["_comment"]))
        f.write('  "routines": [\n')
        f.write(",\n".join("    " + json.dumps(r, ensure_ascii=False) for r in m["routines"]))
        f.write("\n  ]\n}\n")


def final_grade(auto, entry):
    """R3 only with a review on record; the checks alone stop at 'R3?'."""
    if auto["grade"] != "R3":
        return auto["grade"]
    rev = (entry or {}).get("review")
    return "R3" if rev else "R3?"


# ---------------------------------------------------------------- commands

def cmd_summary(res, man):
    by_file = defaultdict(Counter)
    tot = Counter()
    reasons = Counter()
    for va, g in res.items():
        fg = final_grade(g, man.get(va))
        by_file[g["file"]][fg] += 1
        tot[fg] += 1
        for code, _, _ in g["findings"]:
            reasons[code] += 1
    cols = ["R1", "R2", "R3?", "R3"]
    print("%-16s %6s %6s %6s %6s %6s" % ("file", *cols, "total"))
    for f in sorted(by_file, key=lambda f: -sum(by_file[f].values())):
        c = by_file[f]
        print("%-16s %6d %6d %6d %6d %6d" % (f, *(c[k] for k in cols), sum(c.values())))
    print("%-16s %6d %6d %6d %6d %6d" % ("all", *(tot[k] for k in cols), sum(tot.values())))
    print("\nR3? = passes every check, awaiting a person's review (`review 0xVA --by <who>`).")
    print("\nfindings (a routine can have several):")
    for code, k in reasons.most_common():
        print("  %-14s %4d" % (code, k))


def cmd_list(res, man, grade):
    for va in sorted(res):
        g = res[va]
        fg = final_grade(g, man.get(va))
        if fg != grade:
            continue
        print("0x%08X  %-36s %-14s %s" % (va, g["row"]["name"], g["file"], " ".join(g["why"])))


def cmd_va(res, man, va):
    g = res.get(va)
    if not g:
        sys.exit("0x%08X is not in the registry" % va)
    print("0x%08X  %s  (%s)  grade %s" % (va, g["row"]["name"], g["file"], final_grade(g, man.get(va))))
    print("  glue:      %s" % g["row"]["glue"])
    print("  readable:  %s" % (", ".join(g["core"]) or "(none: logic in the glue)"))
    for code, cap, detail in g["findings"]:
        print("  R%d %-14s %s" % (cap, code, detail))
    if not g["findings"]:
        print("  no findings")
    rev = (man.get(va) or {}).get("review")
    if rev:
        print("  reviewed:  %s, %s" % (rev.get("by"), rev.get("date")))


def cmd_write(res):
    m = load_manifest()
    n = 0
    for e in m["routines"]:
        g = res.get(int(e["va"], 16))
        if not g:
            continue
        fg = final_grade(g, e)
        if e.get("grade") != fg or e.get("grade_why") != g["why"]:
            n += 1
        e["grade"] = fg
        e["grade_why"] = g["why"]
    save_manifest(m)
    print("manifest: grades stored (%d changed)" % n)


def cmd_review(res, va, by):
    g = res.get(va)
    if not g:
        sys.exit("0x%08X is not in the registry" % va)
    if g["grade"] != "R3":
        sys.exit("0x%08X does not pass the checks yet (%s: %s); fix those first"
                 % (va, g["grade"], ", ".join(g["why"])))
    m = load_manifest()
    for e in m["routines"]:
        if int(e["va"], 16) == va:
            e["review"] = {"by": by, "date": datetime.date.today().isoformat()}
            e["grade"] = "R3"
            e["grade_why"] = []
            break
    else:
        sys.exit("0x%08X has no manifest entry" % va)
    save_manifest(m)
    print("0x%08X %s: reviewed R3 by %s" % (va, g["row"]["name"], by))


def cmd_check(res, man):
    bad = [(va, g) for va, g in res.items()
           if (man.get(va) or {}).get("review") and g["grade"] != "R3"]
    for va, g in bad:
        print("REGRESSION 0x%08X %s: reviewed R3, now %s (%s)"
              % (va, g["row"]["name"], g["grade"], ", ".join(g["why"])))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--list", metavar="GRADE", help="R1, R2, R3? or R3")
    ap.add_argument("--va", help="one routine in detail")
    ap.add_argument("--write", action="store_true", help="store grades in the manifest")
    ap.add_argument("--check", action="store_true", help="fail on a reviewed routine that regressed")
    sub = ap.add_subparsers(dest="cmd")
    rv = sub.add_parser("review", help="record a person's R3 review")
    rv.add_argument("va")
    rv.add_argument("--by", required=True)
    a = ap.parse_args()

    res = grade_all()
    man = {int(e["va"], 16): e for e in load_manifest()["routines"]}
    if a.cmd == "review":
        return cmd_review(res, int(a.va, 16), a.by)
    if a.check:
        sys.exit(cmd_check(res, man))
    if a.va:
        return cmd_va(res, man, int(a.va, 16))
    if a.list:
        return cmd_list(res, man, a.list)
    cmd_summary(res, man)
    if a.write:
        cmd_write(res)


if __name__ == "__main__":
    main()
