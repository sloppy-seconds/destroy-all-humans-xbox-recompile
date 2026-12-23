# tools/fdis_va.py LO HI REGEX: disassemble every function in [LO,HI) from its start (analysis/function_starts.json); print matching lines
import sys, json, re, struct, bisect, capstone
lo, hi = int(sys.argv[1],16), int(sys.argv[2],16); rx = re.compile(sys.argv[3])
starts = json.load(open("analysis/function_starts.json"))
d=open("game_files/default.xbe","rb").read()
base=struct.unpack_from("<I",d,0x104)[0]; n=struct.unpack_from("<I",d,0x11C)[0]; sh=struct.unpack_from("<I",d,0x120)[0]-base
secs=[struct.unpack_from("<5I",d,sh+i*56) for i in range(n)]
def off(v):
    for f,va,vs,raw,rs in secs:
        if va<=v<va+rs: return raw+v-va
md=capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.skipdata=True
i=bisect.bisect_left(starts, lo)
while i < len(starts) and starts[i] < hi:
    a, b = starts[i], starts[i+1]
    for ins in md.disasm(d[off(a):off(a)+(b-a)], a):
        t = "%s %s" % (ins.mnemonic, ins.op_str)
        if rx.search(t): print("%06x in %06x: %s" % (ins.address, a, t))
    i += 1
