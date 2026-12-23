"""tools/readable_sweep.py: re-check verified routines in bulk, shadow only.

A verified routine can stop matching after its verification: its code edited in
another routine's commit (quat_interp, 2026-12-20), or a save state its gate never
loaded. This runs them again, many to a run.

Shadow-only runs of CHUNK routines at a time on one route, each from a fresh copy
of the player's saves, 300 s, ended by SIGTERM (which now prints a final summary).
Per routine: final calls/mismatches, plus every MISMATCH line. Usage:
  tools/readable_sweep.py ROUTE[@tools/routes/X.eval] OUTDIR VA [VA ...]
  (ROUTE@X.eval runs ROUTE with route X's set-up)
"""
import os, re, subprocess, sys, json

ROOT = "/var/home/paul/Projects/agents/dah/my_xbox_game"
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.argv, args = [sys.argv[0]], sys.argv[1:]
import readable_check as R  # noqa: E402  (fresh_saves, route_eval, BASE_ENV)

route, out, vas = args[0], args[1], args[2:]
eval_override = None
if "@" in route:                       # route@tools/routes/x.eval: another route's set-up
    route, eval_override = route.split("@", 1)
CHUNK, SECS = 120, 300
os.makedirs(out, exist_ok=True)
route_txt = os.path.join(ROOT, "tools", "routes", route + ".txt")
results = {}
for c in range(0, len(vas), CHUNK):
    part = vas[c:c + CHUNK]
    tag = f"{route}{'-' + os.path.basename(eval_override) if eval_override else ''}-{c // CHUNK}"
    saves = os.path.join(out, tag + ".saves")
    R.fresh_saves(saves)
    env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY")}
    env.update(R.BASE_ENV)
    env.update({"DAH_ROUTE": route_txt, "DAH_SAVE_DIR": saves, "DAH_READABLE": "shadow",
                "DAH_READABLE_ONLY": ",".join(part)})
    ev = R.route_eval(eval_override[:-5] + ".txt") if eval_override else R.route_eval(route_txt)
    if ev:
        env["DAH_LUA_EVAL"] = ev
    log = os.path.join(out, tag + ".log")
    with open(log, "w") as f:
        subprocess.run(["timeout", str(SECS), os.path.join(ROOT, "build", "dah_recomp")],
                       cwd=ROOT, env=env, stdout=f, stderr=subprocess.STDOUT)
    text = open(log, errors="replace").read()
    fin = {int(m.group(1), 16): (int(m.group(2)), int(m.group(3)), int(m.group(4)))
           for m in re.finditer(r"\[READABLE\] final\s+\S+\s+0x([0-9A-F]{8}) calls=(\d+) "
                                r"mismatches=(\d+) mode=\S+ skipped=(\d+)", text)}
    lines = {}
    for m in re.finditer(r"\[READABLE\] MISMATCH .*?\(0x([0-9A-F]{8})\)", text):
        lines[int(m.group(1), 16)] = lines.get(int(m.group(1), 16), 0) + 1
    finished = "route finished" in text
    print(f"[CHUNK] {tag}: {len(part)} routines, final={'yes' if fin else 'NO'}, "
          f"route finished={finished}", flush=True)
    for va in part:
        v = int(va, 16)
        calls, mism, skipped = fin.get(v, (0, 0, 0))
        mism = max(mism, lines.get(v, 0))
        results[va] = {"calls": calls, "mismatches": mism, "skipped": skipped, "final": bool(fin)}
        if mism or not fin:
            print(f"[BAD] {va}: calls={calls} mismatches={mism} skipped={skipped} final={bool(fin)}",
                  flush=True)
    subprocess.run(["rm", "-rf", saves])
json.dump(results, open(os.path.join(out, tag + ".json"), "w"), indent=0)
bad = [va for va, r in results.items() if r["mismatches"]]
zero = [va for va, r in results.items() if r["calls"] == 0]
print(f"[DONE] {route}: {len(results)} routines, {len(bad)} with mismatches, "
      f"{len(zero)} not called in this sweep", flush=True)
