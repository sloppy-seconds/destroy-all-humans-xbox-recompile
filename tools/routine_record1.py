# tools/routine_record1.py VA name file convention summary state [calls route window]
# Adds/updates one manifest entry and patches its checklist line + README counts. Nothing else.
import json, re, sys, glob, datetime
va, name, file, conv, summary, state = sys.argv[1:7]
va = "0x%08X" % int(va, 16)
calls, route, window = (sys.argv[7:10] + [None]*3)[:3]
today = datetime.date.today().isoformat()
import subprocess
g = subprocess.run([".venv/bin/python", "tools/routine_grade.py", "--va", va], capture_output=True, text=True).stdout
grade = re.search(r"grade (R\d\??)", g).group(1) if re.search(r"grade (R\d\??)", g) else "R3?"
why = [l.strip()[3:].strip() for l in g.splitlines() if re.match(r"\s+R\d ", l)]
e = {"va": va, "state": state, "owner": "claude", "claimed": today, "name": name, "file": file,
     "convention": conv, "summary": summary, "grade": grade, "grade_why": why}
if state == "verified":
    e["verified"] = {"calls": int(calls), "mismatches": 0, "route": route, "window_s": int(window), "date": today}
p = 'src/readable/manifest.json'; L = open(p).read().split('\n')
idx = [i for i, l in enumerate(L) if re.search(r'"va": "0x[0-9A-F]{8}"', l)]
ind = L[idx[0]][:len(L[idx[0]]) - len(L[idx[0]].lstrip())]
cur = next((i for i in idx if f'"va": "{va}"' in L[i]), None)
was = None
if cur is not None:
    old = json.loads(L[cur].strip().rstrip(',')); was = old.get("state"); old.update(e); e = old
    L[cur] = ind + json.dumps(e) + (',' if L[cur].rstrip().endswith(',') else '')
else:
    pos = next((i for i in idx if int(re.search(r'"va": "(0x[0-9A-F]{8})"', L[i]).group(1), 16) > int(va, 16)))
    L.insert(pos, ind + json.dumps(e) + ',')
open(p, 'w').write('\n'.join(L)); json.load(open(p))
# checklist line
for f in glob.glob('docs/routines/*.md'):
    s = open(f).read()
    m = re.search(r'^- \[[ x]\] \*\*' + va + r'\*\*.*$', s, re.M)
    if not m: continue
    line = re.sub(r' — \*\*(verified|written)\*\*.*$', '', m.group(0))
    if state == "verified":
        line = line.replace('- [ ]', '- [x]', 1) + f" — **verified** as `{name}` ({int(calls):,} calls, {window} s, {route}) · grade **{grade}**"
    else:
        line += f" — **written** as `{name}` · grade **{grade}**"
    s = s[:m.start()] + line + s[m.end():]; open(f, 'w').write(s); break
# README counts
if was != state:
    f = 'docs/routines/README.md'; s = open(f).read()
    def bump(m):
        v, rest = int(m.group(1)), m.group(0)
        return rest
    if state == "verified":
        s = re.sub(r'readable C: (\d+) verified', lambda m: f'readable C: {int(m.group(1))+1} verified', s, 1)
        key = {"R1": r'R1 (\d+),', "R2": r'R2 (\d+),', "R3?": r'R3\? (\d+),'}.get(grade)
        if key: s = re.sub(key, lambda m: m.group(0).replace(m.group(1), str(int(m.group(1))+1)), s, 1)
        if was == "written": s = re.sub(r'(\d+) written', lambda m: f'{int(m.group(1))-1} written', s, 1)
    elif state == "written":
        s = re.sub(r'(\d+) written', lambda m: f'{int(m.group(1))+1} written', s, 1)
    open(f, 'w').write(s)
print("recorded", va, name, state)
