#!/usr/bin/env python3
"""Generate the per-routine work checklist (docs/routines/) and keep the manifest.

    .venv/bin/python -I tools/routine_plan.py [--coverage RUN/coverage.tsv ...]
    .venv/bin/python -I tools/routine_plan.py claim 0x000D54A0 --owner NAME
    .venv/bin/python -I tools/routine_plan.py record RUN/log --route farm_from_title --window 400

Default: regenerate docs/routines/README.md and one checklist file per address
range from the generated code (src/recomp/gen/), the XBE section table, Ghidra
names (analysis/), src/readable/manifest.json (claims and results) and, if given,
DAH_COVERAGE files (which routines a route actually calls).

`claim` adds a manifest entry with state "claimed" (then regenerate and commit
both, so others see it). `record` reads "[READABLE] summary|final" lines from a
DAH_READABLE=shadow run log and stores the evidence (calls, mismatches, route,
window, date) in the manifest: 0 mismatches and >0 calls -> "verified".

Everything written here is committed, so it uses addresses, sizes, Ghidra names
and our own names only -- never names from the 2004 dev build (docs/routines/
README.md, "Names"). The local status page (tools/routine_status.py) is where
those appear.
"""
import argparse
import datetime
import json
import os
import re
import sys
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import routine_status as RS  # noqa: E402  (same directory)

ROOT = RS.ROOT
OUTDIR = os.path.join(ROOT, "docs", "routines")
MANIFEST = os.path.join(ROOT, "src", "readable", "manifest.json")

CALL = re.compile(r"RECOMP_ABI_CALL\(0x([0-9A-F]{8})u")
ICALL = re.compile(r"/\* indirect call \*/")
X87 = re.compile(r"\bfp_(?:push|pop|st|top)\b|g_fp_stack|FP_PC\(")
HW = re.compile(r"xbox_(?:PortIn|PortOut|Cpuid|ReadTimeStampCounter)\(")

LIBRARY_SECTIONS = {"D3D", "XGRPH", "DSOUND", "XPP", "XMV"}  # plus BINK*

TIERS = {
    "T1": "starter: leaf (calls nothing), <= 40 instructions, no indirect calls",
    "T2": "easy: <= 120 instructions, no indirect calls, every callee is a leaf",
    "T3": "medium: <= 400 instructions",
    "T4": "hard: > 400 instructions",
}


def analyse():
    """Every lifted routine with its body facts."""
    rows = {}
    for fn in sorted(os.listdir(RS.GEN)):
        if not (fn.startswith("recomp_") and fn.endswith(".c")) or fn == "recomp_dispatch.c":
            continue
        cur, body = None, []
        with open(os.path.join(RS.GEN, fn), encoding="utf-8", errors="replace") as f:
            for ln, line in enumerate(f, 1):
                m = RS.HDR.match(line)
                if m:
                    cur = {"va": int(m.group(1), 16), "bytes": int(m.group(3)),
                           "insns": int(m.group(4)), "cc": "", "frame": "", "cat": "",
                           "file": fn}
                    continue
                if cur is not None and "sym" not in cur:
                    m = RS.CC.match(line)
                    if m:
                        cur["cc"] = m.group(1)
                    elif line.startswith(" * Frame:"):
                        cur["frame"] = line.split(":", 1)[1].strip()
                    else:
                        m = RS.CAT.match(line)
                        if m:
                            cur["cat"] = m.group(1)
                        else:
                            m = RS.FN.match(line)
                            if m:
                                cur["sym"], cur["line"] = m.group(1), ln
                                body = []
                    continue
                if cur is not None:
                    if line.startswith("}"):
                        text = "".join(body)
                        cur["calls"] = sorted({int(x, 16) for x in CALL.findall(text)} - {cur["va"]})
                        cur["icalls"] = len(ICALL.findall(text))
                        cur["x87"] = bool(X87.search(text))
                        cur["hw"] = bool(HW.search(text))
                        rows[cur["va"]] = cur
                        cur = None
                    else:
                        body.append(line)
    callers = defaultdict(int)
    for r in rows.values():
        for c in r["calls"]:
            callers[c] += 1
    for va, r in rows.items():
        r["callers"] = callers.get(va, 0)
    # depth: 0 for a leaf, else 1 + deepest callee (cycles cut)
    depth, onstack = {}, set()

    def d(va):
        if va in depth:
            return depth[va]
        if va in onstack or va not in rows:
            return 0
        onstack.add(va)
        v = 0 if not rows[va]["calls"] else 1 + max(d(c) for c in rows[va]["calls"])
        onstack.discard(va)
        depth[va] = v
        return v

    sys.setrecursionlimit(100000)
    for va in rows:
        rows[va]["depth"] = d(va)
    for r in rows.values():
        leaf = not r["calls"] and not r["icalls"]
        r["leaf"] = leaf
        if leaf and r["insns"] <= 40:
            r["tier"] = "T1"
        elif (r["insns"] <= 120 and not r["icalls"]
              and all(rows.get(c, {"calls": [1]})["calls"] == [] and not rows.get(c, {}).get("icalls")
                      for c in r["calls"])):
            r["tier"] = "T2"
        elif r["insns"] <= 400:
            r["tier"] = "T3"
        else:
            r["tier"] = "T4"
    return rows


def load_manifest():
    return json.load(open(MANIFEST))


def save_manifest(m):
    m["routines"].sort(key=lambda r: int(r["va"], 16))
    with open(MANIFEST, "w") as f:
        f.write("{\n")
        f.write('  "_comment": %s,\n' % json.dumps(m["_comment"]))
        f.write('  "routines": [\n')
        f.write(",\n".join("    " + json.dumps(r, ensure_ascii=False) for r in m["routines"]))
        f.write("\n  ]\n}\n")


def chunk_of(va, sec):
    """Which checklist file a routine goes in."""
    if sec == ".text":
        lo = va & ~0xFFFF
        return "text-%06X" % lo, ".text 0x%06X-0x%06X" % (lo, lo + 0xFFFF)
    if sec.startswith("BINK"):
        return "lib-bink", "Bink sections (" + sec + " ...)"
    if sec in LIBRARY_SECTIONS:
        return "lib-" + sec.lower(), sec + " section"
    return "sec-" + re.sub(r"[^a-z0-9]+", "", sec.lower()), sec + " section"


def state_of(entry):
    if not entry:
        return "todo"
    return entry.get("state", "written")


MARK = {"todo": "[ ]", "claimed": "[ ]", "written": "[ ]", "verified": "[x]", "mismatch": "[ ]"}


def fmt_line(r, sec, gname, entry, cov):
    st = state_of(entry)
    flags = []
    flags.append("leaf" if r["leaf"] else "depth %d" % r["depth"])
    if r["icalls"]:
        flags.append("indirect calls")
    if r["x87"]:
        flags.append("x87")
    if r["hw"]:
        flags.append("hw")
    hit = ""
    if cov is not None:
        n = cov.get(r["va"], 0)
        hit = " · route calls %s" % ("{:,}".format(n) if n else "**none**")
    cc = r["cc"].replace("returns ", "→ ").replace(" params", "p")
    name = " `%s`" % gname if gname else ""
    status = ""
    if entry:
        who = entry.get("owner", "")
        status = " — **%s**%s" % (st, (" by " + who) if who and st == "claimed" else "")
        if entry.get("name"):
            status += " as `%s`" % entry["name"]
        v = entry.get("verified")
        if v:
            status += " (%s calls, %s s, %s)" % ("{:,}".format(v["calls"]), v["window_s"], v["route"])
        if entry.get("grade"):
            status += " · grade **%s**" % entry["grade"]
    return ("- %s **0x%08X**%s · %s · %d B / %d insns · %s · %s · callers %d%s · [gen](../../src/recomp/gen/%s#L%d)%s"
            % (MARK[st], r["va"], name, r["tier"], r["bytes"], r["insns"], cc, ", ".join(flags),
               r["callers"], hit, r["file"], r["line"], status))


def load_coverage(paths):
    if not paths:
        return None
    cov = defaultdict(int)
    for p in paths:
        for line in open(p):
            parts = line.split()
            if len(parts) == 2:
                cov[int(parts[0], 16)] += int(parts[1])
    return cov


def cmd_generate(a):
    rows = analyse()
    secs = RS.xbe_sections(os.path.join(ROOT, "game_files", "default.xbe"))
    ghidra = {int(k, 16): v for k, v in
              json.load(open(os.path.join(ROOT, "analysis", "ghidra_names_xbe.json"))).items()}
    man = {int(e["va"], 16): e for e in load_manifest()["routines"]}
    cov = load_coverage(a.coverage)

    files = defaultdict(list)
    titles = {}
    for va in sorted(rows):
        r = rows[va]
        sec = RS.section_of(va, secs)
        key, title = chunk_of(va, sec)
        titles[key] = title
        files[key].append((r, sec))

    os.makedirs(OUTDIR, exist_ok=True)
    for old in os.listdir(OUTDIR):
        if old.endswith(".md") and (old.startswith(("text-", "lib-", "sec-"))):
            os.remove(os.path.join(OUTDIR, old))

    summary = []
    tier_tot = defaultdict(int)
    state_tot = defaultdict(int)
    for key in sorted(files, key=lambda k: (not k.startswith("text"), k)):
        items = files[key]
        lib = key.startswith("lib-")
        tiers = defaultdict(int)
        states = defaultdict(int)
        hit = 0
        lines = []
        for r, sec in items:
            e = man.get(r["va"])
            tiers[r["tier"]] += 1
            states[state_of(e)] += 1
            if not lib:
                tier_tot[r["tier"]] += 1
            state_tot[state_of(e)] += 1
            if cov is not None and cov.get(r["va"]):
                hit += 1
            lines.append(fmt_line(r, sec, ghidra.get(r["va"]), e, cov))
        head = ["# %s — %d routines" % (titles[key], len(items)), "",
                "Generated by `tools/routine_plan.py`; do not edit by hand -- claim with "
                "`tools/routine_plan.py claim`, record results with `... record`, then regenerate. "
                "How to work a routine: [README](README.md).", ""]
        if lib:
            head += ["**Deferred:** library code linked into the title (see README, "
                     "\"What to skip\"). Listed for completeness.", ""]
        head += ["Tiers: " + ", ".join("%s %d" % (t, tiers[t]) for t in sorted(tiers)) +
                 " · verified %d · claimed %d" % (states["verified"], states["claimed"]) +
                 (" · called by the coverage route: %d" % hit if cov is not None else ""), ""]
        open(os.path.join(OUTDIR, key + ".md"), "w").write("\n".join(head + lines) + "\n")
        summary.append((key, titles[key], len(items), tiers, states, hit, lib))

    write_readme(rows, summary, tier_tot, state_tot, cov, ghidra, man, secs, a.coverage)
    print("wrote %s: %d routines in %d files%s" % (
        os.path.relpath(OUTDIR, ROOT), len(rows), len(summary),
        "" if cov is None else "; %d routines called by the coverage run(s)" % len(cov)))


def write_readme(rows, summary, tier_tot, state_tot, cov, ghidra, man, secs, cov_paths):
    tpl = open(os.path.join(OUTDIR, "README.template.md")).read()
    table = ["| file | range | routines | T1 | T2 | T3 | T4 | verified |" +
             (" route-called |" if cov is not None else ""),
             "|---|---|---:|---:|---:|---:|---:|---:|" + ("---:|" if cov is not None else "")]
    for key, title, n, tiers, states, hit, lib in summary:
        table.append("| [%s](%s.md)%s | %s | %d | %d | %d | %d | %d | %d |%s" % (
            key, key, " (deferred)" if lib else "", title, n, tiers["T1"], tiers["T2"],
            tiers["T3"], tiers["T4"], states["verified"],
            (" %d |" % hit) if cov is not None else ""))
    # starter picks: game-side T1/T2 routines the route calls, most callers first
    picks = []
    for va, r in rows.items():
        sec = RS.section_of(va, secs)
        if sec != ".text" or r["tier"] not in ("T1", "T2") or va in man:
            continue
        if va in ghidra:            # Ghidra names here are library/CRT routines
            continue
        if cov is not None and not cov.get(va):
            continue
        picks.append(r)
    picks.sort(key=lambda r: (-r["callers"], r["tier"], r["insns"]))
    pick_lines = ["| VA | tier | insns | callers | route calls | generated |",
                  "|---|---|---:|---:|---:|---|"]
    for r in picks[:40]:
        pick_lines.append("| 0x%08X | %s | %d | %d | %s | [%s:%d](../../src/recomp/gen/%s#L%d) |" % (
            r["va"], r["tier"], r["insns"], r["callers"],
            "{:,}".format(cov.get(r["va"], 0)) if cov is not None else "?",
            r["file"], r["line"], r["file"], r["line"]))
    total = len(rows)
    grades = defaultdict(int)
    for e in man.values():
        if e.get("grade"):
            grades[e["grade"]] += 1
    gradenote = (" (readability: %s, from `tools/routine_grade.py --write`)"
                 % ", ".join("%s %d" % (g, grades[g]) for g in ("R1", "R2", "R3?", "R3") if grades[g])
                 if grades else "")
    counts = ("%d routines lifted · readable C: %d verified%s, %d written, %d claimed · "
              "game-side tiers (.text and other non-library sections): %s"
              % (total, state_tot["verified"], gradenote, state_tot["written"], state_tot["claimed"],
                 ", ".join("%s %d" % (t, tier_tot[t]) for t in sorted(tier_tot))))
    covnote = ("Coverage from: " + ", ".join("`%s`" % os.path.relpath(p, ROOT) if p.startswith(ROOT)
                                             else "`%s`" % p for p in cov_paths)
               if cov is not None else "No coverage file given: 'route calls' columns are absent.")
    out = (tpl.replace("{{COUNTS}}", counts)
              .replace("{{DATE}}", datetime.date.today().isoformat())
              .replace("{{FILES}}", "\n".join(table))
              .replace("{{PICKS}}", "\n".join(pick_lines))
              .replace("{{COVERAGE}}", covnote)
              .replace("{{TIERS}}", "\n".join("- **%s** -- %s" % (k, v) for k, v in TIERS.items())))
    open(os.path.join(OUTDIR, "README.md"), "w").write(out)


def cmd_claim(a):
    m = load_manifest()
    va = int(a.va, 16)
    for e in m["routines"]:
        if int(e["va"], 16) == va:
            sys.exit("0x%08X is already in the manifest (state %s, owner %s)"
                     % (va, e.get("state"), e.get("owner", "?")))
    m["routines"].append({"va": "0x%08X" % va, "state": "claimed", "owner": a.owner,
                          "claimed": datetime.date.today().isoformat()})
    save_manifest(m)
    print("claimed 0x%08X for %s; now fill in name/file/convention/summary as you go,"
          " regenerate (tools/routine_plan.py) and commit both" % (va, a.owner))


def cmd_record(a):
    last = {}
    for line in open(a.log, encoding="utf-8", errors="replace"):
        mm = RS.SUMMARY.search(line)
        if mm:
            last[int(mm.group(2), 16)] = (int(mm.group(3)), int(mm.group(4)))
    m = load_manifest()
    for e in m["routines"]:
        va = int(e["va"], 16)
        if va not in last:
            continue
        calls, mism = last[va]
        e["verified" if mism == 0 and calls else "mismatch_run"] = {
            "calls": calls, "mismatches": mism, "route": a.route, "window_s": a.window,
            "date": datetime.date.today().isoformat()}
        if mism:
            e["state"] = "mismatch"
        elif calls:
            e["state"] = "verified"
        print("0x%08X %-20s calls=%d mismatches=%d -> %s"
              % (va, e.get("name", ""), calls, mism, e.get("state")))
    save_manifest(m)


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd")
    c = sub.add_parser("claim")
    c.add_argument("va")
    c.add_argument("--owner", required=True)
    r = sub.add_parser("record")
    r.add_argument("log")
    r.add_argument("--route", required=True)
    r.add_argument("--window", type=int, required=True, help="seconds the run covered")
    ap.add_argument("--coverage", action="append", default=[])
    a = ap.parse_args()
    if a.cmd == "claim":
        cmd_claim(a)
    elif a.cmd == "record":
        cmd_record(a)
    else:
        cmd_generate(a)


if __name__ == "__main__":
    main()
