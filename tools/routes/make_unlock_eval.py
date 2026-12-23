#!/usr/bin/env python3
"""Write a DAH_LUA_EVAL chunk that unlocks every weapon and ability progress key the
disc's scripts use (the d-pad abilities are unlocked the same way as weapons).

The key names are game data: the chunk goes to /var/tmp/dah-eval and this tool prints
counts only. Run with the project's venv:
  .venv/bin/python tools/routes/make_unlock_eval.py [--loop 3400]
then DAH_LUA_EVAL="$(cat /var/tmp/dah-eval/unlock_all.eval)".
"""
import argparse, glob, os, re, sys

ap = argparse.ArgumentParser()
ap.add_argument("--loop", type=int, default=3400, help="route loop at which the chunk runs")
a = ap.parse_args()

root = os.path.join(os.path.dirname(__file__), "..", "..", "game_files", "scripts_src")
keys = set()
for f in glob.glob(os.path.join(root, "sites", "**", "*.lua"), recursive=True):
    keys.update(re.findall(r'progress\.(?:AddKey|RemoveKey|HasKey)\("(weapon\.[a-z]+|ability\.[a-z]+)"', open(f, errors="ignore").read()))
if not keys:
    sys.exit("no keys found under game_files/scripts_src (extract the scripts first)")
out = "/var/tmp/dah-eval"
os.makedirs(out, exist_ok=True)
chunk = os.path.join(out, "unlock_all.lua")
with open(chunk, "w") as o:
    for k in sorted(keys):
        o.write(f'progress.AddKey("{k}")\n')
    o.write(f'OUT = "unlocked {len(keys)}"\n')
with open(os.path.join(out, "unlock_all.eval"), "w") as o:
    o.write(f"{a.loop}:{chunk}\n")
print(f"{len(keys)} weapon/ability keys; chunk and eval spec written under {out}")
