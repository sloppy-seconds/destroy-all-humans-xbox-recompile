#!/usr/bin/env python3
"""The one check a readable routine has to pass, for a batch of routines at once.

    .venv/bin/python tools/readable_check.py 0xF34D0 0x5BEB0          # fast: replay
    .venv/bin/python tools/readable_check.py --live 0xF34D0 0x5BEB0   # the gate

Fail-closed: it prints PASS or FAIL per routine with the first reason, and exits 0
only if every routine passed every step. An agent never decides "done" itself;
this script does.

Steps, in order (any failure stops that routine):
  1. scope    the working tree changes only files a readable routine may touch
  2. build    cmake --build, no new warning in src/readable/
  3. registry each VA has a row in src/readable/registry.c
  4. grade    tools/routine_grade.py --va: R1 (transliterated: registers, offsets or
              addresses in the readable function, logic in the glue) fails; R2
              (typed, some placeholder names) passes with its findings printed
              as a warning, for the naming pass; R3? and R3 pass
  5. replay   (default) DAH_READABLE=replay on the stored corpus
              (docs/routines/README.md "Capture and replay"): every captured call
              equal, and the negative control fires on every call. Seconds.
              No cases for a routine: run with --capture first (one game run).
  6. live     (--live) the gate, all routines in one batch:
              shadow --secs (default 300): calls > 0, mismatches = 0, skipped < 10%;
              break --secs (DAH_READABLE_BREAK, all at once): every call a mismatch
              (as long as shadow: a routine the route reaches late is not called
              in a short run, and 0 calls proves nothing);
              on --secs: the route finishes and the game is still running.
              No new Warning: lines in any of the three.

Options:
  --route NAME   tools/routes/NAME.txt (default farm_from_title)
  --store DIR    the replay corpus (default /var/tmp/dah-replay/<route>)
  --capture      record the corpus for these routines first (one run, --secs)
  --out DIR      where run logs go (default /var/tmp/dah-check)
  --no-build     skip step 2 (the binary is already current)
"""
import argparse
import os
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PY = os.path.join(ROOT, ".venv", "bin", "python")
BIN = os.path.join(ROOT, "build", "dah_recomp")

# What a readable-routine change may touch (relative to ROOT). Anything else in the
# working tree means the agent wandered: refuse, so a stray edit is never verified
# "as part of" a routine.
ALLOWED = (
    re.compile(r"^src/readable/"),
    re.compile(r"^CMakeLists\.txt$"),
    re.compile(r"^docs/routines/"),
    re.compile(r"^tools/routes/"),
)

BASE_ENV = {
    "RECOMP_HEADLESS": "1", "DAH_GPU_NOWIN": "1", "DAH_GPU_SDL3": "1", "DAH_GPU_DRAW": "1",
    "RECOMP_MISSING_FILES": "1", "DAH_INTRO": "0",
}


def say(tag, msg):
    print(f"[{tag}] {msg}", flush=True)


def va_list(args):
    out = []
    for a in args:
        for t in a.replace(",", " ").split():
            out.append(int(t, 16))
    return out


def check_scope():
    r = subprocess.run(["git", "status", "--porcelain"], cwd=ROOT, capture_output=True, text=True)
    bad = []
    for line in r.stdout.splitlines():
        path = line[3:].split(" -> ")[-1].strip('"')
        if path.startswith("third_party/") or not any(p.search(path) for p in ALLOWED):
            bad.append(path)
    return bad


def build():
    r = subprocess.run(["cmake", "--build", "build", "-j16"], cwd=ROOT, capture_output=True, text=True)
    text = r.stdout + r.stderr
    warns = [l for l in text.splitlines() if "src/readable/" in l and ("warning:" in l or "error:" in l)]
    return r.returncode, warns, text


def registry_rows():
    src = open(os.path.join(ROOT, "src/readable/registry.c")).read()
    rows = {}
    for m in re.finditer(r"\{\s*0x([0-9A-Fa-f]{8})u,\s*\"([^\"]+)\",\s*sub_\w+,\s*(\w+),\s*(RET_\w+),\s*(\w+)", src):
        rows[int(m.group(1), 16)] = (m.group(2), m.group(3), m.group(4), m.group(5))
    return rows


def glue_sets_eax(glue):
    """True when the glue function's body assigns g_eax."""
    import glob
    for f in glob.glob(os.path.join(ROOT, "src/readable/*.c")):
        src = open(f).read()
        m = re.search(r"\bvoid\s+" + re.escape(glue) + r"\s*\(void\)\s*\{", src)
        if not m:
            continue
        i, depth = m.end(), 1
        while depth and i < len(src):
            depth += {"{": 1, "}": -1}.get(src[i], 0)
            i += 1
        return bool(re.search(r"\bg_eax\s*[|&^+-]?=", src[m.end():i]))
    return False


def grade(va):
    r = subprocess.run([PY, "tools/routine_grade.py", "--va", f"0x{va:X}"], cwd=ROOT,
                       capture_output=True, text=True)
    text = (r.stdout + r.stderr).strip()
    m = re.search(r"grade (R1|R2|R3\?|R3)\b", text)
    return (m.group(1) if m else None), text


def grade_all(vas):
    """{va: grade(va)}. Each grade is a process of its own that only reads, so several run
    at once; an exception in one is raised here, not lost."""
    with ThreadPoolExecutor(max_workers=max(1, min(8, (os.cpu_count() or 2) // 2))) as pool:
        return dict(zip(vas, pool.map(grade, vas)))


def route_eval(route_txt):
    """A route's set-up: tools/routes/<route>.eval (the DAH_LUA_EVAL value: loop:file;...)
    beside <route>.txt, applied to every run of that route (capture, shadow, reference),
    so the corpus and the live gate see the same game. None when the route has none."""
    p = route_txt[:-4] + ".eval" if route_txt.endswith(".txt") else None
    if not p or not os.path.exists(p):
        return None
    spec = ";".join(l.strip() for l in open(p) if l.strip() and not l.startswith("#"))
    for part in spec.split(";"):
        path = part.split(":", 1)[1] if ":" in part else ""
        if not os.path.exists(path if os.path.isabs(path) else os.path.join(ROOT, path)):
            sys.exit(f"[FAIL] {p}: {path} does not exist (the route's set-up cannot run)")
    return spec


def env_for(extra):
    e = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY")}
    e.update(BASE_ENV)
    e.update(extra)
    if "DAH_ROUTE" in extra and "DAH_LUA_EVAL" not in extra:
        spec = route_eval(extra["DAH_ROUTE"])
        if spec:
            e["DAH_LUA_EVAL"] = spec
    return e


REAL_SAVES = os.path.expanduser("~/.local/share/SloppySeconds/DestroyAllHumans/saves")


def fresh_saves(path):
    """Every run starts from the same game: a fresh scratch copy of the player's saves
    (as tools/farm_run.sh does). A directory reused across runs carries the saves and
    caches earlier runs wrote, so each gate loaded a different game. The real folder is
    only read; the binary writes to whatever DAH_SAVE_DIR names, on every boot."""
    if os.path.realpath(path).startswith(os.path.realpath(REAL_SAVES)):
        sys.exit(f"[FAIL] DAH_SAVE_DIR {path} is the player's own save folder")
    if not os.path.isdir(REAL_SAVES):
        sys.exit(f"[FAIL] no saves at {REAL_SAVES}: the routes load a game")
    subprocess.run(["rm", "-rf", path], check=True)
    subprocess.run(["cp", "-r", "--sparse=always", REAL_SAVES, path], check=True)


def run_game(name, secs, extra, out):
    os.makedirs(out, exist_ok=True)
    if "DAH_SAVE_DIR" not in extra:
        sys.exit(f"[FAIL] run {name} has no DAH_SAVE_DIR (it would write the player's saves)")
    fresh_saves(extra["DAH_SAVE_DIR"])
    log = os.path.join(out, name + ".log")
    say("RUN", f"{name}: {secs} s -> {log}")
    with open(log, "w") as f:
        r = subprocess.run(["timeout", str(secs), BIN], cwd=ROOT, env=env_for(extra),
                           stdout=f, stderr=subprocess.STDOUT)
    return r.returncode, open(log, errors="replace").read()


def summaries(text):
    """Last [READABLE] summary/final line per VA: (calls, mismatches, skipped)."""
    out = {}
    for m in re.finditer(r"\[READABLE\] (?:summary|final)\s+\S+\s+0x([0-9A-F]{8}) calls=(\d+) "
                         r"mismatches=(\d+) mode=\S+ skipped=(\d+)", text):
        out[int(m.group(1), 16)] = (int(m.group(2)), int(m.group(3)), int(m.group(4)))
    return out


def warnings(text):
    return sorted(set(re.sub(r"0x[0-9A-Fa-f]+|\d+", "N", l.strip())
                      for l in text.splitlines() if "Warning:" in l))


def alive(code, text):
    finished = "(route finished)" in text
    crashes = len(re.findall(r"^\[CRASH\]", text, re.M))
    mmio = len(re.findall(r"^\[CRASH\] attributed to MMIO", text, re.M))
    hard = crashes - 2 * mmio          # each MMIO trap prints two [CRASH] lines
    return code == 124 and finished and hard <= 0, finished, hard


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("vas", nargs="+")
    ap.add_argument("--route", default="farm_from_title")
    ap.add_argument("--store")
    ap.add_argument("--capture", action="store_true")
    ap.add_argument("--live", action="store_true")
    ap.add_argument("--secs", type=int, default=300)
    ap.add_argument("--out", default="/var/tmp/dah-check")
    ap.add_argument("--no-build", action="store_true")
    a = ap.parse_args()
    vas = va_list(a.vas)
    store = a.store or f"/var/tmp/dah-replay/{a.route}"
    route = os.path.join(ROOT, "tools/routes", a.route + ".txt")
    failed = {}
    counts = {}

    def fail(va, why):
        if va not in failed:
            failed[va] = why

    # 1. scope
    bad = check_scope()
    if bad:
        say("FAIL", "the working tree changes files outside a readable routine's scope:")
        for p in bad:
            print("    " + p)
        say("FAIL", "commit or revert them first; this check verifies routines only")
        return 1

    # 2. build
    if not a.no_build:
        rc, warns, text = build()
        if rc != 0:
            say("FAIL", "build failed:")
            print("\n".join(l for l in text.splitlines() if "error" in l)[:4000])
            return 1
        if warns:
            say("FAIL", "the build warns in src/readable/ (fix every one):")
            print("\n".join(warns[:40]))
            return 1
        say("OK", "build clean")

    # 3. registry, 4. grade
    rows = registry_rows()
    grades = grade_all([va for va in dict.fromkeys(vas) if va in rows])
    for va in vas:
        if va not in rows:
            fail(va, "no row in src/readable/registry.c k_routines (step 7 of the procedure)")
            continue
        if rows[va][2] == "RET_VOID" and glue_sets_eax(rows[va][1]):
            fail(va, f"the row says RET_VOID but {rows[va][1]} sets g_eax: nothing compares that "
                     "eax. Make the row RET_INT so it is checked")
            continue
        g, text = grades[va]
        if g is None or g == "R1":
            fail(va, f"routine_grade.py says {g or 'nothing'}: R1 is transliterated, not readable:\n"
                     + "\n".join("      " + l for l in text.splitlines()))
        elif g == "R2":
            say("WARN", f"0x{va:08X} grade R2 (passes; the naming pass will need these):\n"
                + "\n".join("      " + l for l in text.splitlines()[3:]))
    todo = [va for va in vas if va not in failed]
    only = ",".join(f"0x{va:X}" for va in todo)

    if todo and a.capture:
        os.makedirs(store, exist_ok=True)
        code, text = run_game("capture", a.secs, {
            "DAH_ROUTE": route, "DAH_SAVE_DIR": os.path.join(a.out, "saves"),
            "DAH_READABLE": "capture", "DAH_READABLE_ONLY": only, "DAH_REPLAY_DIR": store,
        }, a.out)
        for w in [l for l in text.splitlines() if "Warning: [REPLAY]" in l]:
            say("WARN", w)

    # 5. replay
    if todo and not a.live:
        code, text = run_game("replay", 900, {
            "DAH_READABLE": "replay", "DAH_READABLE_ONLY": only, "DAH_REPLAY_DIR": store,
            "DAH_SAVE_DIR": os.path.join(a.out, "saves"),
        }, a.out)
        verdicts = {int(m.group(1), 16): m.group(0) for m in
                    re.finditer(r"\[REPLAY\] 0x([0-9A-F]{8}) .*VERDICT=(\S+)", text)}
        details = [l for l in text.splitlines() if l.startswith("[REPLAY]   ")]
        for va in todo:
            v = verdicts.get(va)
            if v:
                m = re.search(r"cases=(\d+) usable=(\d+)", v)
                counts[va] = f"{m.group(2)} of {m.group(1)} cases" if m else ""
            if not v:
                fail(va, f"no replay result (no cases in {store}? run with --capture)")
            elif not v.endswith("VERDICT=PASS"):
                why = v.split("VERDICT=")[1]
                hint = {
                    "NO-CASES": "the corpus has no calls of it: --capture (with a route that calls it)",
                    "FAIL": "the readable version differs from the lifted code (details above)",
                    "UNDECLARED": "the original changes memory outside the declared ranges (or a range declares "
                                  "the routine's own locals): the live check cannot see or restore it. Declare "
                                  "every write, a callee's included (replay.log has the address)",
                    "BLIND": "the negative control cannot fire: a void routine must declare a write range on every path",
                    "NOT-REPLAYABLE": "it reads state outside guest memory: verify it with --live instead",
                    "PASS-THIN": "under half the calls are replayable: verify it with --live instead",
                }.get(why, why)
                fail(va, f"replay {why}: {hint}\n      {v}")
        for l in details[:30]:
            print(l)

    # 6. live
    if todo and a.live:
        common = {"DAH_ROUTE": route, "DAH_READABLE_ONLY": only,
                  "DAH_SAVE_DIR": os.path.join(a.out, "saves")}
        code_s, text_s = run_game("shadow", a.secs, {**common, "DAH_READABLE": "shadow"}, a.out)
        code_b, text_b = run_game("break", a.secs, {**common, "DAH_READABLE": "shadow",
                                                "DAH_READABLE_BREAK": only}, a.out)
        code_o, text_o = run_game("on", a.secs, {**common, "DAH_READABLE": "on"}, a.out)
        code_r, text_r = run_game("reference", min(a.secs, 120), {"DAH_ROUTE": route,
                                  "DAH_SAVE_DIR": os.path.join(a.out, "saves")}, a.out) \
            if not os.path.exists(os.path.join(a.out, f"reference-{a.route}.warnings")) else (0, None)
        ref_path = os.path.join(a.out, f"reference-{a.route}.warnings")
        if text_r is not None:
            open(ref_path, "w").write("\n".join(warnings(text_r)))
        ref = set(open(ref_path).read().splitlines())
        s, b = summaries(text_s), summaries(text_b)
        # every MISMATCH line counts, whatever the last summary said: a summary prints
        # at most every 30 s, so one taken before a routine's last calls undercounts
        reported = {}
        for m in re.finditer(r"\[READABLE\] MISMATCH .*?\(0x([0-9A-F]{8})\)", text_s):
            reported[int(m.group(1), 16)] = reported.get(int(m.group(1), 16), 0) + 1
        if not re.search(r"\[READABLE\] final ", text_s):
            for va in todo:
                fail(va, "shadow: no final summary (the run ended without SIGTERM's report): "
                         "the counts may be stale")
        for va in todo:
            calls, mism, skipped = s.get(va, (0, 0, 0))
            mism = max(mism, reported.get(va, 0))
            if calls == 0:
                fail(va, f"shadow: 0 calls in {a.secs} s on {a.route}: the route does not reach it")
            elif mism:
                fail(va, f"shadow: {mism} mismatches in {calls} calls (see {a.out}/shadow.log)")
            elif skipped * 10 > calls + skipped:
                fail(va, f"shadow: {skipped} of {calls + skipped} calls skipped (writes() returned -1 or "
                         "nesting too deep): most calls were never compared")
            counts[va] = f"{calls} calls, 0 mismatches, {skipped} skipped"
            bc, bm, _ = b.get(va, (0, 0, 0))
            if va not in failed and bc == 0:
                fail(va, f"negative control: the break run never called it in {a.secs} s (shadow did): "
                         "rerun; nothing is proven either way")
            elif va not in failed and bm != bc:
                fail(va, f"negative control: {bm} of {bc} broken calls caught; every one must be "
                         "(the comparison is not looking at this routine's result)")
        ok_on, fin, hard = alive(code_o, text_o)
        if not ok_on:
            for va in todo:
                fail(va, f"on: the game with these routines in charge did not stay alive "
                         f"(route finished: {fin}, crashes: {hard}, exit {code_o}); bisect the batch")
        for name, t in (("shadow", text_s), ("break", text_b), ("on", text_o)):
            new = [w for w in warnings(t) if w not in ref]
            if new:
                for va in todo:
                    fail(va, f"{name}: Warning: lines the reference run does not print:\n"
                             + "\n".join("      " + w for w in new[:10]))

    for va in vas:
        name = rows.get(va, ("?",))[0]
        if va in failed:
            say("FAIL", f"0x{va:08X} {name}: {failed[va]}")
        else:
            how = f"live, {a.route}, {a.secs} s" if a.live else f"replay of {store}"
            say("PASS", f"0x{va:08X} {name} ({how}): {counts.get(va, '')}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
