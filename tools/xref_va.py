# tools/xref_va.py VA...: aligned dword references to each VA in the XBE sections (vtables, tables)
import sys, struct
d=open('game_files/default.xbe','rb').read()
base=struct.unpack_from('<I',d,0x104)[0]; ns=struct.unpack_from('<I',d,0x11C)[0]; sh=struct.unpack_from('<I',d,0x120)[0]-base
for a in sys.argv[1:]:
    va=int(a,16); out=[]
    for i in range(ns):
        o=sh+i*56; v,vs,ra,rs=struct.unpack_from('<4I',d,o+4); blob=d[ra:ra+rs]; k=0
        while (k:=blob.find(struct.pack('<I',va),k))>=0:
            if k%4==0: out.append('%x'%(v+k))
            k+=1
    print(a, out)
