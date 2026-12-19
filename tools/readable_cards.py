#!/usr/bin/env python3
"""Task cards for readable C: which routine an agent takes next, sorted by difficulty.

    .venv/bin/python tools/readable_cards.py --coverage /var/tmp/dah-cov-fft/coverage.tsv \
        --route farm_from_title [--write] [--vas easy,medium --max 256]

Built on tools/routine_plan.py's analysis (tiers, flags, callers) and its Starter-picks
filter (game .text only, no Ghidra library name, not already in the manifest), plus:

  - the route must call it (coverage > 0): a routine the route never reaches cannot be
    captured, replayed or shadow-verified;
  - the library bands docs/routines/README.md "What to skip" names are left out
    (CRT and Havok around 0x00137000-0x00150000 except the game's Lua glue
    0x00139270-0x001394B0, Lua's core 0x00190000-0x0019FFFF, the XDK helper 0x000B40B4).

Classes:
  easy    T1, or T2 whose every callee is already verified readable; no x87, no SSE,
          no port I/O, no indirect call. For a cheaper agent.
  medium  T1/T2 with x87 or SSE (rounding rules), or T2 with a callee not yet readable.
  hard    the rest (T3/T4, indirect calls, hardware): a stronger model.

--write puts the cards in docs/routines/cards.md. --vas prints the VAs of the named
classes (most callers first) for DAH_CAPTURE_VAS, at most --max.
"""
import argparse
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import routine_plan as RP  # noqa: E402
import routine_status as RS  # noqa: E402

ROOT = RP.ROOT
SSE = re.compile(r"\bg_xmm\d|\bSSE_|\bg_mxcsr")
# routine_plan.py counts RECOMP_ABI_CALL sites only; a tail jump is a call it misses,
# so a "leaf" can still run other code
TAIL = re.compile(r"\bsub_([0-9A-F]{8})\(\); return; /\* tail jmp")
SKIP = [(0x00137000, 0x00139270), (0x001394B0, 0x00150000), (0x00190000, 0x001A0000),
        # the XDK's startup and crypto library: Ghidra names XcSHAUpdate (0x000B1710),
        # mainXapiStartup, cinit, XAutoPowerDownResetTimer, XcHMAC (0x000B6D9A), and the
        # timeout helper 0x000B40B4. Unnamed routines between them are the same library;
        # capturing one at boot stalled start-up long enough for the title to exit.
        (0x000B1000, 0x000B7000)]


REACH_DEPTH = 4   # 3 missed three of hard batch 3's seven give-ups; 5+ finds almost none more

# Routines whose writes nothing bounds, found by agents giving up on their callers.
# The call graph cannot see why (a guarded indirect call lifted as direct arms, a heap,
# rdtsc, a CRT error path), so they are named here, with the reason.
KNOWN_UNBOUNDED = {
    0x0006B6F0: "allocator through a vtable call (lifted as guarded arms)",
    0x000DA4D0: "first-fit heap allocator: splits and merges anywhere in the heap",
    0x000D83E0: "rdtsc: not replayable",
    0x0013B5B4: "CRT pow: FPU control word, matherr and error-handler globals",
}
FUNC = re.compile(r"^void sub_([0-9A-F]{8})\(void\)$")
# every call site carries its target in a comment, named routines (D3D...) included
CALL = re.compile(r"/\* (?:call|tail jmp) 0x([0-9A-F]{8})")


def call_graph():
    """From the generated C: each routine's callees (calls and tail jumps) and the
    set that dispatches indirectly (an indirect call or an indirect tail jump)."""
    calls, indirect, cur = {}, set(), None
    for name in sorted(os.listdir(RS.GEN)):
        if not name.endswith(".c"):
            continue
        with open(os.path.join(RS.GEN, name), encoding="utf-8", errors="replace") as f:
            for line in f:
                m = FUNC.match(line)
                if m:
                    cur = int(m.group(1), 16)
                    calls[cur] = set()
                    continue
                if cur is None:
                    continue
                if "RECOMP_ITAIL(" in line or "/* indirect call */" in line:
                    indirect.add(cur)
                for c in CALL.findall(line):
                    calls[cur].add(int(c, 16))
                if line.startswith("}"):
                    cur = None
    return calls, indirect


LUA_LO, LUA_HI = 0x190AC0, 0x19E4C0


def reaches(va, calls, targets, depth=REACH_DEPTH):
    """The first routine in `targets` reached from va's callees within `depth` calls."""
    seen, frontier = {va}, [va]
    for _ in range(depth):
        nxt = []
        for v in frontier:
            for c in calls.get(v, ()):
                if c in seen:
                    continue
                if c in targets:
                    return c
                seen.add(c)
                nxt.append(c)
        frontier = nxt
    return None


def body_of(r):
    path = os.path.join(RS.GEN, r["file"])
    out, on = [], False
    with open(path, encoding="utf-8", errors="replace") as f:
        for ln, line in enumerate(f, 1):
            if ln == r["line"]:
                on = True
            if on:
                out.append(line)
                if line.startswith("}"):
                    break
    return "".join(out)


def classify(rows, man, cov):
    secs = RS.xbe_sections(os.path.join(ROOT, "game_files", "default.xbe"))
    ghidra = {int(k, 16) for k in
              json.load(open(os.path.join(ROOT, "analysis", "ghidra_names_xbe.json")))}
    verified = {va for va, e in man.items() if e.get("state") == "verified"}
    names = json.load(open(os.path.join(ROOT, "analysis", "ghidra_names_xbe.json")))
    d3d = {int(k, 16) for k, v in names.items() if v.startswith(("D3D", "D3DDevice"))}
    graph, indirect = call_graph()
    lua_core = {v for v in set(graph) | {c for cs in graph.values() for c in cs} if LUA_LO <= v <= LUA_HI}
    cards = {"easy": [], "medium": [], "hard": []}
    for va, r in rows.items():
        if RS.section_of(va, secs) != ".text" or va in man or va in ghidra:
            continue
        if any(lo <= va < hi for lo, hi in SKIP):
            continue
        if not cov.get(va):
            continue
        if "line" not in r:
            continue
        r["route_calls"] = cov[va]
        body = body_of(r)
        r["sse"] = bool(SSE.search(body))
        # routine_plan.py counts "indirect call" sites; an indirect tail jump (a vtable
        # forwarder, `jmp [eax+N]`) writes whatever the handler writes, just the same
        itails = body.count("RECOMP_ITAIL(")
        if itails:
            r["icalls"] = r["icalls"] + itails
        tails = sorted({int(x, 16) for x in TAIL.findall(body)} - set(r["calls"]) - {va})
        if tails:
            r["calls"] = r["calls"] + tails
            if r["tier"] == "T1":           # not a leaf after all
                r["tier"] = "T2" if all(not rows.get(c, {"calls": [1]})["calls"] for c in tails) else "T3"
        flags = []
        # a callee that dispatches through a vtable, or pushes to the D3D push-buffer
        # (whose MakeSpace path moves the write pointer), writes what nothing bounds
        via = reaches(va, graph, indirect)
        if via:
            flags.append("reaches indirect calls (via 0x%X)" % via)
        lib = reaches(va, graph, d3d)
        if lib:
            flags.append("reaches D3D (%s)" % names.get("0x%08X" % lib, hex(lib)))
        # the Lua 4.0 core (docs/lua-api.md: its 290 functions sit in 0x190AC0-0x19E4C0)
        # grows its stack and tables through luaM_realloc: unbounded heap writes
        lua = va if LUA_LO <= va <= LUA_HI else reaches(va, graph, lua_core)
        if lua:
            flags.append("reaches Lua core (0x%X)" % lua)
        known = va if va in KNOWN_UNBOUNDED else reaches(va, graph, set(KNOWN_UNBOUNDED))
        if known:
            flags.append("reaches unbounded 0x%X (%s)" % (known, KNOWN_UNBOUNDED[known]))
        unbounded = bool(via or lib or lua or known)
        if r["x87"]: flags.append("x87")
        if r["sse"]: flags.append("sse")
        if r["hw"]: flags.append("hw")
        if r["icalls"]: flags.append("indirect calls" + (" (tail jump: vtable)" if itails else ""))
        unported = [c for c in r["calls"] if c not in verified]
        if r["calls"]:
            flags.append("callees: " + ", ".join(
                "0x%X%s%s" % (c, " tail" if c in tails else "", "" if c in verified else " (not readable)")
                for c in r["calls"]))
        r["flags"] = flags
        simple = not (r["x87"] or r["sse"] or r["hw"] or r["icalls"])
        if r["tier"] in ("T1", "T2") and simple and not unported and not unbounded:
            cards["easy"].append(r)
        elif r["tier"] in ("T1", "T2") and not r["hw"] and not r["icalls"] and not unbounded:
            cards["medium"].append(r)
        else:
            cards["hard"].append(r)
    for k in cards:
        cards[k].sort(key=lambda r: (-r["callers"], r["insns"], r["va"]))
    return cards


def write_md(cards, route, cov_path):
    lines = [
        "# Task cards: which routine next",
        "",
        "<!-- generated by tools/readable_cards.py --write; do not edit by hand -->",
        "",
        f"Routines the `{route}` route calls (coverage `{os.path.basename(cov_path)}`), not yet in",
        "the manifest, game code only, sorted by difficulty and then by how many places call",
        "them. Take the first one nobody has claimed in your class. The skill:",
        "`.agents/skills/readable-c/SKILL.md`; the check: `tools/readable_check.py`.",
        "",
        "- **easy**: T1, or T2 whose callees are all verified readable; integer only, no",
        "  indirect call. For a cheaper agent.",
        "- **medium**: x87 or SSE (rounding: trap 2 of the skill), or a callee not yet readable",
        "  (call it through `guest_call`).",
        "- **hard**: T3/T4, indirect calls or hardware access. A stronger model.",
        "",
        "| class | count |", "|---|---:|",
    ]
    for k in ("easy", "medium", "hard"):
        lines.append(f"| {k} | {len(cards[k])} |")
    for k in ("easy", "medium", "hard"):
        lines += ["", f"## {k}", "",
                  "| VA | tier | insns | callers | route calls | flags | lifted C |",
                  "|---|---|---:|---:|---:|---|---|"]
        for r in cards[k][:200]:
            lines.append("| 0x%08X | %s | %d | %d | %d | %s | [%s:%d](../../src/recomp/gen/%s#L%d) |" % (
                r["va"], r["tier"], r["insns"], r["callers"], r["route_calls"],
                "; ".join(r["flags"]), r["file"], r["line"], r["file"], r["line"]))
        if len(cards[k]) > 200:
            lines.append(f"| ... | {len(cards[k]) - 200} more not shown | | | | | |")
            lines.append("")
            lines.append(f"**{len(cards[k]) - 200} {k} cards are not in this table.** List them all: "
                         f"`readable_cards.py --coverage ... --route ... --vas {k} --max 9999`.")
    path = os.path.join(ROOT, "docs", "routines", "cards.md")
    open(path, "w").write("\n".join(lines) + "\n")
    return path


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--coverage", required=True)
    ap.add_argument("--route", required=True)
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--vas")
    ap.add_argument("--max", type=int, default=256)
    a = ap.parse_args()
    rows = RP.analyse()
    man = {int(e["va"], 16): e for e in RP.load_manifest()["routines"]}
    cov = RP.load_coverage([a.coverage])
    cards = classify(rows, man, cov)
    if a.vas:
        out = []
        for k in a.vas.split(","):
            out += [r["va"] for r in cards[k]]
        print(",".join("0x%X" % v for v in out[:a.max]))
        return
    for k in ("easy", "medium", "hard"):
        print(f"{k}: {len(cards[k])}")
        for r in cards[k][:8]:
            print("   0x%08X %s %3d insns %3d callers %8d calls  %s" % (
                r["va"], r["tier"], r["insns"], r["callers"], r["route_calls"], "; ".join(r["flags"])))
    if a.write:
        print("wrote", write_md(cards, a.route, a.coverage))


if __name__ == "__main__":
    main()
