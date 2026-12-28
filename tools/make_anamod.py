# Builds the AnaMod folder for the PS5 port from anamod-data.zip and the untouched disc files. Same steps as AnaMod's own patcher
# (MIT, patcher/internal/{bps,xenfile,install}), nothing is written to the disc folder. Usage: build.py <zip> <out folder> [path to leave out ...]
import sys,os,json,zipfile,zlib,hashlib,struct,binascii
from concurrent.futures import ProcessPoolExecutor
DISC=os.environ['P8_DISC']; TOL=277
sha=lambda b:hashlib.sha256(b).hexdigest()
def bps(src,p):
    assert p[:4]==b'BPS1'; sc,tc,pc=struct.unpack('<3I',p[-12:]); assert binascii.crc32(p[:-4])==pc,'patch damaged'
    pos=4; end=len(p)-12
    def num():
        nonlocal pos
        v,s=0,1
        while True:
            x=p[pos]; pos+=1; v+=(x&127)*s
            if x&128: return v
            s<<=7; v+=s
    ss,ts,ms=num(),num(),num(); pos+=ms; assert ss==len(src) and binascii.crc32(src)==sc,'wrong source'
    out=bytearray(); sp=tp=0
    while pos<end:
        a=num(); m=a&3; l=(a>>2)+1
        if m==0: out+=src[len(out):len(out)+l]
        elif m==1: out+=p[pos:pos+l]; pos+=l
        else:
            d=num(); d=-(d>>1) if d&1 else d>>1
            if m==2: sp+=d; out+=src[sp:sp+l]; sp+=l
            else:
                tp+=d; assert 0<=tp<len(out)
                while l:
                    c=out[tp:tp+l]; out+=c; tp+=len(c); l-=len(c)
    assert len(out)==ts and binascii.crc32(out)==tc,'bad result'; return bytes(out)
def inflate(b):
    d=zlib.decompressobj(-15); r=d.decompress(b)+d.flush(); assert d.eof; return r
def overrun(b):
    """The game unpacks in place: how far the output runs past input not read yet, in bytes."""
    d=zlib.decompressobj(-15); w=0; far=-len(b)
    for i in range(len(b)-1):
        w+=len(d.decompress(b[i:i+1])); far=max(far,w-i-1)
        if d.eof: break
    size=(len(inflate(b))+2047)//2048*2048; return far-(size-len(b)),size
def deflate(b,name):
    for ml,st in((9,0),(8,0),(9,1),(8,1)):
        c=zlib.compressobj(9,8,-15,ml,st); x=c.compress(b)+c.flush(); o,s=overrun(x)
        if len(x)<=s and o<=TOL: assert inflate(x)==b; return x,o
    raise SystemExit('does not fit in place: '+name)
def changed(a):
    f,diff=a; v=open(os.path.join(DISC,f['path']),'rb').read(); assert sha(v)==f['vanilla_sha256'],f['path']
    r=bps(inflate(v) if f.get('compressed') else v,diff); assert sha(r)==f['result_sha256'],f['path']
    if not f.get('compressed'): return f,r,len(r),None
    x,o=deflate(r,f['path']); return f,x,len(r),o
if __name__=='__main__':
    z=zipfile.ZipFile(sys.argv[1]); out=sys.argv[2]; skip=set(sys.argv[3:]); g=[g for g in json.loads(z.read('manifest.json'))['games'] if g['id']=='xen-us'][0]
    assert not os.path.exists(out),out+' exists'
    files={}; rows={}; table=None
    todo=[(f,z.read(f['diff'])) for f in g['changed'] if not f.get('table') and f['path'] not in skip]
    with ProcessPoolExecutor(6) as ex:
        for f,b,n,o in ex.map(changed,todo):
            files[f['path']]=b
            if o is not None: rows[f['toc_key']]=(n,len(b))
            print('changed',f['path'],n,len(b),'overrun',o)
    for f in g['added']:
        b=z.read(f['file']); assert sha(b)==f['sha256']; files[f['path']]=b
        if f.get('compressed'): o,s=overrun(b); assert o<=TOL and len(b)<=s; rows[f['toc_key']]=(len(inflate(b)),len(b)); print('added',f['path'],rows[f['toc_key']],'overrun',o)
    t=[f for f in g['changed'] if f.get('table')][0]; v=open(os.path.join(DISC,t['path']),'rb').read(); assert sha(v)==t['vanilla_sha256']
    magic,n,h=struct.unpack('>3I',v[:12]); assert magic==0x544F4331 and h==32
    T={k:(a,b,c) for k,a,b,c in struct.iter_unpack('>4I',v[32:32+16*n])}; assert len(T)==n
    for k,(a,b) in rows.items(): T[k]=(a,b,T.get(k,(0,0,0))[2])
    b=v[:4]+struct.pack('>I',len(T))+v[8:32]+b''.join(struct.pack('>4I',k,*T[k]) for k in sorted(T)); files[t['path']]=b+bytes(-len(b)%2048)
    print('table rows',n,'->',len(T),'bytes',len(v),'->',len(files[t['path']]))
    for p,b in files.items():
        d=os.path.join(out,p); os.makedirs(os.path.dirname(d),exist_ok=True); open(d,'wb').write(b)
    print(len(files),'files written')
