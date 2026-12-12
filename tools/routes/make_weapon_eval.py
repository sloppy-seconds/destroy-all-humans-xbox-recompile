#!/usr/bin/env python3
"""Build the DAH_LUA_EVAL chunk that equips one of Crypto's weapons, from the game's
own scripts, for routes that need a weapon before the mission hands one out.

The weapon names and the progress keys that unlock them are game data, so the chunk
is written under /var/tmp, never into the repo; this prints counts only.

    .venv/bin/python tools/routes/make_weapon_eval.py [--slot N] [--loop L]
    -> /var/tmp/dah-eval/alien_weapon_<N>.lua and /var/tmp/dah-eval/alien_weapon_<N>.eval

The chunk adds the weapon's progress key, equips it with the engine bindings, turns
on infinite ammo, and reports through health: SetHealth(0.25) when the equip
succeeded, 0.75 when it did not (readable at the character's +0xD8).
"""
import argparse, glob, os, re, sys

ap = argparse.ArgumentParser()
ap.add_argument("--slot", type=int, default=1, help="1-based index in the site's alien weapon list")
ap.add_argument("--loop", type=int, default=3400, help="route loop at which the chunk runs")
ap.add_argument("--list", type=int, default=2, help="which list table in the script (1-based); 2 is Crypto's")
ap.add_argument("--finite", action="store_true",
                help="leave ammo finite, so the power meter drains and recharges (files get a _finite suffix)")
a = ap.parse_args()

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "game_files", "scripts_src")
# The farm's site script that equips weapons: the one calling both the engine's
# playerCharacter.SetWeapon and playerShip.SetWeapon (it equips Crypto and the
# saucer). Its second list table is Crypto's (on-foot) weapons; an entry counts only if some
# script unlocks it with a progress key ending in its name.
all_keys = set()
for f in glob.glob(os.path.join(root, "sites", "**", "*.lua"), recursive=True):
    all_keys.update(re.findall(r'progress\.AddKey\("([^"]+)"\)', open(f, errors="ignore").read()))
items = []
for f in sorted(glob.glob(os.path.join(root, "sites", "farm", "**", "*.lua"), recursive=True)):
    text = open(f, errors="ignore").read()
    if "playerCharacter.SetWeapon(" not in text or "playerShip.SetWeapon(" not in text:
        continue
    lists = re.findall(r"items\s*=\s*\{([^}]*)\}", text)
    if len(lists) >= a.list:
        items = re.findall(r'"([^"]+)"', lists[a.list - 1])
        break
if not items:
    sys.exit("no weapon list found under game_files/scripts_src (extract the scripts first)")
name = items[a.slot - 1]
keys = {k for k in all_keys if k.endswith("." + name)}
if not keys:
    sys.exit(f"slot {a.slot}: no progress key unlocks it; wrong list?")
out = "/var/tmp/dah-eval"
os.makedirs(out, exist_ok=True)
tag = f"{a.slot}_finite" if a.finite else f"{a.slot}"
chunk = os.path.join(out, f"alien_weapon_{tag}.lua")
with open(chunk, "w") as o:
    for k in sorted(keys):
        o.write(f'progress.AddKey("{k}")\n')
    o.write(f'if playerCharacter.SetWeapon("{name}") then playerCharacter.SetHealth(0.25) '
            f'else playerCharacter.SetHealth(0.75) end\n')
    if not a.finite:
        o.write('playerCharacter.SetInfiniteWeaponAmmo(1)\n')
with open(os.path.join(out, f"alien_weapon_{tag}.eval"), "w") as o:
    o.write(f"{a.loop}:{chunk}\n")
print(f"{len(items)} alien weapons, slot {a.slot}: {len(keys)} progress key(s); chunk and eval spec written under {out}")
