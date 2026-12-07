#!/usr/bin/env python3
"""Move readable routines out of leaves.c into a subsystem file.

    .venv/bin/python -I tools/readable_move.py --to lists --header types/lists.h \\
        --title "Linked lists and free-list pools" NAME [NAME ...]

NAME is a routine's registry name. Each routine's chunk -- from its header
comment (`/* 0xVA...`) up to the next one -- moves to src/readable/<to>.c,
its glue and write functions renamed from leaves_ to <to>_ (registry.c and
manifest.json follow). Then both files are compiled with -fsyntax-only until
they build: a type, define or static helper one file needs and the other
defines moves into the shared header (static functions become static
inline). Nothing is written to the tree unless both compile; then CMakeLists
gains the file. Behaviour cannot change: it is a text move, and the shadow
run that follows checks that.
"""
import argparse
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RD = os.path.join(ROOT, "src", "readable")

HEADER_RE = re.compile(r'^/\* (0x[0-9A-F]{8}|-{10,} batch \d+ \*/)', re.M)


def compile_flags():
    nin = open(os.path.join(ROOT, "build", "build.ninja")).read()
    m = re.search(r'src/readable/leaves\.c\.o:.*?\n((?:  .*\n)+)', nin)
    vals = dict(re.findall(r'  (\w+) = (.*)', m.group(1)))
    return (vals["DEFINES"] + " " + vals["FLAGS"] + " " + vals["INCLUDES"]).split()


END_RE = re.compile(r'^(?:void \w+_glue_\w+|int \w+_writes_\w+)\(.*?(?:\{[^\n]*\}\n|^\}\n)', re.M | re.S)


def chunks(text):
    """[(start, end)] of every routine chunk, and the preamble end. A chunk
    starts just after the previous routine's last glue or write function, so
    the types and helpers written above a routine's header comment go with
    it, not with the routine before."""
    ends = [m.end() for m in END_RE.finditer(text)]
    starts = []
    for m in HEADER_RE.finditer(text):
        prev = [e for e in ends if e <= m.start()]
        s = prev[-1] if prev else m.start()
        if starts and s <= starts[-1]:
            s = m.start()
        starts.append(s)
    out = []
    for i, s in enumerate(starts):
        e = starts[i + 1] if i + 1 < len(starts) else len(text)
        out.append((s, e))
    return starts[0], out


def try_compile(path, flags):
    p = subprocess.run(["gcc", "-fsyntax-only", "-Wall", "-Wno-unused-function"] + flags + [path],
                       capture_output=True, text=True)
    return p.returncode == 0, p.stderr


MISSING_RES = [
    re.compile(r"‘(\w+)’ undeclared"),
    re.compile(r"unknown type name ‘(\w+)’"),
    re.compile(r"implicit declaration of function ‘(\w+)’"),
    re.compile(r"storage size of .* isn’t known"),
    re.compile(r"invalid use of undefined type ‘struct (\w+)’"),
    re.compile(r"expected .* before ‘(\w+)’"),
]


def missing_names(err):
    names = []
    for rx in MISSING_RES:
        for m in rx.finditer(err):
            if m.groups() and m.group(1) not in names:
                names.append(m.group(1))
    return names


def find_definition(text, name):
    """(start, end) of the top-level definition of name: a typedef, a #define,
    a static function, or a static const table."""
    pats = [
        r'^typedef (?:struct|union|enum) \{[^\n]*\} %s;[^\n]*\n' % name,
        r'^typedef enum \{[^}]*\} %s;\n' % name,
        r'^typedef struct \{[^{}]*?(?:\{[^{}]*\}[^{}]*?)*\} %s;\n(?:_Static_assert\([^\n]*\n)*' % name,
        r'^typedef [^\n;{]*\b%s\b[^\n]*;\n' % name,
        r'^typedef union \{.*?^\} %s;\n(?:_Static_assert\([^\n]*\n)*' % name,
        r'^#define %s\b[^\n]*\n' % name,
        r'^enum \{[^}]*\b%s\b[^}]*\};\n' % name,
        r'^static (?:inline )?[^\n;=]*\b%s\([^;{]*\)\s*\{.*?^\}\n' % name,
        r'^static (?:inline )?[^\n;=]*\b%s\([^;{]*\)\s*\{[^\n]*\}\n' % name,
        r'^static const [^\n=]*\b%s\b[^;]*;\n' % name,
    ]
    # a multi-line typedef of any nesting: from `} NAME;` back to its typedef
    end = re.search(r'^\} %s;[^\n]*\n(?:_Static_assert\([^\n]*\n)*' % name, text, re.M)
    if end:
        depth, i = 0, end.start()
        while i >= 0:
            c = text[i]
            if c == '}':
                depth += 1
            elif c == '{':
                depth -= 1
                if depth == 0:
                    ls = text.rfind("\n", 0, i) + 1
                    if text.startswith("typedef", ls):
                        pats = [re.escape(text[ls:end.end()])]
                    break
            i -= 1
    for p in pats:
        m = re.search(p, text, re.M | re.S)
        if m:
            s = m.start()
            # take the comment block directly above
            before = text[:s]
            cm = re.search(r'(/\*(?:(?!\*/).)*\*/\n)$', before, re.S)
            if cm and not HEADER_RE.match(cm.group(1)):
                s = cm.start()
            return s, m.end()
    return None


def rename_glue(text, frm, to, names):
    for n in names:
        text = re.sub(r'\b%s_glue_%s\b' % (frm, n), '%s_glue_%s' % (to, n), text)
    return text


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--to", required=True)
    ap.add_argument("--header", required=True, help="relative to src/readable")
    ap.add_argument("--title", required=True)
    ap.add_argument("--src", default=RD, help="readable dir to work on (a copy, for a dry run)")
    ap.add_argument("--write", action="store_true")
    ap.add_argument("names", nargs="+")
    a = ap.parse_args()
    rd = a.src
    flags = compile_flags()
    leaves = open(os.path.join(rd, "leaves.c")).read()
    registry = open(os.path.join(rd, "registry.c")).read()

    # registry: name -> glue and writes
    glue_of, writes_of = {}, {}
    for m in re.finditer(r'\{ (0x[0-9A-F]{8})u, "(\w+)", sub_\w+, (\w+), \w+, (\w+) \}', registry):
        glue_of[m.group(2)] = m.group(3)
        writes_of[m.group(2)] = m.group(4)
    pre_end, chs = chunks(leaves)
    take = []
    for n in a.names:
        g = glue_of.get(n)
        if not g or not g.startswith("leaves_glue_"):
            sys.exit("not a leaves.c routine: %s" % n)
        hit = [c for c in chs if re.search(r'^void %s\(void\)' % g, leaves[c[0]:c[1]], re.M)]
        if not hit:
            sys.exit("chunk not found for %s" % n)
        if hit[0] not in take:
            take.append(hit[0])
    take.sort()
    moved = "".join(leaves[s:e] for s, e in take)
    rest = leaves
    for s, e in reversed(take):
        rest = rest[:s] + rest[e:]

    # everything the moved chunks define as glue / writes gets the new prefix
    glue_names = re.findall(r'^void leaves_glue_(\w+)\(void\)', moved, re.M)
    writes_names = re.findall(r'^int leaves_writes_(\w+)\(', moved, re.M)
    # a writes function still used by a routine that stays must stay shared:
    # leave it in leaves.c if a remaining registry row (not moving) uses it
    staying_rows = [n for n in glue_of if n not in a.names]
    shared_writes = [w for w in writes_names
                     if any(writes_of[r] == "leaves_writes_" + w for r in staying_rows)]

    preamble = leaves[:pre_end]
    includes = "".join(l + "\n" for l in preamble.split("\n") if l.startswith("#include"))
    hdr_guard = "DAH_READABLE_" + re.sub(r'\W', '_', a.header.upper())
    header = ("/*\n * %s: types and helpers shared by the routines in %s.c and the ones\n"
              " * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field\n"
              " * has an offsetof assert.\n */\n#ifndef %s\n#define %s\n\n%s\n" %
              (a.title, a.to, hdr_guard, hdr_guard,
               includes.replace('"readable.h"', '"../readable.h"').replace('"types/', '"')))
    hdr_path = os.path.join(rd, a.header)
    if os.path.exists(hdr_path):
        header = open(hdr_path).read().rsplit("#endif", 1)[0]
    new_c = ("/*\n * %s.\n *\n * Readable versions of retail routines, shadow-verified against the lifted\n"
             " * code (see docs/readable-c-plan.md). Each routine: a readable function on\n"
             " * typed structs, a glue that moves arguments and register residue, and the\n"
             " * list of guest memory it may write.\n */\n%s#include \"%s\"\n\n" %
             (a.title, includes, a.header))
    tgt_path = os.path.join(rd, a.to + ".c")
    if os.path.exists(tgt_path):
        new_c = open(tgt_path).read().rstrip("\n") + "\n\n"
    new_c += moved
    if '#include "%s"' % a.header not in rest:
        rest = rest.replace(includes, includes + '#include "%s"\n' % a.header, 1)

    lp, cp, hp = (os.path.join(rd, "leaves.c"), tgt_path, hdr_path)
    tmp = {lp: rest, cp: new_c, hp: header + "#endif\n"}
    saved = {p: open(p).read() if os.path.exists(p) else None for p in tmp}

    def flush():
        for p, s in tmp.items():
            open(p, "w").write(s)

    def body(p):
        return tmp[p] if p != hp else tmp[hp].rsplit("#endif", 1)[0]

    ok = False
    try:
        for it in range(200):
            flush()
            ok1, e1 = try_compile(lp, flags)
            ok2, e2 = try_compile(cp, flags)
            if ok1 and ok2:
                ok = True
                break
            progress = False
            for (okx, err, need_in, other) in ((ok1, e1, lp, cp), (ok2, e2, cp, lp)):
                if okx:
                    continue
                for name in missing_names(err):
                    d = find_definition(tmp[other], name)
                    if not d and hp in err:
                        # the header needs it: it may be in the file that includes it
                        d = find_definition(tmp[need_in], name)
                        if d:
                            other = need_in
                    if not d:
                        continue
                    s, e = d
                    text = tmp[other][s:e]
                    tmp[other] = tmp[other][:s] + tmp[other][e:]
                    # its layout asserts, wherever they are
                    ar = re.compile(r'^_Static_assert\((?:offsetof|sizeof)\(%s\b[^\n]*\n' % name, re.M)
                    asserts = [m.group(0) for m in ar.finditer(tmp[other]) if m.group(0) not in text]
                    for x in asserts:
                        tmp[other] = tmp[other].replace(x, "", 1)
                    text += "".join(asserts)
                    text = re.sub(r'^static (?!inline|const)', 'static inline ', text, flags=re.M)
                    h = body(hp)
                    lm = re.search(re.escape(hp) + r':(\d+):\d+: error: [^\n]*‘%s’' % name, err)
                    if lm:
                        # the header uses it: insert above the paragraph of the first use
                        hl = h.split("\n")
                        k = int(lm.group(1)) - 1
                        while k > 0 and hl[k - 1].strip() != "":
                            k -= 1
                        tmp[hp] = "\n".join(hl[:k]) + "\n" + text + "\n" + "\n".join(hl[k:]) + "\n#endif\n"
                    else:
                        tmp[hp] = h + text + "\n#endif\n"
                    progress = True
                    break
            if not progress:
                print("stuck; compiler says:\n" + (e1 if not ok1 else e2)[:3000])
                break
    finally:
        if not ok or not a.write:
            for p, s in saved.items():
                if s is None:
                    if os.path.exists(p):
                        os.remove(p)
                else:
                    open(p, "w").write(s)
    if not ok:
        return 1
    if not a.write:
        print("dry run: both compile; %d chunks, %d glues, header %d lines" %
              (len(take), len(glue_names), tmp[hp].count("\n")))
        return 0
    # rename glues (and writes not shared) in all three files and the registry
    ren_w = [w for w in writes_names if w not in shared_writes]
    for p in (lp, cp, hp):
        s = open(p).read()
        s = rename_glue(s, "leaves", a.to, glue_names)
        for w in ren_w:
            s = re.sub(r'\bleaves_writes_%s\b' % w, '%s_writes_%s' % (a.to, w), s)
        open(p, "w").write(s)
    # a writes function now in the new file but still named for leaves.c and
    # used by a staying routine: needs a declaration -- registry.c has them all
    reg = registry
    reg = rename_glue(reg, "leaves", a.to, glue_names)
    for w in ren_w:
        reg = re.sub(r'\bleaves_writes_%s\b' % w, '%s_writes_%s' % (a.to, w), reg)
    open(os.path.join(rd, "registry.c"), "w").write(reg)
    man_p = os.path.join(rd, "manifest.json")
    man = open(man_p).read()
    for n in a.names:
        man = re.sub(r'(\{"va": "0x[0-9A-F]{8}", "name": "%s", "file": ")src/readable/leaves\.c"' % n,
                     r'\1src/readable/%s.c"' % a.to, man)
    open(man_p, "w").write(man)
    cm_p = os.path.join(ROOT, "CMakeLists.txt")
    cm = open(cm_p).read()
    line = "    src/readable/%s.c\n" % a.to
    if line not in cm and os.path.samefile(rd, RD):
        cm = cm.replace("    src/readable/leaves.c\n", line + "    src/readable/leaves.c\n", 1)
        open(cm_p, "w").write(cm)
    print("moved %d chunks (%d glues) to %s.c; header %s" % (len(take), len(glue_names), a.to, a.header))
    return 0


if __name__ == "__main__":
    sys.exit(main())
