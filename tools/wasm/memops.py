"""Rewrite the lifted code's guest memory accesses for the wasm build (issue 052).

The native runtime answers device registers with a page trap and an x86 decoder
(xbox_memory_layout.c, nv2a_mmio_hook.c, apu_mmio_hook.c). wasm has no page
protection, so every access the lifted code makes through the MEMn macros is
rewritten into a call that can see the address:

    MEM32(a) = v;     ->  ST_MEM32(a, v);
    ... MEM32(a) ...  ->  ... LD_MEM32(a) ...

for MEM8, MEM16, MEM32, SMEM8, SMEM16, SMEM32, SMEM64, MEMF and MEMD (the
macros of recomp_types.h). tools/wasm/xbox_wasm_memops.h defines LD_* / ST_*:
below 0xFD000000 they are the same load or store through the address fold; at
or above, they call the device dispatch with (address, value, size), which
decides as the native trap does.

Nothing else changes: the text between accesses is copied byte for byte.

Usage: memops.py IN OUT  (stdout: counts)
"""
import re
import sys

KINDS = ("SMEM64", "SMEM32", "SMEM16", "SMEM8", "MEM32", "MEM16", "MEM8", "MEMF", "MEMD")
TOKEN = re.compile(r"\b(S?MEM(?:8|16|32|64)|MEMF|MEMD)\s*\(")
DEFINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(S?MEM(?:8|16|32|64)|MEMF|MEMD)\(", re.M)

counts = {"load": 0, "store": 0}


def skip_literal(s, i):
    """i at a quote or comment start; return the index after it."""
    if s.startswith("//", i):
        j = s.find("\n", i)
        return len(s) if j < 0 else j
    if s.startswith("/*", i):
        j = s.find("*/", i + 2)
        if j < 0:
            raise SystemExit("unterminated comment")
        return j + 2
    q = s[i]
    j = i + 1
    while j < len(s) and s[j] != q:
        j += 2 if s[j] == "\\" else 1
    return j + 1


def match_close(s, i):
    """s[i] is '('; return the index of its matching ')'."""
    depth = 0
    j = i
    while j < len(s):
        c = s[j]
        if c in "\"'" or s.startswith("//", j) or s.startswith("/*", j):
            j = skip_literal(s, j)
            continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                return j
        j += 1
    raise SystemExit("unbalanced parentheses")


def value_end(s, i):
    """The end of an assigned value starting at i: ';' or ',' at depth 0, or a
    closing bracket that ends the enclosing expression."""
    depth = 0
    j = i
    while j < len(s):
        c = s[j]
        if c in "\"'" or s.startswith("//", j) or s.startswith("/*", j):
            j = skip_literal(s, j)
            continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                return j
            depth -= 1
        elif c in ";," and depth == 0:
            return j
        j += 1
    raise SystemExit("assignment without an end")


def transform(s):
    out = []
    i = 0
    n = len(s)
    while i < n:
        c = s[i]
        if c in "\"'" or s.startswith("//", i) or s.startswith("/*", i):
            j = skip_literal(s, i)
            out.append(s[i:j])
            i = j
            continue
        m = TOKEN.match(s, i)
        if m and (i == 0 or not (s[i - 1].isalnum() or s[i - 1] == "_")):
            kind = m.group(1)
            open_ = m.end() - 1
            close = match_close(s, open_)
            addr = transform(s[open_ + 1:close])
            k = close + 1
            while k < n and s[k] in " \t":
                k += 1
            if k < n and s[k] == "=" and (k + 1 >= n or s[k + 1] != "="):
                v0 = k + 1
                v1 = value_end(s, v0)
                val = transform(s[v0:v1])
                # keep the value's trailing whitespace outside the call
                stripped = val.rstrip()
                out.append(f"ST_{kind}({addr},{stripped})" + val[len(stripped):])
                counts["store"] += 1
                i = v1
            else:
                out.append(f"LD_{kind}({addr})")
                counts["load"] += 1
                i = close + 1
            continue
        out.append(c)
        i += 1
    return "".join(out)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    s = open(src, encoding="utf-8", errors="surrogateescape").read()
    # the macro definitions themselves (recomp_types.h) are left as they are
    parts = []
    last = 0
    for m in DEFINE.finditer(s):
        line_end = s.find("\n", m.start())
        parts.append(transform(s[last:m.start()]))
        parts.append(s[m.start():line_end])
        last = line_end
    parts.append(transform(s[last:]))
    open(dst, "w", encoding="utf-8", errors="surrogateescape").write("".join(parts))
    print(f"{src}: {counts['load']} loads, {counts['store']} stores")


if __name__ == "__main__":
    main()
