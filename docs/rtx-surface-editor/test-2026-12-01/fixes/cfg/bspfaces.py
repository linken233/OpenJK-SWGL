import sys, zipfile, struct, glob, os
d, mp, want = sys.argv[1], sys.argv[2], sys.argv[3].lower()
found=None
for p in sorted(glob.glob(os.path.join(d, "*.pk3"))):
    try:
        z=zipfile.ZipFile(p); names={n.lower():n for n in z.namelist()}
        if mp.lower() in names: found=(p,z.read(names[mp.lower()]))
    except Exception: pass
p,data=found
def lump(i): return struct.unpack("<ii", data[8+8*i:16+8*i])
ofs,ln=lump(1)
shaders=[(data[ofs+i*72:ofs+i*72+64].split(b"\0")[0].decode("latin1"),)+struct.unpack("<ii",data[ofs+i*72+64:ofs+i*72+72]) for i in range(ln//72)]
ofs,ln=lump(13); SZ=148
cnt={}; types={}
for i in range(ln//SZ):
    sn,fog,st=struct.unpack("<iii",data[ofs+i*SZ:ofs+i*SZ+12])
    cnt[sn]=cnt.get(sn,0)+1; types.setdefault(sn,set()).add(st)
print("surfaces", ln//SZ, "rem", ln%SZ)
ofs,ln=lump(9); bs={}
for i in range(ln//12):
    pl,sn,draw=struct.unpack("<iii",data[ofs+i*12:ofs+i*12+12]); bs[sn]=bs.get(sn,0)+1
for i,s in enumerate(shaders):
    if want in s[0].lower(): print(i,s,"surfaces",cnt.get(i,0),types.get(i),"brushsides",bs.get(i,0))
