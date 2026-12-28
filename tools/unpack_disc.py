#!/usr/bin/env python3
"""Unpack an Xbox 360 disc image (XDVDFS). Usage: unpack_disc.py image.iso out_dir"""
import os,struct,sys
f=open(sys.argv[1],'rb'); out=sys.argv[2]; n=by=0
for base in (0,0xFD90000,0x2080000,0x18300000):
    f.seek(base+0x10000); v=f.read(0x1c)
    if v[:20]==b'MICROSOFT*XBOX*MEDIA': break
else: sys.exit('no Xbox file system found')
print('partition at',hex(base))
def walk(sec,size,path):
    global n,by
    os.makedirs(path,exist_ok=True); f.seek(base+sec*2048); d=f.read(size); todo=[0]; seen=set(); e=[]
    while todo:
        o=todo.pop()
        if o in seen or o+14>len(d): continue
        seen.add(o); l,r,s,z,a,k=struct.unpack_from('<HHIIBB',d,o)
        if l==0xFFFF: continue
        name=d[o+14:o+14+k].decode('latin-1')
        if not name or '/' in name or '\\' in name or name in('.','..'): sys.exit('bad name %r'%name)
        e.append((name,s,z,a)); todo+=[x*4 for x in(l,r) if x]
    for name,s,z,a in e:
        p=os.path.join(path,name)
        if a&16:
            if z: walk(s,z,p)
            else: os.makedirs(p,exist_ok=True)
            continue
        n+=1; by+=z; f.seek(base+s*2048)
        with open(p,'wb') as w:
            left=z
            while left:
                b=f.read(min(left,1<<24))
                if not b: sys.exit('image ends early in '+p)
                w.write(b); left-=len(b)
s,z=struct.unpack_from('<II',v,20); walk(s,z,out); print(n,'files',round(by/1e9,2),'GB')
